#!/usr/bin/env python3
"""Compare registered and executed tests against the expected inventory.

The baseline records every expected test ID, its canonical suites, and any
documented feature-dependent skip policy. Registered tests are read from a
Meson build directory, a `meson test --list` output file, or tests/Makefile.
Executed results are read from Meson's testlog.json.
"""
import argparse
import json
import re
import shlex
import shutil
import sys
from pathlib import Path

DEFAULT_BASELINE = (
    Path(__file__).resolve().parent.parent / "tests" / "expected-inventory.json"
)
TAP_CASE_RE = re.compile(
    r"^(ok|not ok)\s+\d+\s+(/\S+)(?:\s+#\s*(SKIP|TODO)\b\s*(.*))?$"
)
MAKE_ASSIGN_RE = r"^\s*{name}\s*(?::=|\?=|=)\s*(.*)$"


class InventoryError(Exception):
    pass


def fail(errors, message):
    errors.append(message)


def load_baseline(path):
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except OSError as exc:
        raise InventoryError(f"cannot read baseline {path}: {exc}") from exc
    except json.JSONDecodeError as exc:
        raise InventoryError(f"invalid baseline JSON {path}: {exc}") from exc

    tests = data.get("tests")
    if not isinstance(tests, dict) or not tests:
        raise InventoryError(f"baseline {path} has no tests mapping")
    smoke = data.get("smoke")
    if not isinstance(smoke, list) or not all(isinstance(t, str) for t in smoke):
        raise InventoryError(f"baseline {path} has no valid smoke list")

    known_policies = {"required", "optional"}
    for test_id, entry in tests.items():
        if not isinstance(entry, dict):
            raise InventoryError(f"baseline entry for {test_id} is not an object")
        suites = entry.get("suites")
        if not isinstance(suites, list) or not all(
            isinstance(s, str) for s in suites
        ):
            raise InventoryError(f"baseline entry for {test_id} has no suites")
        policy = entry.get("policy")
        if policy not in known_policies:
            raise InventoryError(
                f"baseline entry for {test_id} has invalid policy {policy!r}"
            )
        if policy == "optional":
            policies = entry.get("skip_policies")
            if not isinstance(policies, list) or not policies:
                raise InventoryError(
                    f"optional test {test_id} has no skip_policies"
                )
            for skip_policy in policies:
                if not isinstance(skip_policy, dict) or not skip_policy.get(
                    "reason"
                ):
                    raise InventoryError(
                        f"optional test {test_id} has an invalid skip policy"
                    )
                if not skip_policy.get("missing_command") and not skip_policy.get(
                    "absent_artifacts"
                ):
                    raise InventoryError(
                        f"skip policy for {test_id} has no condition"
                    )
        if suites and "smoke" in suites and test_id not in smoke:
            raise InventoryError(
                f"baseline {test_id} has smoke suite but is not in smoke list"
            )
    for test_id in smoke:
        if test_id not in tests:
            raise InventoryError(f"baseline smoke test {test_id} is not in tests")
    return data


def normalize_meson_name(name):
    if " - " in name:
        name = name.split(" - ", 1)[1]
    if ":" in name:
        name = name.split(":", 1)[1]
    return name


def strip_suite_prefix(name):
    return name.split(":", 1)[1] if ":" in name else name


