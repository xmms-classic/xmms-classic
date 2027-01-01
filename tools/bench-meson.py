#!/usr/bin/env python3
"""Measure Meson build, cache and concurrent-worktree timings as JSON."""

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
SOURCE_CHANGE = "libxmms/xentry.c"
PLUGIN_CHANGE = "Input/tonegen/tonegen.c"
HEADER_CHANGE = "xmms/xmms.h"
CONFIGS = {
    "default": {
        "setup_args": ["--buildtype=debugoptimized", "--prefix=/usr/local", "--libdir=lib"],
    },
    "minimal": {
        "setup_args": [
            "--buildtype=debugoptimized", "--prefix=/usr/local", "--libdir=lib",
            "-Dopengl=disabled", "-Dmikmod=disabled", "-Dvorbis=disabled",
        ],
    },
    "release": {
        "setup_args": ["--buildtype=release", "--prefix=/usr/local", "--libdir=lib"],
    },
}


def utcnow():
    return datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def run_capture(cmd, cwd=None, env=None):
    try:
        proc = subprocess.run(
            cmd, cwd=cwd, env=env, text=True,
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
        )
        return proc.stdout.strip()
    except OSError:
        return ""


def first_line(cmd, env=None):
    output = run_capture(cmd, env=env)
    return output.splitlines()[0] if output else None


def git(*args):
    return run_capture(["git", "-C", str(ROOT), *args])


def base_env(extra=None):
    env = dict(os.environ)
    for key in (
        "MAKEFLAGS", "MFLAGS", "CFLAGS", "CPPFLAGS", "LDFLAGS", "CC", "CXX",
        "CCACHE_DIR", "CCACHE_BASEDIR", "CCACHE_NOHASHDIR", "CCACHE_DISABLE",
        "XMMS_BUILD_JOBS", "XMMS_BUILD_PRIORITY", "XMMS_SCHED_DIR",
        "XMMS_CCACHE", "XMMS_CCACHE_DIR", "XMMS_NATIVE_MAX_JOBS",
        "XMMS_CONTAINER_MAX_JOBS", "XMMS_CONTAINER_CPUS",
        "XMMS_SLOT_WAIT_SECS", "XMMS_NATIVE_BUILD_SECS",
    ):
        env.pop(key, None)
    env["LC_ALL"] = "C.UTF-8"
    env["TZ"] = "UTC"
    if extra:
        env.update(extra)
    return env


def extract_revision(dest, revision):
    dest.mkdir(parents=True)
    archive = subprocess.Popen(["git", "-C", str(ROOT), "archive", revision], stdout=subprocess.PIPE)
    unpack = subprocess.run(["tar", "-x", "-C", str(dest)], stdin=archive.stdout)
    archive.wait()
    if archive.returncode or unpack.returncode:
        raise RuntimeError(f"cannot extract {revision} into {dest}")


def read_tail(path, limit=8000):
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
        cwd=cwd, env=env, stdout=handle, stderr=subprocess.STDOUT,
        start_new_session=True,
    )
    return {
        "command": [str(c) for c in command], "started": started, "proc": proc,
        "handle": handle, "metrics": metrics, "log": log_path,
        "started_at": utcnow(),
    }


def finish_timed(handle, finished=None):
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
        wall, user, system, rss, _percent, trc = fields[-6:]
        result = {
            "elapsed_seconds": round(elapsed, 3),
            "gnu_time_elapsed_seconds": float(wall),
            "cpu_seconds": round(float(user) + float(system), 2),
            "max_rss_kb": int(rss),
            "time_exit_code": int(trc),
        }
    else:
        result = {"elapsed_seconds": round(elapsed, 3), "error": "missing time metrics"}
    result.update({
        "command": " ".join(handle["command"]),
        "exit_code": rc,
        "started_at": handle["started_at"],
        "finished_at": utcnow(),
    })
    if rc != 0:
        result["log_tail"] = read_tail(handle["log"])
    return result


def run_timed(command, cwd, env, log_path):
    return finish_timed(start_timed(command, cwd, env, log_path))


