#!/usr/bin/env python3
"""Capture XMMS Classic build/test baseline measurements as JSON."""

import argparse
import datetime
import json
import os
import re
import shutil
import statistics
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TIME = "/usr/bin/time"
TIME_FORMAT = "%e\t%U\t%S\t%M\t%P\t%x"
GENERATED = ("aclocal.m4", "configure", "config.h.in", "Makefile.in",
             "xmms/i18n.h.in", "libxmms/aclocal.m4", "libxmms/configure",
             "libxmms/config.h.in", "libxmms/Makefile.in")
CONFIGS = {
    "default": {"args": [], "env": {}},
    "minimal": {"args": ["--disable-opengl", "--disable-mikmod", "--disable-vorbis"], "env": {}},
    "release": {"args": [], "env": {"CFLAGS": "-O3 -DNDEBUG"}},
}
SOURCE_CHANGE = "libxmms/xentry.c"
PLUGIN_CHANGE = "Input/wav/wav.c"
HEADER_CHANGE = "xmms/xmms.h"
FOCUSED_TEST = "test-xentry"
CI_IMAGE = ("ghcr.io/xmms-classic/xmms-classic/ci-noble@sha256:"
            "7dc77834c54234b00e33c7ae78ce3d486748527ca25d9c6e8023c8526a96ad15")


