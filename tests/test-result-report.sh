#!/bin/sh
# Contract tests for tools/test-report.py: reproduction details for drag
# assertions, timeouts, cancellation, incomplete logs, preserved retries,
# raw CI log shapes and missing required results.
set -eu

srcdir=$(CDPATH='' cd -- "${1:-.}" && pwd -P)
report=$srcdir/tools/test-report.py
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
	ok "reports a drag assertion with case, build, display, elapsed and reproduction (skipped: python3 not available)"
	ok "reports a timeout with runner phase, limit and processes (skipped: python3 not available)"
	ok "reports a cancellation separately from an incomplete log (skipped: python3 not available)"
	ok "reports an incomplete log with active work and fails the check (skipped: python3 not available)"
	ok "preserves first failures when a later retry passes (skipped: python3 not available)"
	ok "fails the check when a required result is missing (skipped: python3 not available)"
	ok "consumes the current PR Clang and archive log shapes (skipped: python3 not available)"
	ok "accepts partial Meson JSON with old schema entries (skipped: python3 not available)"
	exit "$failures"
fi

if test ! -f "$report"; then
	not_ok "includes tools/test-report.py"
	exit 1
fi
ok "includes tools/test-report.py"

dir=$(mktemp -d "${TMPDIR:-/tmp}/xmms-result-report-test.XXXXXX")
trap 'rm -rf "$dir"' EXIT HUP INT TERM

