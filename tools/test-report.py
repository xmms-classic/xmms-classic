#!/usr/bin/env python3
"""Turn Meson JSON, TAP and raw CI logs into actionable failure reports.

Consumes the existing Meson testlog schema (including older entries without
is_fail), TAP output, run-test.sh timeout/watchdog/phase lines and GitHub
Actions logs. Partial or truncated inputs still report active work, elapsed
time and failures seen before the cut. Previous attempts are kept visible when
a retry passes. Missing required results fail the check.
"""
from __future__ import annotations

import argparse
import json
import re
import sys
from datetime import datetime, timezone
from pathlib import Path

FAIL_RESULTS = {"FAIL", "TIMEOUT", "INTERRUPT", "UNEXPECTEDPASS", "ERROR"}
PHASES = ("extraction", "setup", "build", "tests", "install", "cleanup")
TAP_RE = re.compile(
    r"^(ok|not ok)\s+(?:(\d+)\s+)?(.*?)(?:\s+#\s*(SKIP|TODO)\b\s*(.*))?$"
)
SUMMARY_RE = re.compile(
    r"^\s*(\d+)/(\d+)\s+(.+?)\s+(FAIL|TIMEOUT|INTERRUPT|UNEXPECTEDPASS|ERROR|SKIP|OK)"
    r"\s+([0-9.]+)s(.*)$"
)
RUNNER_RE = re.compile(
    r"run-test\.sh:\s*(TIMEOUT|WATCHDOG|SIGINT|SIGTERM|FAILURE):\s*(.*)$"
)
TS_RE = re.compile(
    r"^(?P<prefix>.*?)(?P<ts>\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}(?:\.\d+)?Z)\s?(?P<rest>.*)$"
)


def split_spec(spec):
    if "=" in spec:
        label, path = spec.split("=", 1)
        if "/" not in label and label:
            return label, path
    return Path(spec).name or spec, spec


def short_test(name):
    value = str(name or "")
    if " - " in value:
        value = value.split(" - ", 1)[1]
    if ":" in value:
        value = value.split(":", 1)[1]
    if " / " in value:
        value = value.rsplit(" / ", 1)[1]
    return value.strip()


def parse_timestamp(text):
    try:
        return datetime.fromisoformat(text.replace("Z", "+00:00")).timestamp()
    except ValueError:
        return None


def parse_tap(text, failures, cases):
    # Pytest TAP blocks (tests/pytest/tap_runner.py) keep the original node
    # ID in a "# node: ..." comment right after the case line; attach it to
    # the nearest preceding failing case so reports stay actionable.
    last_failure = None
    for raw in (text or "").splitlines():
        line = raw.strip()
        match = TAP_RE.match(line)
        if not match:
            if line.startswith("Bail out!"):
                failures.append({"case": line, "detail": line})
                last_failure = None
                continue
            node = re.match(r"#\s*node:\s*(\S.*)$", line)
            if node and last_failure is not None:
                last_failure["node"] = node.group(1).strip()
                last_failure["detail"] = "%s (node: %s)" % (
                    last_failure["detail"], last_failure["node"],
                )
            continue
        status, _number, case, directive, reason = match.groups()
        case = case.strip()
        last_failure = None
        if case.startswith("- "):
            case = case[2:].strip()
        elif case.startswith("/") and " - " in case:
            case = case.split(" - ", 1)[0].strip()
        if directive == "SKIP":
            cases.append((case, "skip", (reason or "").strip()))
            continue
        if status == "not ok":
            cases.append((case, "fail", (reason or "").strip()))
            failures.append({"case": case, "detail": line})
            last_failure = failures[-1]
        else:
            cases.append((case, "ok", ""))


def extract_assertion(text):
    expected = observed = assertion = None
    for raw in (text or "").splitlines():
        line = raw.strip()
        got = re.search(r"\bgot\s+(.+?)\s+want\s+(.+?)$", line)
        if got:
            observed, expected = got.group(1).strip(), got.group(2).strip()
        if "assertion failed" in line:
            assertion = line
        if "ERROR:" in line and "assertion failed" in line:
            assertion = line
    if assertion is None:
        for raw in (text or "").splitlines():
            if "assertion failed" in raw or re.search(r"\bgot\s+.+\bwant\s+", raw):
                assertion = raw.strip()
                break
    return expected, observed, assertion


