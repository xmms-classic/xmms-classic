#!/bin/sh
# Contract tests for sanitizer, Valgrind, and coverage diagnostics
# (xmms-classic-9bj.7.2). Static checks always run; dynamic scenarios use
# stubbed meson, valgrind, and gcovr tools in a throwaway Git repository and
# report themselves skipped when the host tools are unavailable.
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

require_file()
{
	if test -f "$srcdir/$1"; then
		ok "includes $1"
	else
		not_ok "includes $1"
	fi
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

require_log()
{
	if grep -F -- "$1" "$STUB_LOG" >/dev/null; then
		ok "$2"
	else
		not_ok "$2 (missing in stub log: $1)"
	fi
}

require_no_log()
{
	if grep -F -- "$1" "$STUB_LOG" >/dev/null; then
		not_ok "$2 (unexpected in stub log: $1)"
	else
		ok "$2"
	fi
}

for file in \
	Justfile \
	docs/diagnostics.md \
	tools/dev-just.sh \
	tools/dev-meson.sh \
	tools/coverage-report.py \
	tools/run-valgrind.sh \
	tools/asan-suppressions.txt \
	tools/lsan-suppressions.txt \
	tools/ubsan-suppressions.txt \
	tools/tsan-suppressions.txt \
	tools/valgrind-suppressions.supp \
	tests/test-diagnostics.sh; do
	require_file "$file"
done

require_text Justfile 'asan *tests:' 'exposes just asan'
require_text Justfile 'ubsan *tests:' 'exposes just ubsan'
require_text Justfile 'tsan *tests:' 'exposes just tsan'
require_text Justfile 'valgrind *tests:' 'exposes just valgrind'
require_text Justfile 'coverage *tests:' 'exposes just coverage'
require_text Justfile 'tools/dev-just.sh asan' 'routes asan through dev-just'
require_text Justfile 'tools/dev-just.sh ubsan' 'routes ubsan through dev-just'
require_text Justfile 'tools/dev-just.sh tsan' 'routes tsan through dev-just'
require_text Justfile 'tools/dev-just.sh valgrind' 'routes valgrind through dev-just'
require_text Justfile 'tools/dev-just.sh coverage' 'routes coverage through dev-just'

require_text tools/dev-meson.sh 'debug release debugoptimized asan ubsan tsan coverage ci' \
	'lists the tsan profile with the other profiles'
require_text tools/dev-meson.sh 'debug | release | debugoptimized | asan | ubsan | tsan | coverage | ci' \
	'validates the tsan profile'
require_text tools/dev-meson.sh 'tsan) set -- -Dgtk-mcp=disabled --buildtype=debug -Db_sanitize=thread ;;' \
	'configures an isolated tsan profile'
require_text tools/dev-meson.sh 'asan) set -- -Dgtk-mcp=disabled --buildtype=debug -Db_sanitize=address ;;' \
	'keeps asan in its own profile'
require_text tools/dev-meson.sh 'ubsan) set -- -Dgtk-mcp=disabled --buildtype=debug -Db_sanitize=undefined ;;' \
	'keeps ubsan in its own profile'
require_text tools/dev-meson.sh 'coverage) set -- -Dgtk-mcp=disabled --buildtype=debugoptimized -Db_coverage=true ;;' \
	'keeps coverage in its own profile'
require_text tools/dev-meson.sh 'debug) set -- -Dgtk-mcp=disabled --buildtype=debug ;;' \
	'keeps normal debug builds free of diagnostic flags'
require_text tools/dev-meson.sh 'ci) set -- -Dgtk-mcp=disabled --buildtype=debugoptimized -Dwerror=true ;;' \
	'keeps normal ci builds free of diagnostic flags'
require_text tools/dev-meson.sh 'dev_meson_cmd_build_targets()' \
	'builds selected diagnostic test targets through the profile helper'
require_text tools/dev-meson.sh 'build-targets)' \
	'dispatches the selected-target build helper'

require_text tools/dev-just.sh 'ASAN_OPTIONS=' 'sets ASan runtime options'
require_text tools/dev-just.sh 'LSAN_OPTIONS=' 'sets LSan runtime options'
require_text tools/dev-just.sh 'abort_on_error=1' 'aborts on sanitizer findings'
require_text tools/dev-just.sh 'UBSAN_OPTIONS=' 'sets UBSan runtime options'
require_text tools/dev-just.sh 'halt_on_error=1' 'halts on runtime findings'
require_text tools/dev-just.sh 'TSAN_OPTIONS=' 'sets TSan runtime options'
require_text tools/dev-just.sh 'tools/asan-suppressions.txt' 'passes the ASan suppression file'
require_text tools/dev-just.sh 'tools/lsan-suppressions.txt' 'passes the LSan suppression file'
require_text tools/dev-just.sh 'tools/ubsan-suppressions.txt' 'passes the UBSan suppression file'
require_text tools/dev-just.sh 'tools/tsan-suppressions.txt' 'passes the TSan suppression file'
require_text tools/dev-just.sh 'skip tsan:' 'reports a clean TSan skip'
require_text tools/dev-just.sh 'skip valgrind:' 'reports a clean Valgrind skip'
require_text tools/dev-just.sh 'run-valgrind.sh' 'runs Valgrind through the bounded helper'
require_text tools/dev-just.sh 'coverage-report.py' 'generates coverage through the reporting helper'
require_text tools/dev-just.sh 'gcovr' 'requires gcovr for coverage reports'
require_text tools/dev-just.sh 'diagnostic_smoke_tests' 'runs the bounded sanitizer smoke list'
require_text tools/dev-just.sh '--suite unit' 'runs the unit suite for coverage by default'
require_text tools/dev-just.sh 'gcda' 'clears stale coverage counts before coverage runs'

require_text tools/run-valgrind.sh '--error-exitcode=99' \
	'fails Valgrind runs on memcheck errors'
require_text tools/run-valgrind.sh 'tools/valgrind-suppressions.supp' \
	'passes the Valgrind suppression file'
require_text tools/run-valgrind.sh 'build/valgrind' \
	'keeps per-test Valgrind logs in the ignored build directory'
require_text tools/run-valgrind.sh '--leak-check=full' \
	'enables Valgrind leak checking'
require_text tools/coverage-report.py 'HTML' \
	'produces HTML coverage reports'
require_text tools/coverage-report.py 'coverage.xml' \
	'produces Cobertura machine-readable coverage reports'
require_text tools/coverage-report.py 'coverage.json' \
	'produces JSON coverage reports'
require_text tools/coverage-report.py 'branch_rate' \
	'records branch coverage rates'
require_text tools/coverage-report.py 'summary.json' \
	'writes a machine-readable coverage summary'

require_text tools/asan-suppressions.txt 'No baseline suppressions are active' \
	'documents the ASan suppression baseline'
require_text tools/lsan-suppressions.txt 'leak:<symbol>' \
	'documents narrow LSan suppression syntax'
if grep -Eq '^leak:lib' "$tools/lsan-suppressions.txt"; then
	not_ok 'keeps LSan suppressions off module-wide library patterns'
else
	ok 'keeps LSan suppressions off module-wide library patterns'
fi
require_text tools/ubsan-suppressions.txt 'halt_on_error=1' \
	'documents UBSan failure behavior'
require_text tools/tsan-suppressions.txt 'halt_on_error=1' \
	'documents TSan failure behavior'
require_text tools/valgrind-suppressions.supp 'Valgrind suppression' \
	'documents the Valgrind suppression format'

require_text meson.build "'Sanitizers'" 'reports sanitizer state in the Meson summary'
require_text meson.build "'Coverage'" 'reports coverage state in the Meson summary'
require_text meson.build "get_option('b_sanitize')" 'reports the Meson sanitizer option'
require_text meson.build "get_option('b_coverage')" 'reports the Meson coverage option'
require_text tools/run-quality.py '"tsan"' 'accepts the tsan profile for clang-tidy'

require_text docs/diagnostics.md 'just asan' 'documents just asan'
require_text docs/diagnostics.md 'just ubsan' 'documents just ubsan'
require_text docs/diagnostics.md 'just tsan' 'documents just tsan'
require_text docs/diagnostics.md 'just valgrind' 'documents just valgrind'
require_text docs/diagnostics.md 'just coverage' 'documents just coverage'
require_text docs/diagnostics.md 'build/coverage/reports' \
	'documents the coverage report location'
require_text docs/diagnostics.md 'build/valgrind' \
	'documents the Valgrind log location'
require_text docs/diagnostics.md 'tools/asan-suppressions.txt' \
	'documents the ASan suppression file'
require_text docs/diagnostics.md 'tools/lsan-suppressions.txt' \
	'documents the LSan suppression file'
require_text docs/diagnostics.md 'tools/ubsan-suppressions.txt' \
	'documents the UBSan suppression file'
require_text docs/diagnostics.md 'tools/tsan-suppressions.txt' \
	'documents the TSan suppression file'
require_text docs/diagnostics.md 'tools/valgrind-suppressions.supp' \
	'documents the Valgrind suppression file'
require_text docs/diagnostics.md 'skip' 'documents optional skips'
require_text docs/diagnostics.md 'partial-link' \
	'documents the current sanitizer scope limit'
require_text docs/dev-profiles.md 'just asan' 'dev profiles documents just asan'
require_text docs/dev-profiles.md 'just ubsan' 'dev profiles documents just ubsan'
require_text docs/dev-profiles.md 'just tsan' 'dev profiles documents just tsan'
require_text docs/dev-profiles.md 'just valgrind' 'dev profiles documents just valgrind'
require_text docs/dev-profiles.md 'just coverage' 'dev profiles documents just coverage'
require_text docs/dev-profiles.md 'diagnostics.md' \
	'links the focused diagnostics guide'

for dist_file in \
	Justfile \
	docs/dev-profiles.md \
	docs/diagnostics.md \
	meson.build \
	tests/meson.build \
	tests/expected-inventory.json \
	tests/test-diagnostics.sh \
	tools/dev-just.sh \
	tools/dev-meson.sh \
	tools/run-quality.py \
	tools/coverage-report.py \
	tools/run-valgrind.sh \
	tools/asan-suppressions.txt \
	tools/lsan-suppressions.txt \
	tools/ubsan-suppressions.txt \
	tools/tsan-suppressions.txt \
	tools/valgrind-suppressions.supp; do
	require_file "$dist_file"
done
require_text tests/meson.build "'test-diagnostics'" \
	'registers the diagnostics contract test with Meson'
require_text tests/meson.build 'test-diagnostics.sh' \
	'runs the diagnostics contract test from Meson'
require_text tests/expected-inventory.json '"test-diagnostics"' \
	'records the diagnostics contract test in the expected inventory'

if ! command -v just >/dev/null 2>&1 ||
	! command -v git >/dev/null 2>&1 ||
	! command -v flock >/dev/null 2>&1 ||
	! command -v timeout >/dev/null 2>&1 ||
	! command -v python3 >/dev/null 2>&1 ||
	! command -v cc >/dev/null 2>&1; then
	ok "just asan builds the asan profile and runs smoke with suppressions (skipped: host tools not available)"
	ok "just ubsan builds the ubsan profile and runs smoke with suppressions (skipped: host tools not available)"
	ok "sanitizer recipes fail on test findings (skipped: host tools not available)"
	ok "sanitizer recipes accept named compiled tests and reject shell-backed tests (skipped: host tools not available)"
	ok "normal profiles stay free of sanitizer and coverage flags (skipped: host tools not available)"
	ok "just tsan builds the tsan profile and runs smoke with suppressions (skipped: host tools not available)"
	ok "just tsan skips cleanly when the compiler has no TSan runtime (skipped: host tools not available)"
	ok "just valgrind runs smoke tests through the bounded memcheck helper (skipped: host tools not available)"
	ok "just valgrind fails when memcheck reports errors (skipped: host tools not available)"
	ok "just valgrind skips cleanly when valgrind is unavailable (skipped: host tools not available)"
	ok "just coverage builds, runs unit tests, and writes per-component reports (skipped: host tools not available)"
	ok "just coverage accepts focused compiled tests (skipped: host tools not available)"
	ok "coverage-report.py fails actionably when gcovr is missing (skipped: host tools not available)"
	exit "$failures"
fi

python_bin=$(command -v python3)
dir=$(mktemp -d "${TMPDIR:-/tmp}/xmms-diagnostics-test.XXXXXX")
trap 'rm -rf "$dir"' EXIT HUP INT TERM

fakebin=$dir/fakebin
mkdir -p "$fakebin"

smoke_list='test-xentry test-util-header test-xmms-paths test-charset-repair test-ctrlproto test-ctrlsocket-address test-text-filter test-jtf-search test-eq-state test-vis-frame'

cat >"$fakebin/ninja" <<'EOF'
#!/bin/sh
printf '1.13.2\n'
EOF

cat >"$fakebin/meson" <<'EOF'
#!/bin/sh
{
	printf 'meson'
	for a in "$@"; do printf ' %s' "$a"; done
	printf '\n'
	printf 'env CC=%s ASAN_OPTIONS=%s LSAN_OPTIONS=%s UBSAN_OPTIONS=%s TSAN_OPTIONS=%s\n' \
		"${CC:-}" "${ASAN_OPTIONS:-}" "${LSAN_OPTIONS:-}" \
		"${UBSAN_OPTIONS:-}" "${TSAN_OPTIONS:-}"
} >> "$STUB_LOG"
case ${1:-} in
	setup)
		shift
		case ${1:-} in
			--reconfigure) shift ;;
		esac
		bdir=$1
		mkdir -p "$bdir/xmms" "$bdir/prefs" "$bdir/vis" "$bdir/tests"
		: > "$bdir/build.ninja"
		printf '[]\n' > "$bdir/compile_commands.json"
		printf '/* #undef HAVE_GTK_MCP */\n' > "$bdir/config.h"
		# shellcheck disable=SC2086
	for t in $STUB_TESTS; do
			printf '#!/bin/sh\nexit 0\n' > "$bdir/tests/$t"
			chmod +x "$bdir/tests/$t"
		done
		mkdir -p "$bdir/meson-info"
		{
			printf '['
			sep=
			for t in $STUB_TESTS; do
				printf '%s{"name": "%s", "suite": ["xmms-classic:smoke", "xmms-classic:unit", "xmms-classic:portability"], "depends": []}' \
					"$sep" "$t"
				sep=,
			done
			printf ']\n'
		} > "$bdir/meson-info/intro-tests.json"
		printf '[]\n' > "$bdir/meson-info/intro-targets.json"
		;;
	compile)
		if [ "${STUB_COMPILE_FAIL:-0}" -ne 0 ]; then
			exit 1
		fi
		;;
	test)
		if [ "${STUB_TEST_FAIL:-0}" -ne 0 ]; then
			printf 'stub test finding\n'
			exit 1
		fi
		printf 'Meson test summary (stub)\n'
		;;