cat > "$dir/drag.json" <<'EOF'
{"name":"ui+integration - xmms-classic:test-first-drag-e2e","stdout":"not ok /first-drag/after-startup-scales\n","stderr":"got 1175,20 360x360 want 40,30 360x360\nrun-test.sh: FAILURE: status=1 command=tests/test-first-drag-e2e phase=drag elapsed=14s limit=170s display=:99 profile=debug load=2.10,1.00,0.50 processes=1234(test-first-drag-e2e) \n","result":"FAIL","duration":14.25}
EOF
rc=0
out=$(python3 "$report" --results "$dir/drag.json" --build-dir "$dir/build/ci-clang" \
	--phase tests --label "PR Clang attempt 1" \
	--repro "just test test-first-drag-e2e" \
	--isolated-diff "focused debug run starts one test without archive build load" \
	--json-output "$dir/drag-report.json" 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	[ -f "$dir/drag-report.json" ] &&
	grep -Fq '"status": "FAIL"' "$dir/drag-report.json" &&
	require_out "$out" 'kind: assertion' 'classifies drag failure' &&
	require_out "$out" 'case: /first-drag/after-startup-scales' 'shows TAP case' &&
	require_out "$out" 'test: test-first-drag-e2e' 'shows test name' &&
	require_out "$out" 'observed: 1175,20 360x360' 'shows observed drag position' &&
	require_out "$out" 'expected: 40,30 360x360' 'shows expected drag position' &&
	require_out "$out" 'display: :99' 'shows display' &&
	require_out "$out" 'concurrency: load 2.10,1.00,0.50' 'shows concurrency' &&
	require_out "$out" 'elapsed: 14.25s' 'shows elapsed time' &&
	require_out "$out" 'reproduction: just test test-first-drag-e2e' 'shows reproduction' &&
	require_out "$out" 'focused debug run starts one test without archive build load' 'states isolated run difference' &&
	require_out "$out" 'evidence:' 'shows evidence link' &&
	require_out "$out" 'profile:' 'shows build profile'; then
	ok "reports a drag assertion with case, build, display, elapsed and reproduction"
else
	not_ok "reports a drag assertion with case, build, display, elapsed and reproduction (rc $rc)"
fi

cat > "$dir/timeout.json" <<'EOF'
{"name":"integration - xmms-classic:test-first-drag-e2e","stdout":"","stderr":"run-test.sh: TIMEOUT: command=tests/test-first-drag-e2e phase=waiting-for-child elapsed=170s limit=170s display=:100 profile=debug load=7.25,4.00,2.00 processes=42(test-first-drag-e2e) 43(sh)\n","result":"TIMEOUT","duration":170.0}
EOF
rc=0
out=$(python3 "$report" --results "$dir/timeout.json" --build-dir "$dir/build/release" 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	require_out "$out" 'kind: timeout' 'classifies timeout' &&
	require_out "$out" 'phase: waiting-for-child' 'shows runner phase' &&
	require_out "$out" 'limit: 170s' 'shows timeout limit' &&
	require_out "$out" 'processes: 42(test-first-drag-e2e) 43(sh)' 'shows stuck processes' &&
	require_out "$out" 'display: :100' 'shows timeout display'; then
	ok "reports a timeout with runner phase, limit and processes"
else
	not_ok "reports a timeout with runner phase, limit and processes (rc $rc)"
fi

cat > "$dir/cancel.json" <<'EOF'
{"name":"unit - xmms-classic:test-xentry","stdout":"ok 1 /xentry\n","stderr":"run-test.sh: SIGTERM: command=tests/test-xentry phase=starting elapsed=3s limit=170s display=none profile=debug processes=99(test-xentry)\n","result":"INTERRUPT","duration":3.0}
EOF
cat > "$dir/incomplete.json" <<'EOF'
{"name":"unit - xmms-classic:test-util-header","stdout":"ok 1 /util-header\n","stderr":"","result":"OK","duration":1.0}
{"name":"unit - xmms-classic:test-config-sync","stdout":"ok 1 /start\n","stderr":"active build line
EOF
rc=0
out=$(python3 "$report" --results "$dir/cancel.json" 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	require_out "$out" 'kind: cancellation' 'classifies cancellation' &&
	require_out "$out" 'phase: starting' 'shows cancellation phase' &&
	require_out "$out" 'status: CANCELED' 'marks canceled status'; then
	ok "reports a cancellation separately from an incomplete log"
else
	not_ok "reports a cancellation separately from an incomplete log (rc $rc)"
fi

rc=0
out=$(python3 "$report" --results "$dir/incomplete.json" 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	require_out "$out" 'kind: incomplete' 'classifies incomplete log' &&
	require_out "$out" 'active: active build line' 'shows active work in incomplete log' &&
	require_out "$out" 'truncated or invalid JSON' 'shows incomplete JSON location' &&
	require_out "$out" 'completed: test-util-header' 'preserves completed results before truncation'; then
	ok "reports an incomplete log with active work and fails the check"
else
	not_ok "reports an incomplete log with active work and fails the check (rc $rc)"
fi

cat > "$dir/retry-pass.json" <<'EOF'
{"name":"ui+integration - xmms-classic:test-first-drag-e2e","stdout":"ok 1 /first-drag/after-startup-scales\n","stderr":"","result":"OK","duration":2.0}
EOF
rc=0
out=$(python3 "$report" --results "retry=$dir/retry-pass.json" \
	--previous-results "attempt 1=$dir/drag.json" \
	--require-test test-first-drag-e2e 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	require_out "$out" 'previous failure preserved' 'labels preserved first failure' &&
	require_out "$out" 'attempt 1' 'names previous attempt' &&
	require_out "$out" 'observed: 1175,20 360x360' 'keeps first failure details' &&
	require_out "$out" 'later attempt: OK' 'shows later retry result'; then
	ok "preserves first failures when a later retry passes"
else
	not_ok "preserves first failures when a later retry passes (rc $rc)"
fi

rc=0
out=$(python3 "$report" --results "retry=$dir/retry-pass.json" \
	--require-test test-missing-required 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	require_out "$out" 'kind: missing-result' 'classifies missing required result' &&
	require_out "$out" 'test: test-missing-required' 'names missing required test'; then
	ok "fails the check when a required result is missing"
else
	not_ok "fails the check when a required result is missing (rc $rc)"
fi

cat > "$dir/pr-clang.log" <<'EOF'
Meson build with Clang (ubuntu-24.04)	Test suite	2026-12-30T13:59:28.0676943Z  88/175 xmms-classic:ui+integration / test-window-cover-drag                 OK               4.50s
Meson build with Clang (ubuntu-24.04)	Test suite	2026-12-30T14:05:10.7477649Z 145/175 xmms-classic:ui+integration / test-jtf-search-ui                     FAIL            73.61s   (exit status 134 or signal 6 SIGABRT)
Meson build with Clang (ubuntu-24.04)	Test suite	2026-12-30T14:05:10.7491503Z not ok /jtf-ui/search-100k-latest-sort-activate - ERROR:../../tests/test-jtf-search-ui.c:138:launch_jtf: assertion failed (main_window != None): (0 != 0)
Meson build with Clang (ubuntu-24.04)	Test suite	2026-12-30T14:05:10.7493621Z libEGL warning: DRI3 error: Could not get DRI3 device
Meson build with Clang (ubuntu-24.04)	Test suite	2026-12-30T14:06:32.0779758Z not ok /jtf-ui/search-100k-latest-sort-activate - ERROR:../../tests/test-jtf-search-ui.c:138:launch_jtf: assertion failed (main_window != None): (0 != 0)
EOF
rc=0
out=$(python3 "$report" --raw-log "PR 356 Clang=$dir/pr-clang.log" \
	--build "build/ci-clang (Clang)" --profile debugoptimized \
	--display ":99 (Xvfb 1280x1024x24)" \
	--concurrency "Meson default parallel tests; shared runner" \
	--repro "sh tools/ci-steps.sh meson-test build/ci-clang pr" 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	require_out "$out" 'phase: tests' 'finds test phase in PR log' &&
	require_out "$out" 'test: test-jtf-search-ui' 'finds failing PR test' &&
	require_out "$out" 'case: /jtf-ui/search-100k-latest-sort-activate' 'finds TAP case from PR log' &&
	require_out "$out" 'elapsed: 73.61s' 'shows failing test elapsed time' &&
	require_out "$out" 'active:' 'shows active work from PR log' &&
	require_out "$out" 'build: build/ci-clang (Clang)' 'shows build from PR log context' &&
	require_out "$out" 'lines 2' 'shows evidence line in PR log'; then
	ok "consumes the current PR Clang and archive log shapes"
else
	not_ok "consumes the current PR Clang and archive log shapes (rc $rc)"
fi

cat > "$dir/pr-archive.log" <<'EOF'
Offline archive (ubuntu-24.04)	Offline archive verification	2026-12-30T13:41:50.8222603Z  35/180 xmms-classic:unit+portability / test-c-lint                          FAIL            43.54s   exit status 1
Offline archive (ubuntu-24.04)	Offline archive verification	2026-12-30T13:41:50.8224053Z not ok - accepts the reviewed legacy baseline
Offline archive (ubuntu-24.04)	Offline archive verification	2026-12-30T13:41:50.8230502Z source-archive: error: required tests failed
EOF
rc=0
out=$(python3 "$report" --raw-log "PR 355 archive=$dir/pr-archive.log" 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	require_out "$out" 'phase: tests' 'finds archive test phase' &&
	require_out "$out" 'test: test-c-lint' 'finds failing archive test' &&
	require_out "$out" 'source-archive: error: required tests failed' 'keeps archive failure reason'; then
	ok "reports archive log failure phase and test"
else
	not_ok "reports archive log failure phase and test (rc $rc)"
fi

cat > "$dir/incomplete-raw.log" <<'EOF'
Meson build with Clang (ubuntu-24.04)	Build	2026-12-30T13:53:42.9960075Z [1123/2199] Compiling C object tests/test-window-drag.p/test-window-drag.c.o
Meson build with Clang (ubuntu-24.04)	Build	2026-12-30T13:53:43.0930431Z [1124/2199] Compiling C object tests/test-first-drag-e2e.p/test-first-drag-e2e.c.o
EOF
rc=0
out=$(python3 "$report" --raw-log "PR partial=$dir/incomplete-raw.log" 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	require_out "$out" 'kind: incomplete' 'classifies incomplete raw log' &&
	require_out "$out" 'phase: build' 'shows active phase in partial log' &&
	require_out "$out" 'active: [1124/2199] Compiling C object tests/test-first-drag-e2e.p/test-first-drag-e2e.c.o' 'shows active work in partial log' &&
	require_out "$out" 'elapsed: 0.10s' 'shows elapsed from log timestamps'; then
	ok "reports an incomplete raw log with active work and fails the check"
else
	not_ok "reports an incomplete raw log with active work and fails the check (rc $rc)"
fi

cat > "$dir/old-schema.json" <<'EOF'
{"name":"unit - xmms-classic:test-old","stdout":"not ok 2 /old/case\n","stderr":"boom\n","result":"FAIL"}
EOF
cat > "$dir/partial-ok.json" <<'EOF'
{"name":"unit - xmms-classic:test-new","stdout":"ok 1 /new/case\n","stderr":"","result":"OK","duration":0.5}
EOF
rc=0
out=$(python3 "$report" --results "$dir/old-schema.json" --results "$dir/partial-ok.json" --json 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	require_out "$out" '"test-old"' 'supports old Meson schema' &&
	require_out "$out" '/old/case' 'parses standard numbered TAP' &&
	require_out "$out" '"test-new"' 'consumes multiple result logs'; then
	ok "accepts partial Meson JSON with old schema entries"
else
	not_ok "accepts partial Meson JSON with old schema entries (rc $rc)"
fi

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
	*" setup "*)
		[ "${STUB_SETUP_FAIL:-0}" -ne 1 ] || exit 1
		exit 0
		;;
	*" compile "*)
		[ "${STUB_BUILD_FAIL:-0}" -ne 1 ] || exit 1
		exit 0
		;;
	*" test "*)
		mkdir -p "$bdir/meson-logs"
		if [ "${STUB_TEST_FAIL:-0}" -eq 1 ]; then
			printf '%s\n' '{"name":"ui+integration - xmms-classic:test-first-drag-e2e","stdout":"not ok /first-drag/after-startup-scales\n","stderr":"got 1175,20 360x360 want 40,30 360x360\nrun-test.sh: FAILURE: status=1 command=tests/test-first-drag-e2e phase=drag elapsed=14s limit=170s display=:99 profile=debug load=2.10,1.00,0.50 processes=1234(test-first-drag-e2e)\n","result":"FAIL","duration":14.25}' > "$bdir/meson-logs/testlog.json"
			exit 1
		fi
		printf '%s\n' '{"name":"ui+integration - xmms-classic:test-first-drag-e2e","stdout":"ok 1 /first-drag/after-startup-scales\n","stderr":"","result":"OK","duration":2.0}' > "$bdir/meson-logs/testlog.json"
		exit 0
		;;
esac
exit 0
EOF
chmod +x "$dir/fakebin/meson"
rc=0
out=$(PATH="$dir/fakebin:$PATH" STUB_TEST_FAIL=1 \
	sh "$srcdir/tools/ci-steps.sh" meson-test "$dir/build/ci" smoke 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	require_out "$out" 'ci-steps: phase=tests status=failed' 'ci-steps reports failed test phase' &&
	require_out "$out" 'kind: assertion' 'ci-steps prints failure kind' &&
	require_out "$out" 'case: /first-drag/after-startup-scales' 'ci-steps prints TAP case' &&
	require_out "$out" 'observed: 1175,20 360x360' 'ci-steps prints observed drag position' &&
	require_out "$out" 'reproduction: sh tools/ci-steps.sh meson-test' 'ci-steps prints reproduction' &&
	require_out "$out" 'isolated-run:' 'ci-steps states isolated run difference' &&
	[ -f "$dir/build/ci/verification-logs/report.txt" ] &&
	[ -n "$(find "$dir/build/ci/verification-logs/failures" -name '*.json' | head -n 1)" ] &&
	grep -q 'status=failed' "$dir/build/ci/verification-logs/phases.log"; then
	ok "ci-steps reports a failing selected test and preserves the result"
else
	not_ok "ci-steps reports a failing selected test and preserves the result (rc $rc)"
fi

rc=0
out=$(PATH="$dir/fakebin:$PATH" STUB_TEST_FAIL=0 \
	sh "$srcdir/tools/ci-steps.sh" meson-test "$dir/build/ci" smoke 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	require_out "$out" 'status: PASS' 'ci-steps retry reports pass status' &&
	require_out "$out" 'previous failures preserved: 1' 'ci-steps retry preserves the first failure' &&
	require_out "$out" 'observed: 1175,20 360x360' 'ci-steps retry keeps first failure details' &&
	require_out "$out" 'later attempt: OK' 'ci-steps retry names the later pass'; then
	ok "ci-steps preserves the first failure after a passing retry"
else
	not_ok "ci-steps preserves the first failure after a passing retry (rc $rc)"
fi

rc=0
out=$(PATH="$dir/fakebin:$PATH" STUB_SETUP_FAIL=1 \
	sh "$srcdir/tools/ci-steps.sh" meson-setup "$dir/build/setup" 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	require_out "$out" 'ci-steps: phase=setup status=failed' 'ci-steps reports failed setup phase' &&
	require_out "$out" 'repro="sh tools/ci-steps.sh meson-setup' 'ci-steps setup failure gives reproduction' &&
	grep -q 'phase=setup status=failed' "$dir/build/setup/verification-logs/phases.log"; then
	ok "ci-steps distinguishes setup failures"
else
	not_ok "ci-steps distinguishes setup failures (rc $rc)"
fi

rc=0
out=$(PATH="$dir/fakebin:$PATH" STUB_BUILD_FAIL=1 \
	sh "$srcdir/tools/ci-steps.sh" meson-build "$dir/build/build" 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	require_out "$out" 'ci-steps: phase=build status=failed' 'ci-steps reports failed build phase' &&
	require_out "$out" 'repro="sh tools/ci-steps.sh meson-build' 'ci-steps build failure gives reproduction' &&
	grep -q 'phase=build status=failed' "$dir/build/build/verification-logs/phases.log"; then
	ok "ci-steps distinguishes build failures"
else
	not_ok "ci-steps distinguishes build failures (rc $rc)"
fi

if [ "$failures" -ne 0 ]; then
	echo "$failures result report checks failed" >&2
	exit 1
fi
