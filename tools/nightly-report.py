#!/usr/bin/env python3
"""Report nightly coverage: selected versus executed tests and cases, moved
cases, required checks, last good revision, and actionable failures with
evidence, owner and tracking path.

The report reads the expected inventory and nightly metadata, downloaded
nightly artifacts (status files and Meson JSON logs), and optional fallback
workflow job results. Missing checks, missing results and moved cases that did
not execute become visible failures instead of being inferred away. Targeted
manual nightly runs pass a selection of job names or groups; only selected
checks are required and reported, while the default full selection keeps the
complete nightly contract.
"""
from __future__ import annotations

import argparse
import json
import re
import sys
from datetime import datetime, timezone
from pathlib import Path

TAP_CASE_RE = re.compile(
    r"^(ok|not ok)\s+(?:\d+\s+)?(/\S+)(?:\s+#\s*(SKIP|TODO)\b\s*(.*))?$"
)

# Manual workflow_dispatch selection tokens mapped to inventory check ids.
# The job-level if expressions in .github/workflows/nightly.yml mirror these
# names and groups; tests/test-nightly-workflow.sh keeps them in sync.
SELECTION_GROUPS = {
    "build": ("meson", "clang"),
    "compat": ("ffmpeg-6-1", "ffmpeg-8", "minimal"),
}
SELECTION_ALIASES = {
    "meson": ("meson",),
    "archive": ("archive",),
    "clang": ("clang",),
    "clang-cache": ("clang",),
    "ffmpeg": ("ffmpeg-6-1", "ffmpeg-8"),
    "ffmpeg-compat": ("ffmpeg-6-1", "ffmpeg-8"),
    "minimal": ("minimal",),
    "stress": ("stress",),
    "sanitizers": ("stress",),
}
SELECTION_DESCRIPTION = (
    "all, full, build, compat, meson, archive, clang-cache, clang, "
    "ffmpeg-compat, ffmpeg, minimal, stress, sanitizers"
)


def parse_selection(value, available_ids):
    raw_value = str(value or "")
    if any(char.isspace() for char in raw_value):
        raise ValueError(
            "nightly selection must be comma-separated without spaces")
    raw = raw_value or "all"
    tokens = [token.lower() for token in raw.split(",") if token]
    if not tokens:
        tokens = ["all"]
    selected = set()
    normalized = []
    available = set(available_ids)
    for token in tokens:
        if token in ("all", "full"):
            selected.update(available)
            normalized.append("all")
        elif token in SELECTION_GROUPS:
            selected.update(SELECTION_GROUPS[token])
            normalized.append(token)
        elif token in SELECTION_ALIASES:
            selected.update(SELECTION_ALIASES[token])
            normalized.append(token)
        else:
            raise ValueError(
                f"unknown nightly selection token {token!r}; "
                f"valid selections: {SELECTION_DESCRIPTION}")
    unknown = selected - available
    if unknown:
        raise ValueError(
            f"nightly selection references unknown checks: "
            f"{', '.join(sorted(unknown))}")
    if not selected:
        raise ValueError("nightly selection chooses no checks")
    return selected, normalized


def short_test(name):
    value = str(name or "")
    if " - " in value:
        value = value.split(" - ", 1)[1]
    if ":" in value:
        value = value.split(":", 1)[1]
    if " / " in value:
        value = value.rsplit(" / ", 1)[1]
    return value.strip()