def parse_runner_fields(rest, kind):
    del kind
    keys = (
        "status", "command", "phase", "elapsed", "limit", "display",
        "profile", "load", "processes",
    )
    pattern = re.compile(
        r"(?:^|\s)(" + "|".join(keys) + r")="
    )
    matches = list(pattern.finditer(rest))
    fields = {}
    for index, match in enumerate(matches):
        end = matches[index + 1].start() if index + 1 < len(matches) else len(rest)
        value = rest[match.end():end].strip()
        if value:
            fields[match.group(1)] = value
    return fields


def parse_runner_line(text):
    found = []
    for raw in (text or "").splitlines():
        match = RUNNER_RE.search(raw)
        if match:
            kind, rest = match.groups()
            found.append((kind, rest, parse_runner_fields(rest, kind)))
    return found


def seconds_from_text(text):
    if not text:
        return None
    match = re.match(r"([0-9]+(?:\.[0-9]+)?)s?", str(text))
    if match:
        return float(match.group(1))
    return None


def fmt_seconds(value):
    if value is None:
        return "unknown"
    return f"{float(value):.2f}s"


def infer_phase_from_text(text, default="tests"):
    lowered = (text or "").lower()
    if "extract" in lowered or "gzip" in lowered or "archive is" in lowered:
        if "archive is missing" in lowered or "cannot extract" in lowered:
            return "extraction"
    if "offline meson setup failed" in lowered or "configure" in lowered:
        return "setup"
    if "build failed" in lowered or "compile" in lowered:
        return "build"
    if "required tests failed" in lowered or "test" in lowered:
        return "tests"
    if "install" in lowered or "staged" in lowered:
        return "install"
    if "cleanup" in lowered:
        return "cleanup"
    return default


def base_meta(args):
    build = args.build
    profile = args.profile
    if args.build_dir:
        if not build:
            build = args.build_dir
        if not profile:
            options_path = Path(args.build_dir) / "meson-info" / "intro-buildoptions.json"
            try:
                options = json.loads(options_path.read_text(encoding="utf-8"))
                looked = {item.get("name"): item.get("value") for item in options}
                parts = []
                if looked.get("buildtype"):
                    parts.append(str(looked["buildtype"]))
                if looked.get("b_sanitize"):
                    parts.append(str(looked["b_sanitize"]))
                if parts:
                    profile = " ".join(parts)
            except (OSError, ValueError, AttributeError):
                pass
        if not profile:
            parts = [part for part in Path(args.build_dir).parts
                     if part in ("debug", "release", "debugoptimized", "asan",
                                 "ubsan", "tsan", "coverage", "ci", "ci-clang")]
            profile = " ".join(parts) if parts else Path(args.build_dir).name
    return {
        "phase": args.phase,
        "profile": profile,
        "build": build,
        "display": args.display,
        "concurrency": args.concurrency,
        "evidence": args.evidence,
        "repro": args.repro,
        "isolated_diff": args.isolated_diff,
    }


def new_observation(label, path, line, previous):
    return {
        "attempt": label,
        "source": str(path),
        "line": line,
        "line_end": line,
        "previous": previous,
        "kind": "failure",
        "phase": None,
        "test": None,
        "full_name": None,
        "case": None,
        "status": None,
        "expected": None,
        "observed": None,
        "assertion": None,
        "duration": None,
        "display": None,
        "profile": None,
        "load": None,
        "limit": None,
        "processes": None,
        "command": None,
        "detail": None,
        "active": None,
    }


def apply_runner(obs, combined):
    runner = parse_runner_line(combined)
    if not runner:
        return
    kind, _rest, fields = runner[0]
    obs.update({k: v for k, v in fields.items() if v and k in obs})
    if kind in ("TIMEOUT", "WATCHDOG"):
        obs["kind"] = "timeout"
    elif kind in ("SIGINT", "SIGTERM"):
        obs["kind"] = "cancellation"
    elif kind == "FAILURE":
        obs["kind"] = "assertion" if obs.get("case") or obs.get("assertion") else "failure"
    if fields.get("phase"):
        obs["phase"] = fields["phase"]


