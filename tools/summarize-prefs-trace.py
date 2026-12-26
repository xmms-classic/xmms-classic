#!/usr/bin/env python3
"""Summarize Preferences measurement runs into a baseline report.

Reads the runs.tsv boundaries and per-run trace JSONL files produced by
tools/measure-prefs.sh and writes:

  summary.json   machine-readable aggregates (sample counts, p50/p95/max)
  summary.md     human-readable tables with every anomaly over 1 s

All interactive spans come from the monotonic stage traces; the wall
clock boundaries in runs.tsv only provide the X11 observable mapping
and closing delays, which monotonic cross-process timestamps cannot
see. Timestamps are microseconds.
"""
import json
import statistics
import sys
from pathlib import Path


def read_tsv(path):
    rows = []
    with path.open(encoding="utf-8") as handle:
        next(handle)
        for line in handle:
            run, boundary, wall_ns = line.rstrip("\n").split("\t")
            rows.append((int(run), boundary, int(wall_ns) // 1000))
    return rows


def read_trace(path):
    events = []
    with path.open(encoding="utf-8") as handle:
        for line in handle:
            line = line.strip()
            if not line.startswith("{"):
                continue
            try:
                events.append(json.loads(line))
            except json.JSONDecodeError:
                continue
    events.sort(key=lambda event: event["ts"])
    return events


def stage_ts(events, stage, occurrence=1):
    seen = 0
    for event in events:
        if event.get("stage") == stage:
            seen += 1
            if seen == occurrence:
                return event["ts"], event
    return None, None


def span(start, end):
    if start is None or end is None:
        return None
    return end - start


def split_sessions(events):
    """Split prefs-process events into sessions keyed by prefs.start."""
    sessions = []
    current = None
    for event in events:
        if event.get("proc") != "xmms-prefs":
            continue
        if event.get("stage") == "prefs.start":
            current = []
            sessions.append(current)
        if current is not None:
            current.append(event)
    return sessions


def session_spans(session):
    """Spans inside one prefs process session, in microseconds."""
    spans = {}
    start = session[0]["ts"] if session else None

    def stage(stage_name):
        for event in session:
            if event.get("stage") == stage_name:
                return event["ts"]
        return None

    spans["gtk-init"] = span(start, stage("prefs.gtk-init.end"))
    register = stage("ipc.register")
    spans["register"] = span(start, register)
    build_end = stage("prefs.window-build.end")
    spans["plugin-lists-and-window"] = span(register, build_end)
    spans["window-build-to-first-usable"] = span(build_end,
                                                 stage("prefs.first-usable"))
    spans["window-build-to-presented"] = span(build_end,
                                              stage("prefs.presented"))
    spans["start-to-first-usable"] = span(start, stage("prefs.first-usable"))
    spans["start-to-presented"] = span(start, stage("prefs.presented"))
    return spans


def run_spans(run, boundaries, events):
    """One run's spans in microseconds; missing observations are None."""
    spans = {}
    begin_ts, _ = stage_ts(events, "interaction.begin", 1)
    spawn_ts, _ = stage_ts(events, "core.spawn", 1)
    sessions = split_sessions(events)
    cold = session_spans(sessions[0]) if sessions else {}
    warm = session_spans(sessions[1]) if len(sessions) > 1 else {}
    cold_start = sessions[0][0]["ts"] if sessions else None
    warm_start = sessions[1][0]["ts"] if len(sessions) > 1 else None
    warm_begin, _ = stage_ts(events, "interaction.begin", 2)

    spans["cold.core-interaction-to-spawn"] = span(begin_ts, spawn_ts)
    spans["cold.core-spawn-to-prefs-start"] = span(spawn_ts, cold_start)
    for key, value in cold.items():
        spans[f"cold.{key}"] = value
    if sessions and cold.get("start-to-first-usable") is not None:
        spans["cold.core-interaction-to-first-usable"] = span(
            begin_ts, cold_start + cold["start-to-first-usable"])
    if sessions and cold.get("start-to-presented") is not None:
        spans["cold.core-interaction-to-presented"] = span(
            begin_ts, cold_start + cold["start-to-presented"])
    spans["warm.core-interaction-to-prefs-start"] = span(warm_begin,
                                                         warm_start)
    for key, value in warm.items():
        spans[f"warm.{key}"] = value

    ok_ts, _ = stage_ts(events, "prefs.ok", 1)
    apply_begin, _ = stage_ts(events, "prefs.apply.begin", 1)
    apply_end, _ = stage_ts(events, "prefs.apply.end", 1)
    exit_ok, _ = stage_ts(events, "prefs.exit", 1)
    spans["ok.click-to-apply-end"] = span(ok_ts, apply_end)
    spans["ok.apply-span"] = span(apply_begin, apply_end)
    spans["ok.apply-to-exit"] = span(apply_end, exit_ok)

    # The changed OK: second ok press carries a pending option edit and
    # the core records the changed-batch write.
    changed_ok, _ = stage_ts(events, "prefs.ok", 2)
    changed_begin, _ = stage_ts(events, "prefs.apply.begin", 2)
    changed_end, _ = stage_ts(events, "prefs.apply.end", 2)
    exit_all = [e["ts"] for e in events if e.get("stage") == "prefs.exit"]
    changed_exit = exit_all[2] if len(exit_all) > 2 else None
    spans["changed.click-to-apply-end"] = span(changed_ok, changed_end)
    spans["changed.apply-span"] = span(changed_begin, changed_end)
    spans["changed.apply-to-exit"] = span(changed_end, changed_exit)

    escapes = [e for e in events if e.get("stage") == "prefs.cancel" and
               "escape" in (e.get("detail") or "")]
    if escapes:
        last_escape = escapes[-1]["ts"]
        later = [ts for ts in exit_all if ts >= last_escape]
        spans["escape.click-to-exit"] = span(last_escape,
                                             later[0] if later else None)

    ipc_done = [e for e in events if e.get("stage") == "ipc.request.done"]
    spans["ipc.request-count"] = len(ipc_done)
    waits = []
    for event in ipc_done:
        detail = event.get("detail", "")
        for field in detail.split():
            if field.startswith("waited_us="):
                waits.append(int(field.split("=", 1)[1]))
    spans["ipc.waited-total"] = sum(waits)
    spans["ipc.waited-max"] = max(waits) if waits else None

    # Zero writes are the contract for unchanged OK and cancels: the
    # only disk write of a run must be the startup save.
    flush = [e for e in events if e.get("stage") == "config.flush.end"]
    disk = [e for e in events if e.get("stage") == "config.disk-write.end"]
    spans["config.flush-count"] = len(flush)
    spans["config.disk-write-count"] = len(disk)
    spans["already.recorded"] = len(
        [e for e in events if e.get("stage") == "core.prefs-already-open"])

    # The graceful shutdown (in-band quit command) traces shutdown.begin
    # and shutdown.teardown around the save; the disk write after
    # shutdown.begin is the quit save.
    shutdown_begin, _ = stage_ts(events, "shutdown.begin", 1)
    shutdown_teardown, _ = stage_ts(events, "shutdown.teardown", 1)
    spans["shutdown.total"] = span(shutdown_begin, shutdown_teardown)
    shutdown = [e for e in disk if shutdown_begin and e["ts"] > shutdown_begin]
    spans["shutdown.disk-write-count"] = len(shutdown)
    if shutdown:
        durations = []
        for event in shutdown:
            detail = event.get("detail", "")
            for field in detail.split():
                if field.startswith("waited_us="):
                    durations.append(int(field.split("=", 1)[1]))
        spans["shutdown.disk-write-total"] = sum(durations)
    if shutdown and shutdown_teardown:
        spans["shutdown.teardown"] = span(shutdown[-1]["ts"],
                                          shutdown_teardown)
    return spans


def wall_spans(boundaries):
    """Real-time observations from runs.tsv, in microseconds."""
    walls = {}
    by_boundary = {name: value for _, name, value in boundaries}
    pairs = [
        ("cold.x11-mapped", "cold.trigger", "cold.window-mapped"),
        ("ok.x11-closed", "ok.key", "ok.window-gone"),
        ("warm.x11-mapped", "warm.trigger", "warm.window-mapped"),
        ("escape.x11-closed", "escape.key", "escape.window-gone"),
        ("cold.x11-activate-to-mapped", "cold.activate",
         "cold.window-mapped"),
        ("warm.x11-activate-to-mapped", "warm.activate",
         "warm.window-mapped"),
        ("changed.x11-mapped", "changed.trigger", "changed.window-mapped"),
        ("changed.x11-activate-to-mapped", "changed.activate",
         "changed.window-mapped"),
        ("changed.x11-closed", "changed.ok-key", "changed.window-gone"),
    ]
    for name, start, end in pairs:
        if start in by_boundary and end in by_boundary:
            walls[name] = by_boundary[end] - by_boundary[start]
    return walls


def percentile(values, fraction):
    ordered = sorted(values)
    if not ordered:
        return None
    index = min(len(ordered) - 1, int(round(fraction * (len(ordered) - 1))))
    return ordered[index]


def summarize(samples):
    finite = [v for v in samples if isinstance(v, (int, float))]
    if not finite:
        return {"n": 0}
    return {
        "n": len(finite),
        "p50_us": percentile(finite, 0.50),
        "p95_us": percentile(finite, 0.95),
        "max_us": max(finite),
        "mean_us": round(statistics.mean(finite), 1),
    }


ANOMALY_US = 1_000_000


def format_us(value):
    if value is None:
        return "-"
    return f"{value / 1000:.1f} ms"


def main():
    if len(sys.argv) != 2:
        print("usage: summarize-prefs-trace.py <out-dir>", file=sys.stderr)
        return 2
    out_dir = Path(sys.argv[1])
    boundaries = read_tsv(out_dir / "runs.tsv")
    runs = sorted({run for run, _, _ in boundaries})
    by_run_boundaries = {
        run: [row for row in boundaries if row[0] == run] for run in runs
    }

    per_run = {}
    for run in runs:
        trace = out_dir / f"run-{run:03d}" / "trace.jsonl"
        if not trace.exists():
            print(f"warning: missing {trace}", file=sys.stderr)
            continue
        events = read_trace(trace)
        per_run[run] = {
            "trace": run_spans(run, by_run_boundaries[run], events),
            "walls": wall_spans(by_run_boundaries[run]),
        }

    names = []
    for data in per_run.values():
        for key in data["trace"]:
            if key not in names:
                names.append(key)
    wall_names = []
    for data in per_run.values():
        for key in data["walls"]:
            if key not in wall_names:
                wall_names.append(key)

    aggregate = {}
    anomalies = []
    counts = {}
    for name in names:
        if name.endswith(("-count", "-source")) or name == "already.recorded":
            continue
        samples = [data["trace"][name] for data in per_run.values()
                   if isinstance(data["trace"].get(name), (int, float))]
        aggregate[name] = summarize(samples)
        for run, data in per_run.items():
            value = data["trace"].get(name)
            if isinstance(value, (int, float)) and value > ANOMALY_US:
                anomalies.append((name, run, value))
    for name in names:
        if name.endswith("-count") or name == "already.recorded":
            counts[name] = [
                data["trace"].get(name) for data in per_run.values()
            ]
    wall_aggregate = {}
    for name in wall_names:
        samples = [data["walls"][name] for data in per_run.values()
                   if isinstance(data["walls"].get(name), (int, float))]
        wall_aggregate[name] = summarize(samples)
        for run, data in per_run.items():
            value = data["walls"].get(name)
            if isinstance(value, (int, float)) and value > ANOMALY_US:
                anomalies.append((name, run, value))

    summary = {
        "runs": len(per_run),
        "interactive_traces": aggregate,
        "counts_per_run": counts,
        "wall_observations": wall_aggregate,
        "anomalies_over_1s": [
            {"span": name, "run": run, "value_us": value}
            for name, run, value in anomalies
        ],
    }
    (out_dir / "summary.json").write_text(
        json.dumps(summary, indent=1) + "\n", encoding="utf-8")

    lines = ["# Preferences measurement summary", ""]
    lines.append(f"runs: {len(per_run)}")
    lines.append("")
    lines.append("## Interactive spans (monotonic stage traces)")
    lines.append("")
    lines.append("| span | n | p50 | p95 | max |")
    lines.append("| --- | --- | --- | --- | --- |")
    for name in names:
        if name in counts:
            continue
        stats = aggregate[name]
        if stats.get("n", 0) == 0:
            lines.append(f"| {name} | 0 | - | - | - |")
            continue
        lines.append(
            f"| {name} | {stats['n']} | {format_us(stats['p50_us'])} "
            f"| {format_us(stats['p95_us'])} | {format_us(stats['max_us'])} |")
    lines.append("")
    lines.append("## Wall-clock observations (X11 window mapping/closing)")
    lines.append("")
    lines.append("| observation | n | p50 | p95 | max |")
    lines.append("| --- | --- | --- | --- | --- |")
    for name in wall_names:
        stats = wall_aggregate[name]
        if stats.get("n", 0) == 0:
            lines.append(f"| {name} | 0 | - | - | - |")
            continue
        lines.append(
            f"| {name} | {stats['n']} | {format_us(stats['p50_us'])} "
            f"| {format_us(stats['p95_us'])} | {format_us(stats['max_us'])} |")
    lines.append("")
    lines.append("## Counts per run")
    lines.append("")
    for name, values in counts.items():
        lines.append(f"- {name}: {values}")
    lines.append("")
    if anomalies:
        lines.append("## Anomalies over 1 s")
        lines.append("")
        for name, run, value in anomalies:
            lines.append(f"- {name} run {run}: {format_us(value)}")
    else:
        lines.append("## Anomalies over 1 s")
        lines.append("")
        lines.append("none observed")
    lines.append("")
    (out_dir / "summary.md").write_text("\n".join(lines), encoding="utf-8")
    print(f"wrote {out_dir / 'summary.md'}")


if __name__ == "__main__":
    main()
