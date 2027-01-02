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
	docs/measurements/2026-12-31-audio-stress.md \
	docs/measurements/2026-12-31-sanitizer-failure-injection.md \
	tools/nightly-report.py \
	tools/nightly-status.sh \
	tools/nightly-stress.sh \
	tools/nightly-audio-stress.py \
	tests/test-audio-stress.c \
	tests/test-audio-sanitizer.c \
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

# Pytest case accountability policy (xmms-classic-tzkp.3.2): the PR gate
# requires the pytest CLI cases, the nightly full run covers the same
# registration and a provisioning failure cannot pass or skip.
require_text tests/pytest/run-cases.sh 'run tools/provision-pytest-env.sh first' \
	'makes a missing pytest environment fail the registered test'
require_absent_text tests/pytest/run-cases.sh 'command -v pytest' \
	'keeps run-cases.sh free of a global pytest fallback'
require_text tools/preflight.sh 'meson-test-selection.sh' \
	'keeps preflight on the shared PR selection gate'
require_text tools/preflight.sh '"$build_dir" pr' \
	'runs the PR selection with its pytest cases in preflight'
if command -v python3 >/dev/null 2>&1; then
	if python3 - "$inventory" <<'PY'
import json
import sys
from pathlib import Path

inventory = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8"))
entry = inventory["tests"]["test-pytest-cli-cases"]
ok = (
    "test-pytest-cli-cases" in inventory["pr"]["core"]
    and entry.get("policy") == "required"
    and entry.get("exact_cases") is True
    and entry.get("required_cases") == [
        "/cli/help/long",
        "/cli/help/short",
        "/cli/version/long",
        "/cli/version/short",
    ]
    and "pr-deferred" not in entry.get("suites", [])
)
if ok:
    print("ok - requires the pytest CLI cases in the PR core selection "
          "with exact case accountability")
    raise SystemExit(0)
print("not ok - requires the pytest CLI cases in the PR core selection "
      "with exact case accountability")
raise SystemExit(1)
PY
	then
		:
	else
		failures=$((failures + 1))
	fi
else
	ok "requires the pytest CLI cases in the PR core selection (skipped: python3 not available)"
fi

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
	'keeps extended audio stress tracking visible'
require_text tools/nightly-stress.sh 'nightly-audio-stress.py' \
	'runs the extended audio stress suite nightly'
require_text tools/nightly-audio-stress.py '0x240' \
	'records the default stress seed'
require_text tools/nightly-audio-stress.py 'fixture_recipe' \
	'records the generated fixture recipe'
require_text tools/nightly-audio-stress.py 'tool_versions' \
	'records tool versions in the stress manifest'
require_text tools/nightly-audio-stress.py 'local_repro' \
	'records a local reproduction command'
require_text tools/nightly-audio-stress.py 'max_log_bytes' \
	'bounds stress logs'
require_text tools/nightly-audio-stress.py 'max_output_bytes' \
	'bounds stress output storage'
require_text tools/nightly-audio-stress.py 'shutil.rmtree' \
	'cleans temporary stress state on exit'
require_text tools/nightly-audio-stress.py 'os.killpg' \
	'terminates child process groups on timeout or failure'
require_text tools/nightly-audio-stress.py 'xmms-audio-stress-' \
	'creates sanitizer build roots outside the artifact directory'
require_absent_text tools/nightly-audio-stress.py 'dir=str(out_dir)' \
	'keeps sanitizer build trees out of the uploaded artifact directory'
require_absent_text tools/nightly-audio-stress.py 'temp_root not in path.parents' \
	'accounts for every file under the stress artifact directory'
require_text tools/nightly-audio-stress.py 'signal.SIGTERM' \
	'cleans stress state on terminating signals'
require_text tools/nightly-stress.sh 'XMMS_STRESS_LOG_BYTES' \
	'bounds nightly stress log output'
require_text tools/nightly-stress.sh 'tail -c' \
	'caps oversized stress log sections'
require_text tools/nightly-stress.sh 'truncated' \
	'marks truncated stress log sections'
require_text tests/test-audio-stress.c 'send-eagain' \
	'exercises send EAGAIN stress deterministically'
require_text tests/test-audio-stress.c 'injected-io-and-partial-init' \
	'exercises injected allocation and partial-init failures'
require_text tests/test-audio-stress.c 'fixture-corruption' \
	'exercises seeded malformed header, tag and tail corruption'
require_text tests/test-audio-sanitizer.c 'allocation-failures' \
	'exercises partial allocation cleanup for decoder and AVIO state'
require_text tests/test-audio-sanitizer.c 'test_production_avio_partial_init' \
	'exercises production local and stream AVIO partial-init cleanup'
require_text tests/test-audio-sanitizer.c 'repeated-lifecycle' \
	'exercises repeated seek, pause, drain, switching, unload and shutdown'
require_text tests/test-audio-output.c '/audio-output/ffaudio/prompt-cancellation' \
	'keeps local prompt cancellation state coverage'
require_absent_text tests/test-audio-output.c 'G_TIME_SPAN_MILLISECOND' \
	'avoids wall-clock local stop assertions'
require_text tests/test-ffaudio-network-plugin.c 'ff_http_server_connections(server), ==, 0' \
	'checks selection and metadata avoid network connections'
require_absent_text tests/test-ffaudio-network-plugin.c 'G_TIME_SPAN_MILLISECOND' \
	'avoids wall-clock network latency assertions'
require_text .github/workflows/nightly.yml 'timeout-minutes: 60' \
	'bounds the nightly stress job runtime'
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

# Selective manual dispatch: schedule remains the complete pipeline, while
# workflow_dispatch selects jobs/groups and the report requires only them.
require_text .github/workflows/nightly.yml "cron: '23 3 * * *'" \
	'keeps the scheduled nightly trigger unchanged'
require_text .github/workflows/nightly.yml 'default: all' \
	'defaults manual nightly dispatch to the complete pipeline'
require_text .github/workflows/nightly.yml "group: nightly-\${{ github.ref }}-\${{ github.event_name }}-\${{ github.event.inputs.jobs || 'all' }}" \
	'separates scheduled and targeted nightly concurrency groups'
require_text .github/workflows/nightly.yml 'NIGHTLY_SELECTION: ${{ github.event.inputs.jobs || '\''all'\'' }}' \
	'passes the manual nightly selection to the coverage report'
require_text .github/workflows/nightly.yml '--selection "$NIGHTLY_SELECTION"' \
	'limits targeted report requirements to selected checks'
require_text .github/workflows/nightly.yml 'run-name: Nightly ${{' \
	'names full and targeted nightly runs for baseline lookup'
require_text .github/workflows/nightly.yml '--json displayTitle,headSha,createdAt,url' \
	'filters last good nightly baseline runs by display title'
require_text .github/workflows/nightly.yml 'test("target"; "i")' \
	'excludes targeted manual runs from the last good baseline'
require_absent_text .github/workflows/nightly.yml 'replace(' \
	'uses only GitHub Actions expression functions'
python3 - "$workflow" <<'PY' || failures=$((failures + 1))
import re
import sys
from pathlib import Path

text = Path(sys.argv[1]).read_text(encoding="utf-8")
assert "schedule:\n    - cron: '23 3 * * *'" in text, "schedule trigger changed"
assert text.index("  schedule:") < text.index("  workflow_dispatch:"), (
    "schedule must remain alongside workflow_dispatch")
jobs_text = text.split("\njobs:\n", 1)[1]
parts = re.split(r"(?m)^  ([a-z0-9-]+):\s*$", jobs_text)
jobs = {parts[i]: parts[i + 1] for i in range(1, len(parts), 2)}
expected_tokens = {
    "meson": (",meson,", ",build,"),
    "archive": (",archive,",),
    "clang-cache": (",clang-cache,", ",clang,", ",build,"),
    "ffmpeg-compat": (",ffmpeg-compat,", ",ffmpeg,", ",compat,"),
    "minimal": (",minimal,", ",compat,"),
    "stress": (",stress,", ",sanitizers,"),
}
for name, tokens in expected_tokens.items():
    body = jobs[name]
    assert "if: >-" in body, f"{name} job lacks a dispatch condition"
    condition = body.split("runs-on:", 1)[0]
    assert "github.event_name == 'schedule'" in condition, (
        f"{name} must run on schedule")
    assert "!github.event.inputs.jobs" in condition, (
        f"{name} must default to all when no selection is supplied")
    assert "',all,'" in condition and "',full,'" in condition, (
        f"{name} must run for all/full selections")
    for token in tokens:
        assert token in condition, f"{name} is missing selection token {token}"
    assert "needs:" not in body, f"{name} must not depend on unrelated jobs"