def observation_from_entry(entry, result_label, source, line, previous, tap_failures, combined):
    obs = new_observation(result_label, source, line, previous)
    obs["full_name"] = entry.get("name")
    obs["test"] = short_test(entry.get("name"))
    obs["status"] = entry.get("result", "")
    duration = entry.get("duration")
    if isinstance(duration, (int, float)):
        obs["duration"] = float(duration)
    apply_runner(obs, combined)
    runner_fields = parse_runner_line(combined)
    phase = None
    for _kind, _rest, fields in runner_fields:
        if fields.get("phase"):
            phase = fields["phase"]
            break
    obs["phase"] = phase or "tests"
    for key in ("display", "profile", "load"):
        if not obs.get(key):
            match = re.search(rf"\b{key}=(\S+)", combined)
            if match:
                obs[key] = match.group(1)
    if not obs["duration"]:
        for _kind, _rest, fields in runner_fields:
            if fields.get("elapsed"):
                obs["duration"] = seconds_from_text(fields["elapsed"])
                break
    if tap_failures:
        obs["case"] = tap_failures[0]["case"]
        obs["detail"] = tap_failures[0]["detail"]
    expected, observed, assertion = extract_assertion(combined)
    obs["expected"] = expected
    obs["observed"] = observed
    obs["assertion"] = assertion
    status = str(obs["status"]).upper()
    if obs["kind"] == "failure":
        if status == "TIMEOUT" or next(
            (k for k, _r, _f in runner_fields if k in ("TIMEOUT", "WATCHDOG")), None
        ):
            obs["kind"] = "timeout"
        elif status == "INTERRUPT" or next(
            (k for k, _r, _f in runner_fields if k in ("SIGINT", "SIGTERM")), None
        ) or re.search(r"operation was canceled|##\[error\].*cancel", combined, re.I):
            obs["kind"] = "cancellation"
        elif status in FAIL_RESULTS or tap_failures or assertion or obs["case"]:
            obs["kind"] = "assertion"
    if not obs["detail"]:
        for raw in combined.splitlines():
            line_text = raw.strip()
            if ("assertion failed" in line_text or line_text.startswith("not ok")
                    or "ERROR:" in line_text):
                obs["detail"] = line_text
                break
    obs["detail"] = obs["detail"] or obs.get("assertion") or obs.get("status")
    return obs


def parse_meson_log(spec, previous, errors, active_holder):
    label, path = split_spec(spec)
    observations = []
    completed = []
    tap_cases = []
    try:
        text = Path(path).read_text(encoding="utf-8", errors="replace")
    except OSError as exc:
        errors.append(f"{label}: cannot read Meson result log {path}: {exc}")
        active_holder.append(None)
        return observations, tap_cases, None, completed
    entries = 0
    incomplete = None
    active = None
    lines = text.splitlines()
    for lineno, raw in enumerate(lines, 1):
        stripped = raw.strip()
        if not stripped:
            continue
        try:
            entry = json.loads(stripped)
        except ValueError as exc:
            snippet = stripped[-160:]
            found = re.search(r'"(?:stderr|stdout)":"([^"]*)$', stripped)
            if found:
                snippet = found.group(1)
            incomplete = (
                f"{label}: line {lineno}: truncated or invalid JSON ({exc}); "
                f"last output: {snippet}"
            )
            active = snippet
            break
        if not isinstance(entry, dict) or not entry.get("name"):
            incomplete = f"{label}: line {lineno}: JSON entry has no test name"
            active = stripped[-160:]
            break
        entries += 1
        combined = (entry.get("stdout") or "") + "\n" + (entry.get("stderr") or "")
        tap_failures = []
        entry_cases = []
        parse_tap(combined, tap_failures, entry_cases)
        tap_cases.extend((short_test(entry.get("name")), case, status, reason)
                         for case, status, reason in entry_cases)
        result = str(entry.get("result", "")).upper()
        is_fail = (
            bool(entry.get("is_fail"))
            if "is_fail" in entry
            else result in FAIL_RESULTS
        )
        if is_fail or tap_failures or result == "INTERRUPT":
            obs = observation_from_entry(
                entry, label, path, lineno, previous, tap_failures, combined
            )
            if entry.get("is_fail") is False and result == "OK" and tap_failures:
                obs["status"] = "FAIL"
            observations.append(obs)
        else:
            completed.append((label, short_test(entry.get("name")), result or "unknown"))
        active = f"{short_test(entry.get('name'))} ({result or 'unknown'})"
    if incomplete:
        obs = new_observation(label, path, len(lines), previous)
        obs.update({
            "kind": "incomplete",
            "phase": "tests",
            "test": None,
            "detail": incomplete,
            "active": active,
            "duration": None,
        })
        observations.append(obs)
        errors.append(incomplete)
    elif entries == 0:
        message = f"{label}: Meson result log {path} has no test results (empty or partial)"
        obs = new_observation(label, path, 1, previous)
        obs.update({
            "kind": "incomplete",
            "phase": "tests",
            "detail": message,
            "active": "no completed test results",
        })
        observations.append(obs)
        errors.append(message)
    active_holder.append(active)
    return observations, tap_cases, active, completed


