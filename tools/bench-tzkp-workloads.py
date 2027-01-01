#!/usr/bin/env python3
"""Measure just-recipe test workloads (focused, smoke, selection, full suite,
concurrent worktrees) as JSON for the xmms-classic-tzkp.1.1 baseline.

Runs against a scratch worktree extracted from the target revision so the
calling checkout stays clean. Every timed step is a real just recipe or the
same script the recipes call, driven through the shared scheduler.
"""

import argparse
import datetime
import json
import os
import re
import shutil
import statistics
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TIME = "/usr/bin/time"
TIME_FORMAT = "%e\t%U\t%S\t%M\t%P\t%x"
FOCUSED = "test-xentry"
EDITS = {
    "source": "libxmms/xentry.c",
    "header": "xmms/xmms.h",
    "test": "tests/test-xentry.c",
    "plugin": "Input/tonegen/tonegen.c",
    "fixture": "tests/fixture-input-plugin.c",
}


def utcnow():
    return datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def run_capture(cmd, cwd=None, env=None):
    try:
        proc = subprocess.run(cmd, cwd=cwd, env=env, text=True,
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        return proc.stdout.strip()
    except OSError:
        return ""


def first_line(cmd, env=None):
    out = run_capture(cmd, env=env)
    return out.splitlines()[0] if out else None


def git(*args):
    return run_capture(["git", "-C", str(ROOT), *args])


def base_env(extra=None):
    env = dict(os.environ)
    for key in ("MAKEFLAGS", "MFLAGS", "CFLAGS", "CPPFLAGS", "LDFLAGS", "CC", "CXX",
                "CCACHE_DIR", "CCACHE_BASEDIR", "CCACHE_NOHASHDIR", "CCACHE_DISABLE",
                "XMMS_BUILD_JOBS", "XMMS_BUILD_PRIORITY", "XMMS_SCHED_DIR",
                "XMMS_CCACHE", "XMMS_CCACHE_DIR", "XMMS_NATIVE_MAX_JOBS",
                "XMMS_CONTAINER_MAX_JOBS", "XMMS_CONTAINER_CPUS",
                "XMMS_SLOT_WAIT_SECS", "XMMS_NATIVE_BUILD_SECS"):
        env.pop(key, None)
    env["LC_ALL"] = "C.UTF-8"
    env["TZ"] = "UTC"
    if extra:
        env.update(extra)
    return env


def extract_revision(dest, revision):
    dest.mkdir(parents=True)
    archive = subprocess.Popen(
        ["git", "-C", str(ROOT), "archive", revision], stdout=subprocess.PIPE)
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
        start_new_session=True)
    return {"command": [str(c) for c in command], "started": started, "proc": proc,
            "handle": handle, "metrics": metrics, "log": log_path,
            "started_at": utcnow()}


def finish_timed(handle, finished=None):
    proc = handle["proc"]
    try:
        rc = proc.wait(timeout=3600)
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


def check_ok(result, label):
    if result["exit_code"] != 0:
        raise RuntimeError(f"{label} failed: {result.get('log_tail')}")


def ninja_phase_counts(build_dir):
    """Count compile and link edges recorded in the ninja log."""
    log = Path(build_dir) / ".ninja_log"
    if not log.exists():
        return {}
    counts = {"compile_edges": 0, "link_edges": 0, "other_edges": 0}
    for line in log.read_text(errors="replace").splitlines():
        parts = line.split("\t")
        if len(parts) < 5:
            continue
        out = parts[3]
        if out.endswith(".o") or out.endswith(".P") or out.endswith(".o.d"):
            counts["compile_edges"] += 1
        elif "/tests/" in f"/{out}" and ".so" not in out:
            counts["link_edges"] += 1
        else:
            counts["other_edges"] += 1
    return counts


def append_line(path):
    with open(path, "a", encoding="utf-8") as handle:
        handle.write("\n")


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


def profile_id(path, env):
    output = run_capture(
        ["sh", str(ROOT / "tools" / "worktree-profile.sh"), "ensure"],
        cwd=path, env=env)
    for line in output.splitlines():
        if line.startswith("id="):
            return line.split("=", 1)[1]
    raise RuntimeError(f"cannot determine worktree profile id for {path}: {output}")


def create_worktree(workdir, name, revision):
    path = workdir / name
    run_capture(["git", "-C", str(ROOT), "worktree", "add", "--detach", str(path), revision])
    if not path.exists():
        raise RuntimeError(f"cannot create worktree {path}")
    return path


def remove_worktree(path):
    run_capture(["git", "-C", str(ROOT), "worktree", "remove", "--force", str(path)])
    shutil.rmtree(path, ignore_errors=True)