stress = jobs["stress"]
assert "if: >-" in stress, "stress job lacks a dispatch condition"
assert "',stress,'" in stress and "',sanitizers,'" in stress, (
    "stress-only dispatch must select the stress job")
assert "needs:" not in stress, "stress-only dispatch must not need other jobs"
report = jobs["report"]
assert "if: always()" in report, "report must still run after selected jobs"
assert "NIGHTLY_SELECTION" in report, "report must receive the selection"
assert '--selection "$NIGHTLY_SELECTION"' in report, (
    "report must pass the selection to nightly-report.py")
assert "needs: [meson, archive, clang-cache, ffmpeg-compat, minimal, stress]" in report, (
    "report must aggregate every job but allow targeted runs")
assert "displayTitle" in report and 'test("target"; "i")' in report, (
    "last good baseline must exclude targeted manual runs")
assert "run-name: Nightly ${{" in text, (
    "workflow run names must distinguish full and targeted runs")
assert "  workflow_dispatch:\n    inputs:\n      jobs:\n" in text, (
    "workflow_dispatch must expose a jobs input")
assert "        required: false\n        default: all\n        type: string" in text, (
    "jobs input must be optional and default to all")
print("ok - selective manual nightly dispatch keeps schedule full and stress independent")
PY

# Targeted nightly dispatch documentation and concurrency/report behavior.
require_text docs/TESTING.md 'gh workflow run nightly.yml --ref <branch> -f jobs=stress' \
	'documents the stress/sanitizer-only nightly dispatch command'
require_text docs/TESTING.md 'gh workflow run nightly.yml --ref <branch> -f jobs=meson,stress' \
	'documents multi-job targeted nightly dispatch'
require_text docs/TESTING.md 'gh workflow run nightly.yml --ref <branch> -f jobs=compat' \
	'documents the compatibility nightly group'
require_text docs/TESTING.md 'scheduled' \
	'documents scheduled full nightly behavior'
require_text docs/TESTING.md 'unrun' \
	'documents that targeted reports do not fail on unrun jobs'
require_text docs/TESTING.md 'jobs=all' \
	'documents the full-run default selection'

provision_jobs=$(grep -c 'sh tools/ci-provision-pytest.sh' .github/workflows/nightly.yml || :)
uv_cache_jobs=$(grep -c 'path: .uv-cache' .github/workflows/nightly.yml || :)
if [ "$provision_jobs" -ge 3 ] && [ "$uv_cache_jobs" -ge 3 ]; then
	ok "provisions the locked pytest environment for every nightly job that runs tests"
else
	not_ok "provisions the locked pytest environment for every nightly job that runs tests (provision $provision_jobs, cache $uv_cache_jobs)"
fi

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
require_text .github/workflows/nightly.yml 'short-lived Actions' \
	'distinguishes Actions artifacts from published release artifacts'
require_text .github/workflows/nightly.yml 'publishes a release, package or store artifact' \
	'documents that nightly publishes no release, package or store artifact'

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
stress_checks = [item for item in checks if item.get("id") == "stress"]
assert stress_checks and stress_checks[0].get("tracking_issue") == "xmms-classic-tqz.34", (
    "stress check must track xmms-classic-tqz.34")
assert stress_checks[0].get("local_repro") == "sh tools/nightly-stress.sh", (
    "stress check local_repro changed")
extra = night.get("extended_audio_stress")
assert isinstance(extra, dict), "extended audio stress metadata missing"
assert extra.get("sanitizer_ticket") == "xmms-classic-tqz.22", (
    "extended audio stress metadata must track xmms-classic-tqz.22")
for field in ("tool", "local_repro", "seed", "budget_seconds",
              "target_window_minutes", "measured_local_seconds"):
    assert extra.get(field) not in (None, ""), (
        f"extended audio stress metadata missing {field}")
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
	'documents extended audio stress tracking'
require_text docs/TESTING.md 'Extended audio stress and sanitizers' \
	'documents the extended audio stress suite'
require_text docs/TESTING.md 'xmms-classic-tqz.22' \
	'documents sanitizer failure-injection tracking'
require_text docs/TESTING.md 'without wall-clock' \
	'documents completion assertions without wall-clock thresholds'
require_text docs/TESTING.md 'no GTK-thread network' \
	'documents the network I/O thread check'
require_text docs/TESTING.md 'XMMS_AUDIO_STRESS_SEED' \
	'documents the stress seed override'
require_text docs/TESTING.md 'tools/nightly-audio-stress.py' \
	'documents the local stress reproduction command'
require_text docs/TESTING.md 'tests/audio-fixture.h' \
	'documents the generated fixture recipe source'
require_text docs/TESTING.md '30 to 60 minutes' \
	'documents the nightly target window before enforcing'
require_text docs/TESTING.md 'upper-bound CI planning' \
	'documents the nightly window honestly as an upper bound'
require_text docs/TESTING.md 'XMMS_STRESS_LOG_BYTES' \
	'documents the bounded stress log override'
require_text docs/TESTING.md 'test-vorbis-fileinfo-async' \
	'documents Vorbis File Info sanitizer coverage'
require_text docs/TESTING.md 'short-lived GitHub Actions artifacts' \
	'distinguishes Actions artifacts from published release artifacts'
require_text docs/TESTING.md 'Performance benchmarks stay separate' \
	'keeps optional performance benchmarks separate'
require_text docs/TESTING.md 'restore PR coverage' \
	'documents restoring PR coverage when nightly execution is missing'
require_text docs/TESTING.md 'regression escapes' \
	'documents restoring PR coverage after a regression escapes'
require_text docs/TESTING.md 'Rollback' 'documents nightly rollback'

python3 - "$srcdir/tools/nightly-audio-stress.py" <<'PY' || failures=$((failures + 1))
import json
import subprocess
import sys

out = subprocess.check_output(
    [sys.executable, sys.argv[1], "--print-plan", "--seed", "0x1234",
     "--rounds", "2", "--sanitizers", "asan,ubsan"],
    text=True,
)
plan = json.loads(out)
assert plan["seed"] == "0x1234"
assert plan["seeds"] == ["0x1234", "0x9e376b8d"], plan["seeds"]
assert plan["fixture_recipe"]
assert plan["local_repro"].find("--seed 0x1234") != -1
for key in ("ffmpeg", "gcc", "meson", "python", "git"):
    assert plan["tool_versions"].get(key), key
for key in ("budget_seconds", "per_command_seconds", "max_log_bytes",
            "max_output_bytes", "cleanup"):
    assert plan["limits"].get(key) not in (None, ""), key
assert "send_eagain" in plan["coverage"]
assert "allocation_and_partial_init" in plan["coverage"]
assert "late_corrupt_aac_mp4_tails" in plan["coverage"]
assert "truncated_transport_responses" in plan["coverage"]
assert "lifecycle_seek_pause_drain_switch_unload_shutdown" in plan["coverage"]
assert "stop_targets" in plan["coverage"]
assert "gtk_thread_no_network" in plan["coverage"]
assert "test-audio-sanitizer" in plan["environment"]["test_matrix"]
assert "test-ffaudio-variations" in plan["environment"]["test_matrix"]
assert "test-audio-output" in plan["environment"]["test_matrix"]
assert "test-ffaudio-ownership" in plan["environment"]["test_matrix"]
assert "test-vorbis-comments" in plan["environment"]["test_matrix"]
assert "test-vorbis-fileinfo-async" in plan["environment"]["test_matrix"]
assert "vorbis-comments-edit" in plan["environment"]["plugin_targets"]
assert "vorbis" not in plan["environment"]["plugin_targets"]
assert "wav" not in plan["environment"]["plugin_targets"]
assert "vorbis_editor_and_probe_cleanup" in plan["coverage"]
assert "probe-malformed-metadata" in plan["coverage"]["malformed_headers_and_tags"][-1]
print("ok - stress plan records seed, recipe, versions, bounds and repro")
PY