def save_results(path, data):
    clean = {k: v for k, v in data.items() if k != "_out"}
    tmp = Path(str(path) + ".tmp")
    tmp.parent.mkdir(parents=True, exist_ok=True)
    tmp.write_text(json.dumps(clean, indent=2, sort_keys=False) + "\n", encoding="utf-8")
    os.replace(tmp, path)


def collect_metadata(revision):
    os_release = {}
    if Path("/etc/os-release").exists():
        for line in Path("/etc/os-release").read_text().splitlines():
            if "=" in line:
                key, value = line.split("=", 1)
                os_release[key] = value.strip('"')
    mem_total = None
    if Path("/proc/meminfo").exists():
        for line in Path("/proc/meminfo").read_text().splitlines():
            if line.startswith("MemTotal:"):
                mem_total = int(line.split()[1])
    uname = os.uname()
    ccache = shutil.which("ccache")
    return {
        "generated_at": utcnow(),
        "revision": revision,
        "commit_subject": git("log", "-1", "--format=%s", revision),
        "checkout_status": git("status", "--porcelain"),
        "host": {
            "hostname": uname.nodename,
            "kernel": uname.release,
            "machine": uname.machine,
            "os_pretty_name": os_release.get("PRETTY_NAME"),
            "cpu_model": first_line(
                ["sh", "-c", "grep -m1 '^model name' /proc/cpuinfo | cut -d: -f2- | xargs"]
            ),
            "logical_cpus": os.cpu_count(),
            "mem_total_kb": mem_total,
        },
        "tools": {
            "gcc": first_line(["gcc", "--version"]),
            "clang": first_line(["clang", "--version"]),
            "meson": first_line(["meson", "--version"]),
            "ninja": first_line(["ninja", "--version"]),
            "just": first_line(["just", "--version"]),
            "ccache": first_line([ccache, "--version"]) if ccache else None,
            "ccache_path": ccache,
        },
        "job_limits": {
            "native_max_jobs": 6,
            "slot_wait_seconds": 600,
            "native_build_seconds": 600,
            "focused_run_seconds": 600,
            "logical_cpus": os.cpu_count(),
        },
        "cache_state": {
            "native": "uncached (CC=gcc, CCACHE_DISABLE=1)",
            "ccache": "cold and warm cache with isolated CCACHE_DIR" if ccache else "skipped",
            "worktrees": "uncached (XMMS_CCACHE=0)",
            "temporary_workdir": "isolated per repetition; removed unless --keep",
        },
    }


def check_ok(result, label):
    if result["exit_code"] != 0:
        raise RuntimeError(f"{label} failed: {result.get('log_tail')}")


