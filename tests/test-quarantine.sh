#!/bin/sh
# Contract tests for temporary test quarantine visibility, expiry and metadata.
set -eu

srcdir=$(CDPATH='' cd -- "${1:-.}" && pwd -P)
script=$srcdir/tools/meson-test-selection.sh
inventory=$srcdir/tests/expected-inventory.json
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

for file in \
	tests/expected-inventory.json \
	tools/meson-test-selection.sh \
	.github/workflows/release-gates.yml \
	.github/workflows/nightly.yml \
	docs/TESTING.md; do
	if test -f "$srcdir/$file"; then
		ok "includes $file"
	else
		not_ok "includes $file"
	fi
done

require_text tools/meson-test-selection.sh '--check-quarantine' \
	'exposes quarantine metadata validation'
require_text tools/meson-test-selection.sh '--report-quarantine' \
	'exposes separate quarantine result reporting'
require_text tests/expected-inventory.json '"quarantine"' \
	'records quarantine metadata in the expected inventory'
require_text .github/workflows/release-gates.yml '--report-quarantine' \
	'reports quarantined PR results in release gates'
require_text .github/workflows/nightly.yml '--report-quarantine' \
	'reports quarantined nightly results'

python_bin=$(command -v python3 || true)
if [ -z "$python_bin" ]; then
	ok 'quarantine checks (skipped: python3 not available)'
	exit "$failures"
fi

dir=$(mktemp -d "${TMPDIR:-/tmp}/xmms-quarantine.XXXXXX")
trap 'rm -rf "$dir"' EXIT HUP INT TERM

make_fixture()
{
	dest=$1
	rm -rf "$dest"
	mkdir -p "$dest/tools" "$dest/tests"
	cp "$script" "$dest/tools/meson-test-selection.sh"
	cp "$srcdir/tools/ensure-test-artifacts.sh" \
		"$dest/tools/ensure-test-artifacts.sh"
	cp "$srcdir/tools/test-selection-targets.py" \
		"$dest/tools/test-selection-targets.py"
	cp "$inventory" "$dest/tests/expected-inventory.json"
}

write_intro()
{
	"$python_bin" - "$1/tests/expected-inventory.json" \
		"$1/build/meson-info/intro-tests.json" <<'PY'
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
path = Path(sys.argv[2])
path.parent.mkdir(parents=True, exist_ok=True)
path.write_text(json.dumps(entries), encoding="utf-8")
path.with_name("intro-targets.json").write_text("[]", encoding="utf-8")
PY
}

write_full_log()
{
	"$python_bin" - "$1/tests/expected-inventory.json" \
		"$2/meson-logs/testlog.json" "${3:-ok}" <<'PY'
import json
import sys
from pathlib import Path

inventory = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8"))
path = Path(sys.argv[2])
mode = sys.argv[3]
path.parent.mkdir(parents=True, exist_ok=True)
with path.open("w", encoding="utf-8") as stream:
    for name, entry_data in inventory["tests"].items():
        if mode == "skip-window" and name == "test-first-drag-e2e":
            entry = {
                "name": name,
                "result": "SKIP",
                "stdout": "",
                "stderr": "test-first-drag-e2e: SKIP (coverviewerxp plugin not built)\n",
            }
        else:
            cases = entry_data.get("required_cases", [])
            lines = [f"ok {number} {case}" for number, case in enumerate(cases, 1)]
            entry = {
                "name": name,
                "result": "OK",
                "stdout": ("\n".join(lines) + "\n") if lines else "",
                "stderr": "",
            }
        stream.write(json.dumps(entry) + "\n")
PY
}