stress_dir=$(mktemp -d "${TMPDIR:-/tmp}/xmms-nightly-stress.XXXXXX")
trap 'rm -rf "$stress_dir"' EXIT HUP INT TERM
mkdir -p "$stress_dir/tools"
cp "$srcdir/tools/nightly-stress.sh" "$stress_dir/tools/nightly-stress.sh"
cat > "$stress_dir/tools/dev-just.sh" <<'STUB'
#!/bin/sh
head -c 100000 /dev/zero | tr '\0' x
exit 0
STUB
cat > "$stress_dir/tools/nightly-audio-stress.py" <<'STUB'
print("y" * 200000)
STUB
if XMMS_STRESS_LOG_BYTES=32768 sh "$stress_dir/tools/nightly-stress.sh" "$stress_dir/out" >/dev/null 2>&1 &&
	log_size=$(wc -c < "$stress_dir/out/stress.log") &&
	[ "$log_size" -le 32768 ] &&
	grep -q 'truncated:' "$stress_dir/out/stress.log"; then
	ok "bounds stress.log sections and marks truncation"
else
	not_ok "bounds stress.log sections and marks truncation"
fi

fake_bin=$stress_dir/fake-bin
mkdir -p "$fake_bin" "$stress_dir/audio-tmp"
cat > "$fake_bin/meson" <<'STUB'
#!/bin/sh
if [ "$1" = "setup" ]; then
	mkdir -p "$2" || exit 1
	: > "$2/build-tree"
fi
exit 0
STUB
chmod +x "$fake_bin/meson"
if TMPDIR="$stress_dir/audio-tmp" PATH="$fake_bin:$PATH" \
	python3 "$srcdir/tools/nightly-audio-stress.py" \
	--out-dir "$stress_dir/audio-out" --rounds 1 --sanitizers asan \
	--budget-seconds 60 --per-command-seconds 30 --max-log-bytes 1024 \
	--max-output-bytes 1048576 >/dev/null 2>&1 &&
	[ -z "$(find "$stress_dir/audio-out" -name build-tree -print -quit)" ] &&
	[ -z "$(find "$stress_dir/audio-tmp" -mindepth 1 -print -quit)" ] &&
	python3 - "$stress_dir/audio-out/manifest.json" <<'PY'
import json
import sys

manifest = json.loads(open(sys.argv[1], encoding="utf-8").read())
assert manifest["result"] == "passed", manifest["result"]
assert manifest["output_bytes"] > 0, manifest["output_bytes"]
PY
then
	ok "keeps stress build trees outside artifacts and cleans them on exit"
else
	not_ok "keeps stress build trees outside artifacts and cleans them on exit"
fi

if python3 - "$srcdir" <<'PY'
import argparse
import contextlib
import importlib.util
import io
import json
import sys
import tempfile
from pathlib import Path

root = Path(sys.argv[1]).resolve()
spec = importlib.util.spec_from_file_location(
    "bench_input", root / "tools" / "bench-input.py")
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)
root = Path(mod.ROOT)
home = Path.home()
module_path = str(root / "build" / "debug" / "plugins" / "Input" /
                  "libfake.so")
private_path = str(home / "private" / "note.txt")
mod.discover_modules = lambda dirs, explicit: {"fake": module_path}
mod.libxmms_dir = lambda: root / "build" / "libxmms"
mod.collect_environment = lambda: {
    "cwd": str(root),
    "home": private_path,
    "compiler": f"{home}/bin/cc",
}


def fake_footprint(paths, env, cache, tree=None, snap=None, base_paths=None):
    return {
        "modules": {str(root / "build" / "fake.so"): {"bytes": 1}},
        "base_libraries": [str(root / "build" / "libxmms" /
                               "libxmms.so")],
        "dependency_closure": [{"path": private_path}],
        "tree": {"path": str(tree)} if tree else None,
        "snap": {"path": str(snap)} if snap else None,
    }


mod.footprint_for_files = fake_footprint
with tempfile.TemporaryDirectory(
        prefix="xmms-bench-redaction-", dir="/tmp") as temp:
    out_dir = Path(temp).resolve()
    out = out_dir / "footprint.json"
    args = argparse.Namespace(
        plugin_dir=[], module=[], modules=None, out=str(out),
        tree=str(out_dir / "stage"), snap=str(out_dir / "xmms.snap"))
    assert mod.cmd_footprint(args) == 0
    text = out.read_text()
    data = json.loads(text)
    assert data["environment"]["cwd"] == "<checkout>"
    assert data["environment"]["home"] == "<home>/private/note.txt"
    assert data["modules"]["fake"]["modules"] == {
        "<checkout>/build/fake.so": {"bytes": 1}}
    assert data["modules"]["fake"]["tree"]["path"] == "<out>/stage"
    assert data["modules"]["fake"]["snap"]["path"] == "<out>/xmms.snap"
    for forbidden in (str(root), str(home), "/home/", str(out_dir)):
        assert forbidden not in text, forbidden
    for marker in ("<checkout>", "<home>", "<out>"):
        assert marker in text, marker
    args.out = None
    with contextlib.redirect_stdout(io.StringIO()) as stdout:
        assert mod.cmd_footprint(args) == 0
    printed = stdout.getvalue()
    for forbidden in (str(root), str(home), "/home/"):
        assert forbidden not in printed, forbidden
    for marker in ("<checkout>", "<home>"):
        assert marker in printed, marker
PY
then
	ok "redacts footprints, environments and module paths in all outputs"
else
	not_ok "redacts footprints, environments and module paths in all outputs"
fi

if python3 - "$srcdir" <<'PY'
import contextlib
import importlib.util
import io
import json
import sys
import tempfile
from pathlib import Path

root = Path(sys.argv[1]).resolve()
spec = importlib.util.spec_from_file_location(
    "bench_input", root / "tools" / "bench-input.py")
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)
root = Path(mod.ROOT)
home = Path.home()
module_path = str(root / "build" / "debug" / "plugins" / "Input" /
                  "libfake.so")
private_path = str(home / "private" / "note.txt")
fixture = {
    "name": "bench.wav",
    "sha256": "0" * 64,
    "documented_sha256": "0" * 64,
    "documented_hash_match": True,
    "license": "synthetic",
    "bytes": 1,
    "path": private_path,
    "reference_pcm": {"path": private_path},
}


def fake_result():
    return {
        "ok": True,
        "claimed": True,
        "format_ok": True,
        "duration_ok": True,
        "reference_exact": True,
        "rate": 44100,
        "frames": 1323000,
        "first_pcm_ms": 1.0,
        "eof_ms": 2.0,
        "pcm_sha256": "abc",
        "description": private_path,
        "error": str(root),
        "eq_band_hz": None,
    }


seen_envs = []


def fake_run(command, env=None, stdout=None, stderr=None, timeout=None):
    metrics = Path(command[command.index("-o") + 1])
    result_path = Path(command[command.index("--json") + 1])
    seen_envs.append(dict(env or {}))
    payload = f"helper log {private_path} {root}\n".encode()
    result_path.write_text(json.dumps(fake_result()))
    metrics.write_text("0.1\t0.05\t0.02\t1234\t50%\t0\n")

    class Completed:
        returncode = 0

    if hasattr(stdout, "write"):
        stdout.write(payload)
        Completed.stdout = b""
    else:
        Completed.stdout = payload
    return Completed()


mod.ensure_fixtures = lambda directory, force=False, allow_mismatch=False, prefixes=None: {
    "wav": fixture}