def run_native(revision, results, workdir, config_names, reps, jobs, keep):
    native = results.setdefault("meson", {})
    base = base_env()
    for config in config_names:
        spec = CONFIGS[config]
        block = native.setdefault(
            config,
            {"setup_args": spec["setup_args"], "configure": [], "scenarios": {}},
        )
        for rep in range(1, reps + 1):
            repdir = workdir / f"native-{config}-{rep}"
            shutil.rmtree(repdir, ignore_errors=True)
            extract_revision(repdir, revision)
            env = {**base, "CC": "gcc", "CCACHE_DISABLE": "1"}
            setup_cmd = [
                "meson", "setup", "build", "--wrap-mode=nodownload",
                "-Dgtk-mcp=disabled", *spec["setup_args"],
            ]
            configure = run_timed(
                setup_cmd, repdir, env, repdir / "logs" / "configure.log"
            )
            configure["repetition"] = rep
            block["configure"].append(configure)
            save_results(results["_out"], results)
            check_ok(configure, f"setup {config} rep {rep}")
            for name, changed in (
                ("clean_build", None),
                ("no_change_build", None),
                ("single_source_rebuild", SOURCE_CHANGE),
                ("single_plugin_rebuild", PLUGIN_CHANGE),
                ("shared_header_rebuild", HEADER_CHANGE),
            ):
                if changed:
                    with open(repdir / changed, "a", encoding="utf-8") as handle:
                        handle.write("\n")
                result = run_timed(
                    ["meson", "compile", "-C", "build", f"-j{jobs}"],
                    repdir, env, repdir / "logs" / f"{name}.log",
                )
                result.update({"repetition": rep, "changed_file": changed})
                block["scenarios"].setdefault(name, []).append(result)
                save_results(results["_out"], results)
                check_ok(result, f"{name} {config} rep {rep}")
            focused = repdir / "build" / "tests" / "test-xentry"
            focused.unlink(missing_ok=True)
            build = run_timed(
                ["meson", "compile", "-C", "build", f"-j{jobs}", "tests/test-xentry"],
                repdir, env, repdir / "logs" / "focused_test_build.log",
            )
            build["repetition"] = rep
            block["scenarios"].setdefault("focused_test_build", []).append(build)
            run = run_timed(
                ["./test-xentry"], repdir / "build" / "tests", env,
                repdir / "logs" / "focused_test_run.log",
            )
            run["repetition"] = rep
            block["scenarios"].setdefault("focused_test_run", []).append(run)
            save_results(results["_out"], results)
            check_ok(build, f"focused test build {config} rep {rep}")
            check_ok(run, f"focused test run {config} rep {rep}")
            clean = block["scenarios"]["clean_build"][-1]
            print(f"meson {config} rep {rep}: setup {configure['elapsed_seconds']}s clean {clean['elapsed_seconds']}s", flush=True)
            if not keep:
                shutil.rmtree(repdir, ignore_errors=True)


def ccache_stats(ccache, env):
    stats = {}
    for line in run_capture([ccache, "--print-stats"], env=env).splitlines():
        if "\t" in line:
            key, value = line.split("\t", 1)
            try:
                stats[key] = int(value)
            except ValueError:
                pass
    return stats


def stats_delta(before, after):
    return {
        key: after.get(key, 0) - before.get(key, 0)
        for key in sorted(set(before) | set(after))
        if after.get(key, 0) != before.get(key, 0)
    }


def run_ccache(revision, results, workdir, jobs, keep):
    ccache = shutil.which("ccache")
    if not ccache:
        results["ccache"] = {
            "status": "skipped",
            "reason": "ccache is not installed on this host",
        }
        results.setdefault("skips", []).append({
            "scenario": "cold_and_warm_compiler_cache",
            "reason": "ccache is not installed on this host",
        })
        save_results(results["_out"], results)
        print("ccache skipped: not installed", flush=True)
        return
    repdir = workdir / "ccache-tree"
    cache_dir = workdir / "ccache-cache"
    shutil.rmtree(repdir, ignore_errors=True)
    shutil.rmtree(cache_dir, ignore_errors=True)
    cache_dir.mkdir(parents=True)
    extract_revision(repdir, revision)
    env = base_env({
        "CC": f"{ccache} gcc",
        "CCACHE_DIR": str(cache_dir),
        "CCACHE_BASEDIR": str(repdir),
        "CCACHE_NOHASHDIR": "1",
    })
    setup = run_timed(
        [
            "meson", "setup", "build", "--wrap-mode=nodownload",
            "-Dgtk-mcp=disabled", *CONFIGS["default"]["setup_args"],
        ],
        repdir, env, repdir / "logs" / "configure-ccache.log",
    )
    check_ok(setup, "ccache setup")
    shutil.rmtree(cache_dir)
    cache_dir.mkdir(parents=True)
    run_capture([ccache, "--zero-stats"], env=env)
    before = ccache_stats(ccache, env)
    cold = run_timed(
        ["meson", "compile", "-C", "build", f"-j{jobs}"],
        repdir, env, repdir / "logs" / "cold-ccache-build.log",
    )
    check_ok(cold, "cold ccache build")
    after_cold = ccache_stats(ccache, env)
    clean = run_timed(
        ["meson", "compile", "-C", "build", "--clean"],
        repdir, env, repdir / "logs" / "ccache-clean.log",
    )
    check_ok(clean, "ccache clean")
    before_warm = ccache_stats(ccache, env)
    warm = run_timed(
        ["meson", "compile", "-C", "build", f"-j{jobs}"],
        repdir, env, repdir / "logs" / "warm-ccache-build.log",
    )
    check_ok(warm, "warm ccache build")
    after_warm = ccache_stats(ccache, env)
    size = run_capture(["du", "-sk", str(cache_dir)]).split()
    results["ccache"] = {
        "status": "measured",
        "ccache_bin": ccache,
        "ccache_version": first_line([ccache, "--version"], env=env),
        "configure": setup,
        "clean": clean,
        "cold": cold,
        "warm": warm,
        "cold_stats_delta": stats_delta(before, after_cold),
        "warm_stats_delta": stats_delta(before_warm, after_warm),
        "ccache_dir_size_kib": int(size[0]) if size else None,
    }
    save_results(results["_out"], results)
    print(f"ccache: cold {cold['elapsed_seconds']}s warm {warm['elapsed_seconds']}s", flush=True)
    if not keep:
        shutil.rmtree(repdir, ignore_errors=True)
        shutil.rmtree(cache_dir, ignore_errors=True)


