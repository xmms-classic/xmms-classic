#!/bin/sh
# Run the reviewed pull-request selection or the unrestricted full suite.
set -eu

usage()
{
	echo "usage: meson-test-selection.sh <build-dir> <pr|full> [meson-test args ...]" >&2
	echo "       meson-test-selection.sh <build-dir> <pr|full> --list" >&2
	echo "       meson-test-selection.sh <build-dir> pr --check-results" >&2
	echo "       meson-test-selection.sh <build-dir> full --check-deferred" >&2
	echo "       meson-test-selection.sh <build-dir> <pr|full> --report-quarantine" >&2
	echo "       meson-test-selection.sh --check-quarantine" >&2
	echo "       meson-test-selection.sh --plan [areas]" >&2
	exit 2
}

case $0 in
	*/*) script_dir=${0%/*} ;;
	*) script_dir=. ;;
esac
script_dir=$(CDPATH='' cd -- "$script_dir" && pwd -P) || exit 1
root=$(CDPATH='' cd -- "$script_dir/.." && pwd -P) || exit 1

dump_failed_logs()
{
	log_json=$1
	test -f "$log_json" || return 0
	python3 - "$log_json" <<'PY' || :
import json
import sys

with open(sys.argv[1], encoding="utf-8", errors="replace") as stream:
    entries = []
    for line in stream:
        try:
            entries.append(json.loads(line))
        except ValueError:
            continue
def entry_failed(entry):
    if "is_fail" in entry:
        return bool(entry["is_fail"])
    return str(entry.get("result", "")).upper() in {
        "FAIL", "TIMEOUT", "INTERRUPT", "UNEXPECTEDPASS", "ERROR"}
failed = [entry for entry in entries if entry_failed(entry)]
if not failed:
    print("meson-test-selection: no failed entry in %s" % sys.argv[1],
          file=sys.stderr)
for entry in failed:
    print("meson-test-selection: full log for failed test %s (%s)" %
          (entry.get("name", "<unknown>"), entry.get("result", "FAIL")),
          file=sys.stderr)
    for label in ("stdout", "stderr"):
        text = entry.get(label) or ""
        if text:
            print("--- %s ---" % label, file=sys.stderr)
            sys.stderr.write(text)
            if not text.endswith("\n"):
                sys.stderr.write("\n")
PY
}

selection_tool()
{
	python3 - "$root" "$@" <<'PY'
import json
import os
import re
import shutil
import sys
import textwrap
from datetime import date, datetime, timezone
from pathlib import Path

ROOT = Path(sys.argv[1])
COMMAND = sys.argv[2]
SELECTION = sys.argv[3] if len(sys.argv) > 3 else ""
BUILD_DIR = Path(sys.argv[4]) if len(sys.argv) > 4 else None
TAP_CASE_RE = re.compile(
    r"^(ok|not ok)\s+\d+\s+(/\S+)(?:\s+#\s*(SKIP|TODO)\b\s*(.*))?$"
)


def fail(errors, message):
    errors.append(message)


def normalize_meson_name(name):
    if " - " in name:
        name = name.split(" - ", 1)[1]
    if ":" in name:
        name = name.split(":", 1)[1]
    if " / " in name:
        name = name.rsplit(" / ", 1)[1]
    return name.strip()


def strip_suite_prefix(name):
    return name.split(":", 1)[1] if ":" in name else name


def load_inventory(required=True):
    path = ROOT / "tests" / "expected-inventory.json"
    if not path.is_file():
        if required:
            raise SystemExit(
                f"meson-test-selection: missing expected inventory {path}"
            )
        return None, None, None
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        raise SystemExit(f"meson-test-selection: cannot read {path}: {exc}")
    return data.get("tests"), data.get("pr"), data.get("ui_case_sets"), data


def current_utc_date():
    raw = (os.environ.get("XMMS_QUARANTINE_NOW") or "").strip()
    if not raw:
        return datetime.now(timezone.utc).date()
    if len(raw) == 10:
        return date.fromisoformat(raw)
    if raw.endswith("Z"):
        raw = raw[:-1] + "+00:00"
    parsed = datetime.fromisoformat(raw)
    if parsed.tzinfo is None:
        parsed = parsed.replace(tzinfo=timezone.utc)
    return parsed.astimezone(timezone.utc).date()


QUARANTINE_FIELDS = (
    "test",
    "owner",
    "issue",
    "expires",
    "evidence",
    "assessment",
    "protection",
    "local_command",
)


def analyze_quarantine(data, tests, pr, errors):
    report = {
        "active": [],
        "restored": [],
        "today": None,
    }
    try:
        report["today"] = current_utc_date()
    except ValueError as exc:
        fail(errors, f"invalid XMMS_QUARANTINE_NOW or quarantine clock: {exc}")
    today = report["today"]
    quarantine = data.get("quarantine", {"entries": []})
    entries = []
    if not isinstance(quarantine, dict):
        fail(errors, "expected inventory quarantine mapping is not an object")
    else:
        unknown = sorted(set(quarantine) - {"entries"})
        for key in unknown:
            fail(errors, f"quarantine mapping has unsupported field: {key}")
        entries = quarantine.get("entries", [])
        if not isinstance(entries, list):
            fail(errors, "quarantine entries is not a list")
            entries = []
    base_required = set()
    if isinstance(pr, dict):
        core = pr.get("core", [])
        if isinstance(core, list):
            base_required.update(name for name in core if isinstance(name, str))
        suites = pr.get("suites", [])
        if isinstance(suites, list):
            for name, entry in tests.items():
                if any(suite in entry.get("suites", []) for suite in suites):
                    base_required.add(name)
    pr_deferred = sorted(
        name
        for name, entry in tests.items()
        if "pr-deferred" in entry.get("suites", [])
    )
    seen = set()
    active_by_test = {}
    for index, entry in enumerate(entries):
        label = f"#{index + 1}"
        before = len(errors)
        if not isinstance(entry, dict):
            fail(errors, f"quarantine entry {label} is not an object")
            continue
        test = entry.get("test")
        if isinstance(test, str) and test.strip():
            label = test
        for key in sorted(set(entry) - set(QUARANTINE_FIELDS)):
            fail(
                errors,
                f"quarantine entry for {label} has unsupported field: {key}",
            )
        for key in QUARANTINE_FIELDS:
            if key not in entry:
                fail(errors, f"quarantine entry for {label} is missing {key}")
        if not isinstance(test, str) or not test.strip():
            fail(errors, f"quarantine entry {label} has no valid test name")
        elif test not in tests:
            fail(errors, f"quarantine test is not in the inventory: {test}")
        else:
            if test in seen:
                fail(errors, f"duplicate quarantine entry for {test}")
            seen.add(test)
            suites = tests[test].get("suites", [])
            if "pr-deferred" not in suites:
                fail(
                    errors,
                    f"quarantine test {test} is not marked pr-deferred",
                )
            if test in base_required:
                fail(
                    errors,
                    f"quarantine entry for {test} conflicts with required PR selection",
                )
        for field, description in (
            ("owner", "an owner"),
            ("assessment", "an assessment of the change"),
            ("protection", "equivalent protection for critical behaviours"),
            ("local_command", "a local reproduction command"),
        ):
            if field not in entry:
                continue
            value = entry.get(field)
            if not isinstance(value, str) or not value.strip():
                fail(errors, f"quarantine entry for {label} requires {description}")
        if "issue" in entry:
            issue = entry.get("issue")
            if not isinstance(issue, str) or not issue.strip():
                fail(errors, f"quarantine entry for {label} requires a defect issue")
        expires = None
        if "expires" in entry:
            raw_expires = entry.get("expires")
            if not isinstance(raw_expires, str) or len(raw_expires) != 10:
                fail(
                    errors,
                    f"quarantine entry for {label} has invalid expiry "
                    f"{raw_expires!r}; expected YYYY-MM-DD UTC",
                )
            else:
                try:
                    expires = date.fromisoformat(raw_expires)
                except ValueError:
                    fail(
                        errors,
                        f"quarantine entry for {label} has invalid expiry "
                        f"{raw_expires!r}; expected YYYY-MM-DD UTC",
                    )
                else:
                    if today is not None and expires < today:
                        fail(
                            errors,
                            f"expired quarantine entry for {label} "
                            f"(expired {raw_expires}; owner={entry.get('owner')}; "
                            f"issue={entry.get('issue')})",
                        )
                        expires = None
        if "evidence" in entry:
            evidence = entry.get("evidence")
            if not isinstance(evidence, dict):
                fail(
                    errors,
                    f"quarantine entry for {label} requires intermittency "
                    "evidence with observed_failures",
                )
            else:
                for key in sorted(set(evidence) - {"observed_failures"}):
                    fail(
                        errors,
                        f"quarantine entry for {label} has unsupported evidence "
                        f"field: {key}; a passing retry cannot quarantine a case",
                    )
                failures = evidence.get("observed_failures")
                if (
                    not isinstance(failures, list)
                    or not failures
                    or any(
                        not isinstance(item, str) or not item.strip()
                        for item in failures
                    )
                ):
                    fail(
                        errors,
                        f"quarantine entry for {label} requires observed failure "
                        "evidence (a passing retry cannot quarantine a case)",
                    )
        if (
            len(errors) == before
            and isinstance(test, str)
            and test in tests
            and expires is not None
        ):
            active_by_test[test] = entry
    for name in pr_deferred:
        if name in active_by_test:
            report["active"].append(active_by_test[name])
        else:
            report["restored"].append(name)
    return report


def print_quarantine_report(report):
    active = report["active"]
    restored = report["restored"]
    print(
        f"meson-test-selection: quarantine ({len(active)} active, "
        f"{len(restored)} restored to required PR):"
    )
    for entry in active:
        print(
            f"  {entry['test']}: owner={entry['owner']}; issue={entry['issue']}; "
            f"expires={entry['expires']}"
        )
        print(
            "    failure evidence: "
            + "; ".join(entry["evidence"]["observed_failures"])
        )
        print(f"    assessment: {entry['assessment']}")
        print(f"    protection: {entry['protection']}")
        print(f"    local: {entry['local_command']}")
    for name in restored:
        print(f"  restored to required PR: {name}")


def add_restored_to_core(final_core, suite_tests, report):
    selected = set(final_core) | set(suite_tests)
    for name in report["restored"]:
        if name not in selected:
            final_core.append(name)
            selected.add(name)
    return final_core


def suite_member_names(tests, suite, registered=None):
    if registered is not None:
        return sorted(
            name for name, suites in registered.items() if suite in suites
        )
    return sorted(
        name for name, entry in tests.items()
        if suite in entry.get("suites", [])
    )


def compute_pr_selection(tests, pr, registered=None):
    errors = []
    if not isinstance(tests, dict) or not tests:
        fail(errors, "expected inventory has no tests mapping")
        return [], [], {}, errors
    if not isinstance(pr, dict):
        fail(errors, "expected inventory has no pr selection mapping")
        return [], [], {}, errors
    core = pr.get("core")
    if not isinstance(core, list) or not core or not all(
        isinstance(name, str) and name for name in core
    ):
        fail(errors, "pr selection has no valid core test list")
        core = []
    seen = set()
    for name in core:
        if name in seen:
            fail(errors, f"duplicate PR core test: {name}")
        seen.add(name)
        if name not in tests:
            fail(errors, f"PR core test is not in the inventory: {name}")
    suites = pr.get("suites")
    if not isinstance(suites, list) or not suites or not all(
        isinstance(suite, str) and suite for suite in suites
    ):
        fail(errors, "pr selection has no valid suite list")
        suites = []
    suite_tests = []
    seen_suite = set()
    for suite in suites:
        matches = suite_member_names(tests, suite, registered)
        if not matches:
            fail(errors, f"PR suite selects no inventory tests: {suite}")
        for name in matches:
            if name in seen_suite:
                fail(errors, f"PR test is in more than one PR suite: {name}")
            seen_suite.add(name)
        suite_tests.extend(matches)
    overlap = sorted(set(core) & set(suite_tests))
    for name in overlap:
        fail(errors, f"PR test is selected twice by core and suite: {name}")
    selected = set(core) | set(suite_tests)
    behaviours = pr.get("behaviours")
    if not isinstance(behaviours, dict) or not behaviours:
        fail(errors, "pr selection has no behaviour mapping")
        behaviours = {}
    for behaviour, spec in behaviours.items():
        if not isinstance(spec, dict):
            fail(errors, f"PR behaviour {behaviour} is not an object")
            continue
        mapped = spec.get("tests")
        if not isinstance(mapped, list) or not mapped or not all(
            isinstance(name, str) and name for name in mapped
        ):
            fail(errors, f"PR behaviour {behaviour} has no valid test list")
            continue
        for name in mapped:
            if name not in tests:
                fail(
                    errors,
                    f"PR behaviour {behaviour} maps unknown test: {name}",
                )
            elif name not in selected:
                fail(
                    errors,
                    f"PR behaviour {behaviour} maps unselected test: {name}",
                )
    return core, suite_tests, behaviours, errors


AREA_KEYS = ("window", "audio", "plugins", "packaging", "ci", "build")


def validate_area_mapping(tests, pr, errors):
    mapping = pr.get("areas")
    if not isinstance(mapping, dict) or not mapping:
        fail(errors, "pr selection has no areas mapping")
        return {}
    ordered = {}
    for name in list(AREA_KEYS) + sorted(set(mapping) - set(AREA_KEYS)):
        if name not in mapping:
            continue
        if name not in AREA_KEYS:
            fail(errors, f"PR area has unknown name: {name}")
        spec = mapping[name]
        if not isinstance(spec, dict):
            fail(errors, f"PR area {name} is not an object")
            continue
        description = spec.get("description")
        if not isinstance(description, str) or not description.strip():
            fail(errors, f"PR area {name} has no description")
        names = spec.get("tests")
        if not isinstance(names, list) or not names or not all(
            isinstance(item, str) and item for item in names
        ):
            fail(errors, f"PR area {name} has no valid test list")
            continue
        seen = set()
        for item in names:
            if item in seen:
                fail(errors, f"PR area {name} has duplicate test: {item}")
            seen.add(item)
            if item not in tests:
                fail(errors, f"PR area {name} maps unknown test: {item}")
            elif "pr-deferred" in tests[item].get("suites", []):
                fail(errors, f"PR area {name} selects deferred test: {item}")
        ordered[name] = spec
    return ordered


def parse_change_areas(pr, raw, errors):
    mapping = pr.get("areas")
    if not isinstance(mapping, dict):
        return []
    tokens = [token for token in re.split(r"[\s,]+", (raw or "").strip()) if token]
    if not tokens:
        return []
    selected = []
    fallback = False
    for token in tokens:
        if token in mapping:
            if token not in selected:
                selected.append(token)
        elif token in ("all", "fallback", "*"):
            fallback = True
        else:
            print(
                f"meson-test-selection: warning: unknown change area {token!r}; "
                "selecting all areas",
                file=sys.stderr,
            )
            fallback = True
    if fallback:
        return list(mapping.keys())
    return selected


def apply_area_selection(tests, pr, core, suite_tests, raw_areas, errors):
    mapping = validate_area_mapping(tests, pr, errors)
    selected = [
        area
        for area in parse_change_areas(pr, raw_areas, errors)
        if area in mapping
    ]
    suite_set = set(suite_tests)
    base_core = set(core)
    added = set()
    for area in selected:
        for name in mapping[area].get("tests", []):
            if name in base_core or name in suite_set or name in added:
                continue
            added.add(name)
    final_core = list(core) + sorted(added)
    selected_set = set(final_core) | suite_set
    deferred_area_tests = {}
    for area in mapping:
        deferred_area_tests[area] = [
            name
            for name in mapping[area].get("tests", [])
            if name not in selected_set
        ]
    return (
        final_core,
        selected,
        sorted(added),
        deferred_area_tests,
        mapping,
    )


def print_area_details(selected, added, deferred_area_tests, mapping, plan=False):
    deferred_areas = [area for area in mapping if area not in selected]
    if plan:
        print(
            f"meson-test-selection: plan areas ({len(selected)}): "
            + (" ".join(selected) if selected else "none")
        )
    print(
        "meson-test-selection: change areas "
        f"(selected: {' '.join(selected) if selected else 'none'}; "
        f"deferred: {' '.join(deferred_areas) if deferred_areas else 'none'}):"
    )
    for area in selected:
        print(
            f"meson-test-selection: reason: {area} -- "
            f"{mapping[area].get('description', '')}"
        )
    print(f"meson-test-selection: added area tests ({len(added)} tests):")
    for line in format_names(added):
        print(f"  {line}")
    deferred_count = sum(len(names) for names in deferred_area_tests.values())
    print(
        f"meson-test-selection: deferred area tests ({deferred_count} tests):"
    )
    for area in mapping:
        names = deferred_area_tests.get(area, [])
        if not names:
            continue
        print(f"  {area} ({len(names)} tests):")
        for line in format_names(names, width=92):
            print(f"    {line}")


def validate_ui_case_sets(tests, pr, ui_sets, errors, restored=None,
                          registered=None):
    restored = restored or set()
    if not isinstance(ui_sets, dict):
        fail(errors, "expected inventory has no ui_case_sets mapping")
        return {}
    env = ui_sets.get("representative_env")
    if env != "XMMS_UI_CASE_SET=representative":
        fail(errors, "ui_case_sets has no representative environment mapping")
    sets = ui_sets.get("sets")
    if not isinstance(sets, dict) or not sets:
        fail(errors, "ui_case_sets has no valid sets mapping")
        return {}
    core = set(pr.get("core", []))
    selected = set(core)
    for suite in pr.get("suites", []):
        selected.update(suite_member_names(tests, suite, registered))
    for rep_name, spec in sets.items():
        if not isinstance(spec, dict):
            fail(errors, f"ui case set {rep_name} is not an object")
            continue
        source = spec.get("source")
        if rep_name not in tests:
            fail(errors, f"ui representative test is not in the inventory: {rep_name}")
            continue
        if not isinstance(source, str) or source not in tests:
            fail(errors, f"ui representative test {rep_name} has unknown source: {source!r}")
            continue
        if rep_name not in selected:
            fail(errors, f"ui representative test is not selected for PR: {rep_name}")
        if source in selected and source not in restored:
            fail(errors, f"ui full matrix source is selected for PR: {source}")
        rep_cases = spec.get("representative_cases")
        full_cases = spec.get("full_cases")
        if not isinstance(rep_cases, list) or not rep_cases or not all(
            isinstance(case, str) and case.startswith("/") for case in rep_cases
        ):
            fail(errors, f"ui case set {rep_name} has no valid representative cases")
        elif sorted(rep_cases) != sorted(tests[rep_name].get("required_cases", [])):
            fail(errors, f"ui case set {rep_name} representative cases do not match required_cases")
        if not isinstance(full_cases, list) or not full_cases or not all(
            isinstance(case, str) and case.startswith("/") for case in full_cases
        ):
            fail(errors, f"ui case set {rep_name} has no valid full cases")
        else:
            required = set(tests[source].get("required_cases", []))
            missing = sorted(set(full_cases) - required)
            if missing:
                fail(errors, f"ui full case set {rep_name} is not required in {source}: {' '.join(missing)}")
        behaviours = spec.get("behaviours")
        if not isinstance(behaviours, list) or not behaviours or not all(
            isinstance(item, str) and item for item in behaviours
        ):
            fail(errors, f"ui case set {rep_name} has no valid behaviour list")
    return sets


def load_registered(build_dir):
    path = build_dir / "meson-info" / "intro-tests.json"
    if not path.is_file():
        raise SystemExit(
            f"meson-test-selection: missing Meson introspection {path}; "
            "run meson setup"
        )
    try:
        entries = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        raise SystemExit(f"meson-test-selection: cannot read {path}: {exc}")
    registered = {}
    for entry in entries:
        name = normalize_meson_name(str(entry.get("name", "")))
        if not name:
            continue
        registered[name] = sorted(
            strip_suite_prefix(s) for s in entry.get("suite", [])
        )
    return registered


def load_registered_optional(build_dir):
    path = build_dir / "meson-info" / "intro-tests.json"
    if not path.is_file():
        return None
    return load_registered(build_dir)


def validate_registered(tests, registered, errors):
    for name in sorted(set(tests) - set(registered)):
        fail(errors, f"inventory test is not registered in Meson: {name}")
    for name in sorted(set(registered) - set(tests)):
        fail(errors, f"registered Meson test is not in the inventory: {name}")
    for name in sorted(set(tests) & set(registered)):
        expected = sorted(tests[name].get("suites", []))
        actual = sorted(registered[name])
        if expected != actual:
            fail(
                errors,
                f"inventory suites for {name} do not match Meson registration: "
                f"expected {' '.join(expected)}, registered {' '.join(actual)}",
            )


def load_results(path):
    if not path.is_file():
        return {}, [f"missing result log: {path}"]
    results = {}
    errors = []
    try:
        lines = path.read_text(encoding="utf-8", errors="replace").splitlines()
    except OSError as exc:
        return {}, [f"cannot read result log {path}: {exc}"]
    for lineno, raw in enumerate(lines, 1):
        line = raw.strip()
        if not line:
            continue
        try:
            entry = json.loads(line)
        except json.JSONDecodeError as exc:
            errors.append(f"{path}:{lineno}: invalid test log JSON: {exc}")
            continue
        name = normalize_meson_name(str(entry.get("name", "")))
        if not name:
            errors.append(f"{path}:{lineno}: test entry has no name")
            continue
        if name in results:
            errors.append(f"{path}:{lineno}: duplicate result for {name}")
            continue
        results[name] = entry
    if not results and not errors:
        errors.append(f"result log is empty: {path}")
    return results, errors


def parse_tap(entry):
    cases = {}
    failures = []
    duplicates = []
    text = entry.get("stdout") or ""
    for raw in text.splitlines():
        match = TAP_CASE_RE.match(raw.strip())
        if not match:
            continue
        status, case, directive, reason = match.groups()
        if case in cases:
            duplicates.append(case)
        if status == "not ok":
            failures.append(case)
        if directive == "SKIP":
            cases[case] = ("skip", (reason or "").strip())
        else:
            cases[case] = ("ok", "")
    return cases, failures, duplicates


def skip_reason(entry):
    text = (entry.get("stderr") or "").strip() or (entry.get("stdout") or "").strip()
    lines = text.splitlines()
    return lines[-1].strip() if lines else ""


def check_ok_entry(name, entry, baseline, errors, reject_case_skips=True):
    status = str(entry.get("result", ""))
    if status == "SKIP":
        fail(errors, f"unexpected skip for {name}: {skip_reason(entry)}")
        return False
    if status != "OK":
        fail(errors, f"required PR test {name} result is {status!r}")
        return False
    cases, failures, duplicates = parse_tap(entry)
    for case in duplicates:
        fail(errors, f"{name}: duplicate TAP case {case}")
    for case in failures:
        fail(errors, f"{name}: failed TAP case {case}")
    allowed_case_skips = {
        item["case"]: item["reason"]
        for item in baseline.get("allowed_case_skips", [])
    }
    for case, (case_status, reason) in cases.items():
        if case_status != "skip":
            continue
        if reject_case_skips or case not in allowed_case_skips:
            fail(errors, f"{name}: unexpected skipped TAP case {case}: {reason}")
        elif allowed_case_skips[case] != reason:
            fail(
                errors,
                f"{name}: skip reason changed for {case}: expected "
                f"{allowed_case_skips[case]!r}, got {reason!r}",
            )
    for case in baseline.get("required_cases", []):
        if case not in cases:
            fail(errors, f"{name}: omitted required TAP case {case}")
        elif cases[case][0] == "skip":
            fail(errors, f"{name}: required TAP case skipped {case}")
    if baseline.get("exact_cases"):
        listed_cases = set(baseline.get("required_cases", []))
        listed_cases.update(allowed_case_skips)
        for case in sorted(set(cases) - listed_cases):
            fail(errors, f"{name}: unlisted executed TAP case {case}")
    return True


def format_names(names, width=100):
    return textwrap.wrap(
        " ".join(names),
        width=width,
        break_long_words=False,
        break_on_hyphens=False,
    )


def command_core():
    tests, pr, _ui_sets, data = load_inventory()
    registered = load_registered_optional(BUILD_DIR)
    errors = []
    if registered is not None:
        validate_registered(tests, registered, errors)
    core, suite_tests, _behaviours, selection_errors = compute_pr_selection(
        tests, pr, registered
    )
    errors.extend(selection_errors)
    qreport = analyze_quarantine(data, tests, pr, errors)
    final_core, _selected, _added, _deferred, _mapping = apply_area_selection(
        tests,
        pr,
        core,
        suite_tests,
        os.environ.get("XMMS_CHANGE_AREAS", ""),
        errors,
    )
    final_core = add_restored_to_core(final_core, suite_tests, qreport)
    if errors:
        for message in errors:
            print(f"meson-test-selection: error: {message}", file=sys.stderr)
        return 1
    print(" ".join(final_core))
    return 0


def command_quarantine():
    tests, pr, _ui_sets, data = load_inventory()
    errors = []
    qreport = analyze_quarantine(data, tests, pr, errors)
    if errors:
        for message in errors:
            print(f"meson-test-selection: error: {message}", file=sys.stderr)
        return 1
    print(" ".join(entry["test"] for entry in qreport["active"]))
    return 0


def command_check_quarantine():
    tests, pr, _ui_sets, data = load_inventory()
    errors = []
    qreport = analyze_quarantine(data, tests, pr, errors)
    print_quarantine_report(qreport)
    if errors:
        for message in errors:
            print(f"meson-test-selection: error: {message}", file=sys.stderr)
        print(
            f"meson-test-selection: quarantine check FAILED with "
            f"{len(errors)} problem{'' if len(errors) == 1 else 's'}",
            file=sys.stderr,
        )
        return 1
    print(
        f"meson-test-selection: quarantine OK: {len(qreport['active'])} active, "
        f"{len(qreport['restored'])} restored to required PR"
    )
    return 0


def command_plan(raw_areas):
    tests, pr, _ui_case_sets, data = load_inventory()
    core, suite_tests, _behaviours, errors = compute_pr_selection(tests, pr)
    qreport = analyze_quarantine(data, tests, pr, errors)
    final_core, selected, added, deferred_area, mapping = apply_area_selection(
        tests, pr, core, suite_tests, raw_areas, errors
    )
    final_core = add_restored_to_core(final_core, suite_tests, qreport)
    if errors:
        for message in errors:
            print(f"meson-test-selection: error: {message}", file=sys.stderr)
        print(
            f"meson-test-selection: plan check FAILED with "
            f"{len(errors)} problem{'' if len(errors) == 1 else 's'}",
            file=sys.stderr,
        )
        return 1
    print_area_details(selected, added, deferred_area, mapping, plan=True)
    print_quarantine_report(qreport)
    print(f"meson-test-selection: pr core ({len(final_core)} tests):")
    for line in format_names(final_core):
        print(f"  {line}")
    print(f"meson-test-selection: pr suites ({len(suite_tests)} tests):")
    for line in format_names(suite_tests):
        print(f"  {line}")
    pr_set = set(final_core) | set(suite_tests)
    deferred = sorted(set(tests) - pr_set)
    print(f"meson-test-selection: deferred from PR ({len(deferred)} tests):")
    for line in format_names(deferred):
        print(f"  {line}")
    print(
        f"meson-test-selection: plan OK: {len(final_core)} core tests "
        f"({len(added)} area-targeted), {len(suite_tests)} fast-audio tests, "
        f"{len(deferred)} deferred"
    )
    return 0


def command_report():
    tests, pr, ui_case_sets, data = load_inventory()
    registered = load_registered(BUILD_DIR)
    errors = []
    validate_registered(tests, registered, errors)
    core, suite_tests, behaviours, selection_errors = compute_pr_selection(
        tests, pr, registered
    )
    errors.extend(selection_errors)
    qreport = analyze_quarantine(data, tests, pr, errors)
    final_core, selected, added, deferred_area, mapping = apply_area_selection(
        tests,
        pr,
        core,
        suite_tests,
        os.environ.get("XMMS_CHANGE_AREAS", ""),
        errors,
    )
    final_core = add_restored_to_core(final_core, suite_tests, qreport)
    ui_sets = validate_ui_case_sets(
        tests, pr, ui_case_sets, errors, set(qreport["restored"]),
        registered,
    )
    full = sorted(registered)
    full_set = set(full)
    for name in final_core + suite_tests:
        if name not in full_set:
            fail(errors, f"PR test is not in the full selection: {name}")
    pr_set = set(final_core) | set(suite_tests)
    deferred = sorted(full_set - pr_set)
    if errors:
        for message in errors:
            print(f"meson-test-selection: error: {message}", file=sys.stderr)
        print(
            f"meson-test-selection: PR selection check FAILED with "
            f"{len(errors)} problem{'' if len(errors) == 1 else 's'}",
            file=sys.stderr,
        )
        return 1
    print_area_details(selected, added, deferred_area, mapping)
    print_quarantine_report(qreport)
    print(f"meson-test-selection: pr core ({len(final_core)} tests):")
    for line in format_names(final_core):
        print(f"  {line}")
    print(f"meson-test-selection: pr suites ({len(suite_tests)} tests):")
    for line in format_names(suite_tests):
        print(f"  {line}")
    print(f"meson-test-selection: pr total ({len(pr_set)} tests)")
    print(f"meson-test-selection: full ({len(full)} tests):")
    for line in format_names(full):
        print(f"  {line}")
    print(f"meson-test-selection: deferred from PR ({len(deferred)} tests):")
    for line in format_names(deferred):
        print(f"  {line}")
    print("meson-test-selection: mapped behaviours:")
    for behaviour, spec in behaviours.items():
        print(
            f"  {behaviour}: {' '.join(spec['tests'])}"
            + (f" -- {spec['description']}" if spec.get("description") else "")
        )
    if ui_sets:
        print(
            "meson-test-selection: ui representative case mapping "
            f"({ui_case_sets.get('representative_env')}):"
        )
        for rep_name in sorted(ui_sets):
            spec = ui_sets[rep_name]
            print(
                f"  {rep_name} -> {spec['source']} "
                f"[{', '.join(spec.get('behaviours', []))}]"
            )
            print(
                "    representative: "
                + " ".join(spec.get("representative_cases", []))
                + f" ({spec.get('representative_matrix', '')})"
            )
            print(
                "    full: "
                + " ".join(spec.get("full_cases", []))
                + f" ({spec.get('full_matrix', '')})"
            )
    print(
        f"meson-test-selection: comparison OK: PR selection is a subset of "
        f"full ({len(pr_set)} of {len(full)} tests, {len(deferred)} deferred, "
        f"{len(behaviours)} behaviours covered, {len(ui_sets)} ui case sets)"
    )
    return 0


def command_check_pr():
    tests, pr, _ui_case_sets, data = load_inventory()
    registered = load_registered_optional(BUILD_DIR)
    errors = []
    if registered is not None:
        validate_registered(tests, registered, errors)
    core, suite_tests, _behaviours, selection_errors = compute_pr_selection(
        tests, pr, registered
    )
    errors.extend(selection_errors)
    qreport = analyze_quarantine(data, tests, pr, errors)
    final_core, selected, added, _deferred, _mapping = apply_area_selection(
        tests,
        pr,
        core,
        suite_tests,
        os.environ.get("XMMS_CHANGE_AREAS", ""),
        errors,
    )
    final_core = add_restored_to_core(final_core, suite_tests, qreport)
    logs = BUILD_DIR / "meson-logs"
    core_results, core_errors = load_results(logs / "pr-core.json")
    audio_results, audio_errors = load_results(logs / "pr-audio-fast.json")
    errors.extend(core_errors)
    errors.extend(audio_errors)
    for name in final_core:
        if name not in core_results and not core_errors:
            fail(errors, f"omitted required PR core test result: {name}")
    for name in suite_tests:
        if name not in audio_results and not audio_errors:
            fail(errors, f"omitted required PR suite test result: {name}")
    for name in sorted(set(core_results) - set(final_core)):
        fail(errors, f"unexpected PR core test result: {name}")
    for name in sorted(set(audio_results) - set(suite_tests)):
        fail(errors, f"unexpected PR suite test result: {name}")
    required_cases = 0
    for name in final_core:
        if name in core_results:
            check_ok_entry(name, core_results[name], tests.get(name, {}), errors)
            required_cases += len(tests.get(name, {}).get("required_cases", []))
    for name in suite_tests:
        if name in audio_results:
            check_ok_entry(name, audio_results[name], tests.get(name, {}), errors)
            required_cases += len(tests.get(name, {}).get("required_cases", []))
    active_quarantine = [entry["test"] for entry in qreport["active"]]
    quarantine_counts = {"OK": 0, "FAIL": 0, "SKIP": 0, "OTHER": 0}
    if active_quarantine:
        quarantine_results, quarantine_errors = load_results(
            logs / "pr-quarantine.json"
        )
        errors.extend(quarantine_errors)
        if not quarantine_errors:
            for name in active_quarantine:
                if name not in quarantine_results:
                    fail(errors, f"quarantine test did not execute: {name}")
            for name in sorted(set(quarantine_results) - set(active_quarantine)):
                fail(errors, f"unexpected quarantine test result: {name}")
            for name in active_quarantine:
                if name not in quarantine_results:
                    continue
                status = str(quarantine_results[name].get("result", ""))
                if status in ("OK", "FAIL", "SKIP"):
                    quarantine_counts[status] += 1
                else:
                    quarantine_counts["OTHER"] += 1
            print(
                f"meson-test-selection: quarantine results: "
                f"{len(active_quarantine)} active, "
                f"{quarantine_counts['OK']} passed, "
                f"{quarantine_counts['FAIL']} failed, "
                f"{quarantine_counts['SKIP']} skipped (non-blocking)"
            )
    if errors:
        for message in errors:
            print(f"meson-test-selection: error: {message}", file=sys.stderr)
        print(
            f"meson-test-selection: PR result check FAILED with "
            f"{len(errors)} problem{'' if len(errors) == 1 else 's'}",
            file=sys.stderr,
        )
        return 1
    area_note = (
        f", areas {' '.join(selected)} ({len(added)} added)"
        if selected
        else ""
    )
    quarantine_note = (
        f"; quarantine {len(active_quarantine)} reported "
        f"({quarantine_counts['FAIL']} failed, "
        f"{quarantine_counts['SKIP']} skipped)"
        if active_quarantine
        else ""
    )
    print(
        f"meson-test-selection: PR results OK: {len(final_core)} core tests"
        f"{area_note}, {len(suite_tests)} fast-audio tests, {required_cases} "
        f"required TAP cases, no skips{quarantine_note}"
    )
    return 0


def command_report_quarantine():
    tests, pr, _ui_case_sets, data = load_inventory()
    errors = []
    qreport = analyze_quarantine(data, tests, pr, errors)
    print_quarantine_report(qreport)
    log_name = "pr-quarantine.json" if SELECTION == "pr" else "testlog.json"
    log_path = BUILD_DIR / "meson-logs" / log_name
    if qreport["active"]:
        if not log_path.is_file():
            print(
                f"meson-test-selection: quarantine result log not found: "
                f"{log_path}"
            )
        else:
            results, result_errors = load_results(log_path)
            errors.extend(result_errors)
            for entry in qreport["active"]:
                name = entry["test"]
                result = results.get(name)
                if result is None:
                    print(f"  {name}: no result in {log_name}")
                    continue
                status = str(result.get("result", ""))
                print(f"  {name}: {status}")
                if status != "OK":
                    detail = (
                        (result.get("stderr") or "").strip()
                        or (result.get("stdout") or "").strip()
                    )
                    for line in detail.splitlines()[-5:]:
                        print(f"    {line}")
    if errors:
        for message in errors:
            print(f"meson-test-selection: error: {message}", file=sys.stderr)
        print(
            f"meson-test-selection: quarantine report FAILED with "
            f"{len(errors)} problem{'' if len(errors) == 1 else 's'}",
            file=sys.stderr,
        )
        return 1
    return 0


def artifact_exists(build_dir, artifacts):
    for relative in artifacts:
        if (build_dir / relative).exists():
            return relative
    return None


def command_check_deferred():
    tests, pr, ui_case_sets, data = load_inventory()
    registered = load_registered(BUILD_DIR)
    errors = []
    validate_registered(tests, registered, errors)
    _core, _suite, _behaviours, selection_errors = compute_pr_selection(
        tests, pr, registered
    )
    errors.extend(selection_errors)
    qreport = analyze_quarantine(data, tests, pr, errors)
    final_core, _selected, _added, _deferred_area, _mapping = apply_area_selection(
        tests,
        pr,
        _core,
        _suite,
        os.environ.get("XMMS_CHANGE_AREAS", ""),
        errors,
    )
    final_core = add_restored_to_core(final_core, _suite, qreport)
    ui_sets = validate_ui_case_sets(
        tests, pr, ui_case_sets, errors, set(qreport["restored"]),
        registered,
    )
    pr_set = set(final_core) | set(_suite)
    deferred = sorted(set(registered) - pr_set)
    deferred_set = set(deferred)
    active_quarantine = {
        entry["test"]: entry for entry in qreport["active"]
    }
    pr_deferred_tests = sorted(active_quarantine)
    results, result_errors = load_results(
        BUILD_DIR / "meson-logs" / "testlog.json"
    )
    errors.extend(result_errors)
    ok_count = 0
    skip_count = 0
    pr_deferred_ok = 0
    for name in deferred:
        if name not in results:
            if not result_errors:
                fail(errors, f"deferred test did not execute: {name}")
            continue
        baseline = tests.get(name, {})
        entry = results[name]
        status = str(entry.get("result", ""))
        is_window = name in active_quarantine
        before = len(errors)
        if is_window:
            if check_ok_entry(
                name, entry, baseline, errors, reject_case_skips=True
            ):
                pr_deferred_ok += 1
        elif status == "OK":
            check_ok_entry(
                name, entry, baseline, errors, reject_case_skips=False
            )
        elif status == "SKIP":
            reason = skip_reason(entry)
            if baseline.get("policy") != "optional":
                fail(errors, f"required deferred test was skipped: {name}: {reason}")
            else:
                matched = next(
                    (
                        item
                        for item in baseline.get("skip_policies", [])
                        if item.get("reason") == reason
                    ),
                    None,
                )
                if matched is None:
                    fail(
                        errors,
                        f"{name}: undocumented skip reason: {reason!r}",
                    )
                else:
                    command = matched.get("missing_command")
                    if command and shutil.which(command):
                        fail(
                            errors,
                            f"{name}: skipped although {command} is available: {reason}",
                        )
                    artifacts = matched.get("absent_artifacts", [])
                    present = artifact_exists(BUILD_DIR, artifacts)
                    if artifacts and present:
                        fail(
                            errors,
                            f"{name}: skipped although prerequisite is built "
                            f"({present}): {reason}",
                        )
                    skip_count += 1
        elif status in ("FAIL", "TIMEOUT", "UNEXPECTEDPASS", "ERROR"):
            fail(errors, f"deferred test failed: {name} ({status})")
        else:
            fail(errors, f"deferred test {name} has unknown result {status!r}")
        if before == len(errors) and status == "OK":
            ok_count += 1
    for name in sorted(set(results) - deferred_set - pr_set):
        fail(errors, f"unexpected result outside full selection: {name}")
    ui_ok = 0
    for rep_name in sorted(ui_sets):
        source = ui_sets[rep_name]["source"]
        full_cases = ui_sets[rep_name].get("full_cases", [])
        if source not in results:
            if source not in deferred_set and not result_errors:
                fail(errors, f"ui full matrix did not execute: {source}")
            continue
        entry = results[source]
        status = str(entry.get("result", ""))
        if status == "OK":
            baseline = dict(tests[source])
            baseline["required_cases"] = full_cases
            before = len(errors)
            check_ok_entry(
                source, entry, baseline, errors, reject_case_skips=True
            )
            if before == len(errors):
                ui_ok += 1
        elif source in pr_set:
            fail(errors, f"ui full matrix failed or skipped: {source} ({status})")
    if errors:
        for message in errors:
            print(f"meson-test-selection: error: {message}", file=sys.stderr)
        print(
            f"meson-test-selection: deferred coverage check FAILED with "
            f"{len(errors)} problem{'' if len(errors) == 1 else 's'}",
            file=sys.stderr,
        )
        return 1
    print_quarantine_report(qreport)
    print(
        f"meson-test-selection: deferred coverage OK: {len(deferred)} deferred "
        f"tests ({ok_count} executed OK, {skip_count} documented optional "
        f"skips); pr-deferred windows {pr_deferred_ok}/"
        f"{len(pr_deferred_tests)} OK; ui full matrices {ui_ok}/"
        f"{len(ui_sets)} OK"
    )
    return 0


if COMMAND == "core":
    sys.exit(command_core())
if COMMAND == "quarantine":
    sys.exit(command_quarantine())
if COMMAND == "check-quarantine":
    sys.exit(command_check_quarantine())
if COMMAND == "plan":
    sys.exit(command_plan(SELECTION))
if COMMAND == "report":
    sys.exit(command_report())
if COMMAND == "check-pr":
    sys.exit(command_check_pr())
if COMMAND == "check-deferred":
    sys.exit(command_check_deferred())
if COMMAND == "report-quarantine":
    sys.exit(command_report_quarantine())
print(f"meson-test-selection: unknown selection tool command {COMMAND!r}",
      file=sys.stderr)
sys.exit(2)
PY
}

run_selection()
{
	log_json=$1
	shift
	if meson test -C "$build_dir" "$@"; then
		return 0
	else
		status=$?
		dump_failed_logs "$log_json"
		return "$status"
	fi
}

if [ "${1:-}" = --plan ]; then
	shift
	[ "$#" -le 1 ] || usage
	selection_tool plan "${1:-${XMMS_CHANGE_AREAS:-}}"
	exit $?
fi

if [ "${1:-}" = --check-quarantine ]; then
	[ "$#" -eq 1 ] || usage
	selection_tool check-quarantine
	exit $?
fi

[ "$#" -ge 2 ] || usage
build_dir=$1
selection=$2
shift 2

case $selection in
	pr|full)
		;;
	*)
		usage
		;;
esac

# Prove freshness for --no-rebuild runs: build the selected tests' on-demand
# artifacts (executables, staged plugins, generated fixtures) before any
# `meson test --no-rebuild`. No-op when the selection needs no build products.
ensure_selection_fresh()
{
	sh "$script_dir/ensure-test-artifacts.sh" "$build_dir" "$@"
}

if [ "$#" -ge 1 ]; then
	case $1 in
		--list|--compare)
			[ "$#" -eq 1 ] || usage
			selection_tool report "$selection" "$build_dir"
			exit 0
			;;
		--check-results)
			[ "$#" -eq 1 ] && [ "$selection" = pr ] || usage
			selection_tool check-pr "$selection" "$build_dir"
			exit 0
			;;
		--check-deferred)
			[ "$#" -eq 1 ] && [ "$selection" = full ] || usage
			selection_tool check-deferred "$selection" "$build_dir"
			exit 0
			;;
		--report-quarantine)
			[ "$#" -eq 1 ] || usage
			selection_tool report-quarantine "$selection" "$build_dir"
			exit 0
			;;
	esac
fi

case $selection in
	pr)
		# Keep the PR gate explicit and stable. Full and nightly run the rest.
		core_tests=$(selection_tool core "$selection" "$build_dir")
		quarantine_tests=$(selection_tool quarantine "$selection" "$build_dir")
		echo "meson-test-selection: pr core"
		ensure_selection_fresh --suite audio-fast
		# shellcheck disable=SC2086
		ensure_selection_fresh $core_tests $quarantine_tests
		# shellcheck disable=SC2086
		run_selection "$build_dir/meson-logs/pr-core.json" \
			"$@" $core_tests \
			--print-errorlogs --logbase pr-core
		echo "meson-test-selection: pr audio-fast (--suite audio-fast)"
		run_selection "$build_dir/meson-logs/pr-audio-fast.json" \
			"$@" --suite audio-fast \
			--print-errorlogs --logbase pr-audio-fast
		if [ -n "$quarantine_tests" ]; then
			echo "meson-test-selection: quarantine (separate, non-blocking)"
			quarantine_status=0
			# shellcheck disable=SC2086
			run_selection "$build_dir/meson-logs/pr-quarantine.json" \
				"$@" $quarantine_tests \
				--print-errorlogs --logbase pr-quarantine ||
				quarantine_status=$?
			selection_tool report-quarantine "$selection" "$build_dir" || :
			if [ "$quarantine_status" -ne 0 ]; then
				echo "meson-test-selection: quarantine failures are reported separately; required PR failures remain blocking"
			fi
		fi
		if [ "${XMMS_PR_REQUIRE_RESULTS:-0}" = 1 ]; then
			selection_tool check-pr "$selection" "$build_dir"
		fi
		;;
	full)
		echo "meson-test-selection: full"
		ensure_selection_fresh --all
		run_selection "$build_dir/meson-logs/testlog.json" \
			"$@" --print-errorlogs
		;;
esac
