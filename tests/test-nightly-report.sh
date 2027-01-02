#!/bin/sh
# Contract tests for tools/nightly-report.py: selected versus executed cases,
# last good revision, moved UI and quarantine cases, required checks, visible
# failures with evidence/owner/tracking and verification-metrics integration.
set -eu

srcdir=$(CDPATH='' cd -- "${1:-.}" && pwd -P)
report=$srcdir/tools/nightly-report.py
inventory=$srcdir/tests/expected-inventory.json
metrics=$srcdir/tools/verification-metrics.py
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

require_out()
{
	if printf '%s\n' "$1" | grep -Fq -- "$2"; then
		ok "$3"
		return 0
	fi
	not_ok "$3 (missing: $2)"
	printf '%s\n' "$1" >&2
	return 1
}

if ! command -v python3 >/dev/null 2>&1; then
	ok "reports selected versus executed cases and last good revision (skipped: python3 not available)"
	ok "reports moved cases actually executed (skipped: python3 not available)"
	ok "reports a simulated missing check visibly (skipped: python3 not available)"
	ok "reports a failed check and test with evidence, owner and tracking (skipped: python3 not available)"
	ok "reports a missing moved case and missing selected test (skipped: python3 not available)"
	ok "feeds nightly failures to verification-metrics (skipped: python3 not available)"
	exit "$failures"
fi

if test ! -f "$report"; then
	not_ok "includes tools/nightly-report.py"
	exit 1
fi
ok "includes tools/nightly-report.py"

dir=$(mktemp -d "${TMPDIR:-/tmp}/xmms-nightly-report.XXXXXX")
trap 'rm -rf "$dir"' EXIT HUP INT TERM
expected_tests=$(python3 - "$inventory" <<'PY'
import json
import sys
from pathlib import Path

inventory = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8"))
print(len(inventory["tests"]))
PY
)