write_stub_meson()
{
	stub=$1
	mkdir -p "$stub"
	cat > "$stub/meson" <<'PY'
#!/usr/bin/env python3
import json
import os
import sys
from pathlib import Path

args = sys.argv[1:]
with open(os.environ["STUB_LOG"], "a", encoding="utf-8") as log:
    log.write(" ".join(args) + "\n")


def option(name):
    return args[args.index(name) + 1] if name in args else None


build_dir = Path(option("-C") or "build")
logbase = option("--logbase") or "testlog"
inventory = json.loads(
    Path(os.environ["STUB_INVENTORY"]).read_text(encoding="utf-8")
)
tests = inventory["tests"]
pr = inventory["pr"]
quarantine_entries = {
    entry["test"] for entry in inventory.get("quarantine", {}).get("entries", [])
}
if "--suite" in args:
    suite = option("--suite")
    names = sorted(
        name for name, entry in tests.items()
        if suite in entry.get("suites", [])
    )
elif logbase == "pr-core":
    names = list(pr["core"])
    for name, entry in tests.items():
        if "pr-deferred" in entry.get("suites", []) and name not in quarantine_entries:
            if name not in names:
                names.append(name)
elif logbase == "pr-quarantine":
    names = [
        name for name in os.environ.get("STUB_QUARANTINE_TESTS", "").split() if name
    ]
else:
    names = sorted(tests)

fail_name = ""
if logbase == "pr-quarantine":
    fail_name = os.environ.get("STUB_QUARANTINE_FAIL", "")
elif logbase == "pr-core":
    fail_name = os.environ.get("STUB_CORE_FAIL", "")

entries = []
overall = 0
for name in names:
    if name == fail_name:
        overall = 1
        entries.append({
            "name": name,
            "result": "FAIL",
            "stdout": "not ok 1 /stub/failure\n",
            "stderr": f"stub failure diagnostic: {name}\n",
        })
        continue
    cases = tests.get(name, {}).get("required_cases", [])
    entries.append({
        "name": name,
        "result": "OK",
        "stdout": "".join(
            f"ok {number} {case}\n"
            for number, case in enumerate(cases, 1)
        ),
        "stderr": "",
    })
log_path = build_dir / "meson-logs" / f"{logbase}.json"
log_path.parent.mkdir(parents=True, exist_ok=True)
log_path.write_text(
    "".join(json.dumps(entry) + "\n" for entry in entries),
    encoding="utf-8",
)
sys.exit(overall)
PY
	chmod +x "$stub/meson"
}