def utcnow():
    return datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def run_capture(cmd, cwd=None, env=None):
    try:
        p = subprocess.run(cmd, cwd=cwd, env=env, text=True,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        return p.stdout.strip()
    except OSError:
        return ""


def first_line(cmd, cwd=None, env=None):
    out = run_capture(cmd, cwd=cwd, env=env)
    return out.splitlines()[0] if out else None


def git(*args, cwd=None):
    return run_capture(["git", "-C", str(cwd or ROOT), *args])


def base_env(extra=None):
    env = dict(os.environ)
    for key in ("MAKEFLAGS", "MFLAGS", "CFLAGS", "CPPFLAGS", "LDFLAGS", "CC",
                "CXX", "XMMS_BUILD_JOBS", "XMMS_BUILD_PRIORITY", "XMMS_SCHED_DIR",
                "XMMS_NATIVE_MAX_JOBS", "XMMS_CONTAINER_MAX_JOBS",
                "XMMS_CONTAINER_CPUS", "XMMS_SLOT_WAIT_SECS", "XMMS_NATIVE_BUILD_SECS"):
        env.pop(key, None)
    env["LC_ALL"] = "C.UTF-8"
    env["TZ"] = "UTC"
    if extra:
        env.update(extra)
    return env


def touch_generated(path):
    for rel in GENERATED:
        p = path / rel
        if p.exists():
            os.utime(p, None)


def extract_revision(dest, revision):
    dest.mkdir(parents=True)
    p1 = subprocess.Popen(["git", "-C", str(ROOT), "archive", revision], stdout=subprocess.PIPE)
    p2 = subprocess.run(["tar", "-x", "-C", str(dest)], stdin=p1.stdout)
    p1.wait()
    if p1.returncode or p2.returncode:
        raise RuntimeError(f"cannot extract {revision} into {dest}")
    touch_generated(dest)


def read_tail(path, limit=4000):
    try:
        return Path(path).read_text(errors="replace")[-limit:]
    except OSError:
        return ""


def start_timed(command, cwd, env, log_path):
    log_path = Path(log_path)
    log_path.parent.mkdir(parents=True, exist_ok=True)
    metrics = log_path.with_suffix(log_path.suffix + ".time")
    handle = open(log_path, "wb")
    started = time.monotonic()
    proc = subprocess.Popen(
        [TIME, "-f", TIME_FORMAT, "-o", str(metrics), "--", *command],
        cwd=cwd, env=env, stdout=handle, stderr=subprocess.STDOUT, start_new_session=True)
    return {"command": [str(c) for c in command], "started": started, "proc": proc,
            "handle": handle, "metrics": metrics, "log": log_path, "started_at": utcnow()}


def finish_timed(handle, capture_output=False, finished=None):
    proc = handle["proc"]
    try:
        rc = proc.wait(timeout=1800)
    except subprocess.TimeoutExpired:
        os.killpg(proc.pid, 15)
        time.sleep(2)
        os.killpg(proc.pid, 9)
        rc = proc.wait()
    elapsed = (finished if finished is not None else time.monotonic()) - handle["started"]
    handle["handle"].close()
    lines = handle["metrics"].read_text().strip().splitlines() if handle["metrics"].exists() else []
    fields = lines[-1].split("\t") if lines else []
    if len(fields) >= 6:
        wall, user, sys_, rss, pct, trc = fields[-6:]
        result = {
            "elapsed_seconds": round(elapsed, 3), "gnu_time_elapsed_seconds": float(wall),
            "user_seconds": float(user), "system_seconds": float(sys_),
            "cpu_seconds": round(float(user) + float(sys_), 2),
            "cpu_percent": int(pct.rstrip("%")) if pct.rstrip("%").isdigit() else None,
            "max_rss_kb": int(rss), "time_exit_code": int(trc),
        }
    else:
        result = {"elapsed_seconds": round(elapsed, 3), "error": "missing time metrics"}
    result.update({"command": " ".join(handle["command"]), "exit_code": rc,
                   "started_at": handle["started_at"], "finished_at": utcnow()})
    if capture_output:
        result["output"] = read_tail(handle["log"], 12000)
    if rc != 0:
        result["log_tail"] = read_tail(handle["log"])
    return result


def run_timed(command, cwd, env, log_path, capture_output=False):
    return finish_timed(start_timed(command, cwd, env, log_path), capture_output)


def clean_run_result(result):
    return {k: v for k, v in result.items() if k not in ("started_at", "finished_at")}


def parse_configure(log_path):
    summary, active = {}, False
    for line in Path(log_path).read_text(errors="replace").splitlines():
        if line.strip() == "Configuration:":
            active = True
            continue
        if active:
            m = re.match(r"^\s{2}([^:]+):\s*(.*)$", line)
            if not m:
                break
            summary[m.group(1).strip()] = m.group(2).strip()
    return summary


def read_makefile_value(tree, var):
    mf = (tree / "Makefile").read_text(errors="replace")
    m = re.search(rf"^{re.escape(var)} = (.*)$", mf, re.M)
    return m.group(1).strip() if m else None


def parse_skips_and_tail(log_path):
    text = Path(log_path).read_text(errors="replace")
    skips = [l.strip() for l in text.splitlines() if re.search(r"\bSKIP\b|\(skipped", l)]
    return skips, text[-3000:]


def summarize(runs):
    if not runs:
        return {}
    walls = [r["elapsed_seconds"] for r in runs if "elapsed_seconds" in r]
    cpus = [r["cpu_seconds"] for r in runs if "cpu_seconds" in r]
    rss = [r["max_rss_kb"] for r in runs if "max_rss_kb" in r]
    out = {"repetitions": len(runs)}
    if walls:
        out["elapsed_seconds"] = {
            "median": round(statistics.median(walls), 3), "min": round(min(walls), 3),
            "max": round(max(walls), 3), "mean": round(statistics.mean(walls), 3),
            "stdev": round(statistics.stdev(walls), 3) if len(walls) > 1 else 0.0,
        }
    if cpus:
        out["median_cpu_seconds"] = round(statistics.median(cpus), 2)
    if rss:
        out["median_max_rss_kb"] = int(statistics.median(rss))
    return out


def load_results(path):
    if path and Path(path).exists():
        return json.loads(Path(path).read_text())
    return {"schema": 1, "skips": []}


def save_results(path, data):
    if data.get("native"):
        data["summary"] = {
            "native": {cfg: {name: summarize(runs) for name, runs in cdata["scenarios"].items()}
                       for cfg, cdata in data["native"].items()},
            "configure": {cfg: summarize(cdata["configure"]) for cfg, cdata in data["native"].items()},
        }
    clean = {k: v for k, v in data.items() if k != "_out"}
    tmp = Path(str(path) + ".tmp")
    tmp.parent.mkdir(parents=True, exist_ok=True)
    tmp.write_text(json.dumps(clean, indent=2, sort_keys=False) + "\n")
    os.replace(tmp, path)


def collect_metadata(revision):
    uname = os.uname()
    os_release = {}
    if Path("/etc/os-release").exists():
        for line in Path("/etc/os-release").read_text().splitlines():
            if "=" in line:
                k, v = line.split("=", 1)
                os_release[k] = v.strip('"')
    mem_total = None
    if Path("/proc/meminfo").exists():
        for line in Path("/proc/meminfo").read_text().splitlines():
            if line.startswith("MemTotal:"):
                mem_total = int(line.split()[1])
    ccache = shutil.which("ccache")
    tools = {
        "gcc": first_line(["gcc", "--version"]), "cc": first_line(["cc", "--version"]),
        "gcc_target": first_line(["gcc", "-dumpmachine"]), "ld": first_line(["ld", "--version"]),
        "make": first_line(["make", "--version"]), "autoconf": first_line(["autoconf", "--version"]),
        "automake": first_line(["automake", "--version"]), "libtool": first_line(["libtool", "--version"]),
        "pkg_config": first_line(["pkg-config", "--version"]),
        "glib": first_line(["pkg-config", "--modversion", "glib-2.0"]),
        "gtk4": first_line(["pkg-config", "--modversion", "gtk4"]),
        "ccache": first_line([ccache, "--version"]) if ccache else None,
        "ccache_path": ccache, "clang": first_line(["clang", "--version"]),
        "hyperfine": first_line(["hyperfine", "--version"]),
        "podman": first_line(["podman", "--version"]), "cppcheck": first_line(["cppcheck", "--version"]),
    }
    return {
        "generated_at": utcnow(), "revision": revision,
        "commit_subject": git("log", "-1", "--format=%s", revision), "repo_root": str(ROOT),
        "checkout_status": git("status", "--porcelain"),
        "host": {
            "hostname": uname.nodename, "kernel": uname.release, "machine": uname.machine,
            "os_pretty_name": os_release.get("PRETTY_NAME"),
            "os_version_id": os_release.get("VERSION_ID"),
            "cpu_model": first_line(["sh", "-c", "grep -m1 '^model name' /proc/cpuinfo | cut -d: -f2- | xargs"]),
            "logical_cpus": os.cpu_count(), "mem_total_kb": mem_total,
            "loadavg_at_start": [round(x, 2) for x in os.getloadavg()],
        },
        "tools": tools,
        "job_limits": {
            "native_max_jobs": 6, "container_max_jobs": 4, "container_cpus": 4,
            "slot_wait_seconds": 600, "native_build_seconds": 600,
            "focused_run_seconds": 600, "gate_seconds": 2700, "logical_cpus": os.cpu_count(),
        },
        "cache_state": {
            "compiler_cache_default": "none (ccache not used for default/minimal/release scenarios)",
            "focused_container_cache": "empty for fresh worktree, reused for warm worktree",
            "ci_image": CI_IMAGE,
        },
    }


def run_native(revision, results, workdir, config_names, reps, jobs, keep):
    native = results.setdefault("native", {})
    base = base_env()
    for cname in config_names:
        spec = CONFIGS[cname]
        cdata = native.setdefault(cname, {"configure_args": spec["args"], "env": spec["env"],
                                          "configure": [], "scenarios": {}})
        for rep in range(1, reps + 1):
            repdir = workdir / f"native-{cname}-{rep}"
            shutil.rmtree(repdir, ignore_errors=True)
            extract_revision(repdir, revision)
            env = {**base, **spec["env"]}
            cfg = run_timed(["./configure", *spec["args"]], repdir, env, repdir / "logs" / "configure.log")
            cfg["repetition"] = rep
            cdata["configure"].append(cfg)
            if cfg["exit_code"] != 0:
                save_results(results["_out"], results)
                raise RuntimeError(f"configure failed for {cname} rep {rep}: {cfg.get('log_tail')}")
            cdata["features"] = parse_configure(repdir / "logs" / "configure.log")
            cdata["cflags"] = read_makefile_value(repdir, "CFLAGS")
            cdata["cc"] = read_makefile_value(repdir, "CC")
            cdata["ldflags"] = read_makefile_value(repdir, "LDFLAGS")
            for name, changed in (("clean_build", None), ("no_change_build", None),
                                  ("single_source_rebuild", SOURCE_CHANGE),
                                  ("single_plugin_rebuild", PLUGIN_CHANGE),
                                  ("shared_header_rebuild", HEADER_CHANGE)):
                if changed:
                    with open(repdir / changed, "a") as f:
                        f.write("\n")
                r = run_timed(["make", f"-j{jobs}"], repdir, env, repdir / "logs" / f"{name}.log")
                r.update({"repetition": rep, "changed_file": changed})
                cdata["scenarios"].setdefault(name, []).append(r)
                if r["exit_code"] != 0:
                    save_results(results["_out"], results)
                    raise RuntimeError(f"{name} failed for {cname} rep {rep}: {r.get('log_tail')}")
            focused = repdir / "tests" / FOCUSED_TEST
            focused.unlink(missing_ok=True)
            fb = run_timed(["make", "-C", "tests", FOCUSED_TEST], repdir, env,
                           repdir / "logs" / "focused_test_build.log")
            fb["repetition"] = rep
            cdata["scenarios"].setdefault("focused_test_build", []).append(fb)
            fr = run_timed([str(focused)], repdir / "tests", env, repdir / "logs" / "focused_test_run.log")
            fr["repetition"] = rep
            cdata["scenarios"].setdefault("focused_test_run", []).append(fr)
            if fb["exit_code"] != 0 or fr["exit_code"] != 0:
                save_results(results["_out"], results)
                raise RuntimeError(f"focused test failed for {cname} rep {rep}")
            print(f"native {cname} rep {rep}: clean {cdata['scenarios']['clean_build'][-1]['elapsed_seconds']}s", flush=True)
            save_results(results["_out"], results)
            if not keep:
                shutil.rmtree(repdir)


def ccache_stats(ccache_bin, env):
    stats = {}
    for line in run_capture([ccache_bin, "--print-stats"], env=env).splitlines():
        if "\t" in line:
            k, v = line.split("\t", 1)
            try:
                stats[k] = int(v)
            except ValueError:
                pass
    return stats


def stats_delta(before, after):
    return {k: after.get(k, 0) - before.get(k, 0) for k in sorted(set(before) | set(after))
            if after.get(k, 0) != before.get(k, 0)}


def run_ccache(revision, results, workdir, jobs, keep):
    ccache_bin = shutil.which("ccache")
    if not ccache_bin:
        results["ccache"] = {"status": "skipped", "reason": "ccache is not installed on this host"}
        results["skips"].append({"scenario": "cold_and_warm_compiler_cache",
                                 "reason": "ccache is not installed on this host"})
        save_results(results["_out"], results)
        print("ccache skipped: not installed", flush=True)
        return
    repdir = workdir / "ccache-tree"
    shutil.rmtree(repdir, ignore_errors=True)
    cache_dir = workdir / "ccache-cache"
    shutil.rmtree(cache_dir, ignore_errors=True)
    cache_dir.mkdir(parents=True)
    extract_revision(repdir, revision)
    env = base_env({"CC": "ccache gcc", "CCACHE_DIR": str(cache_dir)})
    cfg = run_timed(["./configure"], repdir, env, repdir / "logs" / "configure-ccache.log")
    if cfg["exit_code"] != 0:
        raise RuntimeError("ccache configure failed")
    shutil.rmtree(cache_dir)
    cache_dir.mkdir(parents=True)
    run_capture([ccache_bin, "--zero-stats"], env=env)
    before = ccache_stats(ccache_bin, env)
    cold = run_timed(["make", f"-j{jobs}"], repdir, env, repdir / "logs" / "cold-ccache-build.log")
    after_cold = ccache_stats(ccache_bin, env)
    if cold["exit_code"] != 0:
        raise RuntimeError(f"cold ccache build failed: {cold.get('log_tail')}")
    clean = run_timed(["make", "clean"], repdir, env, repdir / "logs" / "ccache-clean.log")
    if clean["exit_code"] != 0:
        raise RuntimeError("make clean failed before warm ccache build")
    before_warm = ccache_stats(ccache_bin, env)
    warm = run_timed(["make", f"-j{jobs}"], repdir, env, repdir / "logs" / "warm-ccache-build.log")
    after_warm = ccache_stats(ccache_bin, env)
    if warm["exit_code"] != 0:
        raise RuntimeError(f"warm ccache build failed: {warm.get('log_tail')}")
    results["ccache"] = {
        "status": "measured", "ccache_bin": ccache_bin,
        "ccache_version": first_line([ccache_bin, "--version"], env=env),
        "configure": cfg, "clean": clean, "cold": cold, "warm": warm,
        "cold_stats_delta": stats_delta(before, after_cold),
        "warm_stats_delta": stats_delta(before_warm, after_warm),
        "ccache_dir_size_kib": int(run_capture(["du", "-sk", str(cache_dir)]).split()[0]),
    }
    save_results(results["_out"], results)
    print(f"ccache: cold {cold['elapsed_seconds']}s warm {warm['elapsed_seconds']}s", flush=True)
    if not keep:
        shutil.rmtree(repdir)
        shutil.rmtree(cache_dir, ignore_errors=True)


def isolate_test_env(repdir, extra=None):
    home = repdir / "home"
    (home / ".config").mkdir(parents=True, exist_ok=True)
    runtime = repdir / "run"
    runtime.mkdir(mode=0o700, exist_ok=True)
    (repdir / "tmp").mkdir(exist_ok=True)
    (home / ".gitconfig").write_text("[user]\n\tname = XMMS Benchmark\n\temail = benchmark@example.invalid\n")
    env = base_env({"HOME": str(home), "XDG_RUNTIME_DIR": str(runtime),
                    "TMPDIR": str(repdir / "tmp")})
    for key in ("XDG_DATA_HOME", "XDG_CACHE_HOME", "XDG_CONFIG_HOME"):
        env.pop(key, None)
    if extra:
        env.update(extra)
    return env


def run_tests(revision, results, workdir, config_names, reps_map, jobs, keep):
    tests = results.setdefault("tests", {})
    for cname in config_names:
        spec = CONFIGS[cname]
        tdata = tests.setdefault(cname, {"configure_args": spec["args"], "env": spec["env"], "repetitions": []})
        reps = reps_map.get(cname, reps_map.get("*", 1))
        for rep in range(1, reps + 1):
            repdir = workdir / f"tests-{cname}-{rep}"
            shutil.rmtree(repdir, ignore_errors=True)
            create_worktree(workdir, repdir.name, revision)
            env = isolate_test_env(repdir, spec["env"])
            cfg = run_timed(["./configure", *spec["args"]], repdir, env, repdir / "logs" / "configure.log")
            if cfg["exit_code"] != 0:
                raise RuntimeError(f"tests configure failed {cname}: {cfg.get('log_tail')}")
            tdata["features"] = parse_configure(repdir / "logs" / "configure.log")
            build = run_timed(["make", f"-j{jobs}"], repdir, env, repdir / "logs" / "build.log")
            if build["exit_code"] != 0:
                raise RuntimeError(f"tests build failed {cname}: {build.get('log_tail')}")
            (repdir / "tests" / FOCUSED_TEST).unlink(missing_ok=True)
            fb = run_timed(["make", "-C", "tests", FOCUSED_TEST], repdir, env, repdir / "logs" / "focused-build.log")
            fr = run_timed([str(repdir / "tests" / FOCUSED_TEST)], repdir / "tests", env, repdir / "logs" / "focused-run.log")
            suite = run_timed(["dbus-run-session", "--", "xvfb-run", "--auto-servernum", "make", "check"],
                              repdir, env, repdir / "logs" / "make-check.log")
            skips, tail = parse_skips_and_tail(repdir / "logs" / "make-check.log")
            suite.update({"skip_lines": skips, "log_tail": tail})
            tdata["repetitions"].append({
                "repetition": rep, "setup_configure": clean_run_result(cfg),
                "setup_build": clean_run_result(build), "focused_test_build": fb,
                "focused_test_run": fr, "full_suite": suite,
            })
            save_results(results["_out"], results)
            print(f"tests {cname} rep {rep}: suite {suite['elapsed_seconds']}s exit {suite['exit_code']} skips {len(skips)}", flush=True)
            if suite["exit_code"] != 0 or fb["exit_code"] != 0 or fr["exit_code"] != 0:
                raise RuntimeError(f"tests failed {cname} rep {rep}")
            if not keep:
                remove_worktrees([repdir])


def create_worktree(base, name, revision):
    path = base / name
    out = run_capture(["git", "-C", str(ROOT), "worktree", "add", "--detach", str(path), revision])
    if not path.exists():
        raise RuntimeError(f"cannot create worktree {path}: {out}")
    touch_generated(path)
    return path


def remove_worktrees(paths):
    for path in paths:
        run_capture(["git", "-C", str(ROOT), "worktree", "remove", "--force", str(path)])
        shutil.rmtree(path, ignore_errors=True)


def worktree_env(base, key, sched_name):
    data, cache = base / ("d" + key), base / ("c" + key)
    data.mkdir(parents=True, exist_ok=True)
    cache.mkdir(parents=True, exist_ok=True)
    real_data = Path(os.environ.get("XDG_DATA_HOME") or (Path.home() / ".local" / "share"))
    containers = real_data / "containers"
    if containers.exists() and not (data / "containers").exists():
        os.symlink(containers, data / "containers")
    sched = base / ("sched-" + sched_name)
    sched.mkdir(parents=True, exist_ok=True)
    return base_env({"XDG_DATA_HOME": str(data), "XDG_CACHE_HOME": str(cache),
                     "XMMS_SCHED_DIR": str(sched)})


def worktree_profile_id(path, env):
    out = run_capture(["sh", str(ROOT / "tools" / "worktree-profile.sh"), "ensure"], cwd=path, env=env)
    for line in out.splitlines():
        if line.startswith("id="):
            return line.split("=", 1)[1]
    raise RuntimeError("cannot determine worktree profile id")


def configure_worktree(path, env, log_path):
    r = run_timed(["./configure"], path, env, log_path)
    if r["exit_code"] != 0:
        raise RuntimeError(f"worktree configure failed: {r.get('log_tail')}")
    return r


def scheduler_lines(sched_dir, offset):
    path = sched_dir / "events.log"
    return path.read_text(errors="replace").splitlines()[offset:] if path.exists() else []


def waited_by_owner(lines):
    waited = {}
    for line in lines:
        m = re.search(r"acquire native .*owner=(\S+) waited=(\d+)s", line)
        if m:
            waited[m.group(1)] = int(m.group(2))
    return waited


def line_count(path):
    return len(path.read_text().splitlines()) if path.exists() else 0


def start_batch(entries, batch_name, log_base):
    started = []
    for e in entries:
        h = start_timed(["make", "build"], e["path"], e["env"], log_base / f"{batch_name}-{e['name']}.log")
        h.update({"name": e["name"], "owner": e["owner"], "profile_id": e["profile_id"]})
        started.append(h)
    pending = list(started)
    while pending:
        now = time.monotonic()
        for h in list(pending):
            if h["proc"].poll() is not None:
                h["finished"] = now
                pending.remove(h)
        if pending:
            time.sleep(0.02)
    results = []
    for h in started:
        r = finish_timed(h, capture_output=True, finished=h["finished"])
        r.update({"worktree": h["name"], "profile_id": h["profile_id"], "scheduler_owner": h["owner"]})
        results.append(r)
    return results


def run_worktrees(revision, results, workdir, jobs, keep):
    section = results.setdefault("worktrees", {})
    section["job_limits"] = results.get("metadata", {}).get("job_limits")
    logs = workdir / "worktree-logs"
    logs.mkdir(parents=True, exist_ok=True)
    created = []
    try:
        single_path = create_worktree(workdir, "single-wt", revision)
        created.append(single_path)
        single_env = worktree_env(workdir, "s", "single")
        cfg = configure_worktree(single_path, single_env, logs / "single-configure.log")
        pid = worktree_profile_id(single_path, single_env)
        sched = workdir / "sched-single"
        before = line_count(sched / "events.log")
        cold = run_timed(["make", "build"], single_path, single_env,
                         logs / "single-cold-make-build.log", capture_output=True)
        lines = scheduler_lines(sched, before)
        cold.update({"queue_wait_seconds": waited_by_owner(lines).get(f"make-build:{pid}", 0),
                     "scheduler_events": lines})
        with open(single_path / SOURCE_CHANGE, "a") as f:
            f.write("\n")
        before = line_count(sched / "events.log")
        warm = run_timed(["make", "build"], single_path, single_env,
                         logs / "single-warm-make-build.log", capture_output=True)
        lines = scheduler_lines(sched, before)
        warm.update({"queue_wait_seconds": waited_by_owner(lines).get(f"make-build:{pid}", 0),
                     "scheduler_events": lines})
        section["single"] = {"configure": cfg, "cold": cold, "warm": warm, "profile_id": pid}
        print(f"worktrees single: cold {cold['elapsed_seconds']}s warm {warm['elapsed_seconds']}s", flush=True)
        save_results(results["_out"], results)
        if not keep:
            remove_worktrees([single_path])
            created.remove(single_path)

        entries = []
        for i in range(1, 4):
            name = f"wt{i}"
            path = create_worktree(workdir, name, revision)
            created.append(path)
            env = worktree_env(workdir, f"w{i}", "three")
            cfg_i = configure_worktree(path, env, logs / f"three-configure-{name}.log")
            pid_i = worktree_profile_id(path, env)
            entries.append({"name": name, "path": path, "env": env, "profile_id": pid_i,
                            "owner": f"make-build:{pid_i}", "configure": cfg_i})
        sched = workdir / "sched-three"
        before = line_count(sched / "events.log")
        cold_batch = start_batch(entries, "cold", logs)
        lines = scheduler_lines(sched, before)
        waits = waited_by_owner(lines)
        for r in cold_batch:
            r["queue_wait_seconds"] = waits.get(r["scheduler_owner"], 0)
        for e in entries:
            with open(e["path"] / SOURCE_CHANGE, "a") as f:
                f.write("\n")
        before = line_count(sched / "events.log")
        warm_batch = start_batch(entries, "warm", logs)
        lines2 = scheduler_lines(sched, before)
        waits2 = waited_by_owner(lines2)
        for r in warm_batch:
            r["queue_wait_seconds"] = waits2.get(r["scheduler_owner"], 0)
        section["three"] = {
            "configure": [{**{k: e[k] for k in ("name", "profile_id")}, **clean_run_result(e["configure"])}
                          for e in entries],
            "cold": cold_batch, "warm": warm_batch,
            "scheduler_events_cold": lines, "scheduler_events_warm": lines2,
        }
        save_results(results["_out"], results)
        print(f"worktrees three cold: {[r['elapsed_seconds'] for r in cold_batch]} waited {[r['queue_wait_seconds'] for r in cold_batch]}", flush=True)
        print(f"worktrees three warm: {[r['elapsed_seconds'] for r in warm_batch]} waited {[r['queue_wait_seconds'] for r in warm_batch]}", flush=True)
        if not keep:
            remove_worktrees([e["path"] for e in entries])
            created = [p for p in created if p not in [e["path"] for e in entries]]
    finally:
        if not keep and created:
            remove_worktrees(created)


def run_acceptance(revision, results, workdir, keep):
    logs = workdir / "accept-logs"
    logs.mkdir(parents=True, exist_ok=True)
    path = create_worktree(workdir, "accept-wt", revision)
    env = worktree_env(workdir, "a", "accept")
    try:
        cfg = run_timed(["./configure"], path, env, logs / "configure.log", capture_output=True)
        if cfg["exit_code"] != 0:
            raise RuntimeError("acceptance configure failed")
        pid = worktree_profile_id(path, env)
        r1 = run_timed(["make", "build"], path, env, logs / "fresh-make-build.log", capture_output=True)
        r2 = run_timed(["make", "test-local", "TESTS=test-xentry"], path, env,
                       logs / "fresh-test-local.log", capture_output=True)
        with open(path / SOURCE_CHANGE, "a") as f:
            f.write("\n")
        r3 = run_timed(["make", "build"], path, env, logs / "warm-make-build.log", capture_output=True)
        r4 = run_timed(["make", "build"], path, env, logs / "warm-no-change-make-build.log", capture_output=True)
        r5 = run_timed(["make", "test-local", "TESTS=test-xentry"], path, env,
                       logs / "warm-test-local.log", capture_output=True)
        results["acceptance"] = {
            "worktree": {"revision": revision, "profile_id": pid, "configure": cfg},
            "fresh_make_build": r1, "fresh_test_local_xentry": r2,
            "warm_make_build_after_source_change": r3, "warm_make_build_no_change": r4,
            "warm_test_local_xentry": r5,
        }
        save_results(results["_out"], results)
        print(f"acceptance: fresh build {r1['elapsed_seconds']}s test {r2['elapsed_seconds']}s; "
              f"warm build {r3['elapsed_seconds']}s test {r5['elapsed_seconds']}s", flush=True)
        for name in ("fresh_make_build", "fresh_test_local_xentry",
                     "warm_make_build_after_source_change", "warm_make_build_no_change",
                     "warm_test_local_xentry"):
            if results["acceptance"][name]["exit_code"] != 0:
                raise RuntimeError(f"acceptance {name} failed")
    finally:
        if not keep:
            remove_worktrees([path])


def parse_reps_map(text):
    mapping = {}
    for item in text.split(","):
        if item:
            if "=" in item:
                cfg, n = item.split("=", 1)
                mapping[cfg.strip()] = int(n)
            else:
                mapping["*"] = int(item)
    return mapping


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--revision", default="HEAD")
    parser.add_argument("--out", required=True)
    parser.add_argument("--sections", default="metadata,native,ccache,tests,worktrees,acceptance")
    parser.add_argument("--configs", default="default,minimal,release")
    parser.add_argument("--native-reps", type=int, default=3)
    parser.add_argument("--test-reps", default="default=2,minimal=1,release=1")
    parser.add_argument("--jobs", type=int, default=6)
    parser.add_argument("--work-dir", default=None)
    parser.add_argument("--keep", action="store_true")
    args = parser.parse_args()

    configs = [c.strip() for c in args.configs.split(",") if c.strip()]
    for c in configs:
        if c not in CONFIGS:
            parser.error(f"unknown config {c}")
    revision = git("rev-parse", "--verify", args.revision + "^{commit}")
    if not revision:
        parser.error(f"unknown revision {args.revision}")
    sections = [s.strip() for s in args.sections.split(",") if s.strip()]
    if args.work_dir:
        workdir = Path(args.work_dir)
        workdir.mkdir(parents=True, exist_ok=True)
    else:
        workdir = Path(tempfile.mkdtemp(prefix="b", dir="/tmp/opencode"))
    results = load_results(args.out)
    results["_out"] = args.out
    if "metadata" in sections or "metadata" not in results:
        results["metadata"] = collect_metadata(revision)
    results["metadata"]["loadavg_at_end"] = None
    plan = results.setdefault("measurement_plan", {})
    old_sections = plan.get("sections", [])
    plan.update({"configs": CONFIGS, "revision": revision, "native_reps": args.native_reps,
                 "test_reps": parse_reps_map(args.test_reps), "jobs": args.jobs,
                 "sections": list(dict.fromkeys(old_sections + sections))})
    save_results(args.out, results)
    try:
        if "native" in sections:
            run_native(revision, results, workdir, configs, args.native_reps, args.jobs, args.keep)
        if "ccache" in sections:
            run_ccache(revision, results, workdir, args.jobs, args.keep)
        if "tests" in sections:
            run_tests(revision, results, workdir, configs, parse_reps_map(args.test_reps), args.jobs, args.keep)
        if "worktrees" in sections:
            run_worktrees(revision, results, workdir, args.jobs, args.keep)
        if "acceptance" in sections:
            run_acceptance(revision, results, workdir, args.keep)
    finally:
        results["metadata"]["loadavg_at_end"] = [round(x, 2) for x in os.getloadavg()]
        results.pop("_out", None)
        save_results(args.out, results)
        if not args.keep and not args.work_dir:
            shutil.rmtree(workdir, ignore_errors=True)


if __name__ == "__main__":
    main()