write_fixture()
{
	target=$1
	drop=$2
	if [ -n "$drop" ]; then
		extra=$drop
	else
		extra=
	fi
	python3 - "$inventory" "$target" "$extra" <<'PY'
import json
import sys
from pathlib import Path

inventory = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8"))
root = Path(sys.argv[2])
effect = sys.argv[3]
tests = inventory["tests"]
if root.exists():
    import shutil
    shutil.rmtree(root)
root.mkdir(parents=True)
artifacts = root / "artifacts"

def tap_cases(name, cases, skip_last=False, fail_case=None):
    lines = []
    dropped = False
    for number, case in enumerate(cases, 1):
        if (effect == "drop-moved-case" and name == "test-first-drag-e2e"
                and case == "/first/drag/e2e/stationary/press/scales"
                and not dropped):
            dropped = True
            continue
        if fail_case == case:
            lines.append(f"not ok {number} {case}")
        else:
            lines.append(f"ok {number} {case}")
    if skip_last and cases:
        lines[-1] = lines[-1] + " # SKIP simulated optional skip"
    return "\n".join(lines) + ("\n" if lines else "")

def entries(names):
    out = []
    for name in names:
        data = tests[name]
        cases = data.get("required_cases", [])
        out.append({
            "name": name,
            "result": "OK",
            "stdout": tap_cases(name, cases),
            "stderr": "",
            "duration": 1.0,
        })
    return out

all_tests = sorted(tests)
full_log = entries(all_tests)
if effect == "missing-test":
    full_log = [entry for entry in full_log if entry["name"] != "test-ctrlproto"]
if effect == "fail-test":
    for entry in full_log:
        if entry["name"] == "test-ffaudio":
            entry["result"] = "FAIL"
            entry["stdout"] = "not ok 1 /ffaudio/mono\n"
            entry["stderr"] = "ERROR: simulated ffaudio regression\n"
            break
if effect == "missing-case":
    for entry in full_log:
        if entry["name"] == "test-window-geometry":
            lines = entry["stdout"].splitlines()
            entry["stdout"] = "\n".join(lines[:-1]) + "\n"
            break

# Pytest case accountability effects (xmms-classic-tzkp.3.2): every
# malformed, skipped, failed or missing pytest-shaped result must fail
# the nightly report through the real consumer.
if effect.startswith("pytest-"):
    for entry in full_log:
        if entry["name"] != "test-pytest-cli-cases":
            continue
        cases = entry["stdout"].splitlines()
        if effect == "pytest-skip-required-case":
            entry["stdout"] = "\n".join(
                line + " # SKIP audio hardware busy"
                if line.endswith(" /cli/help/long") else line
                for line in cases
            ) + "\n"
        elif effect == "pytest-duplicate-case":
            dup = next(
                line for line in cases if line.endswith(" /cli/help/long"))
            entry["stdout"] = "\n".join([dup, dup] + cases[1:]) + "\n"
        elif effect == "pytest-failed-case":
            entry["stdout"] = "\n".join(
                line.replace("ok ", "not ok ", 1)
                if line.endswith(" /cli/help/short") else line
                for line in cases
            ) + "\n"
        elif effect == "pytest-provision-failure":
            entry["result"] = "FAIL"
            entry["stdout"] = ""
            entry["stderr"] = (
                "run-cases.sh: no pytest environment at /home/xmms/.venv; "
                "run tools/provision-pytest-env.sh first\n"
            )
        elif effect == "pytest-timeout":
            entry["result"] = "TIMEOUT"
        elif effect == "pytest-collection-error":
            entry["result"] = "FAIL"
            entry["stdout"] = ""
            entry["stderr"] = (
                "ERROR tests/pytest/test_cli.py: collection failed: "
                "ImportError while importing conftest\n"
            )

def write(path, entries_list):
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", encoding="utf-8") as stream:
        for item in entries_list:
            stream.write(json.dumps(item) + "\n")

write(artifacts / "nightly-verification-logs" / "results" / "testlog.json", full_log)
write(artifacts / "nightly-clang-verification-logs" / "results" / "testlog.json", full_log)
write(
    artifacts / "nightly-archive-verification-logs" / "20260101T000000Z-1"
    / "meson-logs" / "testlog.json",
    full_log,
)
audio_fast = sorted(
    name for name, data in tests.items() if "audio-fast" in data.get("suites", [])
)
for series, name in (("6.1", "ffmpeg-6-1"), ("8", "ffmpeg-8")):
    write(
        artifacts / f"nightly-{name}-logs" / "ffmpeg-enabled.json",
        entries(audio_fast),
    )
minimal_check = next(
    check for check in inventory["nightly"]["checks"]
    if check["id"] == "minimal"
)
write(
    artifacts / "nightly-minimal-logs" / "ffmpeg-minimal.json",
    entries(minimal_check.get("selection_tests", ["test-abi-compat"])),
)

targeted_ids = None
if effect in ("targeted-stress", "targeted-stress-failed"):
    targeted_ids = {"stress"}
elif effect == "targeted-compat":
    targeted_ids = {"ffmpeg-6-1", "ffmpeg-8", "minimal"}
elif effect == "targeted-meson-stress":
    targeted_ids = {"meson", "stress"}
for check in inventory["nightly"]["checks"]:
    cid = check["id"]
    if targeted_ids is not None and cid not in targeted_ids:
        continue
    status = "success"
    if effect == "missing-check" and cid == "stress":
        continue
    if effect == "failed-check" and cid == "ffmpeg-6-1":
        status = "failure"
    if effect == "targeted-stress-failed" and cid == "stress":
        status = "failure"
    status_dir = artifacts / f"nightly-status-{cid}"
    status_dir.mkdir(parents=True, exist_ok=True)
    (status_dir / "check.json").write_text(
        json.dumps({
            "id": cid,
            "status": status,
            "job": check["job"],
            "artifact": check.get("artifact"),
            "evidence": check.get("results_path", ""),
        }),
        encoding="utf-8",
    )
PY
}

