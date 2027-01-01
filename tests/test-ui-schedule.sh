#!/bin/sh
# Contract tests for representative UI case selection and deferred full matrices.
set -eu

srcdir=$(CDPATH='' cd -- "${1:-.}" && pwd -P)
tools=$srcdir/tools
failures=0

ok()
{
	echo "ok - $1"
}

not_ok()
{
	echo "not ok - $1" >&2
	failures=$((failures + 1))
}

require_text()
{
	file=$1
	text=$2
	description=$3
	if test -f "$srcdir/$file" &&
		grep -F -- "$text" "$srcdir/$file" >/dev/null; then
		ok "$description"
	else
		not_ok "$description"
	fi
}

require_text tests/meson.build 'test_ui_representative_env' \
	'registers a shared representative UI environment'
require_text tests/meson.build 'XMMS_UI_CASE_SET=representative' \
	'sets XMMS_UI_CASE_SET=representative for representative UI tests'
require_text tests/meson.build "'test-ui-schedule'" \
	'registers the UI schedule contract test with Meson'
require_text tests/expected-inventory.json '"test-ui-schedule"' \
	'records the UI schedule contract test in the expected inventory'
require_text tests/ui-case-set.h 'ui_case_set_representative' \
	'provides a shared representative case-set helper'
for file in \
	tests/test-cvr-default-layout-e2e.c; do
	require_text "$file" 'ui-case-set.h' \
		"$file honors the UI case-set selector"
done
require_text tests/pytest/test_window_startup_e2e.py 'ui_case_set_representative' \
	'tests/pytest/test_window_startup_e2e.py honors the UI case-set selector'
require_text tests/pytest/test_first_drag_e2e.py 'ui_case_scale_limit' \
	'tests/pytest/test_first_drag_e2e.py honors the UI case-set selector'
require_text tests/pytest/test_placement_cancel_e2e.py 'ui_case_set_representative' \
	'tests/pytest/test_placement_cancel_e2e.py honors the UI case-set selector'
require_text tests/pytest/test_jtf_search_ui_representative.py 'JTF_REPRESENTATIVE_ENTRIES' \
	'tests/pytest/test_jtf_search_ui_representative.py honors the UI case-set selector'
require_text tests/pytest/test_coverviewerxp_snap_representative.py 'LIMIT = 1' \
	'tests/pytest/test_coverviewerxp_snap_representative.py honors the UI case-set selector'
require_text tests/pytest/test_coverviewerxp_resize_representative.py 'resize.run_live_stepped(tmp_path, True)' \
	'tests/pytest/test_coverviewerxp_resize_representative.py honors the UI case-set selector'

if [ ! -f "$tools/meson-test-selection.sh" ] ||
	[ ! -f "$srcdir/tests/expected-inventory.json" ]; then
	ok 'UI case mapping is valid (skipped: selection tools not available)'
	ok 'representative UI tests remain in PR while full matrices stay deferred (skipped: selection tools not available)'
	ok 'selection report prints UI representative and full case mapping (skipped: selection tools not available)'
	ok 'strict PR result check requires representative UI cases (skipped: selection tools not available)'
	ok 'deferred coverage check requires full UI matrix cases (skipped: selection tools not available)'
	exit "$failures"
fi

python_bin=$(command -v python3 || true)
if [ -z "$python_bin" ]; then
	ok 'UI case mapping is valid (skipped: python3 not available)'
	ok 'representative UI tests remain in PR while full matrices stay deferred (skipped: python3 not available)'
	ok 'selection report prints UI representative and full case mapping (skipped: python3 not available)'
	ok 'strict PR result check requires representative UI cases (skipped: python3 not available)'
	ok 'deferred coverage check requires full UI matrix cases (skipped: python3 not available)'
	exit "$failures"
fi

if "$python_bin" - "$srcdir/tests/expected-inventory.json" <<'PY'
import json
import sys
from pathlib import Path

data = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8"))
tests = data["tests"]
pr = data["pr"]
ui = data.get("ui_case_sets", {})
errors = []
if ui.get("representative_env") != "XMMS_UI_CASE_SET=representative":
    errors.append("missing representative environment")