def scheduler_waits(sched, offset):
    log = sched / "events.log"
    lines = log.read_text(errors="replace").splitlines()[offset:] if log.exists() else []
    waits = {}
    for line in lines:
        match = re.search(r"acquire native .*owner=(\S+) waited=(\d+)s", line)
        if match:
            waits[match.group(1)] = int(match.group(2))
    return waits


def focused_recipe(path, env, log_dir, label):
    """One `just test test-xentry` run with scheduler wait recorded."""
    result = run_timed(["just", "test", FOCUSED], path, env, log_dir / f"{label}.log")
    return result


def run_focused(revision, results, workdir, warm_reps, keep):
    """Focused recipe: warm reps, cold-from-empty, per-file edits, control."""
    section = results.setdefault("focused_test", {"recipe": f"just test {FOCUSED}"})
    path = create_worktree(workdir, "focused", revision)
    env = worktree_env(workdir, "f1", workdir / "sched-workloads")
    try:
        pid = profile_id(path, env)
        section["worktree_profile_id"] = pid
        cold_setup = run_timed(["just", "setup", "debug"], path, env,
                               workdir / "logs" / "focused-cold-setup.log")
        check_ok(cold_setup, "focused cold setup")
        cold = focused_recipe(path, env, workdir / "logs", "focused-cold")
        cold["phase_counts"] = ninja_phase_counts(path / "build" / "debug")
        cold["setup"] = {k: cold_setup[k] for k in
                         ("elapsed_seconds", "cpu_seconds", "max_rss_kb", "exit_code")}
        section["cold_from_empty"] = cold
        save_results(results["_out"], results)
        warmup = focused_recipe(path, env, workdir / "logs", "focused-warmup")
        check_ok(warmup, "focused warmup")
        section["warmup"] = warmup
        warm = []
        for rep in range(1, warm_reps + 1):
            rep_result = focused_recipe(path, env, workdir / "logs", f"focused-warm-{rep}")
            rep_result["repetition"] = rep
            rep_result["phase_counts"] = ninja_phase_counts(path / "build" / "debug")
            check_ok(rep_result, f"focused warm rep {rep}")
            warm.append(rep_result)
        section["warm_reps"] = warm
        times = [r["elapsed_seconds"] for r in warm]
        section["warm_summary"] = {
            "reps": len(warm), "median_seconds": statistics.median(times),
            "min_seconds": min(times), "max_seconds": max(times),
            "spread_seconds": round(max(times) - min(times), 3),
        }
        edits = {}
        for name, rel in EDITS.items():
            append_line(path / rel)
            result = focused_recipe(path, env, workdir / "logs", f"focused-edit-{name}")
            result["changed_file"] = rel
            result["phase_counts"] = ninja_phase_counts(path / "build" / "debug")
            check_ok(result, f"focused edit {name}")
            edits[name] = result
            append_line(path / rel)  # second newline keeps the next edit a change
        section["after_edit"] = edits
        control = run_timed(
            ["meson", "compile", "-C", "build/debug", "-j6", f"tests/{FOCUSED}"],
            path, env, workdir / "logs" / "focused-control-direct.log")
        check_ok(control, "focused direct control")
        section["direct_compile_control"] = control
        save_results(results["_out"], results)
        print(f"focused: cold {cold['elapsed_seconds']}s "
              f"warm median {section['warm_summary']['median_seconds']}s", flush=True)
    finally:
        if not keep:
            remove_worktree(path)


def run_smoke(revision, results, workdir, reps, keep):
    section = results.setdefault("smoke", {"recipe": "just smoke"})
    path = create_worktree(workdir, "smoke", revision)
    env = worktree_env(workdir, "s1", workdir / "sched-workloads")
    try:
        profile_id(path, env)
        run_timed(["just", "setup", "debug"], path, env,
                  workdir / "logs" / "smoke-setup.log")
        warmup = run_timed(["just", "smoke"], path, env,
                           workdir / "logs" / "smoke-warmup.log")
        check_ok(warmup, "smoke warmup")
        section["warmup"] = warmup
        runs = []
        for rep in range(1, reps + 1):
            result = run_timed(["just", "smoke"], path, env,
                               workdir / "logs" / f"smoke-{rep}.log")
            result["repetition"] = rep
            check_ok(result, f"smoke rep {rep}")
            runs.append(result)
        section["reps"] = runs
        times = [r["elapsed_seconds"] for r in runs]
        section["summary"] = {
            "reps": len(runs), "median_seconds": statistics.median(times),
            "min_seconds": min(times), "max_seconds": max(times),
            "spread_seconds": round(max(times) - min(times), 3),
        }
        save_results(results["_out"], results)
        print(f"smoke: median {section['summary']['median_seconds']}s", flush=True)
    finally:
        if not keep:
            remove_worktree(path)


