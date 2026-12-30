#!/bin/sh
# Contract tests for the nightly coverage workflow, metadata and documentation.
set -eu

srcdir=$(CDPATH='' cd -- "${1:-.}" && pwd -P)
workflow=$srcdir/.github/workflows/nightly.yml
inventory=$srcdir/tests/expected-inventory.json
testing=$srcdir/docs/TESTING.md
stress=$srcdir/tools/nightly-stress.sh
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
		not_ok "$description (missing: $text in $file)"
	fi
}

require_absent_text()
{
	file=$1
	text=$2
	description=$3
	if test -f "$srcdir/$file" &&
		! grep -F -- "$text" "$srcdir/$file" >/dev/null; then
		ok "$description"
	else
		not_ok "$description (unexpected: $text in $file)"
	fi
}

for file in \
	.github/workflows/nightly.yml \
	tests/expected-inventory.json \
	docs/TESTING.md \
	tools/nightly-report.py \
	tools/nightly-status.sh \
	tools/nightly-stress.sh \
	tests/test-nightly-report.sh \
	tests/test-nightly-workflow.sh; do
	if test -f "$srcdir/$file"; then
		ok "includes $file"
	else
		not_ok "includes $file"
	fi
done

# Keep the existing GCC full run, archive verification, quarantine reporting
# and deferred UI coverage checks required by earlier nightly contracts.
require_text .github/workflows/nightly.yml 'sh tools/ci-steps.sh meson-test build/ci full' \
	'keeps the GCC nightly full test run'
require_text .github/workflows/nightly.yml 'sh tools/meson-test-selection.sh build/ci full --check-deferred' \
	'keeps deferred PR coverage verification'
require_text .github/workflows/nightly.yml '--report-quarantine' \
	'keeps nightly quarantine reporting'
require_text .github/workflows/nightly.yml 'sh tools/source-archive.sh dist' \
	'keeps offline archive verification nightly'
require_text .github/workflows/nightly.yml 'tools/meson-test-selection.sh build/ci pr --list' \
	'keeps selected versus deferred selection reporting'

# New nightly matrices, dependency, stress and report coverage.
require_text .github/workflows/nightly.yml 'sh tools/ci-steps.sh meson-test build/ci-clang full' \
	'runs the full selection with Clang nightly'
require_text .github/workflows/nightly.yml 'sh tools/ffmpeg-build-check.sh enabled build/ffmpeg-enabled "${{ matrix.series }}"' \
	'runs FFmpeg enabled compatibility builds nightly'
require_text .github/workflows/nightly.yml 'series: "6.1"' \
	'covers the FFmpeg 6.1 compatibility matrix'
require_text .github/workflows/nightly.yml 'series: "8"' \
	'covers the FFmpeg 8 compatibility matrix'
require_text .github/workflows/nightly.yml 'os: ubuntu-26.04' \
	'covers the newer distribution compatibility matrix'
require_text .github/workflows/nightly.yml 'sh tools/ffmpeg-build-check.sh minimal build/ffmpeg-minimal' \
	'runs the minimal dependency build nightly'
require_text .github/workflows/nightly.yml 'sh tools/nightly-stress.sh' \
	'runs bounded night stress checks'
require_text tools/nightly-stress.sh 'asan' 'runs ASan stress smoke nightly'
require_text tools/nightly-stress.sh 'ubsan' 'runs UBSan stress smoke nightly'
require_text tools/nightly-stress.sh 'xmms-classic-tqz.34' \
	'coordinates extended audio stress with xmms-classic-tqz.34'
require_text .github/workflows/nightly.yml 'python3 tools/nightly-report.py' \
	'generates the nightly coverage report'
require_text .github/workflows/nightly.yml 'nightly-coverage-report' \
	'uploads the nightly coverage report artifact'
require_text .github/workflows/nightly.yml 'nightly-status-${{ matrix.id }}' \
	'records per-matrix nightly check status'
require_text .github/workflows/nightly.yml 'nightly-status-meson' \
	'records the GCC full run status'
require_text .github/workflows/nightly.yml 'nightly-status-archive' \
	'records the archive check status'
require_text .github/workflows/nightly.yml 'nightly-status-stress' \
	'records the stress check status'
require_text .github/workflows/nightly.yml 'job.status' \
	'uses the actual GitHub job status for nightly checks'
require_text .github/workflows/nightly.yml '--last-good-revision' \
	'passes the last good nightly revision to the report'
require_text .github/workflows/nightly.yml '--fallback-status' \
	'passes workflow job results as fallback evidence'
require_text .github/workflows/nightly.yml 'GITHUB_STEP_SUMMARY' \
	'makes the nightly coverage report visible in the run summary'