sets = ui.get("sets")
if not isinstance(sets, dict) or not sets:
    errors.append("missing UI case sets")
    sets = {}
selected = set(pr["core"])
for suite in pr["suites"]:
    selected.update(
        name for name, entry in tests.items()
        if suite in entry.get("suites", [])
    )
required_behaviours = {
    "first-run", "enlargement", "baseline-restoration",
    "restart", "group-movement", "recovery",
}
behaviours = pr.get("behaviours", {})
missing = sorted(required_behaviours - set(behaviours))
if missing:
    errors.append("missing behaviours: " + ", ".join(missing))
for behaviour in required_behaviours & set(behaviours):
    mapped = behaviours[behaviour].get("tests", [])
    if not mapped or any(name not in selected for name in mapped):
        errors.append(f"behaviour {behaviour} does not map PR tests")
for rep_name, spec in sets.items():
    source = spec.get("source")
    if rep_name not in tests:
        errors.append(f"missing representative test {rep_name}")
        continue
    if source not in tests:
        errors.append(f"missing source test {source}")
        continue
    if rep_name not in selected:
        errors.append(f"representative test not selected: {rep_name}")
    if source in selected:
        errors.append(f"full matrix source still selected: {source}")
    if sorted(spec.get("representative_cases", [])) != sorted(
        tests[rep_name].get("required_cases", [])
    ):
        errors.append(f"representative cases do not match required_cases: {rep_name}")
    source_required = set(tests[source].get("required_cases", []))
    missing_cases = sorted(set(spec.get("full_cases", [])) - source_required)
    if missing_cases:
        errors.append(f"full cases missing from {source}: {' '.join(missing_cases)}")
    if "pr-deferred" in tests[source].get("suites", []) and \
        "pr-deferred" in tests[rep_name].get("suites", []):
        errors.append(f"representative alias marked pr-deferred: {rep_name}")
for deferred in {
    "test-first-drag-e2e", "test-scale-seams",
}:
    if deferred not in tests or "pr-deferred" not in tests[deferred].get("suites", []):
        errors.append(f"missing 9fbp.17 deferral marker: {deferred}")
if errors:
    for error in errors:
        print(error, file=sys.stderr)
    sys.exit(1)
PY
then
	ok 'UI case mapping is valid'
	ok 'representative UI tests remain in PR while full matrices stay deferred'
else
	not_ok 'UI case mapping is valid'
	not_ok 'representative UI tests remain in PR while full matrices stay deferred'
fi

dir=$(mktemp -d "${TMPDIR:-/tmp}/xmms-ui-schedule.XXXXXX")
trap 'rm -rf "$dir"' EXIT HUP INT TERM
sel_build=$dir/selection-build
mkdir -p "$sel_build/meson-info" "$sel_build/meson-logs" \
	"$sel_build/plugins/General"
"$python_bin" - "$srcdir/tests/expected-inventory.json" \
	"$sel_build/meson-info/intro-tests.json" <<'PY'
import json
import sys
from pathlib import Path

inventory = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8"))
entries = [
    {
        "name": name,
        "suite": ["xmms-classic:" + suite for suite in entry["suites"]],
    }
    for name, entry in inventory["tests"].items()
]
Path(sys.argv[2]).write_text(json.dumps(entries), encoding="utf-8")
PY