esac
exit 0
EOF

cat >"$fakebin/valgrind" <<'EOF'
#!/bin/sh
if [ "${1:-}" = --version ]; then
	if [ "${STUB_VALGRIND_UNAVAILABLE:-0}" -ne 0 ]; then
		exit 1
	fi
	printf 'valgrind-3.27.1\n'
	exit 0
fi
printf 'valgrind' >> "$STUB_LOG"
for a in "$@"; do printf ' %s' "$a" >> "$STUB_LOG"; done
printf '\n' >> "$STUB_LOG"
if [ "${STUB_VALGRIND_FAIL:-0}" -ne 0 ]; then
	exit 99
fi
exit 0
EOF

cat >"$fakebin/gcovr" <<'EOF'
#!/bin/sh
printf 'gcovr' >> "$STUB_LOG"
for a in "$@"; do printf ' %s' "$a" >> "$STUB_LOG"; done
printf '\n' >> "$STUB_LOG"
if [ "${STUB_GCOVR_FAIL:-0}" -ne 0 ]; then
	exit 1
fi
html=
xml=
json=
prev=
for a in "$@"; do
	case $prev in
		--html-details) html=$a ;;
		--cobertura) xml=$a ;;
		--json) json=$a ;;
	esac
	prev=$a
done
for out in "$html" "$xml" "$json"; do
	[ -n "$out" ] && mkdir -p "${out%/*}"