def worktree_env(base, key, sched):
    data = base / ("d" + key)
    cache = base / ("c" + key)
    data.mkdir(parents=True, exist_ok=True)
    cache.mkdir(parents=True, exist_ok=True)
    return base_env({
        "XDG_DATA_HOME": str(data),
        "XDG_CACHE_HOME": str(cache),
        "XMMS_SCHED_DIR": str(sched),
        "XMMS_CCACHE": "0",
    })


def create_worktree(workdir, name, revision):
    path = workdir / name
    run_capture(["git", "-C", str(ROOT), "worktree", "add", "--detach", str(path), revision])
    if not path.exists():
        raise RuntimeError(f"cannot create worktree {path}")
    return path


def remove_worktree(path):
    run_capture(["git", "-C", str(ROOT), "worktree", "remove", "--force", str(path)])
    shutil.rmtree(path, ignore_errors=True)


def profile_id(path, env):
    output = run_capture(
        ["sh", str(ROOT / "tools" / "worktree-profile.sh"), "ensure"],
        cwd=path, env=env,
    )
    for line in output.splitlines():
        if line.startswith("id="):
            return line.split("=", 1)[1]
    raise RuntimeError(f"cannot determine worktree profile id for {path}: {output}")


def scheduler_waits(sched, offset):
    log = sched / "events.log"
    lines = log.read_text(errors="replace").splitlines()[offset:] if log.exists() else []
    waits = {}
    for line in lines:
        match = re.search(r"acquire native .*owner=(\S+) waited=(\d+)s", line)
        if match:
            waits[match.group(1)] = int(match.group(2))
    return waits


def line_count(path):
    return len(path.read_text().splitlines()) if path.exists() else 0


def run_batch(entries, label, logs, sched):
    offset = line_count(sched / "events.log")
    started = []
    for entry in entries:
        handle = start_timed(
            ["just", "build", "debug"], entry["path"], entry["env"],
            logs / f"{label}-{entry['name']}.log",
        )
        handle.update({"name": entry["name"], "profile_id": entry["profile_id"]})
        started.append(handle)
    pending = list(started)
    while pending:
        now = time.monotonic()
        for handle in list(pending):
            if handle["proc"].poll() is not None:
                handle["finished"] = now
                pending.remove(handle)
        if pending:
            time.sleep(0.02)
    waits = scheduler_waits(sched, offset)
    results = []
    for handle in started:
        result = finish_timed(handle, finished=handle["finished"])
        result.update({
            "worktree": handle["name"],
            "profile_id": handle["profile_id"],
            "scheduler_owner": f"just-build:{handle['profile_id']}:debug",
            "queue_wait_seconds": waits.get(
                f"just-build:{handle['profile_id']}:debug", 0
            ),
        })
        check_ok(result, f"worktree {label} {handle['name']}")
        results.append(result)
    return results


