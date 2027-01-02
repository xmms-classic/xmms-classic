#!/usr/bin/env python3
"""Verify FFmpeg-enabled and FFmpeg-minimal CI test results.

Enabled builds require every named FFmpeg test and required TAP case with no
test or case skips. Duplicate TAP identities fail. Inventory entries with
exact_cases accept executed cases listed in required_cases or
allowed_case_skips and reject unlisted executed cases. Minimal builds must
report the documented optional skips and still pass the required ABI and
linkage checks.
"""
import argparse
import json
import re
import shutil
import sys
from pathlib import Path

DEFAULT_BASELINE = (
    Path(__file__).resolve().parent.parent / "tests" / "expected-inventory.json"
)
TAP_CASE_RE = re.compile(
    r"^(ok|not ok)\s+\d+\s+(/\S+)(?:\s+#\s*(SKIP|TODO)\b\s*(.*))?$"
)


def normalize_name(name):
    if " - " in name:
        name = name.split(" - ", 1)[1]
    if ":" in name:
        name = name.split(":", 1)[1]
    if " / " in name:
        name = name.rsplit(" / ", 1)[1]
    return name


def load_results(paths):
    results = {}
    if isinstance(paths, (str, Path)):
        paths = [paths]
    for path in paths:
        try:
            lines = Path(path).read_text(encoding="utf-8").splitlines()
        except OSError as exc:
            raise SystemExit(f"ffmpeg-results: cannot read {path}: {exc}")
        for lineno, raw in enumerate(lines, 1):
            line = raw.strip()
            if not line:
                continue
            try:
                entry = json.loads(line)
            except json.JSONDecodeError as exc:
                raise SystemExit(
                    f"ffmpeg-results: {path}:{lineno}: invalid JSON: {exc}"
                )
            name = normalize_name(str(entry.get("name", "")))
            if not name:
                raise SystemExit(
                    f"ffmpeg-results: {path}:{lineno}: missing test name"
                )
            if name in results:
                raise SystemExit(
                    f"ffmpeg-results: duplicate executed test result {name}"
                )
            results[name] = entry
    if not results:
        raise SystemExit(f"ffmpeg-results: {paths} has no results")
    return results


def load_baseline(path):
    try:
        data = json.loads(Path(path).read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        raise SystemExit(f"ffmpeg-results: cannot read baseline {path}: {exc}")
    tests = data.get("tests")
    if not isinstance(tests, dict):
        raise SystemExit(f"ffmpeg-results: baseline {path} has no tests mapping")
    return tests


def parse_tap(entry, duplicates=None):
    cases = {}
    failures = []
    text = entry.get("stdout") or ""
    for raw in text.splitlines():
        match = TAP_CASE_RE.match(raw.strip())
        if not match:
            continue
        status, case, directive, reason = match.groups()
        if case in cases and duplicates is not None:
            duplicates.append(case)
        if status == "not ok":
            failures.append(case)
        if directive == "SKIP":
            cases[case] = ("skip", (reason or "").strip())
        else:
            cases[case] = ("ok", "")
    return cases, failures


def skip_reason(entry):
    text = (entry.get("stderr") or "").strip() or (entry.get("stdout") or "").strip()
    lines = text.splitlines()
    return lines[-1].strip() if lines else ""


def check_ok(name, entry, baseline_tests, errors):
    status = entry.get("result", "")
    if status != "OK":
        errors.append(f"{name}: result is {status!r}, expected OK")
        return
    duplicates = []
    cases, failures = parse_tap(entry, duplicates)
    for case in duplicates:
        errors.append(f"{name}: duplicate TAP case {case}")
    for case in failures:
        errors.append(f"{name}: failed TAP case {case}")
    for case, (case_status, reason) in cases.items():
        if case_status == "skip":
            errors.append(f"{name}: unexpected skipped TAP case {case}: {reason}")
    baseline = baseline_tests.get(name, {})
    expected = baseline.get("required_cases", [])
    for case in expected:
        if case not in cases:
            errors.append(f"{name}: missing required TAP case {case}")
        elif cases[case][0] == "skip":
            errors.append(f"{name}: required TAP case skipped {case}")
    if baseline.get("exact_cases"):
        listed_cases = set(expected)
        listed_cases.update(
            item["case"] for item in baseline.get("allowed_case_skips", [])
        )
        for case in sorted(set(cases) - listed_cases):
            errors.append(f"{name}: unlisted executed TAP case {case}")


def check_skip(name, entry, baseline_tests, feature_root, errors):
    status = entry.get("result", "")
    if status != "SKIP":
        errors.append(f"{name}: result is {status!r}, expected documented SKIP")
        return
    reason = skip_reason(entry)
    policies = baseline_tests.get(name, {}).get("skip_policies", [])
    matched = next((p for p in policies if p.get("reason") == reason), None)
    if matched is None:
        errors.append(f"{name}: undocumented skip reason {reason!r}")
        return
    command = matched.get("missing_command")
    if command and shutil.which(command):
        errors.append(f"{name}: skipped although {command} is available")
    artifacts = matched.get("absent_artifacts", [])
    if artifacts:
        if feature_root is None:
            errors.append(f"{name}: cannot verify absent artifacts without a feature root")
            return
        for relative in artifacts:
            if (Path(feature_root) / relative).exists():
                errors.append(
                    f"{name}: skipped although prerequisite exists: {relative}"
                )


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("mode", choices=["enabled", "minimal"])
    parser.add_argument(
        "--results",
        required=True,
        action="append",
        type=Path,
        help="Meson JSON results log; repeat to combine split invocations",
    )
    parser.add_argument("--baseline", type=Path, default=DEFAULT_BASELINE)
    parser.add_argument("--feature-root", type=Path)
    parser.add_argument("--require", action="append", default=[], metavar="TEST")
    parser.add_argument(
        "--require-suite",
        action="append",
        default=[],
        metavar="SUITE",
        help="require every inventory test carrying this suite label",
    )
    parser.add_argument("--skip-test", action="append", default=[], metavar="TEST")
    args = parser.parse_args()

    results = load_results(args.results)
    baseline = load_baseline(args.baseline)
    errors = []
    required = list(args.require)
    for suite in args.require_suite:
        selected = sorted(
            name
            for name, entry in baseline.items()
            if suite in entry.get("suites", [])
        )
        if not selected:
            errors.append(f"required suite {suite} has no inventory tests")
        required.extend(selected)
    required = list(dict.fromkeys(required))
    if args.mode == "enabled":
        if not required and not errors:
            parser.error(
                "enabled mode needs at least one --require or --require-suite"
            )
        for name in required:
            if name not in results:
                errors.append(f"{name}: missing executed result")
            else:
                check_ok(name, results[name], baseline, errors)
    else:
        for name in required:
            if name not in results:
                errors.append(f"{name}: missing executed result")
            else:
                check_ok(name, results[name], baseline, errors)
        for name in args.skip_test:
            if name not in results:
                errors.append(f"{name}: missing executed result")
            else:
                check_skip(name, results[name], baseline,
                           args.feature_root, errors)

    if errors:
        for message in errors:
            print(f"ffmpeg-results: error: {message}", file=sys.stderr)
        print(
            f"ffmpeg-results: FAILED with {len(errors)} problem"
            f"{'' if len(errors) == 1 else 's'}",
            file=sys.stderr,
        )
        return 1
    print(
        f"ffmpeg-results: {args.mode} results verified "
        f"({len(results)} executed, {len(required)} required, "
        f"{len(args.skip_test)} documented skips)"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