done
if [ -n "$html" ]; then
	printf '<html><body>coverage stub</body></html>\n' > "$html"
fi
if [ -n "$xml" ]; then
	cat > "$xml" <<'XML'
<?xml version='1.0' encoding='UTF-8'?>
<coverage line-rate="0.5" branch-rate="0.25" lines-valid="10" lines-covered="5" branches-valid="8" branches-covered="2"><packages/></coverage>
XML
fi
if [ -n "$json" ]; then
	printf '{"files": []}\n' > "$json"
fi
exit 0
EOF

chmod +x "$fakebin/ninja" "$fakebin/meson" "$fakebin/valgrind" "$fakebin/gcovr"

export STUB_TESTS="$smoke_list test-prefs-config"
export STUB_LOG="$dir/stub.log"
: >"$STUB_LOG"
unset XMMS_BUILD_JOBS XMMS_PROFILE XMMS_CCACHE CC CFLAGS CCACHE_DISABLE
unset CCACHE_DIR CCACHE_BASEDIR 2>/dev/null || :
export XMMS_CCACHE=0

make_repo()
{
	_repo=$1
	mkdir -p "$_repo"
	git init -q -b main "$_repo"
	cp "$srcdir/Justfile" "$_repo/Justfile"
	cp "$srcdir/.gitignore" "$_repo/.gitignore"
	: >"$_repo/meson.build"
	ln -s "$tools" "$_repo/tools"
	ln -s "$srcdir/tests" "$_repo/tests"
}