def parse_tap_spec(spec, previous, errors):
    label, path = split_spec(spec)
    observations = []
    try:
        text = Path(path).read_text(encoding="utf-8", errors="replace")
    except OSError as exc:
        errors.append(f"{label}: cannot read TAP file {path}: {exc}")
        return observations
    failures = []
    cases = []
    parse_tap(text, failures, cases)
    if not cases and not failures:
        message = f"{label}: TAP file {path} contains no TAP results"
        obs = new_observation(label, path, 1, previous)
        obs.update({"kind": "incomplete", "phase": "tests", "detail": message})
        observations.append(obs)
        errors.append(message)
        return observations
    if failures:
        obs = new_observation(label, path, 1, previous)
        obs.update({
            "kind": "assertion",
            "phase": "tests",
            "test": label,
            "case": failures[0]["case"],
            "detail": failures[0]["detail"],
            "status": "FAIL",
        })
        expected, observed, assertion = extract_assertion(text)
        obs.update({"expected": expected, "observed": observed, "assertion": assertion})
        observations.append(obs)
    return observations


def phase_from_step(step, rest, current):
    lowered_step = (step or "").lower()
    phase_match = re.search(r"source-archive:\s*phase=([a-z]+)", rest)
    if phase_match:
        return phase_match.group(1)
    lowered = rest.lower()
    if "offline archive verification" in lowered_step:
        if "source-archive: configured" in lowered:
            return "setup"
        if "source-archive: built" in lowered:
            return "build"
        if ("required tests" in lowered or "meson-test-selection" in lowered
                or "not ok" in lowered or "fail " in lowered):
            return "tests"
        if "staged install" in lowered or "staged xmms" in lowered:
            return "install"
        if "build cleanup" in lowered:
            return "cleanup"
        if "source-archive: error:" in lowered:
            return infer_phase_from_text(lowered, current or "tests")
        return current or "tests"
    if "offline setup" in lowered_step or lowered_step == "setup":
        return "setup"
    if lowered_step == "build" or "compile" in lowered_step:
        return "build"
    if "test" in lowered_step:
        return "tests"
    if "archive" in lowered_step:
        return "tests"
    if "lint" in lowered_step:
        return "tests"
    return current