def read_json(path):
    try:
        return json.loads(Path(path).read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return None


def parse_meson_logs(paths):
    tests = {}
    cases = {}
    errors = []
    sources = []
    for path in paths:
        p = Path(path)
        sources.append(str(p))
        if not p.is_file():
            errors.append(f"result log missing: {p}")
            continue
        text = p.read_text(encoding="utf-8", errors="replace")
        entries = []
        stripped = text.strip()
        if stripped.startswith("["):
            data = read_json(p)
            if isinstance(data, list):
                entries = data
        else:
            for lineno, raw in enumerate(text.splitlines(), 1):
                line = raw.strip()
                if not line:
                    continue
                try:
                    entry = json.loads(line)
                except ValueError:
                    errors.append(f"{p}:{lineno}: invalid JSON")
                    continue
                if isinstance(entry, dict) and entry.get("name"):
                    entries.append(entry)
        for entry in entries:
            if not isinstance(entry, dict) or not entry.get("name"):
                continue
            name = short_test(entry.get("name"))
            if name in tests:
                errors.append(f"{p}: duplicate test result for {name}")
                continue
            tests[name] = entry
            parsed = {}
            duplicates = []
            for raw in (entry.get("stdout") or "").splitlines():
                match = TAP_CASE_RE.match(raw.strip())
                if not match:
                    continue
                status, case, directive, reason = match.groups()
                if case in parsed:
                    duplicates.append(case)
                if status == "not ok":
                    parsed[case] = ("fail", (reason or "").strip())
                elif directive == "SKIP":
                    parsed[case] = ("skip", (reason or "").strip())
                else:
                    parsed[case] = ("ok", "")
            cases[name] = (parsed, duplicates)
    return tests, cases, errors, sources


def test_skip_reason(entry):
    text = (entry.get("stderr") or "").strip() or (
        entry.get("stdout") or "").strip()
    lines = text.splitlines()
    return lines[-1].strip() if lines else ""


def documented_skip(entry, baseline):
    reason = test_skip_reason(entry)
    for policy in baseline.get("skip_policies") or []:
        if policy.get("reason") == reason:
            return True
    return False


def find_result_paths(root, check, override):
    if override:
        return [Path(path) for path in override]
    if root is None:
        return []
    artifact = check.get("artifact")
    relative = check.get("results_path")
    if not relative:
        return []
    base = root / artifact if artifact else root
    if not base.exists():
        return []
    candidates = []
    if any(ch in relative for ch in "*?["):
        candidates = sorted(base.glob(relative))
    else:
        direct = base / relative
        if direct.is_file():
            candidates = [direct]
    if not candidates and artifact is None:
        direct = root / relative
        if direct.is_file():
            candidates = [direct]
    return candidates


def first_tap_failure(entry):
    for raw in (entry.get("stdout") or "").splitlines():
        match = TAP_CASE_RE.match(raw.strip())
        if not match:
            continue
        status, case, directive, _reason = match.groups()
        if status == "not ok" and directive != "SKIP":
            return case, raw.strip()
    return None, None


def failure_record(kind, check, test=None, case=None, status="FAIL",
                   detail=None, expected=None, observed=None, evidence=None,
                   owner=None, tracking=None, local_repro=None, phase=None,
                   source=None):
    record = {
        "kind": kind,
        "phase": phase or (check.get("id") if check else "tests"),
        "check": check.get("id") if check else None,
        "test": test if test is not None else (
            check.get("id") if check else None),
        "case": case,
        "status": status,
        "detail": detail or kind,
        "expected": expected,
        "observed": observed,
        "evidence": evidence or "not recorded",
        "source": source or evidence or "not recorded",
        "owner": owner or (check.get("owner") if check else None) or "unknown",
        "tracking_path": "beads:" + (
            tracking or (check.get("tracking_issue") if check else None)
            or "xmms-classic-9fbp.6"),
        "tracking_issue": tracking or (
            check.get("tracking_issue") if check else None)
        or "xmms-classic-9fbp.6",
        "local_reproduction": local_repro or (
            check.get("local_repro") if check else None) or "unknown",
    }
    if check and check.get("job"):
        record["job"] = check.get("job")
    return record


def moved_case_entries(inventory):
    data = inventory
    tests = data.get("tests", {})
    night = data.get("nightly", {})
    entries = {}

    def add(test, case, owner, issue, description):
        key = (test, case)
        item = entries.setdefault(key, {
            "test": test,
            "case": case,
            "owner": owner,
            "tracking_issue": issue,
            "description": description,
        })
        if owner:
            item["owner"] = owner
        if issue:
            item["tracking_issue"] = issue

    default_owner = night.get("owner") or "unknown"
    default_issue = night.get("tracking_issue") or "xmms-classic-9fbp.6"
    moved_meta = night.get("moved_cases", {})
    for rep_name, spec in (
            data.get("ui_case_sets", {}).get("sets", {}).items()):
        source = spec.get("source")
        if not source:
            continue
        meta = moved_meta.get("deferred-ui", {})
        owner = meta.get("owner") or default_owner
        issue = meta.get("tracking_issue") or default_issue
        for case in spec.get("full_cases", []):
            add(source, case, owner, issue,
                f"full UI matrix {rep_name} deferred from PR representative run")
    quarantine = (
        data.get("quarantine", {}).get("entries", [])
        if isinstance(data.get("quarantine"), dict) else [])
    for entry in quarantine:
        test = entry.get("test")
        if not test or test not in tests:
            continue
        for case in tests[test].get("required_cases", []).copy():
            add(test, case, entry.get("owner"), entry.get("issue"),
                "dated pr-deferred window scenario")
        if not tests[test].get("required_cases"):
            add(test, None, entry.get("owner"), entry.get("issue"),
                "dated pr-deferred window scenario")
    return sorted(entries.values(), key=lambda item: (
        item["test"], item["case"] or ""))


def skipped_case_allowed(baseline, case):
    for item in baseline.get("allowed_case_skips") or []:
        if item.get("case") == case:
            return True
    return False


def evaluate_selection(check, paths, inventory, failures, moved):
    tests = inventory.get("tests", {})
    if check.get("full_selection"):
        selected = sorted(tests)
    elif check.get("selection_suite"):
        suite = check["selection_suite"]
        selected = sorted(
            name for name, data in tests.items()
            if suite in data.get("suites", []))
    elif check.get("selection_tests"):
        selected = list(check["selection_tests"])
    else:
        selected = None
    result_tests, result_cases, parse_errors, sources = parse_meson_logs(paths)
    evidence = ", ".join(sources) if sources else (
        f"expected artifact {check.get('artifact', '?')}/"
        f"{check.get('results_path', '?')}")
    summary = {
        "check": check["id"],
        "selected_tests": len(selected) if selected is not None else None,
        "executed_tests": len(result_tests),
        "ok_tests": 0,
        "failed_tests": 0,
        "skipped_tests": 0,
        "missing_tests": 0,
        "selected_cases": 0,
        "executed_cases": 0,
        "ok_cases": 0,
        "failed_cases": 0,
        "skipped_cases": 0,
        "missing_cases": 0,
        "documented_optional_skips": 0,
        "documented_case_skips": 0,
        "verified_moved": 0,
        "total_moved": len(moved) if selected is not None else 0,
        "result_logs": sources,
    }
    if not paths:
        failures.append(failure_record(
            "missing-result", check, status="MISSING",
            detail=f"required result log missing for check {check['id']}",
            expected=f"{check.get('artifact', '?')}/"
                     f"{check.get('results_path', '?')}",
            observed="missing", evidence=evidence,
            local_repro=check.get("local_repro")))
        return summary, {}, {}
    for error in parse_errors:
        failures.append(failure_record(
            "missing-result", check, status="MISSING", detail=error,
            evidence=evidence, local_repro=check.get("local_repro")))
    moved_by_test = {}
    moved_keys = set()
    for item in moved:
        moved_by_test.setdefault(item["test"], []).append(item)
        if item.get("case"):
            moved_keys.add((item["test"], item["case"]))
    if selected is not None:
        selected_set = set(selected)
        for name in selected:
            baseline = tests[name]
            required_cases = baseline.get("required_cases", [])
            summary["selected_cases"] += len(required_cases)
            entry = result_tests.get(name)
            if entry is None:
                summary["missing_tests"] += 1
                summary["missing_cases"] += len(required_cases)
                if name not in moved_by_test:
                    failures.append(failure_record(
                        "missing-test", check, test=name, status="MISSING",
                        detail=f"selected test did not execute: {name}",
                        expected=name, observed="missing", evidence=evidence,
                        local_repro=check.get("local_repro")))
                continue
            status = str(entry.get("result", "")).upper()
            parsed, duplicates = result_cases.get(name, ({}, []))
            if duplicates:
                for case in duplicates:
                    failures.append(failure_record(
                        "duplicate-case", check, test=name, case=case,
                        status="FAIL",
                        detail=f"{name}: duplicate TAP case {case}",
                        evidence=evidence,
                        local_repro=check.get("local_repro")))
            if status == "OK":
                summary["ok_tests"] += 1
                for case in required_cases:
                    is_moved = (name, case) in moved_keys
                    if case not in parsed:
                        summary["missing_cases"] += 1
                        if not is_moved:
                            failures.append(failure_record(
                                "missing-case", check, test=name, case=case,
                                status="MISSING",
                                detail=f"{name}: required TAP case missing: "
                                       f"{case}",
                                expected=case, observed="missing",
                                evidence=evidence,
                                local_repro=check.get("local_repro")))
                        continue
                    case_status, reason = parsed[case]
                    if case_status == "ok":
                        summary["executed_cases"] += 1
                        summary["ok_cases"] += 1
                    elif case_status == "skip":
                        summary["skipped_cases"] += 1
                        if skipped_case_allowed(baseline, case):
                            summary["documented_case_skips"] += 1
                        elif not is_moved:
                            failures.append(failure_record(
                                "case-skip", check, test=name, case=case,
                                status="SKIP",
                                detail=f"{name}: required TAP case skipped: "
                                       f"{case}: {reason}",
                                expected="ok", observed="skip",
                                evidence=evidence,
                                local_repro=check.get("local_repro")))
                    else:
                        summary["failed_cases"] += 1
                        if not is_moved:
                            failures.append(failure_record(
                                "case-failure", check, test=name, case=case,
                                status="FAIL",
                                detail=f"{name}: TAP case failed: {case}: "
                                       f"{reason}",
                                expected="ok", observed="fail",
                                evidence=evidence,
                                local_repro=check.get("local_repro")))
            elif status == "SKIP":
                if documented_skip(entry, baseline):
                    summary["skipped_tests"] += 1
                    summary["documented_optional_skips"] += 1
                else:
                    summary["failed_tests"] += 1
                    failures.append(failure_record(
                        "undocumented-skip", check, test=name, status="SKIP",
                        detail=f"{name}: undocumented skip: "
                               f"{test_skip_reason(entry)}",
                        expected="ok", observed="skip", evidence=evidence,
                        local_repro=check.get("local_repro")))
            else:
                summary["failed_tests"] += 1
                failed_case, failed_line = first_tap_failure(entry)
                detail = (
                    f"{name}: result {status}: "
                    f"{(entry.get('stderr') or entry.get('stdout') or '').strip().splitlines()[-1] if (entry.get('stderr') or entry.get('stdout') or '').strip() else status}")
                failures.append(failure_record(
                    "timeout" if status == "TIMEOUT" else "test-failure",
                    check, test=name, case=failed_case, status=status,
                    detail=detail, expected="OK", observed=status,
                    evidence=evidence,
                    local_repro=check.get("local_repro")))
        for name in sorted(set(result_tests) - selected_set):
            failures.append(failure_record(
                "unexpected-test", check, test=name, status="FAIL",
                detail=f"unexpected executed test outside selection: {name}",
                expected="not selected", observed=name, evidence=evidence,
                local_repro=check.get("local_repro")))
    else:
        for name in sorted(result_tests):
            entry = result_tests[name]
            status = str(entry.get("result", "")).upper()
            if status == "OK":
                summary["ok_tests"] += 1
            elif status == "SKIP":
                summary["skipped_tests"] += 1
            else:
                summary["failed_tests"] += 1
        for name, entry in result_tests.items():
            parsed, _dup = result_cases.get(name, ({}, []))
            summary["executed_cases"] += len(parsed)

    # Verify every moved case in each full selection explicitly.
    if selected is not None and moved:
        for item in moved:
            name = item["test"]
            case = item["case"]
            check_id = check["id"]
            owner = item.get("owner")
            issue = item.get("tracking_issue")
            local_repro = check.get("local_repro")
            entry = result_tests.get(name)
            parsed, _dup = result_cases.get(name, ({}, []))
            if entry is None:
                failures.append(failure_record(
                    "moved-case-missing", check, test=name, case=case,
                    status="MISSING",
                    detail=f"moved case did not execute ({name}): "
                           f"{case or '(test)'}",
                    expected="executed and passed",
                    observed="test missing", evidence=evidence,
                    owner=owner, tracking=issue,
                    local_repro=local_repro, phase=check_id))
                continue
            status = str(entry.get("result", "")).upper()
            if status == "SKIP":
                failures.append(failure_record(
                    "moved-case-skip", check, test=name, case=case,
                    status="SKIP",
                    detail=f"moved case skipped ({name}): "
                           f"{case or '(test)'}: {test_skip_reason(entry)}",
                    expected="executed and passed", observed="skip",
                    evidence=evidence, owner=owner, tracking=issue,
                    local_repro=local_repro, phase=check_id))
                continue
            if status != "OK":
                failures.append(failure_record(
                    "moved-case-failure", check, test=name, case=case,
                    status=status,
                    detail=f"moved case failed ({name}): "
                           f"{case or '(test)'}: {status}",
                    expected="OK", observed=status, evidence=evidence,
                    owner=owner, tracking=issue, local_repro=local_repro,
                    phase=check_id))
                continue
            if case is None:
                summary["verified_moved"] += 1
                continue
            if case not in parsed:
                failures.append(failure_record(
                    "moved-case-missing", check, test=name, case=case,
                    status="MISSING",
                    detail=f"moved case did not execute ({name}): {case}",
                    expected=case, observed="missing", evidence=evidence,
                    owner=owner, tracking=issue, local_repro=local_repro,
                    phase=check_id))
                continue
            case_status, reason = parsed[case]
            if case_status == "ok":
                summary["verified_moved"] += 1
            elif case_status == "skip":
                failures.append(failure_record(
                    "moved-case-skip", check, test=name, case=case,
                    status="SKIP",
                    detail=f"moved case skipped ({name}): {case}: {reason}",
                    expected=case, observed="skip", evidence=evidence,
                    owner=owner, tracking=issue, local_repro=local_repro,
                    phase=check_id))
            else:
                failures.append(failure_record(
                    "moved-case-failure", check, test=name, case=case,
                    status="FAIL",
                    detail=f"moved case failed ({name}): {case}: {reason}",
                    expected=case, observed="fail", evidence=evidence,
                    owner=owner, tracking=issue, local_repro=local_repro,
                    phase=check_id))
    return summary, result_tests, result_cases


def load_status_files(root, explicit):
    statuses = {}
    for path in explicit:
        data = read_json(path)
        if isinstance(data, dict) and data.get("id"):
            statuses[data["id"]] = (data, str(path))
    if root is not None and root.is_dir():
        for status_dir in sorted(root.glob("nightly-status-*")):
            path = status_dir / "check.json"
            data = read_json(path)
            if isinstance(data, dict) and data.get("id"):
                statuses.setdefault(data["id"], (data, str(path)))
        for path in sorted(root.glob("**/check.json")):
            if "nightly-status-" not in str(path):
                continue
            data = read_json(path)
            if isinstance(data, dict) and data.get("id"):
                statuses.setdefault(data["id"], (data, str(path)))
    return statuses


def render_text(report):
    lines = []
    lines.append(f"nightly coverage report: {report['label']}")
    lines.append(f"status: {report['status']}")
    lines.append(f"revision: {report['revision']}")
    lines.append(
        f"last good revision: {report['last_good_revision'] or 'unknown'}")
    lines.append(f"last good source: {report['last_good_source']}")
    if report.get("run_url"):
        lines.append(f"run: {report['run_url']}")
    lines.append("")
    lines.append(f"selected tests: {report['selected_tests']}")
    lines.append(
        f"executed tests: {report['executed_tests']} "
        f"(ok={report['ok_tests']} failed={report['failed_tests']} "
        f"skipped={report['skipped_tests']} missing={report['missing_tests']})")
    lines.append(f"selected cases: {report['selected_cases']}")
    lines.append(
        f"executed cases: {report['executed_cases']} "
        f"(ok={report['ok_cases']} failed={report['failed_cases']} "
        f"skipped={report['skipped_cases']} missing={report['missing_cases']} "
        f"documented_optional_skips="
        f"{report['documented_optional_skips']})")
    selections = report.get("selections") or []
    for selection in selections:
        lines.append(
            f"  selection {selection['check']}: selected tests="
            f"{selection['selected_tests'] if selection['selected_tests'] is not None else 'unknown'} "
            f"executed tests={selection['executed_tests']} "
            f"selected cases={selection['selected_cases']} "
            f"executed cases={selection['executed_cases']} "
            f"missing cases={selection['missing_cases']} "
            f"moved cases={selection['verified_moved']}/"
            f"{selection['total_moved']} "
            f"evidence={', '.join(selection['result_logs']) or 'missing'}")
    lines.append(
        f"moved cases verified: {report['moved_cases_verified']}/"
        f"{report['moved_cases_total']} across "
        f"{report['full_selection_count']} full selections")
    lines.append(
        f"checks passed: {report['checks_passed']}/{report['checks_total']}")
    for check in report["checks"]:
        lines.append(
            f"  check {check['id']}: status={check['status']} "
            f"coverage={check.get('coverage', 'unknown')} "
            f"job={check['job']} evidence={check['evidence']} "
            f"owner={check['owner']} tracking=beads:{check['tracking_issue']}")
    for item in report.get("coordinated") or []:
        lines.append(
            f"coordinated deferred coverage: {item.get('id')}: "
            f"owner={item.get('owner')} "
            f"tracking=beads:{item.get('tracking_issue')} "
            f"-- {item.get('description', '')}")
    if report.get("restore_pr_coverage"):
        lines.append(
            f"restore PR coverage: {report['restore_pr_coverage']}")
    lines.append("")
    failures = report.get("current_failures") or []
    lines.append(f"failures: {len(failures)}")
    for failure in failures:
        lines.append(
            f"failure: [{failure.get('status', 'FAIL')}] {failure['kind']}")
        lines.append(f"  kind: {failure['kind']}")
        lines.append(
            f"  phase: {failure.get('phase') or failure.get('check') or 'tests'}")
        if failure.get("check"):
            lines.append(f"  check: {failure['check']}")
        if failure.get("job"):
            lines.append(f"  job: {failure['job']}")
        if failure.get("selection"):
            lines.append(f"  selection: {failure['selection']}")
        if failure.get("test") and failure.get("test") != failure.get("check"):
            lines.append(f"  test: {failure['test']}")
        if failure.get("case"):
            lines.append(f"  case: {failure['case']}")
        lines.append(f"  status: {failure.get('status') or 'FAIL'}")
        if failure.get("expected") is not None:
            lines.append(f"  expected: {failure['expected']}")
        if failure.get("observed") is not None:
            lines.append(f"  observed: {failure['observed']}")
        if failure.get("detail"):
            lines.append(f"  detail: {failure['detail']}")
        lines.append(f"  evidence: {failure.get('evidence')}")
        lines.append(f"  owner: {failure.get('owner')}")
        lines.append(f"  tracking: {failure.get('tracking_path')}")
        lines.append(
            f"  local reproduction: {failure.get('local_reproduction')}")
    return "\n".join(lines) + "\n"


def render_markdown(report):
    lines = ["## Nightly coverage report", ""]
    lines.append(f"- Status: **{report['status']}**")
    lines.append(f"- Revision: `{report['revision']}`")
    lines.append(
        f"- Last good revision: "
        f"`{report['last_good_revision'] or 'unknown'}` "
        f"({report['last_good_source']})")
    if report.get("run_url"):
        lines.append(f"- Run: {report['run_url']}")
    lines.append(
        f"- Selected tests: {report['selected_tests']}; executed tests: "
        f"{report['executed_tests']} (failed {report['failed_tests']}, "
        f"skipped {report['skipped_tests']}, missing {report['missing_tests']})")
    lines.append(
        f"- Selected cases: {report['selected_cases']}; executed cases: "
        f"{report['executed_cases']} (failed {report['failed_cases']}, "
        f"skipped {report['skipped_cases']}, missing {report['missing_cases']})")
    lines.append(
        f"- Moved cases verified: {report['moved_cases_verified']}/"
        f"{report['moved_cases_total']} across "
        f"{report['full_selection_count']} full selections")
    lines.append(
        f"- Checks passed: {report['checks_passed']}/"
        f"{report['checks_total']}")
    lines.append("")
    lines.append("### Selected versus executed")
    lines.append("")
    lines.append(
        "| Selection | Selected tests | Executed tests | Selected cases | "
        "Executed cases | Missing cases | Moved cases | Evidence |")
    lines.append("| --- | ---: | ---: | ---: | ---: | ---: | ---: | --- |")
    for selection in report.get("selections") or []:
        selected_tests = selection["selected_tests"]
        lines.append(
            f"| {selection['check']} | "
            f"{selected_tests if selected_tests is not None else 'unknown'} | "
            f"{selection['executed_tests']} | "
            f"{selection['selected_cases']} | "
            f"{selection['executed_cases']} | "
            f"{selection['missing_cases']} | "
            f"{selection['verified_moved']}/{selection['total_moved']} | "
            f"{', '.join(selection['result_logs']) or 'missing'} |")
    lines.append("")
    lines.append("### Checks")
    lines.append("")
    lines.append("| Check | Status | Coverage | Owner | Tracking | Evidence |")
    lines.append("| --- | --- | --- | --- | --- | --- |")
    for check in report["checks"]:
        lines.append(
            f"| {check['id']} | {check['status']} | "
            f"{check.get('coverage', 'unknown')} | {check['owner']} | "
            f"`beads:{check['tracking_issue']}` | {check['evidence']} |")
    for item in report.get("coordinated") or []:
        lines.append("")
        lines.append(
            f"Coordinated deferred coverage `{item.get('id')}`: "
            f"{item.get('description', '')} "
            f"(owner {item.get('owner')}, tracking "
            f"`beads:{item.get('tracking_issue')}`).")
    failures = report.get("current_failures") or []
    lines.append("")
    lines.append(f"### Failures ({len(failures)})")
    lines.append("")
    if not failures:
        lines.append("None.")
    for failure in failures:
        lines.append(
            f"- **{failure['kind']}** ({failure.get('status', 'FAIL')}): "
            f"check `{failure.get('check') or 'tests'}`"
            + (f", test `{failure['test']}`" if failure.get("test") and
               failure.get("test") != failure.get("check") else "")
            + (f", case `{failure['case']}`" if failure.get("case") else ""))
        lines.append(f"  - Detail: {failure.get('detail')}")
        lines.append(f"  - Evidence: `{failure.get('evidence')}`")
        lines.append(f"  - Owner: {failure.get('owner')}")
        lines.append(f"  - Tracking: `{failure.get('tracking_path')}`")
        lines.append(
            f"  - Local reproduction: `{failure.get('local_reproduction')}`")
    if report.get("restore_pr_coverage"):
        lines.append("")
        lines.append(
            f"Restore PR coverage: {report['restore_pr_coverage']}")
    return "\n".join(lines).rstrip() + "\n"


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--inventory",
                        default="tests/expected-inventory.json")
    parser.add_argument("--artifacts",
                        help="directory containing downloaded nightly artifacts")
    parser.add_argument("--results", action="append", default=[],
                        help="local full Meson testlog overriding meson artifact")
    parser.add_argument("--status-file", action="append", default=[],
                        help="nightly check status JSON file")
    parser.add_argument("--fallback-status",
                        help="JSON mapping check id to workflow job result")
    parser.add_argument("--selection", default="all",
                        help="comma-separated nightly jobs/groups to require "
                             f"({SELECTION_DESCRIPTION})")
    parser.add_argument("--revision",
                        default=__import__("os").environ.get("GITHUB_SHA", "unknown"))
    parser.add_argument("--last-good-revision", default="")
    parser.add_argument("--last-good-source", default="not recorded")
    parser.add_argument("--run-url", default="")
    parser.add_argument("--json-output")
    parser.add_argument("--markdown-output")
    parser.add_argument("--text-output")
    parser.add_argument("--format", choices=("text", "json", "markdown"),
                        default="text")
    args = parser.parse_args(argv)

    inventory = read_json(args.inventory)
    if not isinstance(inventory, dict) or not isinstance(
            inventory.get("tests"), dict):
        print(f"nightly-report: cannot read inventory {args.inventory}",
              file=sys.stderr)
        return 2
    night = inventory.get("nightly")
    if not isinstance(night, dict):
        print("nightly-report: inventory has no nightly metadata",
              file=sys.stderr)
        return 2
    checks_meta = night.get("checks")
    if not isinstance(checks_meta, list) or not checks_meta:
        print("nightly-report: inventory nightly metadata has no checks",
              file=sys.stderr)
        return 2
    available_ids = {
        check.get("id") for check in checks_meta if check.get("id")
    }
    try:
        selected_ids, selection_tokens = parse_selection(
            args.selection, available_ids)
    except ValueError as exc:
        print(f"nightly-report: {exc}", file=sys.stderr)
        return 2
    selected_checks = [
        check for check in checks_meta if check.get("id") in selected_ids
    ]
    full_run = str(args.selection or "").lower() in ("", "all", "full")
    artifacts = Path(args.artifacts) if args.artifacts else None
    fallback = read_json(args.fallback_status) if args.fallback_status else {}
    if not isinstance(fallback, dict):
        fallback = {}
    statuses = load_status_files(artifacts, args.status_file)
    failures = []
    check_rows = []
    checks_passed = 0
    selections = []
    selection_objs = []
    moved = moved_case_entries(inventory)
    primary = None
    full_count = 0
    moved_verified_total = 0
    moved_total = 0
    full_ids = {
        check["id"] for check in checks_meta if check.get("full_selection")
    }
    for check in selected_checks:
        cid = check["id"]
        status_info = statuses.get(cid)
        status = "missing"
        evidence = (
            f"expected artifact nightly-status-{cid}/check.json")
        if status_info:
            data, path = status_info
            status = str(data.get("status") or "unknown").lower()
            evidence = str(path)
            if data.get("artifact"):
                evidence += f" (artifact {data['artifact']})"
        else:
            if cid in fallback:
                evidence += f" (workflow job result: {fallback[cid]})"
        passed = status == "success"
        if passed:
            checks_passed += 1
        else:
            kind = "missing-check" if status == "missing" else "check-failure"
            observed = status.upper()
            detail = (
                f"required nightly check {cid} missing"
                if status == "missing" else
                f"nightly check {cid} job {check.get('job')} "
                f"reported {status}")
            failures.append(failure_record(
                kind, check, status=observed, detail=detail,
                expected="success", observed=observed, evidence=evidence,
                owner=check.get("owner"),
                tracking=check.get("tracking_issue"),
                local_repro=check.get("local_repro")))
        check_rows.append({
            "id": cid,
            "job": check.get("job"),
            "status": status.upper(),
            "coverage": check.get("coverage"),
            "description": check.get("description"),
            "owner": check.get("owner"),
            "tracking_issue": check.get("tracking_issue"),
            "evidence": evidence,
            "artifact": check.get("artifact"),
            "local_repro": check.get("local_repro"),
        })
        override = args.results if cid == "meson" else []
        paths = find_result_paths(artifacts, check, override)
        if paths or check.get("results_path") or override:
            before = len(failures)
            summary, _rt, _rc = evaluate_selection(
                check, paths, inventory, failures, moved if cid in full_ids else [])
            if cid in full_ids:
                full_count += 1
                moved_verified_total += summary["verified_moved"]
                moved_total += summary["total_moved"]
            selections.append(summary)
            if cid == "meson" and primary is None:
                primary = summary
            if any(item.get("check") == cid for item in failures[before:]):
                if passed:
                    checks_passed -= 1
                for row in check_rows:
                    if row["id"] == cid:
                        row["status"] = "FAIL"
                        break
    if primary is None:
        primary = {
            "selected_tests": 0, "executed_tests": 0, "ok_tests": 0,
            "failed_tests": 0, "skipped_tests": 0, "missing_tests": 0,
            "selected_cases": 0, "executed_cases": 0, "ok_cases": 0,
            "failed_cases": 0, "skipped_cases": 0, "missing_cases": 0,
            "documented_optional_skips": 0,
        }
    status = "PASS" if not failures else "FAIL"
    last_good = args.last_good_revision or ""
    if not last_good:
        last_good_source = "unknown (no previous successful nightly revision supplied)"
        last_good = None
    else:
        last_good_source = args.last_good_source or "recorded"
    label = "nightly full"
    if not full_run:
        label = "nightly target " + ",".join(selection_tokens)
    report = {
        "schema": 1,
        "label": label,
        "targeted": not full_run,
        "selection": [check["id"] for check in selected_checks],
        "status": status,
        "generated_at": datetime.now(timezone.utc).strftime(
            "%Y-%m-%dT%H:%M:%SZ"),
        "revision": args.revision,
        "last_good_revision": last_good,
        "last_good_source": last_good_source,
        "run_url": args.run_url or None,
        "selected_tests": primary["selected_tests"],
        "executed_tests": primary["executed_tests"],
        "ok_tests": primary["ok_tests"],
        "failed_tests": primary["failed_tests"],
        "skipped_tests": primary["skipped_tests"],
        "missing_tests": primary["missing_tests"],
        "selected_cases": primary["selected_cases"],
        "executed_cases": primary["executed_cases"],
        "ok_cases": primary["ok_cases"],
        "failed_cases": primary["failed_cases"],
        "skipped_cases": primary["skipped_cases"],
        "missing_cases": primary["missing_cases"],
        "documented_optional_skips": primary["documented_optional_skips"],
        "checks": check_rows,
        "checks_total": len(check_rows),
        "checks_passed": max(0, checks_passed),
        "selections": selections,
        "full_selection_count": full_count,
        "moved_cases": moved,
        "moved_cases_total": moved_total,
        "moved_cases_verified": moved_verified_total,
        "coordinated": night.get("coordinated", []),
        "restore_pr_coverage": night.get("restore_pr_coverage"),
        "current_failures": failures,
        "previous_failures": [],
    }
    if args.json_output:
        output = Path(args.json_output)
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text(
            json.dumps(report, indent=2, sort_keys=True) + "\n",
            encoding="utf-8")
    if args.markdown_output:
        output = Path(args.markdown_output)
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text(render_markdown(report), encoding="utf-8")
    if args.text_output:
        output = Path(args.text_output)
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text(render_text(report), encoding="utf-8")
    if args.format == "json":
        print(json.dumps(report, indent=2, sort_keys=True))
    elif args.format == "markdown":
        print(render_markdown(report), end="")
    else:
        print(render_text(report), end="")
    return 0 if report["status"] == "PASS" else 1


if __name__ == "__main__":
    sys.exit(main())