run_just_in()
{
	_r=$1
	_f=$2
	_d=$3
	_c=$4
	_s=$5
	shift 5
	(
		cd "$_r" || exit 1
		PATH="$_f:$PATH" \
			XDG_DATA_HOME="$_d" \
			XDG_CACHE_HOME="$_c" \
			XMMS_SCHED_DIR="$_s" \
			just "$@"
	)
}

repo=$dir/repo
make_repo "$repo"
data=$dir/data
cache=$dir/cache
sched=$dir/sched

rc=0
out=$(run_just_in "$repo" "$fakebin" "$data" "$cache" "$sched" asan 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	grep -q '^meson setup .*build/asan .* -Dgtk-mcp=disabled --buildtype=debug -Db_sanitize=address$' "$STUB_LOG" &&
	grep -q '^meson compile -C .*build/asan -j 6 test-xentry .*test-vis-frame$' "$STUB_LOG" &&
	grep -q 'ASAN_OPTIONS=abort_on_error=1:detect_leaks=1:suppressions=.*/tools/asan-suppressions.txt' "$STUB_LOG" &&
	grep -q 'LSAN_OPTIONS=suppressions=.*/tools/lsan-suppressions.txt' "$STUB_LOG" &&
	grep -q '^meson test -C .*build/asan --no-rebuild --print-errorlogs test-xentry .*test-vis-frame$' "$STUB_LOG" &&
	printf '%s\n' "$out" | grep -q 'asan smoke suite.*passed' &&
	grep -q 'owner=just-asan:' "$sched/events.log" &&
	grep -q 'release native owner=just-asan:' "$sched/events.log"; then
	ok "just asan builds the asan profile and runs smoke with suppressions"
else
	not_ok "just asan builds the asan profile and runs smoke with suppressions (rc $rc)"
fi

: >"$STUB_LOG"
rc=0
out=$(run_just_in "$repo" "$fakebin" "$data" "$cache" "$sched" ubsan 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	grep -q '^meson setup .*build/ubsan .* -Dgtk-mcp=disabled --buildtype=debug -Db_sanitize=undefined$' "$STUB_LOG" &&
	grep -q '^meson compile -C .*build/ubsan -j 6 test-xentry .*test-vis-frame$' "$STUB_LOG" &&
	grep -q 'UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1:suppressions=.*/tools/ubsan-suppressions.txt' "$STUB_LOG" &&
	grep -q '^meson test -C .*build/ubsan --no-rebuild --print-errorlogs test-xentry .*test-vis-frame$' "$STUB_LOG" &&
	printf '%s\n' "$out" | grep -q 'ubsan smoke suite.*passed'; then
	ok "just ubsan builds the ubsan profile and runs smoke with suppressions"
else
	not_ok "just ubsan builds the ubsan profile and runs smoke with suppressions (rc $rc)"
fi

: >"$STUB_LOG"
rc=0
out=$(STUB_TEST_FAIL=1 run_just_in "$repo" "$fakebin" "$data" "$cache" "$sched" asan 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'stub test finding'; then
	ok "sanitizer recipes fail on test findings"
else
	not_ok "sanitizer recipes fail on test findings (rc $rc)"
fi

: >"$STUB_LOG"
rc=0
out=$(run_just_in "$repo" "$fakebin" "$data" "$cache" "$sched" asan test-prefs-config 2>&1) || rc=$?
rc_shell=0
out_shell=$(run_just_in "$repo" "$fakebin" "$data" "$cache" "$sched" asan test-source-archive 2>&1) || rc_shell=$?
if [ "$rc" -eq 0 ] && [ "$rc_shell" -ne 0 ] &&
	grep -q '^meson compile -C .*build/asan -j 6 test-prefs-config$' "$STUB_LOG" &&
	grep -q '^meson test -C .*build/asan --no-rebuild --print-errorlogs test-prefs-config$' "$STUB_LOG" &&
	printf '%s\n' "$out_shell" | grep -q 'shell-backed' &&
	! printf '%s\n' "$out_shell" | grep -q 'meson compile'; then
	ok "sanitizer recipes accept named compiled tests and reject shell-backed tests"
else
	not_ok "sanitizer recipes accept named compiled tests and reject shell-backed tests (rc $rc/$rc_shell)"
fi

: >"$STUB_LOG"
rc=0
run_just_in "$repo" "$fakebin" "$data" "$cache" "$sched" setup debug >/dev/null 2>&1 || rc=$?
rc_rel=0
run_just_in "$repo" "$fakebin" "$data" "$cache" "$sched" setup release >/dev/null 2>&1 || rc_rel=$?
rc_ci=0
run_just_in "$repo" "$fakebin" "$data" "$cache" "$sched" setup ci >/dev/null 2>&1 || rc_ci=$?
if [ "$rc" -eq 0 ] && [ "$rc_rel" -eq 0 ] && [ "$rc_ci" -eq 0 ] &&
	grep -q '^meson setup .*build/debug .* -Dgtk-mcp=disabled --buildtype=debug$' "$STUB_LOG" &&
	grep -q '^meson setup .*build/release .* -Dgtk-mcp=disabled --buildtype=release$' "$STUB_LOG" &&
	grep -q '^meson setup .*build/ci .* -Dgtk-mcp=disabled --buildtype=debugoptimized -Dwerror=true$' "$STUB_LOG" &&
	! grep -q 'b_sanitize\|b_coverage' "$STUB_LOG"; then
	ok "normal profiles stay free of sanitizer and coverage flags"
else
	not_ok "normal profiles stay free of sanitizer and coverage flags (rc $rc/$rc_rel/$rc_ci)"
fi

tsan_probe_ok=0
printf 'int main(void)\n{\n\treturn 0;\n}\n' >"$dir/tsan-probe.c"
if cc -fsanitize=thread -o "$dir/tsan-probe" "$dir/tsan-probe.c" >/dev/null 2>&1 &&
	"$dir/tsan-probe" >/dev/null 2>&1; then
	tsan_probe_ok=1
fi
if [ "$tsan_probe_ok" -eq 1 ]; then
	: >"$STUB_LOG"
	rc=0
	out=$(run_just_in "$repo" "$fakebin" "$data" "$cache" "$sched" tsan 2>&1) || rc=$?
	if [ "$rc" -eq 0 ] &&
		grep -q '^meson setup .*build/tsan .* -Dgtk-mcp=disabled --buildtype=debug -Db_sanitize=thread$' "$STUB_LOG" &&
		grep -q '^meson compile -C .*build/tsan -j 6 test-xentry .*test-vis-frame$' "$STUB_LOG" &&
		grep -q 'TSAN_OPTIONS=halt_on_error=1:second_deadlock_stack=1:suppressions=.*/tools/tsan-suppressions.txt' "$STUB_LOG" &&
		grep -q '^meson test -C .*build/tsan --no-rebuild --print-errorlogs test-xentry .*test-vis-frame$' "$STUB_LOG" &&
		printf '%s\n' "$out" | grep -q 'tsan smoke suite.*passed'; then
		ok "just tsan builds the tsan profile and runs smoke with suppressions"
	else
		not_ok "just tsan builds the tsan profile and runs smoke with suppressions (rc $rc)"
	fi
else
	ok "just tsan builds the tsan profile and runs smoke with suppressions (skipped: TSan runtime unavailable)"
fi

: >"$STUB_LOG"
rc=0
out=$(
	export CC=definitely-missing-tsan-cc
	run_just_in "$repo" "$fakebin" "$data" "$cache" "$sched" tsan 2>&1
) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'skip tsan:' &&
	! grep -q '^meson ' "$STUB_LOG"; then
	ok "just tsan skips cleanly when the compiler has no TSan runtime"
else
	not_ok "just tsan skips cleanly when the compiler has no TSan runtime (rc $rc)"
fi

: >"$STUB_LOG"
rc=0
out=$(run_just_in "$repo" "$fakebin" "$data" "$cache" "$sched" valgrind 2>&1) || rc=$?
vg_calls=$(grep -c '^valgrind ' "$STUB_LOG" || :)
if [ "$rc" -eq 0 ] &&
	grep -q '^meson compile -C .*build/debug -j 6 test-xentry .*test-vis-frame$' "$STUB_LOG" &&
	[ "$vg_calls" -eq 10 ] &&
	grep -q 'valgrind --quiet --error-exitcode=99 .*--suppressions=.*/tools/valgrind-suppressions.supp ./test-xentry' "$STUB_LOG" &&
	[ -f "$repo/build/valgrind/test-xentry.log" ] &&
	printf '%s\n' "$out" | grep -q 'valgrind memcheck (debug profile) passed'; then
	ok "just valgrind runs smoke tests through the bounded memcheck helper"
else
	not_ok "just valgrind runs smoke tests through the bounded memcheck helper (rc $rc, calls $vg_calls)"
fi

: >"$STUB_LOG"
rc=0
out=$(STUB_VALGRIND_FAIL=1 run_just_in "$repo" "$fakebin" "$data" "$cache" \
	"$sched" valgrind test-xentry 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'FAIL test-xentry'; then
	ok "just valgrind fails when memcheck reports errors"
else
	not_ok "just valgrind fails when memcheck reports errors (rc $rc)"
fi

: >"$STUB_LOG"
rc=0
out=$(STUB_VALGRIND_UNAVAILABLE=1 run_just_in "$repo" "$fakebin" "$data" \
	"$cache" "$sched" valgrind 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'skip valgrind:' &&
	! grep -q '^meson ' "$STUB_LOG"; then
	ok "just valgrind skips cleanly when valgrind is unavailable"
else
	not_ok "just valgrind skips cleanly when valgrind is unavailable (rc $rc)"
fi

repo_cov=$dir/repo-cov
make_repo "$repo_cov"
data_cov=$dir/data-cov
cache_cov=$dir/cache-cov
sched_cov=$dir/sched-cov
: >"$STUB_LOG"
rc=0
out=$(run_just_in "$repo_cov" "$fakebin" "$data_cov" "$cache_cov" \
	"$sched_cov" coverage 2>&1) || rc=$?
gcovr_calls=$(grep -c '^gcovr ' "$STUB_LOG" || :)
reports=$repo_cov/build/coverage/reports
if [ "$rc" -eq 0 ] &&
	grep -q '^meson setup .*build/coverage .* --buildtype=debugoptimized -Db_coverage=true$' "$STUB_LOG" &&
	grep -q '^meson compile -C .*build/coverage -j 6$' "$STUB_LOG" &&
	grep -q '^meson test -C .*build/coverage --no-rebuild --print-errorlogs --suite unit$' "$STUB_LOG" &&
	[ "$gcovr_calls" -eq 12 ] &&
	[ -f "$reports/aggregate/index.html" ] &&
	[ -f "$reports/aggregate/coverage.xml" ] &&
	[ -f "$reports/aggregate/coverage.json" ] &&
	[ -f "$reports/components/libxmms/index.html" ] &&
	[ -f "$reports/components/xmms/coverage.xml" ] &&
	[ -f "$reports/components/prefs/coverage.json" ] &&
	[ -f "$reports/components/tests/index.html" ] &&
	[ -f "$reports/summary.json" ] &&
	[ -f "$reports/summary.txt" ] &&
	grep -q '"aggregate"' "$reports/summary.json" &&
	grep -q '"branch_rate": 0.25' "$reports/summary.json" &&
	printf '%s\n' "$out" | grep -q 'reports written under'; then
	ok "just coverage builds, runs unit tests, and writes per-component reports"
else
	not_ok "just coverage builds, runs unit tests, and writes per-component reports (rc $rc, gcovr $gcovr_calls)"
fi

: >"$STUB_LOG"
rc=0
out=$(run_just_in "$repo_cov" "$fakebin" "$data_cov" "$cache_cov" \
	"$sched_cov" coverage test-xentry 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	grep -q '^meson compile -C .*build/coverage -j 6 test-xentry$' "$STUB_LOG" &&
	grep -q '^meson test -C .*build/coverage --no-rebuild --print-errorlogs test-xentry$' "$STUB_LOG"; then
	ok "just coverage accepts focused compiled tests"
else
	not_ok "just coverage accepts focused compiled tests (rc $rc)"
fi

emptybin=$dir/emptybin
mkdir -p "$emptybin"
rc=0
out=$(PATH="$emptybin" "$python_bin" "$srcdir/tools/coverage-report.py" \
	--root "$repo_cov" --build-dir "$repo_cov/build/coverage" \
	--output-dir "$dir/missing-gcovr" --gcovr gcovr 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'gcovr was not found'; then
	ok "coverage-report.py fails actionably when gcovr is missing"
else
	not_ok "coverage-report.py fails actionably when gcovr is missing (rc $rc)"
fi

if test "$failures" -ne 0; then
	echo "$failures diagnostics checks failed" >&2
	exit 1
fi