require_text .github/workflows/nightly.yml 'nightly-verification-logs' \
	'keeps nightly verification log uploads'
require_text .github/workflows/nightly.yml 'nightly-clang-verification-logs' \
	'uploads Clang full-suite logs nightly'
require_text .github/workflows/nightly.yml 'nightly-archive-verification-logs' \
	'uploads nightly archive logs'
require_text .github/workflows/nightly.yml 'nightly-stress-logs' \
	'uploads nightly stress logs'
require_text .github/workflows/nightly.yml 'needs: [meson, archive, clang-cache, ffmpeg-compat, minimal, stress]' \
	'aggregates every nightly coverage check in the report job'

# Development artifacts stay separate from releases and remain read-only.
require_text .github/workflows/nightly.yml 'contents: read' \
	'keeps workflow contents permission read-only'
require_text .github/workflows/nightly.yml 'actions: read' \
	'reads previous nightly run metadata read-only'
require_text .github/workflows/nightly.yml 'packages: read' \
	'keeps package permission read-only'
require_absent_text .github/workflows/nightly.yml 'contents: write' \
	'never grants write permission in nightly'
require_absent_text .github/workflows/nightly.yml 'gh release' \
	'never creates a release from nightly'
require_absent_text .github/workflows/nightly.yml 'docker push' \
	'never pushes a container from nightly'
require_absent_text .github/workflows/nightly.yml 'snapcraft push' \
	'never publishes a snap from nightly'
require_absent_text .github/workflows/nightly.yml 'twine upload' \
	'never publishes a package from nightly'
require_text .github/workflows/nightly.yml 'retention-days: 7' \
	'keeps nightly artifacts short-lived development artifacts'

# Nightly metadata assigns every check an owner and tracking path.
python3 - "$inventory" <<'PY' || failures=$((failures + 1))
import json
import sys
from pathlib import Path

data = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8"))
night = data.get("nightly")
assert isinstance(night, dict), "missing nightly metadata"
assert night.get("owner"), "nightly metadata needs an owner"
assert night.get("tracking_issue"), "nightly metadata needs a tracking issue"
checks = night.get("checks")
required_ids = {
    "meson", "clang", "ffmpeg-6-1", "ffmpeg-8", "minimal", "archive", "stress",
}
assert isinstance(checks, list), "nightly checks missing"
seen = set()
for check in checks:
    for field in ("id", "job", "owner", "tracking_issue", "description"):
        assert isinstance(check.get(field), str) and check[field].strip(), (
            f"nightly check missing {field}: {check.get('id')}")
    seen.add(check["id"])
    assert check.get("local_repro"), f"check {check['id']} lacks local reproduction"
assert required_ids <= seen, f"missing nightly checks: {sorted(required_ids - seen)}"
assert any(
    item.get("tracking_issue") == "xmms-classic-tqz.34"
    for item in night.get("coordinated", [])
), "extended audio coordination with xmms-classic-tqz.34 missing"
assert night.get("restore_pr_coverage"), "restore PR coverage pointer missing"
for rep, spec in data.get("ui_case_sets", {}).get("sets", {}).items():
    assert spec.get("full_cases"), f"ui case set {rep} lacks full cases"
for entry in data.get("quarantine", {}).get("entries", []):
    assert entry.get("owner") and entry.get("issue"), (
        f"quarantine entry {entry.get('test')} lacks owner/issue")
print("ok - nightly metadata covers checks, owners and tracking")
PY

require_text tests/expected-inventory.json '"nightly"' \
	'records nightly coverage metadata in the expected inventory'
require_text tests/expected-inventory.json '"xmms-classic-tqz.34"' \
	'records extended audio coordination'

# Document nightly coverage, restoring PR coverage and rollback.
require_text docs/TESTING.md '## Nightly coverage report' \
	'documents the nightly coverage report'
require_text docs/TESTING.md 'selected versus executed' \
	'documents selected versus executed case reporting'
require_text docs/TESTING.md 'last good revision' \
	'documents last good revision reporting'
require_text docs/TESTING.md 'moved cases' \
	'documents verification of moved cases'
require_text docs/TESTING.md 'owner' 'documents nightly failure owners'
require_text docs/TESTING.md 'tracking path' 'documents nightly tracking paths'
require_text docs/TESTING.md 'xmms-classic-tqz.34' \
	'documents coordination with extended audio stress'
require_text docs/TESTING.md 'restore PR coverage' \
	'documents restoring PR coverage when nightly execution is missing'
require_text docs/TESTING.md 'regression escapes' \
	'documents restoring PR coverage after a regression escapes'
require_text docs/TESTING.md 'Rollback' 'documents nightly rollback'

if [ "$failures" -ne 0 ]; then
	echo "$failures nightly workflow checks failed" >&2
	exit 1
fi