def parse_raw_log(spec, previous, errors, active_holder):
    label, path = split_spec(spec)
    try:
        text = Path(path).read_text(encoding="utf-8", errors="replace")
    except OSError as exc:
        errors.append(f"{label}: cannot read raw log {path}: {exc}")
        active_holder.append(None)
        return []
    observations = []
    current_phase = None
    step = None
    first_ts = last_ts = None
    active = None
    terminal = False
    pending = {}
    pending_order = []
    line_count = 0
    for lineno, raw in enumerate(text.splitlines(), 1):
        if not raw.strip():
            continue
        line_count = lineno
        ts = parse_timestamp((TS_RE.match(raw) or {}).group("ts")) if TS_RE.match(raw) else None
        match = TS_RE.match(raw)
        if match:
            prefix = match.group("prefix")
            rest = match.group("rest")
            ts_text = match.group("ts")
            ts = parse_timestamp(ts_text)
            parts = prefix.rstrip("\t").split("\t") if prefix else []
            if len(parts) >= 2:
                step = parts[-1]
            elif len(parts) == 1 and parts[0].strip():
                step = parts[0]
            if ts is not None:
                if first_ts is None:
                    first_ts = ts
                last_ts = ts
        else:
            rest = raw
        current_phase = phase_from_step(step, rest, current_phase)
        stripped = rest.strip()
        if not stripped:
            continue
        is_activity = False
        summary = SUMMARY_RE.match(stripped)
        if summary:
            _num, _total, full_name, result, duration, tail = summary.groups()
            test_name = short_test(full_name)
            is_activity = True
            if result in ("FAIL", "TIMEOUT", "INTERRUPT", "UNEXPECTEDPASS", "ERROR"):
                obs = new_observation(label, path, lineno, previous)
                obs.update({
                    "kind": "timeout" if result == "TIMEOUT" else (
                        "cancellation" if result == "INTERRUPT" else "assertion"
                    ),
                    "phase": current_phase or "tests",
                    "test": test_name,
                    "full_name": full_name,
                    "status": result,
                    "duration": float(duration),
                    "detail": (tail or "").strip() or None,
                })
                observations.append(obs)
                pending[test_name] = obs
                pending_order.append(obs)
        if stripped.startswith("not ok"):
            is_activity = True
            tap_failures = []
            cases = []
            parse_tap(stripped, tap_failures, cases)
            case = tap_failures[0]["case"] if tap_failures else stripped
            target = pending_order[-1] if pending_order else None
            if target is not None and not target.get("case"):
                target["case"] = case
                target["line_end"] = lineno
                if "assertion failed" in stripped or "ERROR:" in stripped:
                    target["assertion"] = stripped
                    if "not ok" in stripped and " - " in stripped:
                        target["detail"] = stripped
            else:
                source_match = re.search(r"tests/(test-[A-Za-z0-9_-]+)\.c", stripped)
                test_name = source_match.group(1) if source_match else (
                    target.get("test") if target else None
                )
                if target is None or case not in str(target.get("case") or ""):
                    obs = new_observation(label, path, lineno, previous)
                    obs.update({
                        "kind": "assertion",
                        "phase": current_phase or "tests",
                        "test": test_name,
                        "case": case,
                        "status": "FAIL",
                        "detail": stripped,
                    })
                    observations.append(obs)
                    pending_order.append(obs)
        if "assertion failed" in stripped or "got " in stripped and " want " in stripped:
            is_activity = True
            target = pending_order[-1] if pending_order else None
            if target is None:
                source_match = re.search(r"tests/(test-[A-Za-z0-9_-]+)\.c", stripped)
                obs = new_observation(label, path, lineno, previous)
                obs.update({
                    "kind": "assertion",
                    "phase": current_phase or "tests",
                    "test": source_match.group(1) if source_match else None,
                    "status": "FAIL",
                    "detail": stripped,
                })
                observations.append(obs)
                pending_order.append(obs)
                target = obs
            if "assertion failed" in stripped:
                target["assertion"] = stripped
            got = re.search(r"\bgot\s+(.+?)\s+want\s+(.+?)$", stripped)
            if got:
                target["observed"] = got.group(1).strip()
                target["expected"] = got.group(2).strip()
        if "source-archive: error:" in stripped:
            is_activity = True
            target = pending_order[-1] if pending_order else None
            if target is not None:
                existing = target.get("detail") or ""
                if stripped not in existing:
                    target["detail"] = (existing + "; " if existing else "") + stripped
                target["phase"] = infer_phase_from_text(
                    stripped, current_phase or "tests"
                )
            else:
                obs = new_observation(label, path, lineno, previous)
                obs.update({
                    "kind": "phase-failure",
                    "phase": infer_phase_from_text(stripped, current_phase or "tests"),
                    "status": "FAIL",
                    "detail": stripped,
                })
                observations.append(obs)
                pending_order.append(obs)
        if re.search(r"source-archive: verify OK|^Ok:\s+\d+|^Fail:\s+\d+|"
                     r"staged install verified|build cleanup restored|"
                     r"all \d+ runs completed|Process completed with exit code", stripped):
            terminal = True
        if "operation was canceled" in stripped.lower() or "##[error]cancel" in stripped.lower():
            is_activity = True
            obs = new_observation(label, path, lineno, previous)
            obs.update({
                "kind": "cancellation",
                "phase": current_phase or "tests",
                "status": "INTERRUPT",
                "detail": stripped,
            })
            observations.append(obs)
            pending_order.append(obs)
        if re.search(r"^\s*\[\d+/\d+\]|^\s*\d+/\d+\s+\S|^source-archive:|"
                     r"^meson-test-selection:|^ninja:|not ok|assertion failed|"
                     r"Running Cppcheck|^static analysis", stripped):
            is_activity = True
            active = stripped[-240:]
        elif is_activity and summary is None:
            active = stripped[-240:]
    duration = None
    if first_ts is not None and last_ts is not None:
        duration = max(0.0, last_ts - first_ts)
    has_failure = bool(observations)
    in_progress = bool(active and (
        re.search(r"^\s*\[\d+/\d+\]|^\s*\d+/\d+\s+\S.*\s(in_progress|queued)", active)
        or active.startswith("meson-test-selection:") and "passed" not in active
        or active.startswith("Compiling ") or active.startswith("Linking ")
    ))
    if (not has_failure and not terminal) or (in_progress and not terminal and not has_failure):
        message = f"{label}: raw log ends before a terminal result ({path}:{line_count})"
        obs = new_observation(label, path, line_count, previous)
        obs.update({
            "kind": "incomplete",
            "phase": current_phase or "tests",
            "detail": message,
            "active": active,
            "duration": duration,
        })
        observations.append(obs)
        errors.append(message)
    if line_count == 0:
        message = f"{label}: raw log {path} is empty"
        obs = new_observation(label, path, 1, previous)
        obs.update({
            "kind": "incomplete",
            "phase": current_phase or "tests",
            "detail": message,
            "active": "no log output",
        })
        observations.append(obs)
        errors.append(message)
    for obs in observations:
        if obs["phase"] is None:
            obs["phase"] = current_phase or "tests"
        if obs["duration"] is None and obs["kind"] == "incomplete":
            obs["duration"] = duration
    deduped = []
    for obs in observations:
        match = None
        for existing in deduped:
            same_case = (
                existing.get("case") == obs.get("case")
                or not existing.get("case") or not obs.get("case")
            )
            if (existing.get("test") == obs.get("test")
                    and existing.get("status") == obs.get("status")
                    and existing.get("kind") == obs.get("kind")
                    and existing.get("attempt") == obs.get("attempt")
                    and same_case):
                match = existing
                break
        if match is None:
            deduped.append(obs)
            continue
        for key in ("case", "expected", "observed", "assertion", "duration",
                    "display", "profile", "load", "limit", "processes",
                    "command", "detail"):
            if not match.get(key) and obs.get(key):
                match[key] = obs[key]
        if obs.get("line_end", 0) > match.get("line_end", 0):
            match["line_end"] = obs["line_end"]
        if obs.get("line") and (not match.get("line") or obs["line"] < match["line"]):
            match["line"] = obs["line"]
    active_holder.append(active)
    return deduped