def run_worktrees(revision, results, workdir, keep):
    if not shutil.which("just"):
        results["worktrees"] = {"status": "skipped", "reason": "just is not installed"}
        results.setdefault("skips", []).append({
            "scenario": "concurrent_worktrees",
            "reason": "just is not installed",
        })
        return
    logs = workdir / "worktree-logs"
    logs.mkdir(parents=True, exist_ok=True)
    sched = workdir / "sched-worktrees"
    sched.mkdir(parents=True, exist_ok=True)
    entries = []
    try:
        for index in range(1, 4):
            name = f"wt{index}"
            path = create_worktree(workdir, name, revision)
            env = worktree_env(workdir, f"w{index}", sched)
            pid = profile_id(path, env)
            setup = run_timed(
                ["just", "setup", "debug"], path, env,
                logs / f"configure-{name}.log",
            )
            check_ok(setup, f"worktree setup {name}")
            entries.append({
                "name": name, "path": path, "env": env,
                "profile_id": pid, "configure": setup,
            })
        cold = run_batch(entries, "cold", logs, sched)
        for entry in entries:
            with open(entry["path"] / SOURCE_CHANGE, "a", encoding="utf-8") as handle:
                handle.write("\n")
        warm = run_batch(entries, "warm", logs, sched)
        results["worktrees"] = {
            "status": "measured",
            "configure": [
                {**{k: e[k] for k in ("name", "profile_id")},
                 **{k: v for k, v in e["configure"].items()
                    if k in ("elapsed_seconds", "cpu_seconds", "max_rss_kb", "exit_code")}}
                for e in entries
            ],
            "cold": cold,
            "warm": warm,
        }
        save_results(results["_out"], results)
        print(
            "worktrees cold:",
            [r["elapsed_seconds"] for r in cold],
            "waited", [r["queue_wait_seconds"] for r in cold],
            flush=True,
        )
        print(
            "worktrees warm:",
            [r["elapsed_seconds"] for r in warm],
            "waited", [r["queue_wait_seconds"] for r in warm],
            flush=True,
        )
    finally:
        if not keep:
            for entry in entries:
                remove_worktree(entry["path"])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--revision", default="HEAD")
    parser.add_argument("--out", required=True)
    parser.add_argument("--sections", default="native,ccache,worktrees")
    parser.add_argument("--configs", default="default,minimal,release")
    parser.add_argument("--native-reps", type=int, default=3)
    parser.add_argument("--jobs", type=int, default=6)
    parser.add_argument("--work-dir", default=None)
    parser.add_argument("--keep", action="store_true")
    args = parser.parse_args()

    configs = [c.strip() for c in args.configs.split(",") if c.strip()]
    for config in configs:
        if config not in CONFIGS:
            parser.error(f"unknown config {config}")
    revision = git("rev-parse", "--verify", args.revision + "^{commit}")
    if not revision:
        parser.error(f"unknown revision {args.revision}")
    sections = [s.strip() for s in args.sections.split(",") if s.strip()]
    if args.work_dir:
        workdir = Path(args.work_dir)
        workdir.mkdir(parents=True, exist_ok=True)
    else:
        default_tmp = "/tmp/opencode" if Path("/tmp/opencode").is_dir() else tempfile.gettempdir()
        workdir = Path(tempfile.mkdtemp(prefix="meson-parity-", dir=default_tmp))
    results = {"schema": 1, "_out": args.out}
    results["metadata"] = collect_metadata(revision)
    results["measurement_plan"] = {
        "revision": revision,
        "configs": {
            name: CONFIGS[name]["setup_args"] for name in configs
        },
        "native_reps": args.native_reps,
        "jobs": args.jobs,
        "sections": sections,
    }
    save_results(args.out, results)
    try:
        if "native" in sections:
            run_native(revision, results, workdir, configs, args.native_reps, args.jobs, args.keep)
        if "ccache" in sections:
            run_ccache(revision, results, workdir, args.jobs, args.keep)
        if "worktrees" in sections:
            run_worktrees(revision, results, workdir, args.keep)
    finally:
        save_results(args.out, results)
        if not args.keep and not args.work_dir:
            shutil.rmtree(workdir, ignore_errors=True)


if __name__ == "__main__":
    main()