mod.discover_modules = lambda dirs, explicit: {"wav": module_path}
mod.build_helper = lambda out_dir, prefixes=None: root / "build" / "bench-input"
mod.libxmms_dir = lambda: root / "build" / "libxmms"
mod.collect_environment = lambda: {
    "cwd": str(root),
    "home": private_path,
    "compiler": f"{home}/bin/cc",
}
mod.footprint_for_files = lambda paths, env, cache, tree=None, snap=None, base_paths=None: {
    "modules": {str(root / "build" / "fake.so"): {"bytes": 1}},
    "tree": {"path": str(tree)} if tree else None,
}
mod.sha256_file = lambda path: "0" * 64
mod.subprocess.run = fake_run

with tempfile.TemporaryDirectory(
        prefix="xmms-bench-run-redaction-", dir="/tmp") as temp:
    temp_dir = Path(temp).resolve()
    initial_out = temp_dir / "initial"
    (initial_out / "homes").mkdir(parents=True)
    trial_id = "0001-wav-wav-unpaced-none-measured-1"
    initial_raw = mod.run_one(
        root / "build" / "bench-input", initial_out, trial_id, "wav",
        module_path, "wav", fixture, "unpaced", "none", {}, None, {},
        timeout=10)
    initial_text = (initial_out / "raw" / f"{trial_id}.json").read_text()
    json.loads(initial_text)
    assert initial_raw["module_path"] == "<checkout>/build/debug/plugins/Input/libfake.so"
    for forbidden in (str(root), str(home), "/home/", str(initial_out)):
        assert forbidden not in initial_text, forbidden
    for marker in ("<checkout>", "<home>", "<out>"):
        assert marker in initial_text, marker
    assert not (initial_out / "raw" / f"{trial_id}.result.json").exists()
    assert seen_envs and "XMMS_BENCH_REDACT" in seen_envs[-1], seen_envs

    interrupt_out = temp_dir / "interrupt"
    (interrupt_out / "homes").mkdir(parents=True)

    def interrupt_run(command, env=None, stdout=None, stderr=None,
                      timeout=None):
        result_path = Path(command[command.index("--json") + 1])
        result_path.write_text(json.dumps({
            "error": str(root), "file": private_path}))
        raise KeyboardInterrupt

    saved_run = mod.subprocess.run
    mod.subprocess.run = interrupt_run
    try:
        mod.run_one(
            root / "build" / "bench-input", interrupt_out, "0002-interrupt",
            "wav", module_path, "wav", fixture, "unpaced", "none", {}, None,
            {}, timeout=10)
    except KeyboardInterrupt:
        pass
    else:
        raise AssertionError("interrupt did not propagate")
    finally:
        mod.subprocess.run = saved_run
    assert not list((interrupt_out / "raw").glob("*.result.json"))
    assert not list((interrupt_out / "homes").iterdir())

    run_out = temp_dir / "run"
    args = mod.build_parser().parse_args([
        "run", "--fixtures", str(temp_dir / "fixtures"),
        "--out", str(run_out), "--modes", "unpaced", "--reps", "1",
        "--no-warmup", "--allow-mismatch"])
    with contextlib.redirect_stdout(io.StringIO()) as stdout:
        assert mod.cmd_run(args) == 0
    printed = stdout.getvalue()
    assert "to <out>" in printed, printed
    for forbidden in (str(root), str(home), "/home/", str(run_out)):
        assert forbidden not in printed, forbidden
    outputs = {}
    for path in (run_out / "raw" / f"{trial_id}.json",
                 run_out / "summary.json",
                 run_out / "environment.json",
                 run_out / "combined.json"):
        text = path.read_text()
        json.loads(text)
        outputs[path.name] = text
        for forbidden in (str(root), str(home), "/home/", str(temp_dir)):
            assert forbidden not in text, (path, forbidden)
    for name in (f"{trial_id}.json", "combined.json"):
        for marker in ("<checkout>", "<home>", "<out>"):
            assert marker in outputs[name], (name, marker)
PY
then
	ok "redacts initial trial writes and run output paths"
else
	not_ok "redacts initial trial writes and run output paths"
fi

if python3 - "$srcdir" <<'PY'
import contextlib
import importlib.util
import io
import sys
import tempfile
from pathlib import Path

root = Path(sys.argv[1]).resolve()
spec = importlib.util.spec_from_file_location(
    "bench_input", root / "tools" / "bench-input.py")
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)
with tempfile.TemporaryDirectory(
        prefix="xmms-bench-plugin-dir-", dir="/tmp") as temp:
    plugin_dir = Path(temp).resolve() / "private-plugins"
    old_argv = sys.argv
    sys.argv = [
        "bench-input.py", "footprint", "--plugin-dir", str(plugin_dir)]
    stdout = io.StringIO()
    stderr = io.StringIO()
    try:
        with contextlib.redirect_stdout(stdout), \
                contextlib.redirect_stderr(stderr):
            rc = mod.main()
    finally:
        sys.argv = old_argv
    output = stdout.getvalue() + stderr.getvalue()
    assert rc == 1, (rc, output)
    assert "plugin directory not found" in output, output
    assert str(plugin_dir) not in output, output
    assert "<plugin-dir>" in output, output
PY
then
	ok "redacts plugin directory in failure output"
else
	not_ok "redacts plugin directory in failure output"
fi

if python3 - "$srcdir" <<'PY'
import os
import subprocess
import sys
import tempfile
from pathlib import Path

root = Path(sys.argv[1]).resolve()
home = Path.home()
with tempfile.TemporaryDirectory(
        prefix="xmms-bench-ffmpeg-redact-", dir="/tmp") as temp:
    temp_dir = Path(temp).resolve()
    module_dir = temp_dir / "external-modules"
    fixture_dir = temp_dir / "external-fixtures"
    fixture_dir.mkdir(parents=True)
    module_dir.mkdir(parents=True)
    module_path = module_dir / "libwav.so"
    module_path.write_bytes(b"fake")
    bin_dir = temp_dir / "fake-bin"
    bin_dir.mkdir()
    ffmpeg = bin_dir / "ffmpeg"
    ffmpeg.write_text(
        "#!/bin/sh\n"
        "if [ \"$1\" = \"-version\" ]; then\n"
        "  echo 'ffmpeg version test'\n"
        "  exit 0\n"
        "fi\n"
        f"echo 'cannot open {fixture_dir}/bench.wav' >&2\n"
        f"echo 'module {module_path} checkout {root} home {home}' >&2\n"
        "exit 1\n")
    ffmpeg.chmod(0o755)
    out_dir = temp_dir / "bench-out"
    child = (
        "import importlib.util, sys\n"
        "from pathlib import Path\n"
        "root = Path(sys.argv[1])\n"
        "spec = importlib.util.spec_from_file_location(\n"
        "    'bench_input', root / 'tools' / 'bench-input.py')\n"
        "mod = importlib.util.module_from_spec(spec)\n"
        "spec.loader.exec_module(mod)\n"
        "sys.argv = [\n"
        "    'bench-input.py', 'run', '--fixtures', sys.argv[2],\n"
        "    '--out', sys.argv[3], '--module', 'wav=' + sys.argv[4],\n"
        "    '--modes', 'unpaced', '--reps', '1', '--no-warmup',\n"
        "    '--allow-mismatch',\n"
        "]\n"
        "raise SystemExit(mod.main())\n")
    env = os.environ.copy()
    env["PATH"] = str(bin_dir) + os.pathsep + env.get("PATH", "")
    proc = subprocess.run(
        [sys.executable, "-c", child, str(root), str(fixture_dir),
         str(out_dir), str(module_path)],
        env=env, capture_output=True, text=True)
    output = proc.stdout + proc.stderr
    assert proc.returncode == 1, (proc.returncode, output)
    assert "cannot open" in output, output
    for forbidden in (str(fixture_dir), "external-fixtures",
                      str(module_dir), "external-modules", str(root),
                      str(home), str(temp_dir)):
        assert forbidden not in output, (forbidden, output)
    for marker in ("<fixtures>/bench.wav", "<plugin-dir>/libwav.so",
                   "<checkout>", "<home>"):
        assert marker in output, (marker, output)
PY
then
	ok "redacts FFmpeg failure diagnostics before display"
else
	not_ok "redacts FFmpeg failure diagnostics before display"
fi

if python3 - "$srcdir" <<'PY'
import importlib.util
import sys
import tempfile
from pathlib import Path