# Existing 9fbp.17 deferrals remain active, visible and complete until expiry.
rc=0
out=$(XMMS_QUARANTINE_NOW=2026-12-31 sh "$script" --check-quarantine 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'quarantine (2 active, 0 restored' &&
	printf '%s\n' "$out" | grep -q 'owner=Tuomo Tuunanen; issue=xmms-classic-9fbp.9; expires=2027-01-13' &&
	printf '%s\n' "$out" | grep -q 'owner=Tuomo Tuunanen; issue=xmms-classic-9fbp.10; expires=2027-01-13' &&
	printf '%s\n' "$out" | grep -q 'failure evidence:' &&
	printf '%s\n' "$out" | grep -q 'assessment:' &&
	printf '%s\n' "$out" | grep -q 'protection:' &&
	printf '%s\n' "$out" | grep -q 'local: just test test-scale-seams'; then
	ok 'existing 9fbp.17 deferrals are visibly reported with owner, defect, expiry, evidence, assessment and protection'
else
	not_ok "existing 9fbp.17 deferrals are visibly reported (rc $rc)"
	printf '%s\n' "$out" >&2
fi

rc=0
out=$(XMMS_QUARANTINE_NOW=2027-01-13 sh "$script" --check-quarantine 2>&1) || rc=$?
if [ "$rc" -eq 0 ]; then
	ok 'existing deferrals remain active through 2027-01-13 UTC'
else
	not_ok "existing deferrals remain active through 2027-01-13 UTC (rc $rc)"
	printf '%s\n' "$out" >&2
fi

rc=0
out=$(XMMS_QUARANTINE_NOW=2027-01-14 sh "$script" --check-quarantine 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'expired quarantine entry for test-scale-seams' &&
	printf '%s\n' "$out" | grep -q 'restored to required PR: test-scale-seams' &&
	printf '%s\n' "$out" | grep -q 'quarantine check FAILED'; then
	ok 'expiry rejects expired exemptions and restores the tests to blocking PR coverage'
else
	not_ok "expiry rejects expired exemptions and restores blocking coverage (rc $rc)"
	printf '%s\n' "$out" >&2
fi

current=$dir/current
make_fixture "$current"
write_intro "$current"
rc=0
out=$(XMMS_QUARANTINE_NOW=2026-12-31 sh \
	"$current/tools/meson-test-selection.sh" "$current/build" pr --list 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'quarantine (2 active, 0 restored' &&
	printf '%s\n' "$out" | grep -q 'pr core (36 tests)' &&
	printf '%s\n' "$out" | grep -q 'owner=Tuomo Tuunanen; issue=xmms-classic-9fbp.9; expires=2027-01-13' &&
	printf '%s\n' "$out" | grep -q 'protection:'; then
	ok 'selection report prints active quarantine metadata and keeps deferred tests out of the required core'
else
	not_ok "selection report prints active quarantine metadata (rc $rc)"
	printf '%s\n' "$out" >&2
fi

# Active quarantine still runs separately, reports failures and stays non-blocking.
active=$dir/active
make_fixture "$active"
write_intro "$active"
write_stub_meson "$dir/stubbin"
: > "$dir/stub.log"
rc=0
out=$(PATH="$dir/stubbin:$PATH" STUB_LOG="$dir/stub.log" \
	STUB_INVENTORY="$active/tests/expected-inventory.json" \
	STUB_QUARANTINE_TESTS='test-first-drag-e2e test-scale-seams' \
	STUB_QUARANTINE_FAIL=test-scale-seams STUB_CORE_FAIL='' \
	XMMS_QUARANTINE_NOW=2026-12-31 XMMS_PR_REQUIRE_RESULTS=1 \
	sh "$active/tools/meson-test-selection.sh" "$active/build" pr \
	--no-rebuild 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	grep -q -- '--logbase pr-quarantine' "$dir/stub.log" &&
	grep -q 'test-first-drag-e2e' "$dir/stub.log" &&
	grep -q 'test-scale-seams' "$dir/stub.log" &&
	printf '%s\n' "$out" | grep -q 'quarantine (separate, non-blocking)' &&
	printf '%s\n' "$out" | grep -q 'stub failure diagnostic: test-scale-seams' &&
	printf '%s\n' "$out" | grep -q 'test-scale-seams: FAIL' &&
	printf '%s\n' "$out" | grep -q 'quarantine results: 2 active, 1 passed, 1 failed' &&
	printf '%s\n' "$out" | grep -q 'PR results OK: 36 core tests' &&
	test -f "$active/build/meson-logs/pr-quarantine.json"; then
	ok 'active quarantine runs separately, reports failures and does not block the required PR result'
else
	not_ok "active quarantine runs separately and reports failures (rc $rc)"
	printf '%s\n' "$out" >&2
fi

: > "$dir/stub.log"
rc=0
out=$(PATH="$dir/stubbin:$PATH" STUB_LOG="$dir/stub.log" \
	STUB_INVENTORY="$active/tests/expected-inventory.json" \
	STUB_QUARANTINE_TESTS='test-first-drag-e2e test-scale-seams' \
	STUB_QUARANTINE_FAIL='' STUB_CORE_FAIL=test-charset-repair \
	XMMS_QUARANTINE_NOW=2026-12-31 XMMS_PR_REQUIRE_RESULTS=1 \
	sh "$active/tools/meson-test-selection.sh" "$active/build" pr \
	--no-rebuild 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'meson-test-selection: pr core' &&
	printf '%s\n' "$out" | grep -q 'stub failure diagnostic: test-charset-repair' &&
	! printf '%s\n' "$out" | grep -q 'pr audio-fast' ; then
	ok 'a required PR failure still blocks while an active quarantine exemption exists'
else
	not_ok "a required PR failure still blocks (rc $rc)"
	printf '%s\n' "$out" >&2
fi

# Unsupported, unowned and incomplete exemptions are rejected.
for mutation in unowned missing-assessment missing-protection missing-issue; do
	fixture=$dir/$mutation
	make_fixture "$fixture"
	"$python_bin" - "$fixture/tests/expected-inventory.json" "$mutation" <<'PY'
import json
import sys
from pathlib import Path

path = Path(sys.argv[1])
mutation = sys.argv[2]
data = json.loads(path.read_text(encoding="utf-8"))
entry = next(
    item for item in data["quarantine"]["entries"]
    if item["test"] == "test-scale-seams"
)
if mutation == "unowned":
    entry["owner"] = ""
elif mutation == "missing-assessment":
    entry.pop("assessment")
elif mutation == "missing-protection":
    entry["protection"] = ""
elif mutation == "missing-issue":
    entry["issue"] = ""
path.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")
PY
	rc=0
	out=$(XMMS_QUARANTINE_NOW=2026-12-31 sh \
		"$fixture/tools/meson-test-selection.sh" --check-quarantine 2>&1) || rc=$?
	case $mutation in
		unowned) expected='requires an owner' ;;
		missing-assessment) expected='is missing assessment' ;;
		missing-protection) expected='requires equivalent protection for critical behaviours' ;;
		missing-issue) expected='requires a defect issue' ;;
	esac
	if [ "$rc" -ne 0 ] && printf '%s\n' "$out" | grep -q "$expected"; then
		ok "quarantine rejects $mutation exemption"
	else
		not_ok "quarantine rejects $mutation exemption (rc $rc)"
		printf '%s\n' "$out" >&2
	fi
done

# A passing retry or empty failure list is not intermittency evidence.
for mutation in retry-passed empty-failures; do
	fixture=$dir/$mutation
	make_fixture "$fixture"
	"$python_bin" - "$fixture/tests/expected-inventory.json" "$mutation" <<'PY'
import json
import sys
from pathlib import Path

path = Path(sys.argv[1])
mutation = sys.argv[2]
data = json.loads(path.read_text(encoding="utf-8"))
entry = next(
    item for item in data["quarantine"]["entries"]
    if item["test"] == "test-scale-seams"
)
if mutation == "retry-passed":
    entry["evidence"] = {"retry_passed": "test passed on retry"}
else:
    entry["evidence"] = {"observed_failures": []}
path.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")
PY
	rc=0
	out=$(XMMS_QUARANTINE_NOW=2026-12-31 sh \
		"$fixture/tools/meson-test-selection.sh" --check-quarantine 2>&1) || rc=$?
	if [ "$rc" -ne 0 ] &&
		printf '%s\n' "$out" | grep -q 'observed failure evidence' &&
		printf '%s\n' "$out" | grep -q 'a passing retry cannot quarantine a case'; then
		ok "quarantine rejects $mutation evidence and cannot quarantine from a passing retry"
	else
		not_ok "quarantine rejects $mutation evidence (rc $rc)"
		printf '%s\n' "$out" >&2
	fi
done

expired=$dir/expired
make_fixture "$expired"
"$python_bin" - "$expired/tests/expected-inventory.json" <<'PY'
import json
import sys
from pathlib import Path

path = Path(sys.argv[1])
data = json.loads(path.read_text(encoding="utf-8"))
for entry in data["quarantine"]["entries"]:
    if entry["test"] == "test-scale-seams":
        entry["expires"] = "2020-01-01"
path.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")
PY
rc=0
out=$(XMMS_QUARANTINE_NOW=2026-12-31 sh \
	"$expired/tools/meson-test-selection.sh" --plan 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'expired quarantine entry for test-scale-seams'; then
	ok 'expired quarantine entry blocks PR selection instead of exempting the test'
else
	not_ok "expired quarantine entry blocks PR selection (rc $rc)"
	printf '%s\n' "$out" >&2
fi

# Removing the exemption after a verified fix restores required PR blocking.
fixed=$dir/fixed
make_fixture "$fixed"
"$python_bin" - "$fixed/tests/expected-inventory.json" <<'PY'
import json
import sys
from pathlib import Path

path = Path(sys.argv[1])
data = json.loads(path.read_text(encoding="utf-8"))
data["quarantine"]["entries"] = [
    entry for entry in data["quarantine"]["entries"]
    if entry["test"] != "test-scale-seams"
]
path.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")
PY
write_intro "$fixed"
rc=0
out=$(XMMS_QUARANTINE_NOW=2026-12-31 sh \
	"$fixed/tools/meson-test-selection.sh" --check-quarantine 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'quarantine OK: 1 active, 1 restored to required PR' &&
	printf '%s\n' "$out" | grep -q 'restored to required PR: test-scale-seams'; then
	ok 'removing a quarantine entry after a verified fix restores the test to required PR'
else
	not_ok "removing a quarantine entry restores required PR (rc $rc)"
	printf '%s\n' "$out" >&2
fi
rc=0
out=$(XMMS_QUARANTINE_NOW=2026-12-31 sh \
	"$fixed/tools/meson-test-selection.sh" --plan 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'pr core (37 tests)' &&
	printf '%s\n' "$out" | grep -q 'test-scale-seams'; then
	ok 'restored test returns to the blocking PR core list'
else
	not_ok "restored test returns to the blocking PR core list (rc $rc)"
	printf '%s\n' "$out" >&2
fi
: > "$dir/stub.log"
rc=0
out=$(PATH="$dir/stubbin:$PATH" STUB_LOG="$dir/stub.log" \
	STUB_INVENTORY="$fixed/tests/expected-inventory.json" \
	STUB_QUARANTINE_TESTS='test-first-drag-e2e' \
	STUB_QUARANTINE_FAIL='' STUB_CORE_FAIL=test-scale-seams \
	XMMS_QUARANTINE_NOW=2026-12-31 XMMS_PR_REQUIRE_RESULTS=1 \
	sh "$fixed/tools/meson-test-selection.sh" "$fixed/build" pr \
	--no-rebuild 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'meson-test-selection: pr core' &&
	printf '%s\n' "$out" | grep -q 'stub failure diagnostic: test-scale-seams' &&
	! printf '%s\n' "$out" | grep -q 'pr audio-fast' ; then
	ok 'a restored test fails the PR gate after removal of its quarantine entry'
else
	not_ok "a restored test fails the PR gate (rc $rc)"
	printf '%s\n' "$out" >&2
fi

fixed_ui=$dir/fixed-ui
make_fixture "$fixed_ui"
"$python_bin" - "$fixed_ui/tests/expected-inventory.json" <<'PY'
import json
import sys
from pathlib import Path

path = Path(sys.argv[1])
data = json.loads(path.read_text(encoding="utf-8"))
data["quarantine"]["entries"] = [
    entry for entry in data["quarantine"]["entries"]
    if entry["test"] != "test-scale-seams"
]
path.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")
PY
write_intro "$fixed_ui"
rc=0
out=$(XMMS_QUARANTINE_NOW=2026-12-31 sh \
	"$fixed_ui/tools/meson-test-selection.sh" "$fixed_ui/build" pr --list 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'pr core (37 tests)' &&
	printf '%s\n' "$out" | grep -q 'restored to required PR: test-scale-seams' &&
	! printf '%s\n' "$out" | grep -q 'ui full matrix source is selected for PR'; then
	ok 'removing a full-matrix UI quarantine entry restores it without a representative conflict'
else
	not_ok "removing a full-matrix UI quarantine entry restores it (rc $rc)"
	printf '%s\n' "$out" >&2
fi

# Quarantine remains distinct from optional-feature skips in nightly/full coverage.
deferred_count=$("$python_bin" - "$current/tests/expected-inventory.json" <<'PY'
import json
import sys
from pathlib import Path

inventory = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8"))
tests = inventory["tests"]
pr = inventory["pr"]
selected = set(pr["core"])
for suite in pr["suites"]:
    selected.update(
        name for name, entry in tests.items()
        if suite in entry.get("suites", [])
    )
print(len(tests) - len(selected))
PY
)
write_full_log "$current" "$current/build" ok
rc=0
out=$(XMMS_QUARANTINE_NOW=2026-12-31 sh \
	"$current/tools/meson-test-selection.sh" "$current/build" full \
	--check-deferred 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q "deferred coverage OK: $deferred_count deferred tests" &&
	printf '%s\n' "$out" | grep -q 'pr-deferred windows 2/2 OK' &&
	printf '%s\n' "$out" | grep -q 'quarantine (2 active' &&
	printf '%s\n' "$out" | grep -q 'protection:'; then
	ok 'full deferred coverage keeps active quarantine entries visible and requires them to execute'
else
	not_ok "full deferred coverage keeps quarantine visible (rc $rc)"
	printf '%s\n' "$out" >&2
fi
write_full_log "$current" "$current/build" skip-window
rc=0
out=$(XMMS_QUARANTINE_NOW=2026-12-31 sh \
	"$current/tools/meson-test-selection.sh" "$current/build" full \
	--check-deferred 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'unexpected skip for test-first-drag-e2e'; then
	ok 'a quarantined test skip is rejected instead of treated as an optional-feature skip'
else
	not_ok "a quarantined test skip is rejected (rc $rc)"
	printf '%s\n' "$out" >&2
fi

if [ "$failures" -ne 0 ]; then
	echo "$failures quarantine checks failed" >&2
	exit 1
fi
echo 'test-quarantine: all checks passed'