def load_meson_build_dir(build_dir):
    build_path = Path(build_dir)
    tests_file = build_path / "meson-info" / "intro-tests.json"
    if not tests_file.is_file():
        raise InventoryError(
            f"missing Meson introspection file {tests_file}; run meson setup"
        )
    try:
        entries = json.loads(tests_file.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        raise InventoryError(f"cannot read {tests_file}: {exc}") from exc
    tests = {}
    suites = {}
    for entry in entries:
        name = normalize_meson_name(entry["name"])
        tests[name] = entry
        suites[name] = sorted(
            strip_suite_prefix(s) for s in entry.get("suite", [])
        )
    return tests.keys(), suites


def load_list_file(path):
    tests = set()
    suites = {}
    try:
        lines = Path(path).read_text(encoding="utf-8").splitlines()
    except OSError as exc:
        raise InventoryError(f"cannot read test list {path}: {exc}") from exc
    for lineno, raw in enumerate(lines, 1):
        line = raw.strip()
        if not line:
            continue
        if " - " not in line:
            raise InventoryError(
                f"{path}:{lineno}: expected 'suites - project:test'"
            )
        suite_text, right = line.split(" - ", 1)
        name = normalize_meson_name(right)
        tests.add(name)
        suites[name] = sorted(
            s for s in suite_text.split("+") if s
        )
    return tests, suites


def logical_makefile_lines(text):
    logical = []
    buffer = ""
    for raw in text.splitlines():
        if buffer:
            buffer += " " + raw.strip()
        else:
            buffer = raw
        if buffer.rstrip().endswith("\\"):
            buffer = buffer.rstrip()[:-1]
            continue
        logical.append(buffer)
        buffer = ""
    if buffer:
        logical.append(buffer)
    return logical


def makefile_variable(text, name):
    pattern = re.compile(MAKE_ASSIGN_RE.format(name=re.escape(name)))
    for line in logical_makefile_lines(text):
        match = pattern.match(line)
        if match:
            try:
                return shlex.split(match.group(1))
            except ValueError:
                return match.group(1).split()
    raise InventoryError(f"tests/Makefile has no {name} variable")


def load_autotools_makefile(path):
    try:
        text = Path(path).read_text(encoding="utf-8")
    except OSError as exc:
        raise InventoryError(f"cannot read {path}: {exc}") from exc
    tests = set(makefile_variable(text, "check_prereqs"))
    smoke = makefile_variable(text, "smoke_tests")
    return tests, smoke


def compare_registered(baseline, actual_tests, suites, smoke_actual, errors):
    expected_tests = baseline["tests"]
    actual_set = set(actual_tests)
    expected_set = set(expected_tests)

    for test_id in sorted(expected_set - actual_set):
        fail(errors, f"missing required test: {test_id}")
    for test_id in sorted(actual_set - expected_set):
        fail(errors, f"unexpected extra test: {test_id}")

    if suites is not None:
        for test_id in sorted(expected_set & actual_set):
            expected_suites = sorted(expected_tests[test_id]["suites"])
            actual_suites = sorted(suites.get(test_id, []))
            if expected_suites != actual_suites:
                fail(
                    errors,
                    f"suite mismatch for {test_id}: expected "
                    f"{expected_suites}, registered {actual_suites}",
                )
        actual_smoke = sorted(
            test_id for test_id, test_suites in suites.items()
            if "smoke" in test_suites
        )
        compare_smoke(baseline["smoke"], actual_smoke, errors)

    if smoke_actual is not None:
        compare_smoke(baseline["smoke"], smoke_actual, errors)


def compare_smoke(expected_smoke, actual_smoke, errors):
    expected = set(expected_smoke)
    actual = set(actual_smoke)
    if expected == actual:
        return
    for test_id in sorted(expected - actual):
        fail(errors, f"smoke suite is missing required test: {test_id}")
    for test_id in sorted(actual - expected):
        fail(errors, f"smoke suite has unexpected extra test: {test_id}")


def load_results(path):
    results = {}
    try:
        lines = Path(path).read_text(encoding="utf-8").splitlines()
    except OSError as exc:
        raise InventoryError(f"cannot read test results {path}: {exc}") from exc
    for lineno, raw in enumerate(lines, 1):
        line = raw.strip()
        if not line:
            continue
        try:
            entry = json.loads(line)
        except json.JSONDecodeError as exc:
            raise InventoryError(
                f"{path}:{lineno}: invalid test log JSON: {exc}"
            ) from exc
        name = normalize_meson_name(str(entry.get("name", "")))
        if not name:
            raise InventoryError(f"{path}:{lineno}: test entry has no name")
        results[name] = entry
    if not results:
        raise InventoryError(f"test results {path} is empty")
    return results


def parse_tap_cases(entry):
    text = entry.get("stdout") or ""
    cases = {}
    failures = []
    for raw in text.splitlines():
        match = TAP_CASE_RE.match(raw.strip())
        if not match:
            continue
        status, case, directive, reason = match.groups()
        if status == "not ok":
            failures.append(case)
        if directive == "SKIP":
            cases[case] = ("skip", (reason or "").strip())
        else:
            cases[case] = ("ok", "")
    return cases, failures


def artifact_exists(feature_root, artifacts):
    if feature_root is None:
        return None
    root = Path(feature_root)
    for relative in artifacts:
        if (root / relative).exists():
            return relative
    return None


def check_results(baseline, results, feature_root, errors):
    entries = baseline["tests"]
    for test_id in sorted(entries):
        if test_id not in results:
            fail(errors, f"missing executed test result: {test_id}")
    for test_id in sorted(results):
        if test_id not in entries:
            fail(errors, f"unexpected executed test result: {test_id}")

    skip_count = 0
    case_skip_count = 0
    for test_id in sorted(set(entries) & set(results)):
        entry = entries[test_id]
        result = results[test_id]
        status = result.get("result", "")
        stdout = result.get("stdout") or ""
        stderr = result.get("stderr") or ""
        tap_cases, tap_failures = parse_tap_cases(result)

        if status in ("FAIL", "TIMEOUT", "UNEXPECTEDPASS"):
            fail(errors, f"{test_id}: test result is {status}")
            continue
        if status == "EXPECTEDFAIL":
            fail(errors, f"{test_id}: unexpected expected-fail result")
            continue

        if status == "SKIP":
            skip_count += 1
            reason = (stderr or stdout).strip().splitlines()
            reason_text = reason[-1].strip() if reason else ""
            if entry["policy"] != "optional":
                fail(
                    errors,
                    f"{test_id}: required test was skipped: {reason_text}",
                )
                continue
            matched = None
            for skip_policy in entry.get("skip_policies", []):
                if skip_policy["reason"] == reason_text:
                    matched = skip_policy
                    break
            if matched is None:
                fail(
                    errors,
                    f"{test_id}: undocumented skip reason: {reason_text!r}",
                )
                continue
            command = matched.get("missing_command")
            if command and shutil.which(command):
                fail(
                    errors,
                    f"{test_id}: skipped although {command} is available: "
                    f"{reason_text}",
                )
                continue
            if matched.get("absent_artifacts"):
                if feature_root is None:
                    fail(
                        errors,
                        f"{test_id}: cannot verify absent prerequisite for "
                        f"skip without --feature-root: {reason_text}",
                    )
                    continue
                present = artifact_exists(
                    feature_root, matched["absent_artifacts"]
                )
                if present:
                    fail(
                        errors,
                        f"{test_id}: skipped although prerequisite is built "
                        f"({present}): {reason_text}",
                    )
                    continue
            continue
        elif status != "OK":
            fail(errors, f"{test_id}: unknown test result {status!r}")
            continue

        for case in tap_failures:
            fail(errors, f"{test_id}: failed case {case}")

        allowed_case_skips = {
            item["case"]: item["reason"]
            for item in entry.get("allowed_case_skips", [])
        }
        for case, (case_status, reason) in tap_cases.items():
            if case_status == "skip":
                case_skip_count += 1
                expected_reason = allowed_case_skips.get(case)
                if expected_reason is None:
                    fail(
                        errors,
                        f"{test_id}: undocumented skipped case {case}: "
                        f"{reason}",
                    )
                elif expected_reason != reason:
                    fail(
                        errors,
                        f"{test_id}: skip reason changed for {case}: "
                        f"expected {expected_reason!r}, got {reason!r}",
                    )

        for case in entry.get("required_cases", []):
            if case not in tap_cases:
                fail(errors, f"{test_id}: missing required case {case}")
            elif tap_cases[case][0] == "skip":
                fail(
                    errors,
                    f"{test_id}: required case skipped {case}: "
                    f"{tap_cases[case][1]}",
                )
    return skip_count, case_skip_count


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument(
        "--baseline",
        type=Path,
        default=DEFAULT_BASELINE,
        help=f"expected inventory baseline (default {DEFAULT_BASELINE})",
    )
    parser.add_argument(
        "--meson-build-dir",
        type=Path,
        help="Meson build directory for registered tests and testlog.json",
    )
    parser.add_argument(
        "--list-file",
        type=Path,
        help="file containing `meson test --list` output",
    )
    parser.add_argument(
        "--autotools-makefile",
        type=Path,
        help="tests/Makefile whose inventory variables are checked",
    )
    parser.add_argument(
        "--results",
        type=Path,
        help="Meson testlog.json file with executed results",
    )
    parser.add_argument(
        "--feature-root",
        type=Path,
        help="build root used to check optional skip prerequisites",
    )
    args = parser.parse_args()

    errors = []
    try:
        baseline = load_baseline(args.baseline)
    except InventoryError as exc:
        print(f"inventory: error: {exc}", file=sys.stderr)
        return 2

    registered = None
    suites = None
    smoke_actual = None
    source = None
    if args.meson_build_dir is not None:
        try:
            registered, suites = load_meson_build_dir(args.meson_build_dir)
        except InventoryError as exc:
            print(f"inventory: error: {exc}", file=sys.stderr)
            return 2
        source = f"Meson build {args.meson_build_dir}"
    elif args.list_file is not None:
        try:
            registered, suites = load_list_file(args.list_file)
        except InventoryError as exc:
            print(f"inventory: error: {exc}", file=sys.stderr)
            return 2
        source = str(args.list_file)
    elif args.autotools_makefile is not None:
        try:
            registered, smoke_actual = load_autotools_makefile(
                args.autotools_makefile
            )
        except InventoryError as exc:
            print(f"inventory: error: {exc}", file=sys.stderr)
            return 2
        source = str(args.autotools_makefile)

    results_path = args.results

    if registered is not None:
        compare_registered(
            baseline, registered, suites, smoke_actual, errors
        )
    if results_path is not None:
        try:
            results = load_results(results_path)
        except InventoryError as exc:
            print(f"inventory: error: {exc}", file=sys.stderr)
            return 2
        feature_root = args.feature_root
        if feature_root is None and args.meson_build_dir is not None:
            feature_root = args.meson_build_dir
        skip_count, case_skip_count = check_results(
            baseline, results, feature_root, errors
        )
    else:
        skip_count = case_skip_count = 0

    if registered is None and results_path is None:
        print(
            "inventory: error: give --meson-build-dir, --list-file, "
            "--autotools-makefile, or --results",
            file=sys.stderr,
        )
        return 2

    if errors:
        for message in errors:
            print(f"inventory: error: {message}", file=sys.stderr)
        print(
            f"inventory: FAILED with {len(errors)} problem"
            f"{'' if len(errors) == 1 else 's'}",
            file=sys.stderr,
        )
        return 1

    expected_count = len(baseline["tests"])
    if registered is not None:
        print(
            f"inventory: {expected_count} expected tests match {source}"
        )
    if results_path is not None:
        print(
            f"inventory: {len(results)} executed results match "
            f"{results_path} ({skip_count} feature skips, "
            f"{case_skip_count} documented case skips)"
        )
    return 0


if __name__ == "__main__":
    sys.exit(main())