write_logs()
{
	target=$1
	kind=$2
	drop_rep_case=${3:-}
	omit_full_case=${4:-}
	mkdir -p "$target/meson-logs"
	"$python_bin" - "$srcdir/tests/expected-inventory.json" \
		"$target/meson-logs" "$kind" "$drop_rep_case" "$omit_full_case" <<'PY'
import json
import sys
from pathlib import Path

inventory = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8"))
logs = Path(sys.argv[2])
kind = sys.argv[3]
drop_rep_case = sys.argv[4]
omit_full_case = sys.argv[5]
tests = inventory["tests"]
pr = inventory["pr"]
core = pr["core"]
suite_tests = sorted(
    name for name, entry in tests.items()
    if any(suite in entry["suites"] for suite in pr["suites"])
)

def record(name, dropped=""):
    cases = tests[name].get("required_cases", [])
    lines = []
    for number, case in enumerate(cases, 1):
        if case == dropped:
            continue
        lines.append(f"ok {number} {case}")
    return {
        "name": name,
        "result": "OK",
        "stdout": ("\n".join(lines) + "\n") if lines else "",
        "stderr": "",
    }

quarantine_tests = sorted(
    item["test"] for item in inventory.get("quarantine", {}).get("entries", [])
)
if kind == "pr":
    for filename, names in (
        ("pr-core.json", core),
        ("pr-audio-fast.json", suite_tests),
        ("pr-quarantine.json", quarantine_tests),
    ):
        with (logs / filename).open("w", encoding="utf-8") as stream:
            for name in names:
                dropped = drop_rep_case if kind == "pr" and filename == "pr-core.json" else ""
                stream.write(json.dumps(record(name, dropped)) + "\n")
else:
    with (logs / "testlog.json").open("w", encoding="utf-8") as stream:
        for name in tests:
            dropped = omit_full_case if name == "test-window-startup-e2e" else ""
            stream.write(json.dumps(record(name, dropped)) + "\n")
PY
}

rc=0
out=$(PATH="$PATH" sh "$tools/meson-test-selection.sh" \
	"$sel_build" pr --list 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'ui representative case mapping' &&
	printf '%s\n' "$out" | grep -q 'test-window-startup-e2e-representative -> test-window-startup-e2e' &&
	printf '%s\n' "$out" | grep -q 'representative: /window/startup/e2e/existing/session/preserves/coordinates' &&
	printf '%s\n' "$out" | grep -q 'full: /window/startup/e2e/existing/session/preserves/coordinates' &&
	printf '%s\n' "$out" | grep -q 'ui case sets'; then
	ok 'selection report prints UI representative and full case mapping'
else
	not_ok 'selection report prints UI representative and full case mapping'
	printf '%s\n' "$out" >&2
fi

write_logs "$sel_build" pr
rc=0
out=$(PATH="$PATH" sh "$tools/meson-test-selection.sh" \
	"$sel_build" pr --check-results 2>&1) || rc=$?
if [ "$rc" -eq 0 ] && printf '%s\n' "$out" | grep -q 'PR results OK'; then
	ok 'strict PR result check accepts representative UI results'
else
	not_ok 'strict PR result check accepts representative UI results'
	printf '%s\n' "$out" >&2
fi

write_logs "$sel_build" pr \
	'/jtf/search/ui/representative/search/latest/sort/activate'
rc=0
out=$(PATH="$PATH" sh "$tools/meson-test-selection.sh" \
	"$sel_build" pr --check-results 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'omitted required TAP case /jtf/search/ui/representative/search/latest/sort/activate'; then
	ok 'strict PR result check requires representative UI cases'
else
	not_ok 'strict PR result check requires representative UI cases'
	printf '%s\n' "$out" >&2
fi

write_logs "$sel_build" full
rc=0
out=$(PATH="$PATH" sh "$tools/meson-test-selection.sh" \
	"$sel_build" full --check-deferred 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'deferred coverage OK' &&
	printf '%s\n' "$out" | grep -q 'ui full matrices 7/7 OK' &&
	printf '%s\n' "$out" | grep -q 'pr-deferred windows 2/2 OK'; then
	ok 'deferred coverage check accepts full UI matrix execution'
else
	not_ok 'deferred coverage check accepts full UI matrix execution'
	printf '%s\n' "$out" >&2
fi

write_logs "$sel_build" full '' \
	'/window/startup/e2e/malformed/dimensions/recover/safely'
rc=0
out=$(PATH="$PATH" sh "$tools/meson-test-selection.sh" \
	"$sel_build" full --check-deferred 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'omitted required TAP case /window/startup/e2e/malformed/dimensions/recover/safely'; then
	ok 'deferred coverage check requires full UI matrix cases'
else
	not_ok 'deferred coverage check requires full UI matrix cases'
	printf '%s\n' "$out" >&2
fi

if test "$failures" -ne 0; then
	echo "$failures UI schedule checks failed" >&2
	exit 1
fi