root = Path(sys.argv[1]).resolve()
spec = importlib.util.spec_from_file_location(
    "bench_input", root / "tools" / "bench-input.py")
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)
with tempfile.TemporaryDirectory(
        prefix="xmms-bench-shell-redact-", dir="/tmp") as temp:
    temp_dir = Path(temp).resolve()
    fixtures = temp_dir / "O'Brien-private-fixtures"
    fixtures.mkdir()
    fixture = fixtures / "bench.wav"
    fixture.write_text("fake")
    prefixes = sorted(
        [(str(fixtures), "<fixtures>"), (str(temp_dir), "<out>")],
        key=lambda item: len(item[0]), reverse=True)
    try:
        mod.run_checked(
            [
                sys.executable,
                "-c",
                "import sys; print(sys.argv[1]); raise SystemExit(1)",
                str(fixture),
            ],
            prefixes,
            "shell redaction fixture",
        )
    except RuntimeError as exc:
        message = str(exc)
    else:
        raise AssertionError("run_checked did not fail")
    assert "shell redaction fixture failed" in message, message
    for forbidden in (str(fixtures), "O'Brien", "private-fixtures",
                      str(temp_dir)):
        assert forbidden not in message, (forbidden, message)
    assert "<fixtures>/bench.wav" in message, message
PY
then
	ok "redacts failing shell command diagnostics with apostrophe directories"
else
	not_ok "redacts failing shell command diagnostics with apostrophe directories"
fi

if python3 - "$srcdir" <<'PY'
import base64
import contextlib
import importlib.util
import io
import json
import sys
import tempfile
from pathlib import Path

root = Path(sys.argv[1]).resolve()
spec = importlib.util.spec_from_file_location(
    "bench_input", root / "tools" / "bench-input.py")
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)
home = Path.home()
with tempfile.TemporaryDirectory(
        prefix="xmms-bench-explicit-module-", dir="/tmp") as temp:
    temp_dir = Path(temp).resolve()
    private_dir = temp_dir / "private-name" / "external-plugins"
    fixture_dir = temp_dir / "private-fixtures" / "external-fixtures"
    private_dir.mkdir(parents=True)
    fixture_dir.mkdir(parents=True)
    module_path = private_dir / "libffaudio.so"
    module_path.write_bytes(b"fake")
    fixture_path = fixture_dir / "bench.wav"
    reference_path = fixture_dir / "bench.reference.pcm"
    fixture_path.write_bytes(b"fake")
    reference_path.write_bytes(b"fake")
    out = temp_dir / "out.json"

    mod.libxmms_dir = lambda: temp_dir / "libxmms"
    mod.collect_environment = lambda: {
        "cwd": str(root), "home": str(home / "private")}

    def fake_footprint(paths, env, cache, tree=None, snap=None,
                       base_paths=None):
        resolved = str(Path(paths[0]).resolve())
        return {
            "modules": {resolved: {"bytes": 1}},
            "dependency_closure": [{"path": str(private_dir / "dep.so")}],
            "tree": {"path": str(tree)} if tree else None,
            "snap": {"path": str(snap)} if snap else None,
        }

    mod.footprint_for_files = fake_footprint
    old_argv = sys.argv
    try:
        sys.argv = ["bench-input.py", "footprint",
                    "--module", f"ffaudio={module_path}",
                    "--out", str(out)]
        stdout = io.StringIO()
        stderr = io.StringIO()
        with contextlib.redirect_stdout(stdout), \
                contextlib.redirect_stderr(stderr):
            rc = mod.main()
        assert rc == 0, (rc, stdout.getvalue(), stderr.getvalue())
        text = out.read_text()
        data = json.loads(text)
        assert data["modules"]["ffaudio"]["modules"] == {
            "<plugin-dir>/libffaudio.so": {"bytes": 1}}, data
        assert data["modules"]["ffaudio"]["dependency_closure"] == [
            {"path": "<plugin-dir>/dep.so"}], data
        for forbidden in (str(private_dir), "private-name", str(temp_dir),
                          str(home)):
            assert forbidden not in text, (forbidden, text)
        assert "<plugin-dir>/libffaudio.so" in text, text

        sys.argv = ["bench-input.py", "footprint",
                    "--module", f"ffaudio={module_path}"]
        stdout = io.StringIO()
        stderr = io.StringIO()
        with contextlib.redirect_stdout(stdout), \
                contextlib.redirect_stderr(stderr):
            rc = mod.main()
        printed = stdout.getvalue() + stderr.getvalue()
        assert rc == 0, (rc, printed)
        for forbidden in (str(private_dir), "private-name", str(temp_dir),
                          str(home)):
            assert forbidden not in printed, (forbidden, printed)
        assert "<plugin-dir>/libffaudio.so" in printed, printed

        def failing_footprint(paths, env, cache, tree=None, snap=None,
                              base_paths=None):
            raise RuntimeError(f"cannot inspect {paths[0]}")

        mod.footprint_for_files = failing_footprint
        sys.argv = ["bench-input.py", "footprint",
                    "--module", f"ffaudio={module_path}"]
        stdout = io.StringIO()
        stderr = io.StringIO()
        with contextlib.redirect_stdout(stdout), \
                contextlib.redirect_stderr(stderr):
            rc = mod.main()
        failure = stdout.getvalue() + stderr.getvalue()
        assert rc == 1, (rc, failure)
        for forbidden in (str(private_dir), "private-name", str(temp_dir),
                          str(home)):
            assert forbidden not in failure, (forbidden, failure)
        assert "<plugin-dir>/libffaudio.so" in failure, failure

        fixture = {
            "name": "bench.wav",
            "sha256": "0" * 64,
            "documented_sha256": "0" * 64,
            "documented_hash_match": True,
            "license": "synthetic",
            "bytes": 1,
            "path": str(fixture_path),
            "reference_pcm": {"path": str(reference_path)},
        }
        mod.ensure_fixtures = lambda directory, force=False, allow_mismatch=False, prefixes=None: {
            "wav": fixture}
        mod.build_helper = lambda out_dir, prefixes=None: root / "build" / "bench-input"
        mod.collect_environment = lambda: {
            "cwd": str(root), "home": str(home / "private")}

        def helper_text():
            return json.dumps({
                "ok": False,
                "module": str(module_path),
                "file": str(fixture_path),
                "error": f"cannot load {module_path} from {fixture_path}",
            })

        def redact_with_env(text, env):
            for line in env.get("XMMS_BENCH_REDACT", "").splitlines():
                old, new = line.split("\t")
                text = text.replace(
                    base64.b64decode(old).decode(),
                    base64.b64decode(new).decode())
            return text

        seen_envs = []
        intermediate_results = []

        def fake_run(command, env=None, stdout=None, stderr=None,
                     timeout=None):
            seen_envs.append(dict(env or {}))
            result_path = Path(command[command.index("--json") + 1])
            unredacted = helper_text()
            intermediate_results.append(
                redact_with_env(unredacted, env or {}))
            result_path.write_text(unredacted)
            payload = (
                f"log {module_path} {fixture_path} {fixture_dir}\n".encode())

            class Completed:
                returncode = 1

            if hasattr(stdout, "write"):
                stdout.write(payload)
                Completed.stdout = b""
            else:
                Completed.stdout = payload
            return Completed()

        mod.subprocess.run = fake_run
        run_out = temp_dir / "run-out"
        (run_out / "homes").mkdir(parents=True)
        prefixes = mod.redaction_prefixes(
            run_out, [], [f"wav={module_path}"], fixtures_dir=fixture_dir)
        trial_id = "0001-wav-wav-unpaced-none-measured-1"
        raw = mod.run_one(
            root / "build" / "bench-input", run_out, trial_id,
            "wav", str(module_path), "wav", fixture, "unpaced", "none",
            {}, None, {}, prefixes=prefixes, timeout=10)
        initial_text = (run_out / "raw" / f"{trial_id}.json").read_text()
        initial_log = (run_out / "logs" / f"{trial_id}.log").read_text()
        assert "log " in initial_log, initial_log
        for text in (intermediate_results[-1], initial_text, json.dumps(raw),
                     initial_log):
            for forbidden in (str(private_dir), "private-name",
                              str(fixture_dir), "private-fixtures",
                              str(temp_dir), str(home)):
                assert forbidden not in text, (forbidden, text)
            assert "<plugin-dir>/libffaudio.so" in text, text
            assert "<fixtures>/bench.wav" in text, text
        assert "<out>" in initial_text, initial_text

        sys.argv = [
            "bench-input.py", "run",
            "--fixtures", str(fixture_dir),
            "--out", str(run_out),
            "--module", f"wav={module_path}",
            "--modes", "unpaced", "--reps", "1", "--no-warmup",
        ]
        stdout = io.StringIO()
        stderr = io.StringIO()
        with contextlib.redirect_stdout(stdout), \
                contextlib.redirect_stderr(stderr):
            rc = mod.main()
        failure = stdout.getvalue() + stderr.getvalue()
        assert rc == 1, (rc, failure)
        decoded = {}
        for line in seen_envs[-1].get("XMMS_BENCH_REDACT", "").splitlines():
            old, new = line.split("\t")
            decoded[base64.b64decode(old).decode()] = \
                base64.b64decode(new).decode()
        assert decoded.get(str(private_dir)) == "<plugin-dir>", decoded
        assert decoded.get(str(fixture_dir)) == "<fixtures>", decoded
        assert decoded.get(str(run_out.resolve())) == "<out>", decoded
        raw_files = list((run_out / "raw").glob("*.json"))
        assert raw_files, list(run_out.rglob("*"))
        final_text = raw_files[0].read_text()
        final_log_path = run_out / "logs" / f"{trial_id}.log"
        assert final_log_path.exists(), list(run_out.rglob("*"))
        final_log = final_log_path.read_text()
        for text in (intermediate_results[-1], final_text, failure, final_log):
            for forbidden in (str(private_dir), "private-name",
                              str(fixture_dir), "private-fixtures",
                              str(temp_dir), str(home)):
                assert forbidden not in text, (forbidden, text)
            assert "<plugin-dir>/libffaudio.so" in text, text
            assert "<fixtures>/bench.wav" in text, text
    finally:
        sys.argv = old_argv