def run_selection(revision, results, workdir, reps, keep):
    """Preflight PR test selection on a warm build, as preflight.sh calls it."""
    section = results.setdefault("preflight_selection", {
        "command": "sh tools/meson-test-selection.sh <build> pr --no-rebuild"})
    path = create_worktree(workdir, "selection", revision)
    env = worktree_env(workdir, "p1", workdir / "sched-workloads")
    try:
        profile_id(path, env)
        run_timed(["just", "setup", "debug"], path, env,
                  workdir / "logs" / "selection-setup.log")
        run_timed(["just", "build", "debug"], path, env,
                  workdir / "logs" / "selection-build.log")
        runs = []
        for rep in range(1, reps + 1):
            result = run_timed(
                ["sh", "tools/meson-test-selection.sh", "build/debug", "pr",
                 "--no-rebuild"],
                path, env, workdir / "logs" / f"selection-{rep}.log")
            result["repetition"] = rep
            check_ok(result, f"selection rep {rep}")
            runs.append(result)
        section["reps"] = runs
        times = [r["elapsed_seconds"] for r in runs]
        section["summary"] = {"reps": len(runs), "median_seconds": statistics.median(times)}
        save_results(results["_out"], results)
        print(f"selection: median {section['summary']['median_seconds']}s", flush=True)
    finally:
        if not keep:
            remove_worktree(path)


def suite_summary(log_path):
    text = read_tail(log_path, 200000)
    passed = re.findall(r"^\s*(\d+)/\d+\s+tests? successful", text, re.M)
    failed = re.findall(r"^\s*(\d+)/\d+\s+tests? failed", text, re.M)
    skipped = re.findall(r"^\s*(\d+)/\d+\s+tests? skipped", text, re.M)
    return {"successful": passed[-1] if passed else None,
            "failed": failed[-1] if failed else None,
            "skipped": skipped[-1] if skipped else None}


def run_full_suite(revision, results, workdir, keep):
    """One clean full-suite run: empty build, setup, then the whole suite."""
    section = results.setdefault("full_suite", {
        "command": "just setup debug && meson test -C build/debug (suite: default)"})
    path = create_worktree(workdir, "full", revision)
    env = worktree_env(workdir, "u1", workdir / "sched-workloads")
    try:
        profile_id(path, env)
        setup = run_timed(["just", "setup", "debug"], path, env,
                          workdir / "logs" / "full-setup.log")
        check_ok(setup, "full suite setup")
        build = run_timed(["just", "build", "debug"], path, env,
                          workdir / "logs" / "full-build.log")
        check_ok(build, "full suite build")
        build["phase_counts"] = ninja_phase_counts(path / "build" / "debug")
        section["setup"] = setup
        section["build"] = build
        result = run_timed(["meson", "test", "-C", "build/debug"], path, env,
                           workdir / "logs" / "full-suite.log")
        result["suite_summary"] = suite_summary(workdir / "logs" / "full-suite.log")
        section["run"] = result
        save_results(results["_out"], results)
        print(f"full suite: build {build['elapsed_seconds']}s "
              f"run {result['elapsed_seconds']}s "
              f"summary {result['suite_summary']}", flush=True)
    finally:
        if not keep:
            remove_worktree(path)


