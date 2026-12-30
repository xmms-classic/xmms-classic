#!/bin/sh
# Contract tests for tools/verification-metrics.py: local result files,
# parallel workers, retries, cancellations, slow tests, failure signatures,
# quarantine expiry, overnight regressions, baseline comparison, explicit
# missing data and the ci-steps JSON/summary integration.
set -eu

srcdir=$(CDPATH='' cd -- "${1:-.}" && pwd -P)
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

require_absent_out()
{
	if printf '%s\n' "$1" | grep -Fq -- "$2"; then
		not_ok "$3 (unexpected: $2)"
		printf '%s\n' "$1" >&2
		return 1
	fi
	ok "$3"
	return 0
}

if ! command -v python3 >/dev/null 2>&1; then
	ok "reports local slow tests, phases and rerun history (skipped: python3 not available)"
	ok "tracks active and expired quarantine entries (skipped: python3 not available)"
	ok "reads the expected-inventory quarantine mapping (skipped: python3 not available)"
	ok "shows parallel workers without summing their durations (skipped: python3 not available)"
	ok "tracks first failures, retries, time to green and cancellations separately (skipped: python3 not available)"
	ok "reports overnight regressions and missing nightly data (skipped: python3 not available)"
	ok "compares against a baseline and states missing metrics (skipped: python3 not available)"
	ok "keeps missing job metadata explicit and supports strict mode (skipped: python3 not available)"
	ok "writes report JSON, result copies and a metrics summary from ci-steps (skipped: python3 not available)"
	exit "$failures"
fi

if test ! -f "$metrics"; then
	not_ok "includes tools/verification-metrics.py"
	exit 1
fi
ok "includes tools/verification-metrics.py"

dir=$(mktemp -d "${TMPDIR:-/tmp}/xmms-metrics-test.XXXXXX")
trap 'rm -rf "$dir"' EXIT HUP INT TERM

# Github fixtures: parallel workers, a retried failed worker, and cancellation.
cat > "$dir/parallel.json" <<'EOF'
{"id":101,"name":"Release gates","run_attempt":1,"event":"pull_request","head_sha":"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa","head_branch":"feature/parallel","status":"completed","conclusion":"success","created_at":"2026-12-30T10:00:00Z","updated_at":"2026-12-30T10:03:20Z","jobs":[
{"id":1,"name":"C lint (noble pinned image)","status":"completed","conclusion":"success","started_at":"2026-12-30T10:00:10Z","completed_at":"2026-12-30T10:01:10Z","steps":[]},
{"id":2,"name":"Offline archive (ubuntu-24.04)","status":"completed","conclusion":"success","started_at":"2026-12-30T10:00:12Z","completed_at":"2026-12-30T10:01:52Z","steps":[]},
{"id":3,"name":"Meson build with Clang (ubuntu-24.04)","status":"completed","conclusion":"success","started_at":"2026-12-30T10:00:15Z","completed_at":"2026-12-30T10:03:10Z","steps":[{"name":"Test suite","status":"completed","conclusion":"success","started_at":"2026-12-30T10:02:30Z","completed_at":"2026-12-30T10:03:10Z"}]},
{"id":4,"name":"gates (noble pinned image)","status":"completed","conclusion":"success","started_at":"2026-12-30T10:03:15Z","completed_at":"2026-12-30T10:03:20Z","steps":[]}
]}
EOF
cat > "$dir/retry.json" <<'EOF'
[
{"id":102,"name":"Release gates","run_attempt":1,"event":"pull_request","head_sha":"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb","head_branch":"feature/retry","status":"completed","conclusion":"failure","created_at":"2026-12-30T11:00:00Z","updated_at":"2026-12-30T11:03:30Z","jobs":[
{"id":11,"name":"Meson build with Clang (ubuntu-24.04)","status":"completed","conclusion":"failure","started_at":"2026-12-30T11:00:10Z","completed_at":"2026-12-30T11:03:20Z","steps":[{"name":"Test suite","status":"completed","conclusion":"failure","started_at":"2026-12-30T11:02:00Z","completed_at":"2026-12-30T11:03:20Z"}]},
{"id":12,"name":"gates (noble pinned image)","status":"completed","conclusion":"failure","started_at":"2026-12-30T11:03:25Z","completed_at":"2026-12-30T11:03:30Z","steps":[]}
]},
{"id":102,"name":"Release gates","run_attempt":2,"event":"pull_request","head_sha":"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb","head_branch":"feature/retry","status":"completed","conclusion":"success","created_at":"2026-12-30T11:05:00Z","updated_at":"2026-12-30T11:08:30Z","jobs":[
{"id":21,"name":"Meson build with Clang (ubuntu-24.04)","status":"completed","conclusion":"success","started_at":"2026-12-30T11:05:10Z","completed_at":"2026-12-30T11:08:20Z","steps":[{"name":"Test suite","status":"completed","conclusion":"success","started_at":"2026-12-30T11:07:00Z","completed_at":"2026-12-30T11:08:20Z"}]},
{"id":22,"name":"gates (noble pinned image)","status":"completed","conclusion":"success","started_at":"2026-12-30T11:08:25Z","completed_at":"2026-12-30T11:08:30Z","steps":[]}
]}
]
EOF
cat > "$dir/cancel.json" <<'EOF'
{"id":103,"name":"Release gates","run_attempt":1,"event":"pull_request","head_sha":"cccccccccccccccccccccccccccccccccccccccc","head_branch":"feature/cancel","status":"completed","conclusion":"cancelled","created_at":"2026-12-30T12:00:00Z","updated_at":"2026-12-30T12:03:15Z","jobs":[
{"id":31,"name":"C lint (noble pinned image)","status":"completed","conclusion":"success","started_at":"2026-12-30T12:00:10Z","completed_at":"2026-12-30T12:02:00Z","steps":[]},
{"id":32,"name":"Meson build with Clang (ubuntu-24.04)","status":"completed","conclusion":"cancelled","started_at":"2026-12-30T12:00:12Z","completed_at":"2026-12-30T12:03:10Z","steps":[{"name":"Test suite","status":"completed","conclusion":"cancelled"}]},
{"id":33,"name":"gates (noble pinned image)","status":"completed","conclusion":"cancelled","started_at":"2026-12-30T12:03:11Z","completed_at":"2026-12-30T12:03:15Z","steps":[]}
]}
EOF