write_fixture "$dir/good" ""
rc=0
out=$(python3 "$report" --inventory "$inventory" \
	--artifacts "$dir/good/artifacts" \
	--revision 1111111111111111111111111111111111111111 \
	--last-good-revision 2222222222222222222222222222222222222222 \
	--last-good-source "previous successful nightly run" \
	--json-output "$dir/good/report.json" 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	require_out "$out" 'status: PASS' 'reports a green nightly run' &&
	require_out "$out" 'revision: 1111111111111111111111111111111111111111' 'shows tested revision' &&
	require_out "$out" 'last good revision: 2222222222222222222222222222222222222222' 'shows last good revision' &&
	require_out "$out" "selected tests: $expected_tests" 'shows selected test count' &&
	require_out "$out" "executed tests: $expected_tests" 'shows executed test count' &&
	require_out "$out" 'selected cases:' 'shows selected case count' &&
	require_out "$out" 'executed cases:' 'shows executed case count' &&
	require_out "$out" 'moved cases verified:' 'shows moved case verification' &&
	require_out "$out" 'checks passed: 7/7' 'shows required checks'; then
	ok "reports selected versus executed cases and last good revision"
	ok "reports moved cases actually executed"
else
	not_ok "reports selected versus executed cases and last good revision (rc $rc)"
	not_ok "reports moved cases actually executed (rc $rc)"
	printf '%s\n' "$out" >&2
fi

write_fixture "$dir/missing-check" "missing-check"
rc=0
out=$(python3 "$report" --inventory "$inventory" \
	--artifacts "$dir/missing-check/artifacts" \
	--revision 1111111111111111111111111111111111111111 \
	--last-good-revision 2222222222222222222222222222222222222222 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	require_out "$out" 'status: FAIL' 'fails a simulated missing check' &&
	require_out "$out" 'kind: missing-check' 'reports missing-check evidence type' &&
	require_out "$out" 'check: stress' 'names the missing stress check' &&
	require_out "$out" 'status: MISSING' 'marks the check missing' &&
	require_out "$out" 'evidence:' 'shows evidence for the missing check' &&
	require_out "$out" 'owner: Tuomo Tuunanen' 'shows a failure owner' &&
	require_out "$out" 'tracking: beads:xmms-classic-tqz.34' 'shows a tracking path' &&
	require_out "$out" 'local reproduction: sh tools/nightly-stress.sh' \
		'shows the local reproduction command'; then
	ok "reports a simulated missing check visibly"
else
	not_ok "reports a simulated missing check visibly (rc $rc)"
	printf '%s\n' "$out" >&2
fi

write_fixture "$dir/failed-check" "failed-check"
rc=0
out=$(python3 "$report" --inventory "$inventory" \
	--artifacts "$dir/failed-check/artifacts" \
	--revision 1111111111111111111111111111111111111111 \
	--last-good-revision 2222222222222222222222222222222222222222 \
	--json-output "$dir/failed-check/nightly-report.json" 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	require_out "$out" 'kind: check-failure' 'reports a failed compatibility check' &&
	require_out "$out" 'check: ffmpeg-6-1' 'names the failed compatibility check' &&
	require_out "$out" 'status: FAILURE' 'keeps the failed job status visible' &&
	require_out "$out" 'evidence:' 'shows evidence for a failed check' &&
	require_out "$out" 'owner: Tuomo Tuunanen' 'shows an owner for the failed check' &&
	require_out "$out" 'tracking: beads:xmms-classic-9fbp.6' 'shows a tracking path for the failed check' &&
	require_out "$out" 'local reproduction: sh tools/ffmpeg-build-check.sh enabled' \
		'shows compatibility local reproduction'; then
	ok "reports a failed check and test with evidence, owner and tracking"
else
	not_ok "reports a failed check and test with evidence, owner and tracking (rc $rc)"
	printf '%s\n' "$out" >&2
fi

write_fixture "$dir/fail-test" "fail-test"
rc=0
out=$(python3 "$report" --inventory "$inventory" \
	--artifacts "$dir/fail-test/artifacts" \
	--revision 1111111111111111111111111111111111111111 \
	--last-good-revision 2222222222222222222222222222222222222222 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	require_out "$out" 'kind: test-failure' 'reports a failed full-suite test' &&
	require_out "$out" 'test: test-ffaudio' 'names the failed test' &&
	require_out "$out" 'evidence:' 'shows testlog evidence' &&
	require_out "$out" 'owner:' 'shows an owner for the test failure' &&
	require_out "$out" 'tracking:' 'shows a tracking path for the test failure'; then
	ok "reports a test failure visibly with evidence, owner and tracking"
else
	not_ok "reports a test failure visibly with evidence, owner and tracking (rc $rc)"
	printf '%s\n' "$out" >&2
fi

write_fixture "$dir/drop-moved" "drop-moved-case"
rc=0
out=$(python3 "$report" --inventory "$inventory" \
	--artifacts "$dir/drop-moved/artifacts" \
	--revision 1111111111111111111111111111111111111111 \
	--last-good-revision 2222222222222222222222222222222222222222 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	require_out "$out" 'kind: moved-case-missing' 'reports an unexecuted moved case' &&
	require_out "$out" 'test: test-first-drag-e2e' 'names the moved case test' &&
	require_out "$out" 'case: /first/drag/e2e/stationary/press/scales' \
		'names the missing moved case' &&
	require_out "$out" 'tracking: beads:xmms-classic-9fbp.10' \
		'uses the quarantine tracking path for the moved case'; then
	ok "reports a missing moved case"
else
	not_ok "reports a missing moved case (rc $rc)"
	printf '%s\n' "$out" >&2
fi

write_fixture "$dir/missing-case" "missing-case"
rc=0
out=$(python3 "$report" --inventory "$inventory" \
	--artifacts "$dir/missing-case/artifacts" \
	--revision 1111111111111111111111111111111111111111 \
	--last-good-revision 2222222222222222222222222222222222222222 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	require_out "$out" 'kind: missing-case' 'reports a missing required case' &&
	require_out "$out" 'test: test-window-geometry' 'names the case test' &&
	require_out "$out" 'expected:' 'shows expected case evidence'; then
	ok "reports a missing required case"
else
	not_ok "reports a missing required case (rc $rc)"
	printf '%s\n' "$out" >&2
fi

write_fixture "$dir/missing-test" "missing-test"
rc=0
out=$(python3 "$report" --inventory "$inventory" \
	--artifacts "$dir/missing-test/artifacts" \
	--revision 1111111111111111111111111111111111111111 \
	--last-good-revision 2222222222222222222222222222222222222222 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	require_out "$out" 'kind: missing-test' 'reports a missing selected test' &&
	require_out "$out" 'test: test-ctrlproto' 'names the missing selected test'; then
	ok "reports a missing moved case and missing selected test"
else
	not_ok "reports a missing moved case and missing selected test (rc $rc)"
	printf '%s\n' "$out" >&2
fi

cat > "$dir/skipped-fallback.json" <<'JSON'
{"meson":"skipped","clang":"skipped","ffmpeg-compat":"skipped","minimal":"skipped","archive":"skipped","stress":"skipped"}
JSON
write_fixture "$dir/targeted-stress" "targeted-stress"
rc=0
out=$(python3 "$report" --inventory "$inventory" \
	--artifacts "$dir/targeted-stress/artifacts" \
	--fallback-status "$dir/skipped-fallback.json" \
	--selection stress \
	--revision 1111111111111111111111111111111111111111 \
	--last-good-revision 2222222222222222222222222222222222222222 \
	--json-output "$dir/targeted-stress/report.json" 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	require_out "$out" 'nightly coverage report: nightly target stress' \
		'labels a targeted nightly report' &&
	require_out "$out" 'checks passed: 1/1' \
		'requires only the selected targeted check' &&
	require_out "$out" 'check stress: status=SUCCESS' \
		'reports the selected stress check' &&
	! printf '%s\n' "$out" | grep -Fq 'check meson:'; then
	ok "reports a green stress-only targeted run without failing unrun jobs"
else
	not_ok "reports a green stress-only targeted run without failing unrun jobs (rc $rc)"
	printf '%s\n' "$out" >&2
fi

write_fixture "$dir/targeted-stress-failed" "targeted-stress-failed"
rc=0
out=$(python3 "$report" --inventory "$inventory" \
	--artifacts "$dir/targeted-stress-failed/artifacts" \
	--selection stress \
	--revision 1111111111111111111111111111111111111111 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	require_out "$out" 'kind: check-failure' 'fails a targeted stress run when stress fails' &&
	require_out "$out" 'check: stress' 'names the failed targeted stress check' &&
	require_out "$out" 'status: FAILURE' 'keeps the targeted job status visible' &&
	! printf '%s\n' "$out" | grep -Fq 'kind: missing-check'; then
	ok "fails a targeted run only for its selected failed check"
else
	not_ok "fails a targeted run only for its selected failed check (rc $rc)"
	printf '%s\n' "$out" >&2
fi

write_fixture "$dir/targeted-compat" "targeted-compat"
rc=0
out=$(python3 "$report" --inventory "$inventory" \
	--artifacts "$dir/targeted-compat/artifacts" \
	--selection compat \
	--revision 1111111111111111111111111111111111111111 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	require_out "$out" 'checks passed: 3/3' \
		'expands the compatibility group to its three checks' &&
	require_out "$out" 'check ffmpeg-6-1: status=SUCCESS' \
		'reports FFmpeg 6.1 in the compatibility group' &&
	require_out "$out" 'check ffmpeg-8: status=SUCCESS' \
		'reports FFmpeg 8 in the compatibility group' &&
	require_out "$out" 'check minimal: status=SUCCESS' \
		'reports the minimal check in the compatibility group' &&
	! printf '%s\n' "$out" | grep -Fq 'check stress:'; then
	ok "reports a green compatibility group without unrelated checks"
else
	not_ok "reports a green compatibility group without unrelated checks (rc $rc)"
	printf '%s\n' "$out" >&2
fi

write_fixture "$dir/targeted-meson-stress" "targeted-meson-stress"
rc=0
out=$(python3 "$report" --inventory "$inventory" \
	--artifacts "$dir/targeted-meson-stress/artifacts" \
	--selection "meson,stress" \
	--revision 1111111111111111111111111111111111111111 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	require_out "$out" 'checks passed: 2/2' \
		'allows a comma-separated targeted selection' &&
	require_out "$out" 'check meson: status=SUCCESS' \
		'reports the selected full-selection job' &&
	require_out "$out" 'check stress: status=SUCCESS' \
		'reports the selected stress job'; then
	ok "reports multiple selected nightly jobs"
else
	not_ok "reports multiple selected nightly jobs (rc $rc)"
	printf '%s\n' "$out" >&2
fi

rc=0
out=$(python3 "$report" --inventory "$inventory" \
	--selection "meson, stress" \
	--revision 1111111111111111111111111111111111111111 2>&1) || rc=$?
if [ "$rc" -eq 2 ] &&
	require_out "$out" 'comma-separated without spaces' \
		'rejects whitespace in nightly selections like the workflow'; then
	ok "rejects whitespace in nightly selection input"
else
	not_ok "rejects whitespace in nightly selection input (rc $rc)"
	printf '%s\n' "$out" >&2
fi

write_fixture "$dir/targeted-all" ""
rc=0
out=$(python3 "$report" --inventory "$inventory" \
	--artifacts "$dir/targeted-all/artifacts" \
	--selection all \
	--revision 1111111111111111111111111111111111111111 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	require_out "$out" 'nightly coverage report: nightly full' \
		'keeps the full report label for an explicit all selection' &&
	require_out "$out" 'checks passed: 7/7' \
		'keeps the complete nightly matrix for the all selection'; then
	ok "keeps full-run reporting for the all selection"
else
	not_ok "keeps full-run reporting for the all selection (rc $rc)"
	printf '%s\n' "$out" >&2
fi

write_fixture "$dir/targeted-composite" ""
rc=0
out=$(python3 "$report" --inventory "$inventory" \
	--artifacts "$dir/targeted-composite/artifacts" \
	--selection "all,stress" \
	--revision 1111111111111111111111111111111111111111 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	require_out "$out" 'nightly coverage report: nightly target all,stress' \
		'labels composite selections as targeted like the workflow run name' &&
	require_out "$out" 'checks passed: 7/7' \
		'still verifies every selected check in a composite selection'; then
	ok "aligns composite targeted labels with workflow baseline eligibility"
else
	not_ok "aligns composite targeted labels with workflow baseline eligibility (rc $rc)"
	printf '%s\n' "$out" >&2
fi

rc=0
out=$(python3 "$report" --inventory "$inventory" \
	--selection bogus \
	--revision 1111111111111111111111111111111111111111 2>&1) || rc=$?
if [ "$rc" -eq 2 ] &&
	require_out "$out" 'unknown nightly selection token' \
		'rejects an unknown nightly selection token' &&
	require_out "$out" 'valid selections: all, full, build, compat' \
		'lists valid nightly selection tokens'; then
	ok "rejects an invalid nightly selection"
else
	not_ok "rejects an invalid nightly selection (rc $rc)"
	printf '%s\n' "$out" >&2
fi

	write_fixture "$dir/pytest-skip-required" "pytest-skip-required-case"
	rc=0
	out=$(python3 "$report" --inventory "$inventory" \
		--artifacts "$dir/pytest-skip-required/artifacts" \
		--revision 1111111111111111111111111111111111111111 \
		--last-good-revision 2222222222222222222222222222222222222222 2>&1) || rc=$?
	if [ "$rc" -ne 0 ] &&
		require_out "$out" 'kind: case-skip' 'rejects a skipped required pytest case' &&
		require_out "$out" 'test: test-pytest-cli-cases' 'names the pytest test with the skipped case' &&
		require_out "$out" 'case: /cli/help/long' 'names the skipped required pytest case' &&
		require_out "$out" 'audio hardware busy' 'keeps the skip reason visible'; then
		ok "rejects a skipped required pytest case"
	else
		not_ok "rejects a skipped required pytest case (rc $rc)"
		printf '%s\n' "$out" >&2
	fi

	write_fixture "$dir/pytest-duplicate" "pytest-duplicate-case"
	rc=0
	out=$(python3 "$report" --inventory "$inventory" \
		--artifacts "$dir/pytest-duplicate/artifacts" \
		--revision 1111111111111111111111111111111111111111 \
		--last-good-revision 2222222222222222222222222222222222222222 2>&1) || rc=$?
	if [ "$rc" -ne 0 ] &&
		require_out "$out" 'kind: duplicate-case' 'rejects a duplicate pytest case' &&
		require_out "$out" 'test: test-pytest-cli-cases' 'names the pytest test with the duplicate case' &&
		require_out "$out" 'case: /cli/help/long' 'names the duplicate pytest case'; then
		ok "rejects a duplicate pytest case"
	else
		not_ok "rejects a duplicate pytest case (rc $rc)"
		printf '%s\n' "$out" >&2
	fi

	write_fixture "$dir/pytest-failed-case" "pytest-failed-case"
	rc=0
	out=$(python3 "$report" --inventory "$inventory" \
		--artifacts "$dir/pytest-failed-case/artifacts" \
		--revision 1111111111111111111111111111111111111111 \
		--last-good-revision 2222222222222222222222222222222222222222 2>&1) || rc=$?
	if [ "$rc" -ne 0 ] &&
		require_out "$out" 'kind: case-failure' 'rejects a failed pytest case' &&
		require_out "$out" 'test: test-pytest-cli-cases' 'names the pytest test with the failed case' &&
		require_out "$out" 'case: /cli/help/short' 'names the failed pytest case'; then
		ok "rejects a failed pytest case"
	else
		not_ok "rejects a failed pytest case (rc $rc)"
		printf '%s\n' "$out" >&2
	fi

	write_fixture "$dir/pytest-provision" "pytest-provision-failure"
	rc=0
	out=$(python3 "$report" --inventory "$inventory" \
		--artifacts "$dir/pytest-provision/artifacts" \
		--revision 1111111111111111111111111111111111111111 \
		--last-good-revision 2222222222222222222222222222222222222222 2>&1) || rc=$?
	if [ "$rc" -ne 0 ] &&
		require_out "$out" 'kind: test-failure' 'rejects a pytest provisioning failure' &&
		require_out "$out" 'test: test-pytest-cli-cases' 'names the pytest test that could not run' &&
		require_out "$out" 'run tools/provision-pytest-env.sh first' \
			'keeps the provisioning diagnostic visible'; then
		ok "rejects a pytest provisioning failure instead of counting it as a pass or skip"
	else
		not_ok "rejects a pytest provisioning failure instead of counting it as a pass or skip (rc $rc)"
		printf '%s\n' "$out" >&2
	fi

	write_fixture "$dir/pytest-timeout" "pytest-timeout"
	rc=0
	out=$(python3 "$report" --inventory "$inventory" \
		--artifacts "$dir/pytest-timeout/artifacts" \
		--revision 1111111111111111111111111111111111111111 \
		--last-good-revision 2222222222222222222222222222222222222222 2>&1) || rc=$?
	if [ "$rc" -ne 0 ] &&
		require_out "$out" 'kind: timeout' 'rejects a timed out pytest test' &&
		require_out "$out" 'test: test-pytest-cli-cases' 'names the timed out pytest test'; then
		ok "rejects a timed out pytest test"
	else
		not_ok "rejects a timed out pytest test (rc $rc)"
		printf '%s\n' "$out" >&2
	fi

	write_fixture "$dir/pytest-collection-error" "pytest-collection-error"
	rc=0
	out=$(python3 "$report" --inventory "$inventory" \
		--artifacts "$dir/pytest-collection-error/artifacts" \
		--revision 1111111111111111111111111111111111111111 \
		--last-good-revision 2222222222222222222222222222222222222222 2>&1) || rc=$?
	if [ "$rc" -ne 0 ] &&
		require_out "$out" 'kind: test-failure' 'rejects a pytest collection error' &&
		require_out "$out" 'test: test-pytest-cli-cases' 'names the pytest test whose collection failed' &&
		require_out "$out" 'collection failed' 'keeps the collection diagnostic visible'; then
		ok "rejects a pytest collection error"
	else
		not_ok "rejects a pytest collection error (rc $rc)"
		printf '%s\n' "$out" >&2
	fi

rc=0
out=$(python3 "$metrics" --required-workflow "Release gates" \
	--nightly-report "$dir/failed-check/nightly-report.json" \
	--quarantine "$inventory" 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	require_out "$out" 'overnight regressions: known' \
		'feeds nightly report failures into verification-metrics' &&
	require_out "$out" 'quarantine: active' 'reads the tracked quarantine manifest' &&
	require_out "$out" 'test-first-drag-e2e case=* expires=2027-01-13 status=active issue=xmms-classic-9fbp.10' \
		'lists the active quarantined test with its issue and expiry' &&
	require_out "$out" 'ffmpeg-6-1' 'lists the failed nightly check'; then
	ok "feeds nightly failures to verification-metrics"
else
	not_ok "feeds nightly failures to verification-metrics (rc $rc)"
	printf '%s\n' "$out" >&2
fi

if [ "$failures" -ne 0 ]; then
	echo "$failures nightly report checks failed" >&2
	exit 1
fi