def run_concurrent(revision, results, workdir, keep):
    """Two worktrees, distinct source edits, shared scheduler limit."""
    section = results.setdefault("concurrent_worktrees", {
        "command": "just build debug in two worktrees, distinct edits",
        "worktrees": 2})
    logs = workdir / "concurrent-logs"
    logs.mkdir(parents=True, exist_ok=True)
    sched = workdir / "sched-workloads"
    entries = []
    try:
        for index in (1, 2):
            path = create_worktree(workdir, f"conc{index}", revision)
            env = worktree_env(workdir, f"w{index}", sched)
            pid = profile_id(path, env)
            setup = run_timed(["just", "setup", "debug"], path, env,
                              logs / f"configure-conc{index}.log")
            check_ok(setup, f"concurrent setup {index}")
            entries.append({"name": f"conc{index}", "path": path, "env": env,
                            "profile_id": pid, "setup": setup})
        cold = []
        offset = sum(1 for _ in open(sched / "events.log")) if (sched / "events.log").exists() else 0
        handles = [start_timed(["just", "build", "debug"], e["path"], e["env"],
                               logs / f"cold-{e['name']}.log") for e in entries]
        pending = list(handles)
        while pending:
            now = time.monotonic()
            for h in list(pending):
                if h["proc"].poll() is not None:
                    h["finished"] = now
                    pending.remove(h)
            if pending:
                time.sleep(0.02)
        waits = scheduler_waits(sched, offset)
        for h, e in zip(handles, entries):
            result = finish_timed(h, finished=h["finished"])
            result.update({"worktree": e["name"], "profile_id": e["profile_id"],
                           "queue_wait_seconds": waits.get(
                               f"just-build:{e['profile_id']}:debug", 0)})
            check_ok(result, f"concurrent cold {e['name']}")
            cold.append(result)
        section["cold"] = cold
        # Distinct edits in each worktree, then rerun warm.
        append_line(entries[0]["path"] / EDITS["source"])
        append_line(entries[1]["path"] / EDITS["plugin"])
        offset = sum(1 for _ in open(sched / "events.log")) if (sched / "events.log").exists() else 0
        handles = [start_timed(["just", "build", "debug"], e["path"], e["env"],
                               logs / f"warm-{e['name']}.log") for e in entries]
        pending = list(handles)
        while pending:
            now = time.monotonic()
            for h in list(pending):
                if h["proc"].poll() is not None:
                    h["finished"] = now
                    pending.remove(h)
            if pending:
                time.sleep(0.02)
        waits = scheduler_waits(sched, offset)
        warm = []
        for h, e in zip(handles, entries):
            result = finish_timed(h, finished=h["finished"])
            result.update({"worktree": e["name"], "profile_id": e["profile_id"],
                           "queue_wait_seconds": waits.get(
                               f"just-build:{e['profile_id']}:debug", 0)})
            check_ok(result, f"concurrent warm {e['name']}")
            warm.append(result)
        section["warm_distinct_edits"] = warm
        section["warm_edits"] = {"conc1": EDITS["source"], "conc2": EDITS["plugin"]}
        save_results(results["_out"], results)
        print(f"concurrent warm: {[r['elapsed_seconds'] for r in warm]} "
              f"waited {[r['queue_wait_seconds'] for r in warm]}", flush=True)
    finally:
        if not keep:
            for entry in entries:
                remove_worktree(entry["path"])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--revision", default="HEAD")
    parser.add_argument("--out", required=True)
    parser.add_argument("--sections", default="focused,smoke,selection,full,concurrent")
    parser.add_argument("--warm-reps", type=int, default=5)
    parser.add_argument("--smoke-reps", type=int, default=3)
    parser.add_argument("--selection-reps", type=int, default=3)
    parser.add_argument("--work-dir", default=None)
    parser.add_argument("--keep", action="store_true")
    args = parser.parse_args()

    revision = git("rev-parse", "--verify", args.revision + "^{commit}")
    if not revision:
        parser.error(f"unknown revision {args.revision}")
    sections = [s.strip() for s in args.sections.split(",") if s.strip()]
    if args.work_dir:
        workdir = Path(args.work_dir)
        workdir.mkdir(parents=True, exist_ok=True)
    else:
        import tempfile
        default_tmp = "/tmp/opencode" if Path("/tmp/opencode").is_dir() else tempfile.gettempdir()
        workdir = Path(tempfile.mkdtemp(prefix="tzkp-workloads-", dir=default_tmp))
    sched = workdir / "sched-workloads"
    sched.mkdir(parents=True, exist_ok=True)
    results = {"schema": 1, "_out": args.out}
    results["metadata"] = {
        "generated_at": utcnow(),
        "revision": revision,
        "commit_subject": git("log", "-1", "--format=%s", revision),
        "sections": sections,
        "warm_reps": args.warm_reps,
        "smoke_reps": args.smoke_reps,
        "scheduler_dir": str(sched),
        "memory_scope": ("max_rss_kb is GNU time %%M: the largest single process "
                         "RSS across the timed command and its descendants"),
        "edits": EDITS,
    }
    save_results(args.out, results)
    try:
        if "focused" in sections:
            run_focused(revision, results, workdir, args.warm_reps, args.keep)
        if "smoke" in sections:
            run_smoke(revision, results, workdir, args.smoke_reps, args.keep)
        if "selection" in sections:
            run_selection(revision, results, workdir, args.selection_reps, args.keep)
        if "full" in sections:
            run_full_suite(revision, results, workdir, args.keep)
        if "concurrent" in sections:
            run_concurrent(revision, results, workdir, args.keep)
    finally:
        save_results(args.out, results)
        if not args.keep and not args.work_dir:
            shutil.rmtree(workdir, ignore_errors=True)


if __name__ == "__main__":
    main()