# Parallel workers, retry and cancellation report.
rc=0
out=$(python3 "$metrics" --required-workflow "Release gates" \
	--github "$dir/parallel.json" --github "$dir/retry.json" \
	--github "$dir/cancel.json" 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	require_out "$out" 'parallel_workers=3 max_concurrency=3' 'shows parallel workers' &&
	require_out "$out" 'worker times listed, not summed' 'does not sum parallel worker times' &&
	require_out "$out" 'first_attempt_seconds=200.0s' 'uses wall-clock required result time' &&
	require_out "$out" 'queue_seconds=10.0s' 'reports queue time separately' &&
	require_out "$out" 'first failure: Release gates / Meson build with Clang (ubuntu-24.04) / Test suite' 'shows first failure job and step' &&
	require_out "$out" 'retries=1 green=True' 'shows retry and later green result' &&
	require_out "$out" 'time_to_green_seconds=510.0s' 'includes retry wait in time to green' &&
	require_out "$out" 'first attempt failures: 1 of 2 known' 'reports first-attempt failure rate' &&
	require_out "$out" 'cancellations separately: 2 events in 1 revisions' 'reports cancellations separately' &&
	require_out "$out" 'first_attempt_seconds=unknown' 'keeps cancelled required-result time unknown' &&
	require_out "$out" 'player-only sample size (completed first attempts): 2' 'excludes cancellations from completed sample' &&
	require_out "$out" 'player-only median first-attempt required-result time: 200.0s' 'reports player-only median' &&
	require_out "$out" 'player-only p95 first-attempt required-result time: 210.0s' 'reports player-only p95' &&
	require_out "$out" 'time to green sample=2 median=200.0s' 'reports time-to-green median' &&
	require_out "$out" 'quarantine: unknown' 'states missing quarantine manifest' &&
	require_out "$out" 'overnight regressions: unknown' 'states missing nightly data'; then
	ok "tracks first failures, retries, time to green and cancellations separately"
	ok "shows parallel workers without summing their durations"
	ok "reports overnight regressions and missing nightly data"
else
	not_ok "tracks first failures, retries, time to green and cancellations separately (rc $rc)"
	not_ok "shows parallel workers without summing their durations"
	not_ok "states missing data explicitly"
fi

# Local result files, reruns, slow tests and quarantine expiry.
mkdir -p "$dir/local/results" "$dir/localretry/results"
cat > "$dir/local/phases.log" <<'EOF'
2026-12-30T10:00:00Z phase=setup status=done elapsed=5s
2026-12-30T10:00:05Z phase=build status=done elapsed=20s
2026-12-30T10:00:25Z phase=tests status=done elapsed=30s
EOF
cat > "$dir/local/results/testlog.json" <<'EOF'
{"name":"ui+integration - xmms-classic:test-slow","stdout":"not ok /drag/case\n","stderr":"got 1175,20 360x360 want 40,30 360x360\n","result":"FAIL","duration":12.5}
{"name":"unit - xmms-classic:test-fast","stdout":"ok 1 /fast\n","stderr":"","result":"OK","duration":1.2}
EOF
cat > "$dir/local/report.json" <<'EOF'
{"label":"test selection pr","status":"FAIL","phase":"tests","elapsed":30.0,"current_failures":[{"kind":"assertion","phase":"tests","test":"test-slow","case":"/drag/case","detail":"not ok /drag/case","assertion":"got 1175,20 360x360 want 40,30 360x360","expected":"40,30 360x360","observed":"1175,20 360x360","status":"FAIL","duration":12.5,"source":"/tmp/x"}],"previous_failures":[]}
EOF
cat > "$dir/localretry/phases.log" <<'EOF'
2026-12-30T10:10:00Z phase=tests status=done elapsed=30s
EOF
cat > "$dir/localretry/results/testlog.json" <<'EOF'
{"name":"ui+integration - xmms-classic:test-slow","stdout":"ok 1 /drag/case\n","stderr":"","result":"OK","duration":2.0}
EOF
cat > "$dir/localretry/report.json" <<'EOF'
{"label":"test selection retry","status":"PASS","phase":"tests","elapsed":30.0,"current_failures":[],"previous_failures":[{"kind":"assertion","phase":"tests","test":"test-slow","case":"/drag/case","detail":"not ok /drag/case","assertion":"got 1175,20 360x360 want 40,30 360x360","status":"FAIL","duration":12.5,"source":"/tmp/x"}]}
EOF
cat > "$dir/quarantine.json" <<'EOF'
{"quarantined":[
{"test":"test-slow","case":"/drag/case","issue":"xmms-classic-9fbp.10","owner":"ci","expires":"2027-01-15","reason":"intermittent drag"},
{"test":"test-other","issue":"xmms-classic-9fbp.11","owner":"ci","expires":"2026-12-01","reason":"expired"}
]}
EOF
rc=0
out=$(python3 "$metrics" --local-dir "$dir/local" \
	--local-dir "$dir/localretry" --quarantine "$dir/quarantine.json" \
	--now 2026-12-31 --json-output "$dir/local.json" 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	require_out "$out" 'test-slow: median=2.0s p95=12.5s max=12.5s samples=2' 'reports slow test samples' &&
	require_out "$out" 'test-fast: median=1.2s p95=1.2s max=1.2s samples=1' 'reports second slow test' &&
	require_out "$out" 'local phase total: 55.0s' 'sums sequential local phases' &&
	require_out "$out" 'reruns: 1 reports preserved first failures; later_success=1' 'tracks local rerun history' &&
	require_out "$out" 'first failure: test-slow /drag/case assertion: got 1175,20 360x360 want 40,30 360x360 later=PASS' 'preserves first failure details' &&
	require_out "$out" 'quarantined active failures: 1' 'matches active quarantine' &&
	require_out "$out" 'expired quarantine failures: 0' 'keeps expired unmatched entries visible' &&
	require_out "$out" 'test-other case=* expires=2026-12-01 status=expired' 'marks expired quarantine entry'; then
	ok "reports local slow tests, phases and rerun history"
	ok "tracks active and expired quarantine entries"
else
	not_ok "reports local slow tests, phases and rerun history (rc $rc)"
	not_ok "tracks active and expired quarantine entries (rc $rc)"
fi

# An expired quarantine failure is reported separately instead of hiding failure.
cat > "$dir/expired.json" <<'EOF'
{"quarantined":[{"test":"test-slow","case":"/drag/case","issue":"xmms-classic-9fbp.10","owner":"ci","expires":"2026-12-01","reason":"expired"}]}
EOF
rc=0
out=$(python3 "$metrics" --local-dir "$dir/local" \
	--quarantine "$dir/expired.json" --now 2026-12-31 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	require_out "$out" 'quarantined active failures: 0' 'does not suppress expired quarantine' &&
	require_out "$out" 'expired quarantine failures: 1' 'reports expired quarantine failure'; then
	ok "expired quarantine no longer hides a failure"
else
	not_ok "expired quarantine no longer hides a failure (rc $rc)"
fi

# The tracked expected-inventory manifest uses quarantine.entries.
cat > "$dir/inventory-quarantine.json" <<'EOF'
{"quarantine":{"entries":[
{"test":"test-slow","case":"/drag/case","issue":"xmms-classic-9fbp.10","owner":"ci","expires":"2027-01-15","assessment":"intermittent drag"},
{"test":"test-other","issue":"xmms-classic-9fbp.11","owner":"ci","expires":"2026-12-01","assessment":"expired"}
]}}
EOF
rc=0
out=$(python3 "$metrics" --local-dir "$dir/local" \
	--quarantine "$dir/inventory-quarantine.json" --now 2026-12-31 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	require_out "$out" 'quarantine: expired' 'reads mixed active and expired quarantine mapping' &&
	require_out "$out" 'quarantined active failures: 1' 'matches active inventory quarantine entry' &&
	require_out "$out" 'test-other case=* expires=2026-12-01 status=expired' 'marks expired inventory quarantine entry'; then
	ok "reads the expected-inventory quarantine mapping"
else
	not_ok "reads the expected-inventory quarantine mapping (rc $rc)"
fi

# Overnight regression from nightly metadata and nightly report cleanup.
cat > "$dir/nightly.json" <<'EOF'
{"id":201,"name":"Nightly development build","run_attempt":1,"event":"schedule","head_sha":"dddddddddddddddddddddddddddddddddddddddd","head_branch":"main","status":"completed","conclusion":"failure","created_at":"2026-12-30T03:23:00Z","updated_at":"2026-12-30T03:40:00Z","jobs":[
{"id":41,"name":"Nightly Meson build (ubuntu-24.04)","status":"completed","conclusion":"failure","started_at":"2026-12-30T03:23:10Z","completed_at":"2026-12-30T03:40:00Z","steps":[{"name":"Test suite","status":"completed","conclusion":"failure","started_at":"2026-12-30T03:30:00Z","completed_at":"2026-12-30T03:40:00Z"}]}
]}
EOF
mkdir -p "$dir/nightly-report/results"
cat > "$dir/nightly-report/results/testlog.json" <<'EOF'
{"name":"unit - xmms-classic:test-nightly-only","stdout":"not ok /nightly/case\n","stderr":"ERROR: nightly assertion failed\n","result":"FAIL","duration":4.0}
EOF
cat > "$dir/nightly-report/report.json" <<'EOF'
{"label":"nightly full","status":"FAIL","phase":"tests","elapsed":4.0,"current_failures":[{"kind":"assertion","phase":"tests","test":"test-nightly-only","case":"/nightly/case","detail":"not ok /nightly/case","assertion":"ERROR: nightly assertion failed","status":"FAIL"}],"previous_failures":[]}
EOF
rc=0
out=$(python3 "$metrics" --required-workflow "Release gates" \
	--github "$dir/parallel.json" --github "$dir/nightly.json" \
	--nightly-dir "$dir/nightly-report" 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	require_out "$out" 'overnight regressions: known' 'classifies nightly data as known' &&
	require_out "$out" 'test-nightly-only /nightly/case assertion: error: nightly assertion failed regression=True' 'reports nightly test regression' &&
	require_out "$out" 'Nightly development build / Nightly Meson build (ubuntu-24.04)' 'reports nightly job failure' &&
	require_absent_out "$out" 'overnight regressions: unknown' 'does not report nightly data as missing'; then
	ok "reports overnight regressions and missing nightly data"
else
	not_ok "reports overnight regressions and missing nightly data (rc $rc)"
fi

# Baseline comparison with explicit missing baseline metric.
python3 "$metrics" --required-workflow "Release gates" \
	--github "$dir/parallel.json" --github "$dir/retry.json" \
	--github "$dir/cancel.json" --format json \
	--json-output "$dir/baseline.json" > /dev/null
rc=0
out=$(python3 "$metrics" --required-workflow "Release gates" \
	--github "$dir/parallel.json" --baseline "$dir/baseline.json" 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	require_out "$out" 'sample_size_revisions: current=1 baseline=3 delta=-2 status=known' 'compares sample size with baseline' &&
	require_out "$out" 'player_first_attempt_median_seconds: current=200.0 baseline=200.0 delta=0.0 status=known' 'compares median with baseline' &&
	require_out "$out" 'new failure signatures:' 'compares failure signatures'; then
	ok "compares against a baseline and states missing metrics"
else
	not_ok "compares against a baseline and states missing metrics (rc $rc)"
fi
cat > "$dir/empty-baseline.json" <<'EOF'
{"schema":1,"github":{"aggregate":{}}}
EOF
rc=0
out=$(python3 "$metrics" --required-workflow "Release gates" \
	--github "$dir/parallel.json" --baseline "$dir/empty-baseline.json" 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	require_out "$out" 'player_first_attempt_median_seconds: current=200.0 baseline=None delta=None status=missing_baseline' 'states missing baseline metric'; then
	ok "keeps missing baseline measurements explicit"
else
	not_ok "keeps missing baseline measurements explicit (rc $rc)"
fi

# Missing job metadata is explicit and strict mode fails.
cat > "$dir/empty-run.json" <<'EOF'
{"id":301,"name":"Release gates","run_attempt":1,"event":"pull_request","head_sha":"eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee","head_branch":"feature/empty","status":"completed","conclusion":"success"}
EOF
rc=0
out=$(python3 "$metrics" --required-workflow "Release gates" \
	--github "$dir/empty-run.json" 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	require_out "$out" 'jobs missing for Release gates run 301 attempt 1' 'reports missing jobs' &&
	require_out "$out" 'workflow creation timestamp missing' 'reports missing workflow timestamp' &&
	require_out "$out" 'first_attempt_seconds=unknown' 'keeps missing duration unknown'; then
	ok "keeps missing job metadata explicit and supports strict mode"
else
	not_ok "keeps missing job metadata explicit and supports strict mode (rc $rc)"
fi
strict_rc=0
python3 "$metrics" --required-workflow "Release gates" \
	--github "$dir/empty-run.json" --strict >/dev/null 2>&1 || strict_rc=$?
if [ "$strict_rc" -eq 1 ]; then
	ok "strict mode fails on missing data"
else
	not_ok "strict mode fails on missing data (rc $strict_rc)"
fi

# ci-steps integration: report JSON, result copies and summary.
mkdir -p "$dir/fakebin"
cat > "$dir/fakebin/meson" <<'EOF'
#!/bin/sh
args=$*
bdir=
for a in "$@"; do
	if [ "${prev:-}" = "-C" ]; then bdir=$a; fi
	prev=$a
done
case " $args " in
	*" test "*)
		mkdir -p "$bdir/meson-logs"
		printf '%s\n' '{"name":"ui+integration - xmms-classic:test-first-drag-e2e","stdout":"ok 1 /first-drag/after-startup-scales\n","stderr":"","result":"OK","duration":2.0}' > "$bdir/meson-logs/testlog.json"
		exit 0
		;;
esac
exit 0
EOF
chmod +x "$dir/fakebin/meson"
: > "$dir/step-summary.md"
rc=0
out=$(PATH="$dir/fakebin:$PATH" GITHUB_STEP_SUMMARY="$dir/step-summary.md" \
	sh "$srcdir/tools/ci-steps.sh" meson-test "$dir/build/ci" smoke 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	[ -f "$dir/build/ci/verification-logs/report.json" ] &&
	[ -f "$dir/build/ci/verification-logs/results/testlog.json" ] &&
	[ -f "$dir/build/ci/verification-logs/summary.md" ] &&
	grep -Fq 'slow tests' "$dir/build/ci/verification-logs/summary.md" &&
	grep -Fq 'test-first-drag-e2e' "$dir/build/ci/verification-logs/summary.md" &&
	grep -Fq '### local results' "$dir/step-summary.md" &&
	require_out "$out" 'status: PASS' 'ci-steps still prints test report'; then
	ok "writes report JSON, result copies and a metrics summary from ci-steps"
else
	not_ok "writes report JSON, result copies and a metrics summary from ci-steps (rc $rc)"
	[ -f "$dir/build/ci/verification-logs/summary.md" ] &&
		cat "$dir/build/ci/verification-logs/summary.md" >&2 || :
fi

if [ "$failures" -ne 0 ]; then
	echo "$failures verification metrics checks failed" >&2
	exit 1
fi