PY
then
	ok "redacts explicit module paths in footprint and run failures"
else
	not_ok "redacts explicit module paths in footprint and run failures"
fi

if python3 - "$srcdir" <<'PY'
import base64
import json
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

root = Path(sys.argv[1]).resolve()
cc = shutil.which("cc")
pkg_config = shutil.which("pkg-config")
if not cc or not pkg_config or subprocess.run(
        [pkg_config, "--exists", "gtk4"]).returncode != 0:
    raise SystemExit(0)
with tempfile.TemporaryDirectory(
        prefix="xmms-bench-report-redact-", dir="/tmp") as temp:
    temp_dir = Path(temp).resolve()
    source = temp_dir / "main.c"
    source.write_text(
        '#include <glib.h>\n'
        '#include "bench-input-report.h"\n'
        'int main(int argc, char **argv)\n'
        '{\n'
        '\t(void) argc;\n'
        '\tInputCapture capture = { 0 };\n'
        '\tGByteArray pcm = { 0 };\n'
        '\tcapture.pcm = &pcm;\n'
        '\tcapture.format = FMT_S16_NE;\n'
        '\tBenchReport report = {\n'
        '\t\t.module = argv[1], .file = argv[2], .mode = "unpaced",\n'
        '\t\t.description = argv[3], .title = (gchar *) argv[3],\n'
        '\t\t.error = argv[4], .json_path = argv[5],\n'
        '\t\t.capture = &capture, .ok = TRUE,\n'
        '\t};\n'
        '\treturn bench_report_write(&report) ? 0 : 1;\n'
        '}\n')
    exe = temp_dir / "report"
    cflags = subprocess.run(
        [pkg_config, "--cflags", "gtk4"], capture_output=True, text=True,
        check=True).stdout.split()
    libs = subprocess.run(
        [pkg_config, "--libs", "gtk4"], capture_output=True, text=True,
        check=True).stdout.split()
    subprocess.run([
        cc, "-O0", f"-I{root}", f"-I{root / 'xmms'}",
        f"-I{root / 'libxmms'}", f"-I{root / 'tests'}",
        f"-I{root / 'tools'}", *cflags, str(source),
        str(root / "tools" / "bench-input-report.c"), "-o", str(exe),
        *libs, "-lm",
    ], check=True)
    plugin_dir = temp_dir / "private-plugins"
    out_dir = temp_dir / "out"
    out_dir.mkdir()
    home = Path.home()
    module_path = str(plugin_dir / "libfake.so")
    input_path = str(home / "private" / "input.wav")
    description = str(home / "description")
    error = str(root / "error")
    result_path = out_dir / "trial.result.json"
    prefixes = [
        (str(root), "<checkout>"),
        (str(home), "<home>"),
        (str(out_dir), "<out>"),
        (str(plugin_dir), "<plugin-dir>"),
    ]

    def encode(text):
        return base64.b64encode(text.encode()).decode("ascii")

    env = os.environ.copy()
    env["XMMS_BENCH_REDACT"] = "\n".join(
        f"{encode(old)}\t{encode(new)}" for old, new in prefixes)
    subprocess.run([
        str(exe), module_path, input_path, description, error,
        str(result_path),
    ], env=env, check=True)
    text = result_path.read_text()
    data = json.loads(text)
    assert data["module"] == "<plugin-dir>/libfake.so", data
    assert data["file"] == "<home>/private/input.wav", data
    assert data["description"] == "<home>/description", data
    assert data["error"] == "<checkout>/error", data
    for forbidden in (str(root), str(home), "/home/", str(out_dir),
                      str(plugin_dir)):
        assert forbidden not in text, forbidden
PY
then
	ok "redacts intermediate helper result files"
else
	not_ok "redacts intermediate helper result files"
fi

python3 - "$srcdir/tools/nightly-audio-stress.py" "$stress_dir" <<'PY' || failures=$((failures + 1))
import importlib.util
import os
import signal
import subprocess
import sys
import time
from pathlib import Path

sys.dont_write_bytecode = True
tool = Path(sys.argv[1])
stress_dir = Path(sys.argv[2])
spec = importlib.util.spec_from_file_location("nightly_audio_stress", tool)
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)

in_memory = stress_dir / "interrupt-in-memory"
in_memory.mkdir()
pidfile = in_memory / "child.pid"
logfile = in_memory / "command.log"
active = []
original_select = module.select.select


def interrupt_select(*args, **kwargs):
    deadline = time.monotonic() + 5
    while not pidfile.exists():
        if time.monotonic() >= deadline:
            raise AssertionError("child did not start before interruption")
        time.sleep(0.01)
    raise SystemExit(143)


module.select.select = interrupt_select
try:
    try:
        module.run_command(
            [
                sys.executable,
                "-c",
                "import os, sys, time; "
                "tmp = sys.argv[1] + '.tmp'; "
                "open(tmp, 'w').write(str(os.getpid())); "
                "os.replace(tmp, sys.argv[1]); "
                "time.sleep(60)",
                str(pidfile),
            ],
            os.environ.copy(),
            logfile,
            1024,
            30,
            active,
        )
    except SystemExit as exc:
        assert exc.code == 143, exc.code
    else:
        raise AssertionError("interruption did not propagate")
finally:
    module.select.select = original_select

assert active == [], active
child_pid = int(pidfile.read_text(encoding="ascii"))
try:
    os.kill(child_pid, 0)
except ProcessLookupError:
    pass
else:
    try:
        os.kill(child_pid, signal.SIGKILL)
    finally:
        raise AssertionError(f"child {child_pid} survived interruption")