def format_observation(obs, meta):
    lines = []
    attempt = obs.get("attempt") or "current"
    prefix = "previous failure preserved" if obs.get("previous") else "failure"
    lines.append(f"{prefix}: [{attempt}]")
    lines.append(f"  kind: {obs.get('kind')}")
    lines.append(f"  phase: {obs.get('phase') or meta.get('phase') or 'unknown'}")
    if obs.get("test"):
        lines.append(f"  test: {obs['test']}")
    if obs.get("case"):
        lines.append(f"  case: {obs['case']}")
    if obs.get("expected"):
        lines.append(f"  expected: {obs['expected']}")
    if obs.get("observed"):
        lines.append(f"  observed: {obs['observed']}")
    if obs.get("assertion"):
        lines.append(f"  assertion: {obs['assertion']}")
    if obs.get("detail"):
        lines.append(f"  detail: {obs['detail']}")
    if obs.get("limit"):
        lines.append(f"  limit: {obs['limit']}")
    if obs.get("processes"):
        lines.append(f"  processes: {obs['processes']}")
    if obs.get("command"):
        lines.append(f"  command: {obs['command']}")
    if obs.get("active"):
        lines.append(f"  active: {obs['active']}")
    lines.append(f"  elapsed: {fmt_seconds(obs.get('duration'))}")
    display = obs.get("display") or meta.get("display") or "not recorded"
    lines.append(f"  display: {display}")
    concurrency = obs.get("load") or meta.get("concurrency") or "not recorded"
    if obs.get("load"):
        concurrency = f"load {obs['load']}"
    lines.append(f"  concurrency: {concurrency}")
    build = meta.get("build") or obs.get("build") or "not recorded"
    lines.append(f"  build: {build}")
    profile = obs.get("profile") or meta.get("profile") or "not recorded"
    lines.append(f"  profile: {profile}")
    evidence = meta.get("evidence")
    source = obs.get("source")
    line = obs.get("line")
    end = obs.get("line_end") or line
    if source:
        location = f"{source} lines {line}" if line else source
        if line and end and end != line:
            location = f"{source} lines {line}-{end}"
        if evidence and evidence not in str(source):
            location = f"{evidence} ({location})"
    else:
        location = evidence or "not recorded"
    lines.append(f"  evidence: {location}")
    repro = meta.get("repro")
    if not repro:
        test_name = obs.get("test")
        if (meta.get("label", "").lower().find("archive") >= 0
                or "archive" in str(obs.get("source", "")).lower()):
            repro = "XMMS_ARCHIVE_TEST_SELECTION=full just dist"
        elif test_name and (obs.get("phase") in ("tests", None) or obs.get("kind") != "phase-failure"):
            profile_prefix = ""
            if meta.get("profile") and meta["profile"] not in ("debug", "not recorded"):
                profile_prefix = f"XMMS_PROFILE={meta['profile'].split()[0]} "
            repro = f"{profile_prefix}just test {test_name}"
        elif obs.get("phase") in ("setup", "build"):
            repro = "just build"
        elif obs.get("phase") == "install":
            repro = "just dist"
        else:
            repro = "just test"
    lines.append(f"  reproduction: {repro}")
    isolated = meta.get("isolated_diff") or (
        "isolated focused runs execute one case without the recorded concurrent "
        "build/load or archive profile; a pass does not erase this failure"
    )
    lines.append(f"  isolated-run: {isolated}")
    return "\n".join(lines)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--label", default="test report")
    parser.add_argument("--phase")
    parser.add_argument("--profile")
    parser.add_argument("--build")
    parser.add_argument("--build-dir")
    parser.add_argument("--display")
    parser.add_argument("--concurrency")
    parser.add_argument("--evidence")
    parser.add_argument("--repro")
    parser.add_argument("--isolated-diff")
    parser.add_argument("--results", action="append", default=[])
    parser.add_argument("--raw-log", action="append", default=[])
    parser.add_argument("--tap", action="append", default=[])
    parser.add_argument("--previous-results", action="append", default=[])
    parser.add_argument("--previous-results-dir", action="append", default=[])
    parser.add_argument("--previous-raw-log", action="append", default=[])
    parser.add_argument("--require-test", action="append", default=[])
    parser.add_argument("--require-phase", action="append", default=[])
    parser.add_argument("--json", action="store_true")
    parser.add_argument("--json-output")
    args = parser.parse_args(argv)
    meta = base_meta(args)
    errors = []
    observations = []
    completed = []
    active_holder = []
    tap_cases = []
    current_tests = set()
    for spec in args.results:
        obs, cases, _active, done = parse_meson_log(spec, False, errors, active_holder)
        observations.extend(obs)
        completed.extend(done)
        tap_cases.extend(cases)
        _label, path = split_spec(spec)
        if Path(path).is_file():
            try:
                for raw in Path(path).read_text(encoding="utf-8", errors="replace").splitlines():
                    try:
                        entry = json.loads(raw)
                    except ValueError:
                        continue
                    if isinstance(entry, dict) and entry.get("name"):
                        current_tests.add(short_test(entry["name"]))
            except OSError:
                pass
    previous_specs = list(args.previous_results)
    for directory in args.previous_results_dir:
        try:
            for path in sorted(Path(directory).glob("*.json")):
                previous_specs.append(f"{path.name}={path}")
        except OSError:
            pass
    for spec in previous_specs:
        obs, cases, _active, done = parse_meson_log(spec, True, errors, active_holder)
        observations.extend(obs)
        completed.extend(done)
        tap_cases.extend(cases)
    for spec in args.raw_log:
        observations.extend(parse_raw_log(spec, False, errors, active_holder))
    for spec in args.previous_raw_log:
        observations.extend(parse_raw_log(spec, True, errors, active_holder))
    for spec in args.tap:
        observations.extend(parse_tap_spec(spec, False, errors))
    for required in args.require_test:
        if required not in current_tests:
            obs = new_observation("required results", args.evidence or "", None, False)
            obs.update({
                "kind": "missing-result",
                "phase": meta.get("phase") or "tests",
                "test": required,
                "status": "MISSING",
                "detail": f"required result missing from current attempt: {required}",
            })
            observations.append(obs)
    current_obs = [obs for obs in observations if not obs.get("previous")]
    previous_obs = [obs for obs in observations if obs.get("previous")]
    phases_seen = {obs.get("phase") for obs in observations if obs.get("phase")}
    if meta.get("phase"):
        phases_seen.add(meta["phase"])
    for required_phase in args.require_phase:
        if required_phase not in phases_seen:
            obs = new_observation("required phase", args.evidence or "", None, False)
            obs.update({
                "kind": "missing-result",
                "phase": required_phase,
                "detail": f"required phase missing from current attempt: {required_phase}",
            })
            observations.append(obs)
            errors.append(f"required phase missing: {required_phase}")
    current_obs = [obs for obs in observations if not obs.get("previous")]
    previous_obs = [obs for obs in observations if obs.get("previous")]
    current_failures = [obs for obs in current_obs if obs.get("kind") != "incomplete"]
    incomplete_obs = [obs for obs in current_obs if obs.get("kind") == "incomplete"]
    if any(obs.get("kind") == "timeout" for obs in current_obs):
        status = "TIMEOUT"
    elif any(obs.get("kind") == "cancellation" for obs in current_obs):
        status = "CANCELED"
    elif incomplete_obs or errors:
        status = "INCOMPLETE"
    elif current_failures:
        status = "FAIL"
    else:
        status = "PASS"
    # Later successful results for a previously failed test are stated explicitly.
    latest_status = {}
    for obs in current_obs:
        if obs.get("test") and obs.get("status") in ("OK", "SKIP", "FAIL", "TIMEOUT"):
            latest_status[obs["test"]] = obs["status"]
    for obs in args.results:
        _label, path = split_spec(obs)
        try:
            for raw in Path(path).read_text(encoding="utf-8", errors="replace").splitlines():
                try:
                    entry = json.loads(raw)
                except ValueError:
                    continue
                name = short_test(entry.get("name")) if isinstance(entry, dict) else ""
                if name and entry.get("result") in ("OK", "FAIL", "SKIP", "TIMEOUT"):
                    latest_status[name] = entry["result"]
        except OSError:
            pass
    total_duration = None
    durations = [obs.get("duration") for obs in observations if obs.get("duration") is not None]
    if durations:
        total_duration = sum(durations) if any(obs.get("source") and obs["source"].endswith(".json")
                                              for obs in observations) else max(durations)
    active = next((item for item in reversed(active_holder) if item), None)
    if not active:
        active = "none"
    report = {
        "label": args.label,
        "status": status,
        "phase": meta.get("phase"),
        "build": meta.get("build"),
        "profile": meta.get("profile"),
        "display": meta.get("display"),
        "concurrency": meta.get("concurrency"),
        "elapsed": total_duration,
        "active": active,
        "completed": completed,
        "errors": errors,
        "current_failures": current_obs,
        "previous_failures": previous_obs,
        "tap_cases": tap_cases,
    }
    if args.json_output:
        try:
            output_path = Path(args.json_output)
            output_path.parent.mkdir(parents=True, exist_ok=True)
            output_path.write_text(
                json.dumps(report, indent=2, sort_keys=True) + "\n",
                encoding="utf-8",
            )
        except OSError as exc:
            print(f"error: cannot write JSON report {args.json_output}: {exc}",
                  file=sys.stderr)
            return 1
    if args.json:
        print(json.dumps(report, indent=2, sort_keys=True))
    else:
        print(f"verification report: {args.label}")
        print(f"status: {status}")
        if meta.get("phase"):
            print(f"phase: {meta['phase']}")
        if meta.get("build"):
            print(f"build: {meta['build']}")
        if meta.get("profile"):
            print(f"profile: {meta['profile']}")
        if meta.get("display"):
            print(f"display: {meta['display']}")
        if meta.get("concurrency"):
            print(f"concurrency: {meta['concurrency']}")
        print(f"elapsed: {fmt_seconds(total_duration)}")
        print(f"active: {active}")
        if status == "INCOMPLETE":
            for _label, test_name, result in completed:
                print(f"completed: {test_name} ({result})")
        if current_obs:
            print(f"failures: {len(current_obs)}")
        else:
            print("failures: 0")
        for obs in current_obs:
            print(format_observation(obs, meta))
        if previous_obs:
            print(f"previous failures preserved: {len(previous_obs)}")
            for obs in previous_obs:
                print(format_observation(obs, meta))
                if obs.get("test") and obs["test"] in latest_status:
                    print(f"  later attempt: {latest_status[obs['test']]}")
        if errors and status != "INCOMPLETE":
            for error in errors:
                print(f"error: {error}")
    failed = status != "PASS"
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