integration = stress_dir / "interrupt-integration"
fake_bin = integration / "fake-bin"
integration_tmp = integration / "tmp"
integration_out = integration / "out"
fake_bin.mkdir(parents=True)
integration_tmp.mkdir()
setup_pidfile = integration / "meson.pid"
meson = fake_bin / "meson"
meson.write_text(
    "#!/bin/sh\n"
    "if [ \"$1\" = \"setup\" ]; then\n"
    "  mkdir -p \"$2\" || exit 1\n"
    "  printf '%s\\n' $$ > \"$XMMS_INTERRUPT_PIDFILE.tmp\"\n"
    "  mv \"$XMMS_INTERRUPT_PIDFILE.tmp\" \"$XMMS_INTERRUPT_PIDFILE\"\n"
    "  sleep 60\n"
    "fi\n"
    "exit 0\n",
    encoding="utf-8",
)
meson.chmod(0o755)
env = os.environ.copy()
env["PATH"] = f"{fake_bin}:{env.get('PATH', '')}"
env["TMPDIR"] = str(integration_tmp)
env["XMMS_INTERRUPT_PIDFILE"] = str(setup_pidfile)
proc = subprocess.Popen(
    [
        sys.executable,
        str(tool),
        "--out-dir",
        str(integration_out),
        "--rounds",
        "1",
        "--sanitizers",
        "asan",
        "--budget-seconds",
        "60",
        "--per-command-seconds",
        "30",
        "--max-log-bytes",
        "1024",
        "--max-output-bytes",
        "1048576",
    ],
    env=env,
    stdout=subprocess.DEVNULL,
    stderr=subprocess.DEVNULL,
)
try:
    deadline = time.monotonic() + 10
    while not setup_pidfile.exists():
        if proc.poll() is not None:
            raise AssertionError(
                f"stress exited early with {proc.returncode} before setup started"
            )
        if time.monotonic() >= deadline:
            raise AssertionError("stress setup child did not start")
        time.sleep(0.01)
    proc.send_signal(signal.SIGTERM)
    returncode = proc.wait(timeout=10)
    assert returncode == 128 + signal.SIGTERM, returncode
finally:
    if proc.poll() is None:
        proc.kill()
        proc.wait(timeout=5)
setup_pid = int(setup_pidfile.read_text(encoding="ascii"))
deadline = time.monotonic() + 3
while True:
    try:
        os.killpg(setup_pid, 0)
    except ProcessLookupError:
        break
    if time.monotonic() >= deadline:
        try:
            os.killpg(setup_pid, signal.SIGKILL)
        finally:
            raise AssertionError(
                f"process group {setup_pid} survived interruption"
            )
    time.sleep(0.01)
assert not any(integration_tmp.iterdir()), list(integration_tmp.iterdir())
print("ok - interruption terminates active child process group and cleans temp state")

leader_exit = stress_dir / "leader-exit-interrupt"
leader_exit.mkdir()
descendant_pidfile = leader_exit / "descendant.pid"
leader_log = leader_exit / "command.log"
leader_active = []
original_select = module.select.select


def interrupt_after_leader_exit(*args, **kwargs):
    deadline = time.monotonic() + 5
    while not descendant_pidfile.exists():
        if time.monotonic() >= deadline:
            raise AssertionError("descendant did not start before interruption")
        time.sleep(0.01)
    time.sleep(0.2)
    raise SystemExit(143)


module.select.select = interrupt_after_leader_exit
try:
    try:
        module.run_command(
            [
                sys.executable,
                "-c",
                "import os, subprocess, sys; "
                "child = subprocess.Popen([sys.executable, '-c', "
                "'import time; time.sleep(60)']); "
                "tmp = sys.argv[1] + '.tmp'; "
                "open(tmp, 'w').write(str(child.pid)); "
                "os.replace(tmp, sys.argv[1]); "
                "os._exit(0)",
                str(descendant_pidfile),
            ],
            os.environ.copy(),
            leader_log,
            1024,
            30,
            leader_active,
        )
    except SystemExit as exc:
        assert exc.code == 143, exc.code
    else:
        raise AssertionError("interruption did not propagate")
finally:
    module.select.select = original_select

assert leader_active == [], leader_active
descendant_pid = int(descendant_pidfile.read_text(encoding="ascii"))
deadline = time.monotonic() + 3
while True:
    try:
        os.kill(descendant_pid, 0)
    except ProcessLookupError:
        break
    if time.monotonic() >= deadline:
        try:
            os.kill(descendant_pid, signal.SIGKILL)
        finally:
            raise AssertionError(
                f"descendant {descendant_pid} survived leader-exit interruption"
            )
    time.sleep(0.01)
print("ok - interruption cleans descendants after the leader already exited")

term_ignoring = stress_dir / "term-ignoring"
term_ignoring.mkdir()
ignoring_pidfile = term_ignoring / "descendant.pid"
ignoring_ready = term_ignoring / "descendant.ready"
child_code = (
    "import os, signal, sys, time\n"
    "signal.signal(signal.SIGTERM, signal.SIG_IGN)\n"
    "tmp = sys.argv[1] + '.tmp'\n"
    "open(tmp, 'w').write(str(os.getpid()))\n"
    "os.replace(tmp, sys.argv[1])\n"
    "open(sys.argv[2], 'w').write('ready')\n"
    "time.sleep(60)\n")
leader_code = (
    "import subprocess, sys, time\n"
    "subprocess.Popen([sys.executable, '-c', sys.argv[1], "
    "sys.argv[2], sys.argv[3]])\n"
    "time.sleep(60)\n")
term_leader = subprocess.Popen(
    [
        sys.executable,
        "-c",
        leader_code,
        child_code,
        str(ignoring_pidfile),
        str(ignoring_ready),
    ],
    start_new_session=True,
    stdout=subprocess.DEVNULL,
    stderr=subprocess.DEVNULL,
)
original_term_grace = module.TERM_GRACE_SECONDS
original_os = module.os
try:
    deadline = time.monotonic() + 5
    while not ignoring_ready.exists():
        if term_leader.poll() is not None:
            raise AssertionError(
                f"leader exited early with {term_leader.returncode}"
            )
        if time.monotonic() >= deadline:
            raise AssertionError("term-ignoring descendant did not start")
        time.sleep(0.01)
    ignoring_pid = int(ignoring_pidfile.read_text(encoding="ascii"))
    sent_signals = []

    class OsProxy:
        def __getattr__(self, name):
            return getattr(os, name)

        def killpg(self, pgid, sig):
            sent_signals.append(sig)
            return os.killpg(pgid, sig)

    module.os = OsProxy()
    try:
        module.TERM_GRACE_SECONDS = 0.5
        module.terminate_group(term_leader)
    finally:
        module.os = original_os
    assert signal.SIGTERM in sent_signals, sent_signals
    assert signal.SIGKILL in sent_signals, sent_signals
    assert term_leader.returncode is not None, term_leader.returncode
    assert not module.process_group_exists(term_leader.pid), term_leader.pid
    try:
        os.kill(ignoring_pid, 0)
    except ProcessLookupError:
        pass
    else:
        try:
            os.kill(ignoring_pid, signal.SIGKILL)
        finally:
            raise AssertionError(
                f"term-ignoring descendant {ignoring_pid} survived cleanup"
            )
finally:
    module.os = original_os
    module.TERM_GRACE_SECONDS = original_term_grace
    if module.process_group_exists(term_leader.pid):
        try:
            os.killpg(term_leader.pid, signal.SIGKILL)
        except ProcessLookupError:
            pass
    if term_leader.poll() is None:
        term_leader.wait(timeout=5)
print("ok - process group cleanup escalates to SIGKILL for term-ignoring descendants")
PY

# Compiler caches are keyed by commit and saved before tests so a retried
# flaky job restores the build objects from the same commit.
require_text .github/workflows/nightly.yml 'Restore GCC compiler cache' \
	'restores the GCC nightly compiler cache'
require_text .github/workflows/nightly.yml 'Restore Clang compiler cache' \
	'restores the Clang nightly compiler cache'
require_text .github/workflows/nightly.yml 'actions/cache/restore@0057852bfaa89a56745cba8c7296529d2fc39830' \
	'uses the restore-only cache action so saves happen before tests'
require_text .github/workflows/nightly.yml 'actions/cache/save@0057852bfaa89a56745cba8c7296529d2fc39830' \
	'saves compiler caches explicitly after a successful build'
require_text .github/workflows/nightly.yml 'key: ${{ runner.os }}-gcc-ccache-${{ github.sha }}-v1' \
	'keys the GCC cache by commit for retries'
require_text .github/workflows/nightly.yml 'key: ${{ runner.os }}-clang-ccache-${{ github.sha }}-v1' \
	'keys the Clang cache by commit for retries'
require_text .github/workflows/nightly.yml "if: steps.ccache.outputs.cache-hit != 'true'" \
	'only saves a cache when the exact commit cache is absent'
require_text .github/workflows/nightly.yml 'CCACHE_MAXSIZE: 1G' \
	'bounds each compiler cache entry'
require_text .github/workflows/nightly.yml 'ccache \' \
	'installs ccache for the GCC nightly build'

# Weekly cache pruning enforces the repository cache budget while preserving
# the newest compiler-cache entries and the shared uv cache.
require_text .github/workflows/cache-cleanup.yml "cron: '17 4 * * 0'" \
	'schedules weekly Actions cache pruning'
require_text .github/workflows/cache-cleanup.yml 'workflow_dispatch:' \
	'offers a manual cache pruning trigger'
require_text .github/workflows/cache-cleanup.yml 'actions: write' \
	'grants only the cache-pruning workflow actions write access'
require_absent_text .github/workflows/cache-cleanup.yml 'contents: write' \
	'keeps contents read-only in the cache-pruning workflow'
require_text .github/workflows/cache-cleanup.yml 'python3 tools/prune-actions-caches.py' \
	'runs the cache-pruning script'
require_text .github/workflows/cache-cleanup.yml '--max-bytes 9663676416' \
	'targets 9 GiB to leave headroom below the 10 GB repository limit'
require_absent_text .github/workflows/cache-cleanup.yml '--all' \
	'never deletes every cache with gh cache delete --all'
require_text docs/TESTING.md 'tools/prune-actions-caches.py' \
	'documents the weekly Actions cache pruning script'

if python3 - "$srcdir" <<'PY'
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

root = Path(sys.argv[1]).resolve()
script = root / "tools" / "prune-actions-caches.py"
caches = [
    {
        "id": 1,
        "key": "Linux-uv-cache-lock-v1",
        "ref": "refs/heads/main",
        "sizeInBytes": 500,
        "createdAt": "2026-01-01T00:00:00Z",
        "lastAccessedAt": "2026-01-10T00:00:00Z",
    },
    {
        "id": 2,
        "key": "Linux-gcc-ccache-old-v1",
        "ref": "refs/heads/main",
        "sizeInBytes": 400,
        "createdAt": "2026-01-01T00:00:00Z",
        "lastAccessedAt": "2026-01-01T00:00:00Z",
    },
    {
        "id": 3,
        "key": "Linux-gcc-ccache-mid-v1",
        "ref": "refs/heads/main",
        "sizeInBytes": 400,
        "createdAt": "2026-01-02T00:00:00Z",
        "lastAccessedAt": "2026-01-02T00:00:00Z",
    },
    {
        "id": 4,
        "key": "Linux-gcc-ccache-new-v1",
        "ref": "refs/heads/main",
        "sizeInBytes": 400,
        "createdAt": "2026-01-03T00:00:00Z",
        "lastAccessedAt": "2026-01-03T00:00:00Z",
    },
    {
        "id": 5,
        "key": "Linux-clang-ccache-old-v1",
        "ref": "refs/heads/main",
        "sizeInBytes": 300,
        "createdAt": "2026-01-01T00:00:00Z",
        "lastAccessedAt": "2026-01-01T00:00:00Z",
    },
    {
        "id": 6,
        "key": "Linux-clang-ccache-new-v1",
        "ref": "refs/heads/main",
        "sizeInBytes": 300,
        "createdAt": "2026-01-02T00:00:00Z",
        "lastAccessedAt": "2026-01-02T00:00:00Z",
    },
]


def run_plan(payload, *extra, env=None):
    with tempfile.TemporaryDirectory(
            prefix="xmms-cache-cleanup-", dir="/tmp") as temp:
        fixture = Path(temp) / "caches.json"
        fixture.write_text(json.dumps(payload), encoding="utf-8")
        return subprocess.run(
            [
                sys.executable,
                str(script),
                "--input",
                str(fixture),
                "--json",
                *extra,
            ],
            capture_output=True,
            text=True,
            env=env,
            check=False,
        )


dry = run_plan(caches, "--dry-run", "--max-bytes", "10000",
               "--keep-per-family", "2")
assert dry.returncode == 0, (dry.returncode, dry.stderr)
plan = json.loads(dry.stdout)
assert [item["id"] for item in plan["deleted"]] == [2], plan
assert plan["retainedBytes"] == 1900, plan
assert plan["reclaimBytes"] == 400, plan
assert plan["dryRun"] is True, plan
assert plan["failures"] == [], plan

budget_caches = [
    {
        "id": 11,
        "key": "Linux-uv-cache-lock-v1",
        "sizeInBytes": 1000,
        "createdAt": "2026-01-01T00:00:00Z",
        "lastAccessedAt": "2026-01-05T00:00:00Z",
    },
    {
        "id": 12,
        "key": "Linux-gcc-ccache-a-v1",
        "sizeInBytes": 100,
        "createdAt": "2026-01-01T00:00:00Z",
        "lastAccessedAt": "2026-01-10T00:00:00Z",
    },
    {
        "id": 13,
        "key": "Linux-gcc-ccache-b-v1",
        "sizeInBytes": 100,
        "createdAt": "2026-01-02T00:00:00Z",
        "lastAccessedAt": "2026-01-09T00:00:00Z",
    },
    {
        "id": 14,
        "key": "Linux-gcc-ccache-c-v1",
        "sizeInBytes": 300,
        "createdAt": "2025-12-01T00:00:00Z",
        "lastAccessedAt": "2025-12-01T00:00:00Z",
    },
    {
        "id": 15,
        "key": "Linux-clang-ccache-a-v1",
        "sizeInBytes": 400,
        "createdAt": "2026-01-01T00:00:00Z",
        "lastAccessedAt": "2026-01-01T00:00:00Z",
    },
]
budget = run_plan(budget_caches, "--dry-run", "--max-bytes", "1200",
                  "--keep-per-family", "2")
assert budget.returncode == 0, (budget.returncode, budget.stderr)
budget_plan = json.loads(budget.stdout)
assert [item["id"] for item in budget_plan["deleted"]] == [14, 15], budget_plan
assert budget_plan["retainedBytes"] == 1200, budget_plan
assert budget_plan["retainedBytes"] <= 1200, budget_plan

with tempfile.TemporaryDirectory(
        prefix="xmms-cache-delete-", dir="/tmp") as temp:
    temp_dir = Path(temp)
    fixture = temp_dir / "caches.json"
    fixture.write_text(json.dumps(budget_caches), encoding="utf-8")
    log = temp_dir / "deleted.log"
    fake_bin = temp_dir / "bin"
    fake_bin.mkdir()
    gh = fake_bin / "gh"
    gh.write_text(
        "#!/bin/sh\n"
        "printf '%s\\n' \"$*\" >> \"$GH_DELETE_LOG\"\n"
        "exit 0\n",
        encoding="utf-8",
    )
    gh.chmod(0o755)
    env = os.environ.copy()
    env["PATH"] = f"{fake_bin}{os.pathsep}{env.get('PATH', '')}"
    env["GH_DELETE_LOG"] = str(log)
    env["GH_REPO"] = "example/project"
    deleted = subprocess.run(
        [
            sys.executable,
            str(script),
            "--input",
            str(fixture),
            "--max-bytes",
            "1200",
            "--keep-per-family",
            "2",
        ],
        capture_output=True,
        text=True,
        env=env,
        check=False,
    )
    assert deleted.returncode == 0, (deleted.returncode, deleted.stderr)
    calls = log.read_text(encoding="utf-8").splitlines()
    assert calls == [
        "cache delete 14 --repo example/project",
        "cache delete 15 --repo example/project",
    ], calls
print("ok - prunes stale compiler caches and enforces the cache budget")
PY
then
	:
else
	not_ok "prunes stale compiler caches and enforces the cache budget"
fi

if [ "$failures" -ne 0 ]; then
	echo "$failures nightly workflow checks failed" >&2
	exit 1
fi
