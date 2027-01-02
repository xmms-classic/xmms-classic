#!/bin/sh
# Contract tests for the local and extended verification gates, controlled
# warning policy, and audio flag comparison (xmms-classic-9bj.7.3). Static
# checks always run; dynamic scenarios use stubbed meson, compiler, gcovr,
# valgrind, and python tools in a throwaway Git repository and are reported
# as skipped when the host tools are unavailable.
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

for file in \
	Justfile \
	docs/dev-profiles.md \
	docs/diagnostics.md \
	docs/measurements/audio-flags.json \
	docs/measurements/audio-flags.md \
	docs/measurements/warning-policy.json \
	tests/fixture-audio-flags.c \
	tests/test-verification-gates.sh \
	tools/check-warning-policy.py \
	tools/compare-audio-flags.py \
	tools/dev-just.sh \
	meson.build; do
	require_file "$file"
done

require_text Justfile 'check:' 'exposes just check'
require_text Justfile 'deep-check:' 'exposes just deep-check'
require_text Justfile 'warning-policy *args:' 'exposes just warning-policy'
require_text Justfile 'tools/dev-just.sh check' 'routes check through dev-just'
require_text Justfile 'tools/dev-just.sh deep-check' 'routes deep-check through dev-just'
require_text Justfile 'tools/dev-just.sh warning-policy' 'routes warning-policy through dev-just'

require_text tools/dev-just.sh 'cmd_check()' 'implements the check gate'
require_text tools/dev-just.sh 'cmd_deep_check()' 'implements the deep-check gate'
require_text tools/dev-just.sh 'gate_step()' 'reports named gate steps'
require_text tools/dev-just.sh 'just --justfile' 'composes existing Just recipes'
require_text tools/dev-just.sh 'check passed' 'reports a passing check gate'
require_text tools/dev-just.sh 'deep-check passed' 'reports a passing deep-check gate'
require_text tools/dev-just.sh 'check-warning-policy.py' \
	'uses the warning-policy verifier'
require_text tools/dev-just.sh 'AddressSanitizer smoke suite' 'runs ASan in deep-check'
require_text tools/dev-just.sh 'UndefinedBehaviorSanitizer smoke suite' \
	'runs UBSan in deep-check'
require_text tools/dev-just.sh 'coverage unit suite and reports' 'runs coverage in deep-check'
require_text tools/dev-just.sh 'ThreadSanitizer smoke suite' 'offers TSan in deep-check'
require_text tools/dev-just.sh 'Valgrind memcheck smoke suite' 'offers Valgrind in deep-check'
require_text tools/dev-just.sh 'lint (Cppcheck and changed-code checks)' 'runs lint in check'
require_text tools/dev-just.sh 'smoke suite (debug profile)' 'runs smoke in check'
if ! grep -F 'focused tests (debug profile)' "$tools/dev-just.sh" >/dev/null; then
	ok 'does not repeat focused smoke tests as a separate check step'
else
	not_ok 'does not repeat focused smoke tests as a separate check step'
fi

require_text meson.build 'warning_level=1' 'keeps warning_level=1'
require_text meson.build "'-Wpointer-arith'" 'keeps the legacy pointer-arith warning'
require_text meson.build '-DGLIB_DISABLE_DEPRECATION_WARNINGS' \
	'suppresses the GLib macro deprecation pragma explicitly'
require_text meson.build '-Wno-deprecated-declarations' \
	'suppresses legacy deprecation warnings explicitly'
require_text meson.build '-Wno-pointer-sign' 'suppresses legacy pointer-sign warnings'
require_text meson.build '-Wno-discarded-qualifiers' 'suppresses GCC qualifier discards'
require_text meson.build '-Wno-restrict' 'suppresses the GCC overlapping sprintf warning'
require_text meson.build '-Wno-incompatible-pointer-types-discards-qualifiers' \
	'suppresses Clang qualifier discards'
require_text meson.build "'Warnings as errors'" 'reports werror in the Meson summary'
require_text tools/dev-meson.sh \
	'ci) set -- -Dgtk-mcp=disabled --buildtype=debugoptimized -Dwerror=true ;;' \
	'enforces werror in the controlled ci profile'
require_text tools/check-warning-policy.py '-Dwerror=true' \
	'verifies the policy with werror enabled'
require_text tools/check-warning-policy.py 'skip' 'reports missing compilers as skips'
require_text tools/check-warning-policy.py 'warning_flags' \
	'records warning flags from the compilation database'

require_text tools/compare-audio-flags.py 'fast-math' 'compares fast-math flags'
require_text tools/compare-audio-flags.py 'funroll-all-loops' 'compares loop unrolling flags'
require_text tools/compare-audio-flags.py 'historical-debug' \
	'compares historical default flags'
require_text tools/compare-audio-flags.py 'historical-release' \
	'compares historical release flags'
require_text tools/compare-audio-flags.py 'max_abs_diff' \
	'records bounded numeric differences'
require_text tools/compare-audio-flags.py 'correctness' 'runs audio correctness checks'
require_text tools/compare-audio-flags.py 'tolerance' 'enforces a numeric tolerance'
require_text tests/fixture-audio-flags.c 'christmas_audio_analysis_update' \
	'fixture exercises the audio analysis path'
require_text tests/fixture-audio-flags.c 'vis_frame_compute' \
	'fixture exercises the visualization FFT path'
require_text tests/fixture-audio-flags.c 'benchmark_min_us' \
	'fixture records a bounded timing'
require_text docs/measurements/audio-flags.json '"cross_compiler"' \
	'records the cross-compiler audio comparison'
require_text docs/measurements/audio-flags.json '"standard-debugoptimized"' \
	'compares the standard debugoptimized level'
require_text docs/measurements/warning-policy.json '"warning_count": 0' \
	'records a clean warning-policy build'

require_text docs/diagnostics.md 'just check' 'documents the check gate'
require_text docs/diagnostics.md 'just deep-check' 'documents the deep-check gate'
require_text docs/diagnostics.md 'just warning-policy' 'documents warning-policy'
require_text docs/diagnostics.md 'measurements/warning-policy.json' \
	'links the warning-policy measurement'
require_text docs/diagnostics.md 'measurements/audio-flags.md' \
	'documents the audio flag findings'
require_text docs/dev-profiles.md 'just check' 'dev profiles documents just check'
require_text docs/dev-profiles.md 'just deep-check' 'dev profiles documents just deep-check'
require_text docs/dev-profiles.md 'just warning-policy' \
	'dev profiles documents just warning-policy'

for dist_file in \
	Justfile \
	docs/dev-profiles.md \
	docs/diagnostics.md \
	docs/measurements/audio-flags.json \
	docs/measurements/audio-flags.md \
	docs/measurements/warning-policy.json \
	meson.build \
	tests/meson.build \
	tests/expected-inventory.json \
	tests/fixture-audio-flags.c \
	tests/test-verification-gates.sh \
	tools/check-warning-policy.py \
	tools/compare-audio-flags.py \
	tools/dev-just.sh \
	tools/dev-meson.sh; do
	require_file "$dist_file"
done
require_text tests/meson.build "'test-verification-gates'" \
	'registers the verification contract test with Meson'
require_text tests/meson.build 'test-verification-gates.sh' \
	'runs the verification contract test from Meson'
require_text tests/meson.build "test_timeout_long_args = ['--timeout', '290']" \
	'centralizes long Meson/runner timeout pairing'
require_text tests/meson.build "test_timeout_extended_args = ['--timeout', '230']" \
	'centralizes extended Meson/runner timeout pairing'
if [ "$(grep -c "'--timeout'" "$srcdir/tests/meson.build")" -eq 2 ]; then
	ok 'test registrations reuse the shared timeout definitions'
else
	not_ok 'test registrations reuse the shared timeout definitions'
fi
if ! grep -q "'--'" "$srcdir/tests/meson.build"; then
	ok 'test registrations pass commands without redundant separators'
else
	not_ok 'test registrations pass commands without redundant separators'
fi
require_text tests/expected-inventory.json '"test-verification-gates"' \
	'records the verification contract test in the expected inventory'

if ! command -v just >/dev/null 2>&1 ||
	! command -v git >/dev/null 2>&1 ||
	! command -v flock >/dev/null 2>&1 ||
	! command -v timeout >/dev/null 2>&1 ||
	! command -v python3 >/dev/null 2>&1; then
	ok "just check runs build, lint, and smoke in order without repeating focused smoke tests (skipped: host tools not available)"
	ok "just check propagates step failures and stops early (skipped: host tools not available)"
	ok "just check propagates a smoke failure after build and lint (skipped: host tools not available)"
	ok "just deep-check runs sanitizers, coverage, warning policy, tsan, and valgrind (skipped: host tools not available)"
	ok "just deep-check propagates failures and keeps optional skips honest (skipped: host tools not available)"
	ok "warning-policy skips a missing compiler without failing (skipped: host tools not available)"
	ok "audio flag comparison passes matching outputs and rejects out-of-tolerance differences (skipped: host tools not available)"
	ok "audio flag comparison skips a missing compiler honestly (skipped: host tools not available)"
	exit "$failures"
fi

python_bin=$(command -v python3)
dir=$(mktemp -d "${TMPDIR:-/tmp}/xmms-gates-test.XXXXXX")
trap 'rm -rf "$dir"' EXIT HUP INT TERM

realbin=$dir/realbin
mkdir -p "$realbin"
for _tool in sh dirname basename git python3 cat sed awk grep head tail \
	mkdir cp mv rm ln chmod mktemp cut tr wc find timeout flock; do
	_where=$(command -v "$_tool" 2>/dev/null || true)
	if [ -n "$_where" ]; then
		ln -s "$_where" "$realbin/$_tool"
	fi
done

fakebin=$dir/fakebin
mkdir -p "$fakebin"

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
	printf 'env CC=%s CCACHE_DISABLE=%s\n' "${CC:-}" "${CCACHE_DISABLE:-}"
} >> "$STUB_LOG"
case ${1:-} in
	setup)
		shift
		case ${1:-} in
			--reconfigure) shift ;;
		esac
		bdir=$1
		werror=0
		for a in "$@"; do
			[ "$a" = -Dwerror=true ] && werror=1
		done
		if [ "${STUB_FAIL:-}" = werror ] && [ "$werror" -eq 1 ]; then
			exit 1
		fi
		mkdir -p "$bdir/xmms" "$bdir/prefs" "$bdir/vis" "$bdir/tests"
		: > "$bdir/build.ninja"
		cat > "$bdir/compile_commands.json" <<'JSON'
[{"directory": ".", "command": "cc -Wall -Werror -Wno-deprecated-declarations -DGLIB_DISABLE_DEPRECATION_WARNINGS -Wno-discarded-qualifiers -Wno-restrict -c x.c", "file": "x.c"}]
JSON
		printf '/* #undef HAVE_GTK_MCP */\n' > "$bdir/config.h"
		printf '#!/bin/sh\nexit 0\n' > "$bdir/xmms/xmms-classic"
		printf '#!/bin/sh\nexit 0\n' > "$bdir/prefs/xmms-prefs"
		printf '#!/bin/sh\nexit 0\n' > "$bdir/vis/xmms-vis"
		chmod +x "$bdir/xmms/xmms-classic" "$bdir/prefs/xmms-prefs" \
			"$bdir/vis/xmms-vis"
		# shellcheck disable=SC2086
		for t in $STUB_TESTS; do
			printf '#!/bin/sh\nexit 0\n' > "$bdir/tests/$t"
			chmod +x "$bdir/tests/$t"
		done
		;;
	compile)
		for a in "$@"; do
			[ "$a" = --clean ] && exit 0
		done
		if [ "${STUB_FAIL:-}" = compile ]; then
			exit 1
		fi
		;;
	test)
		if [ "${STUB_FAIL:-}" = focused ] &&
			! printf '%s\n' "$*" | grep -q -- '--suite smoke'; then
			exit 1
		fi
		if [ "${STUB_FAIL:-}" = smoke ] &&
			printf '%s\n' "$*" | grep -q -- '--suite smoke'; then
			exit 1
		fi
		if [ "${STUB_FAIL:-}" = asan ] &&
			printf '%s\n' "$*" | grep -q 'build/asan'; then
			exit 1
		fi
		printf 'Meson test summary (stub)\n'
		;;
esac
exit 0
EOF

cat >"$fakebin/gcc" <<'EOF'
#!/bin/sh
printf 'gcc (stub) 1.0\n'
EOF
cat >"$fakebin/clang" <<'EOF'
#!/bin/sh
printf 'clang (stub) 1.0\n'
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
{
	printf 'valgrind'
	for a in "$@"; do printf ' %s' "$a"; done
	printf '\n'
} >> "$STUB_LOG"
if [ "${STUB_VALGRIND_FAIL:-0}" -ne 0 ]; then
	exit 99
fi
exit 0
EOF

cat >"$fakebin/gcovr" <<'EOF'
#!/bin/sh
{
	printf 'gcovr'
	for a in "$@"; do printf ' %s' "$a"; done
	printf '\n'
} >> "$STUB_LOG"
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
[ -n "$html" ] && printf '<html><body>coverage stub</body></html>\n' > "$html"
if [ -n "$xml" ]; then
	cat > "$xml" <<'XML'
<?xml version='1.0' encoding='UTF-8'?>
<coverage line-rate="0.5" branch-rate="0.25" lines-valid="10" lines-covered="5" branches-valid="8" branches-covered="2"><packages/></coverage>
XML
fi
[ -n "$json" ] && printf '{"files": []}\n' > "$json"
exit 0
EOF

cat >"$fakebin/python3" <<'EOF'
#!/bin/sh
{
	printf 'python3'
	for a in "$@"; do printf ' %s' "$a"; done
	printf '\n'
} >> "$STUB_LOG"
for a in "$@"; do
	case ${a##*/} in
		run-quality.py)
			exit "${STUB_LINT_RC:-0}"
			;;
		check-warning-policy.py | coverage-report.py | compare-audio-flags.py)
			exec "$REAL_PYTHON" "$@"
			;;
	esac
done
out=
prev=
for a in "$@"; do
	if [ "$prev" = --out ]; then out=$a; fi
	prev=$a
done
if [ -n "$out" ]; then
	mkdir -p "${out%/*}"
	printf '{}\n' > "$out"
fi
exit 0
EOF

chmod +x "$fakebin/ninja" "$fakebin/meson" "$fakebin/gcc" "$fakebin/clang" \
	"$fakebin/valgrind" "$fakebin/gcovr" "$fakebin/python3"

export REAL_PYTHON="$python_bin"
export STUB_LOG="$dir/stub.log"
export STUB_TESTS='test-xentry test-util-header test-xmms-paths test-charset-repair test-ctrlproto test-ctrlsocket-address test-text-filter test-jtf-search test-eq-state test-vis-frame'
: >"$STUB_LOG"
unset XMMS_BUILD_JOBS XMMS_PROFILE XMMS_CCACHE CCACHE_DISABLE CC
unset CCACHE_DIR CCACHE_BASEDIR STUB_FAIL STUB_LINT_RC 2>/dev/null || :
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
	_repo=$1
	_fake=$2
	_data=$3
	_cache=$4
	_sched=$5
	shift 5
	(
		cd "$_repo" || exit 1
		CC=definitely-missing-tsan-cc \
			PATH="$_fake:$PATH" \
			XDG_DATA_HOME="$_data" \
			XDG_CACHE_HOME="$_cache" \
			XMMS_SCHED_DIR="$_sched" \
			just "$@"
	)
}

line_of()
{
	_pattern=$1
	grep -n -- "$_pattern" "$STUB_LOG" | head -1 | cut -d: -f1
}

repo_check=$dir/repo-check
make_repo "$repo_check"
data_check=$dir/data-check
cache_check=$dir/cache-check
sched_check=$dir/sched-check

rc=0
out=$(run_just_in "$repo_check" "$fakebin" "$data_check" "$cache_check" \
	"$sched_check" check 2>&1) || rc=$?
first_compile=$(line_of '^meson compile -C .*build/debug -j 6$')
lint_line=$(line_of '^python3 .*run-quality.py lint$')
smoke_line=$(line_of '^meson test -C .*build/debug --no-rebuild --print-errorlogs --suite smoke$')
if [ "$rc" -eq 0 ] &&
	[ -n "$first_compile" ] && [ -n "$lint_line" ] && [ -n "$smoke_line" ] &&
	[ "$first_compile" -lt "$lint_line" ] &&
	[ "$lint_line" -lt "$smoke_line" ] &&
	printf '%s\n' "$out" | grep -q 'dev-just: check: step 1/3: build (debug profile)' &&
	printf '%s\n' "$out" | grep -q 'dev-just: check: step 3/3 passed: smoke suite (debug profile)' &&
	printf '%s\n' "$out" | grep -q 'dev-just: check passed' &&
	[ "$(grep -c '^meson test ' "$STUB_LOG")" -eq 1 ] &&
	! grep -q 'test-xentry test-util-header test-xmms-paths' "$STUB_LOG"; then
	ok "just check runs build, lint, and smoke in order without repeating focused smoke tests"
else
	not_ok "just check runs build, lint, and smoke in order without repeating focused smoke tests (rc $rc)"
fi

: >"$STUB_LOG"
rc=0
out=$(STUB_FAIL=compile run_just_in "$repo_check" "$fakebin" "$data_check" \
	"$cache_check" "$sched_check" check 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'check failed at step 1/3' &&
	! grep -q '^meson test ' "$STUB_LOG" &&
	! grep -q 'run-quality.py' "$STUB_LOG"; then
	ok "just check fails fast when the build step fails"
else
	not_ok "just check fails fast when the build step fails (rc $rc)"
fi

: >"$STUB_LOG"
rc=0
out=$(STUB_LINT_RC=3 run_just_in "$repo_check" "$fakebin" "$data_check" \
	"$cache_check" "$sched_check" check 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'check failed at step 2/3' &&
	grep -q '^meson compile -C .*build/debug -j 6$' "$STUB_LOG" &&
	! grep -q -- '--suite smoke' "$STUB_LOG"; then
	ok "just check propagates lint failure and stops before smoke"
else
	not_ok "just check propagates lint failure and stops before smoke (rc $rc)"
fi

: >"$STUB_LOG"
rc=0
out=$(STUB_FAIL=smoke run_just_in "$repo_check" "$fakebin" "$data_check" \
	"$cache_check" "$sched_check" check 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'check failed at step 3/3' &&
	grep -q '^meson compile -C .*build/debug -j 6$' "$STUB_LOG" &&
	grep -q '^python3 .*run-quality.py lint$' "$STUB_LOG" &&
	! printf '%s\n' "$out" | grep -q 'check passed'; then
	ok "just check propagates a smoke failure after build and lint"
else
	not_ok "just check propagates a smoke failure after build and lint (rc $rc)"
fi

repo_deep=$dir/repo-deep
make_repo "$repo_deep"
data_deep=$dir/data-deep
cache_deep=$dir/cache-deep
sched_deep=$dir/sched-deep

: >"$STUB_LOG"
rc=0
out=$(run_just_in "$repo_deep" "$fakebin" "$data_deep" "$cache_deep" \
	"$sched_deep" deep-check 2>&1) || rc=$?
asan_line=$(line_of '^meson setup .*build/asan .* -Db_sanitize=address$')
ubsan_line=$(line_of '^meson setup .*build/ubsan .* -Db_sanitize=undefined$')
coverage_line=$(line_of '^meson setup .*build/coverage .* -Db_coverage=true$')
warning_line=$(line_of '^meson setup .* -Dwerror=true$')
valgrind_line=$(line_of '^valgrind --quiet')
if [ "$rc" -eq 0 ] &&
	[ -n "$asan_line" ] && [ -n "$ubsan_line" ] &&
	[ -n "$coverage_line" ] && [ -n "$warning_line" ] &&
	[ -n "$valgrind_line" ] &&
	[ "$asan_line" -lt "$ubsan_line" ] &&
	[ "$ubsan_line" -lt "$coverage_line" ] &&
	[ "$coverage_line" -lt "$warning_line" ] &&
	[ "$warning_line" -lt "$valgrind_line" ] &&
	printf '%s\n' "$out" | grep -q 'dev-just: deep-check: step 1/6' &&
	printf '%s\n' "$out" | grep -q 'dev-just: deep-check: step 6/6 passed' &&
	printf '%s\n' "$out" | grep -q 'skip tsan:' &&
	printf '%s\n' "$out" | grep -q 'warning-policy: gcc .*: ok' &&
	printf '%s\n' "$out" | grep -q 'warning-policy: clang .*: ok' &&
	printf '%s\n' "$out" | grep -q 'dev-just: deep-check passed' &&
	! grep -q '^meson setup .*build/tsan' "$STUB_LOG"; then
	ok "just deep-check runs sanitizers, coverage, warning policy, tsan, and valgrind"
else
	not_ok "just deep-check runs sanitizers, coverage, warning policy, tsan, and valgrind (rc $rc)"
fi

: >"$STUB_LOG"
rc=0
out=$(STUB_FAIL=asan run_just_in "$repo_deep" "$fakebin" "$data_deep" \
	"$cache_deep" "$sched_deep" deep-check 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'deep-check failed at step 1/6' &&
	! grep -q 'build/ubsan' "$STUB_LOG"; then
	ok "just deep-check fails fast on sanitizer findings"
else
	not_ok "just deep-check fails fast on sanitizer findings (rc $rc)"
fi

: >"$STUB_LOG"
rc=0
out=$(STUB_FAIL=werror run_just_in "$repo_deep" "$fakebin" "$data_deep" \
	"$cache_deep" "$sched_deep" deep-check 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'deep-check failed at step 4/6' &&
	! grep -q '^valgrind ' "$STUB_LOG"; then
	ok "just deep-check propagates warning-policy failure and stops before valgrind"
else
	not_ok "just deep-check propagates warning-policy failure and stops before valgrind (rc $rc)"
fi

skipbin=$dir/skipbin
mkdir -p "$skipbin"
cp "$fakebin/meson" "$fakebin/ninja" "$fakebin/gcc" "$skipbin/"
chmod +x "$skipbin/meson" "$skipbin/ninja" "$skipbin/gcc"
rc=0
out=$(PATH="$skipbin:$realbin" "$python_bin" "$tools/check-warning-policy.py" \
	--jobs 2 --out "$dir/warning-skip.json" 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'skip clang: not found in PATH' &&
	grep -q '"passed": true' "$dir/warning-skip.json" &&
	grep -q '"compiler": "clang"' "$dir/warning-skip.json"; then
	ok "warning-policy skips a missing compiler without failing"
else
	not_ok "warning-policy skips a missing compiler without failing (rc $rc)"
fi

audio_bin=$dir/audio-bin
mkdir -p "$audio_bin"
cat >"$audio_bin/pkg-config" <<'EOF'
#!/bin/sh
case ${1:-} in
	--cflags) printf '%s\n' '-I/stub/include' ;;
	--libs) printf '%s\n' '-lglib-2.0' ;;
	*) exit 1 ;;
esac
exit 0
EOF
cat >"$audio_bin/compiler" <<'EOF'
#!/bin/sh
if [ "${1:-}" = --version ]; then
	printf '%s (stub) 1.0\n' "${0##*/}"
	exit 0
fi
{
	printf '%s' "${0##*/}"
	for a in "$@"; do printf ' %s' "$a"; done
	printf '\n'
} >> "$STUB_LOG"
out=
prev=
for a in "$@"; do
	if [ "$prev" = -o ]; then out=$a; fi
	prev=$a
done
variant=same
for a in "$@"; do
	if [ "$a" = -ffast-math ] && [ "${STUB_AUDIO_BAD_FASTMATH:-0}" = 1 ]; then
		variant=bad
	fi
done
mkdir -p "${out%/*}"
case ${out##*/} in
	audio-flags-fixture)
		cat > "$out" <<FIXTURE
#!/bin/sh
if [ "$variant" = bad ]; then
	printf 'value 0 0 0.75\n'
	printf 'hash fedcba9876543210\n'
else
	printf 'value 0 0 0.5\n'
	printf 'hash 0123456789abcdef\n'
fi
printf 'frames 480\n'
printf 'beat_count 1\n'
printf 'idle 0\n'
printf 'benchmark_min_us 1000\n'
printf 'benchmark_frames 480\n'
printf 'benchmark_iterations 1\n'
FIXTURE
		;;
	*)
		printf '#!/bin/sh\nexit 0\n' > "$out"
		;;
esac
chmod +x "$out"
exit 0
EOF
cp "$audio_bin/compiler" "$audio_bin/gcc"
cp "$audio_bin/compiler" "$audio_bin/clang"
rm "$audio_bin/compiler"
chmod +x "$audio_bin/pkg-config" "$audio_bin/gcc" "$audio_bin/clang"
: >"$STUB_LOG"
rc=0
out=$(PATH="$audio_bin:$realbin" "$python_bin" "$tools/compare-audio-flags.py" \
	--benchmark-iterations 1 --out "$dir/audio.json" 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'audio-flags: gcc .*: ok' &&
	printf '%s\n' "$out" | grep -q 'audio-flags: clang .*: ok' &&
	grep -q '"bit_exact": true' "$dir/audio.json" &&
	grep -q '"cross_compiler"' "$dir/audio.json" &&
	grep -q '"passed": true' "$dir/audio.json"; then
	ok "audio flag comparison passes matching outputs"
else
	not_ok "audio flag comparison passes matching outputs (rc $rc)"
fi

: >"$STUB_LOG"
rc=0
out=$(STUB_AUDIO_BAD_FASTMATH=1 \
	PATH="$audio_bin:$realbin" "$python_bin" "$tools/compare-audio-flags.py" \
	--benchmark-iterations 1 --out "$dir/audio-bad.json" 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'exceeds tolerance' &&
	grep -q '"passed": false' "$dir/audio-bad.json"; then
	ok "audio flag comparison rejects out-of-tolerance differences"
else
	not_ok "audio flag comparison rejects out-of-tolerance differences (rc $rc)"
fi

rm "$audio_bin/clang"
: >"$STUB_LOG"
rc=0
out=$(PATH="$audio_bin:$realbin" "$python_bin" "$tools/compare-audio-flags.py" \
	--benchmark-iterations 1 --out "$dir/audio-skip.json" 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'skip clang: not found in PATH' &&
	grep -q '"compiler": "clang"' "$dir/audio-skip.json" &&
	grep -q '"passed": true' "$dir/audio-skip.json"; then
	ok "audio flag comparison skips a missing compiler honestly"
else
	not_ok "audio flag comparison skips a missing compiler honestly (rc $rc)"
fi

require_text .github/workflows/release-gates.yml \
	'sh tools/meson-test-selection.sh "$BUILD_DIR" "$TEST_SELECTION" --list' \
	'compares PR and full selections in the release-gates Meson worker'
require_text .github/workflows/release-gates.yml \
	"XMMS_PR_REQUIRE_RESULTS: '1'" \
	'enforces strict PR result checks in the release-gates Meson worker'
require_text .github/workflows/nightly.yml \
	'sh tools/ci-steps.sh meson-test build/ci full' \
	'keeps the nightly full test selection explicit'
require_text .github/workflows/nightly.yml \
	'sh tools/meson-test-selection.sh build/ci full --check-deferred' \
	'verifies deferred PR scenarios run in the nightly full selection'

if [ -f "$tools/meson-test-selection.sh" ] && [ -f "$srcdir/tests/expected-inventory.json" ]; then
	sel_build=$dir/selection-build
	mkdir -p "$sel_build/meson-info" "$sel_build/meson-logs"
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
	counts=$("$python_bin" - "$srcdir/tests/expected-inventory.json" <<'PY'
import json
import sys
from pathlib import Path

inventory = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8"))
tests = inventory["tests"]
pr = inventory["pr"]
core = len(pr["core"])
suite = len(set(
    name for name, entry in tests.items()
    if any(item in entry.get("suites", []) for item in pr["suites"])
))
full = len(tests)
deferred = full - core - suite
windows = len(inventory.get("quarantine", {}).get("entries", []))
ui_sets = len(inventory.get("ui_case_sets", {}).get("sets", {}))
print(core, suite, core + suite, full, deferred, windows, ui_sets)
PY
)
	old_ifs=$IFS
	IFS=' '
	set -- $counts
	IFS=$old_ifs
	exp_core=$1
	exp_suite=$2
	exp_total=$3
	exp_full=$4
	exp_deferred=$5
	exp_windows=$6
	exp_ui_sets=$7

	rc=0
	out=$(PATH="$realbin" sh "$tools/meson-test-selection.sh" \
		"$sel_build" pr --list 2>&1) || rc=$?
	if [ "$rc" -eq 0 ] &&
		printf '%s\n' "$out" | grep -q "pr core ($exp_core tests)" &&
		printf '%s\n' "$out" | grep -q "pr suites ($exp_suite tests)" &&
		printf '%s\n' "$out" | grep -q "pr total ($exp_total tests)" &&
		printf '%s\n' "$out" | grep -q "full ($exp_full tests)" &&
		printf '%s\n' "$out" | grep -q "deferred from PR ($exp_deferred tests)" &&
		printf '%s\n' "$out" | grep -q 'launch-and-control: test-bare-launch' &&
		printf '%s\n' "$out" | grep -q 'comparison OK: PR selection is a subset of full'; then
		ok 'selection report prints and compares the PR and full selections'
	else
		not_ok "selection report prints and compares the PR and full selections (rc $rc)"
		printf '%s\n' "$out" >&2
	fi

	for registration_case in suite-mismatch missing-test extra-test; do
		bad_build=$dir/registration-$registration_case
		mkdir -p "$bad_build/meson-info"
		cp "$sel_build/meson-info/intro-tests.json" \
			"$bad_build/meson-info/intro-tests.json"
		"$python_bin" - "$bad_build/meson-info/intro-tests.json" \
			"$registration_case" <<'PY'
import json
import sys
from pathlib import Path

path = Path(sys.argv[1])
case = sys.argv[2]
entries = json.loads(path.read_text(encoding="utf-8"))
if case == "suite-mismatch":
    for entry in entries:
        if entry["name"] == "test-ffaudio":
            entry["suite"] = [
                item for item in entry["suite"] if not item.endswith(":audio-fast")
            ]
elif case == "missing-test":
    entries = [entry for entry in entries if entry["name"] != "test-charset-repair"]
else:
    entries.append({
        "name": "test-registration-extra",
        "suite": ["xmms-classic:unit"],
    })
path.write_text(json.dumps(entries), encoding="utf-8")
PY
		rc=0
		out=$(PATH="$realbin" sh "$tools/meson-test-selection.sh" \
			"$bad_build" pr --list 2>&1) || rc=$?
		case $registration_case in
			suite-mismatch)
				expected_error='inventory suites for test-ffaudio do not match Meson registration'
				ok_label='selection report rejects registered suites that differ from inventory'
				;;
			missing-test)
				expected_error='inventory test is not registered in Meson: test-charset-repair'
				ok_label='selection report rejects an inventory test missing from Meson registration'
				;;
			extra-test)
				expected_error='registered Meson test is not in the inventory: test-registration-extra'
				ok_label='selection report rejects an extra Meson registration missing from inventory'
				;;
		esac
		if [ "$rc" -ne 0 ] &&
			printf '%s\n' "$out" | grep -q "$expected_error"; then
			ok "$ok_label"
		else
			not_ok "$ok_label (rc $rc)"
			printf '%s\n' "$out" >&2
		fi
	done

	write_pr_logs()
	{
		target=$1
		mode=${2:-ok}
		mkdir -p "$target/meson-logs" "$target/meson-info"
		if [ "$target" != "$sel_build" ]; then
			cp "$sel_build/meson-info/intro-tests.json" \
				"$target/meson-info/intro-tests.json"
		fi
		"$python_bin" - "$srcdir/tests/expected-inventory.json" \
			"$target/meson-logs" "$mode" <<'PY'
import json
import sys
from pathlib import Path

inventory = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8"))
logs = Path(sys.argv[2])
mode = sys.argv[3]
tests = inventory["tests"]
pr = inventory["pr"]
core = pr["core"]
suite_tests = sorted(
    name
    for name, entry in tests.items()
    if any(suite in entry["suites"] for suite in pr["suites"])
)

def entry(name, drop_case=False, skip=False, extra_case=False):
    if skip:
        return {
            "name": name,
            "result": "SKIP",
            "stdout": "",
            "stderr": "unexpected skip: test dependency missing\n",
        }
    cases = tests[name].get("required_cases", [])
    lines = []
    dropped = False
    for number, case in enumerate(cases, 1):
        if drop_case and not dropped:
            dropped = True
            continue
        lines.append(f"ok {number} {case}")
    if extra_case:
        lines.append("ok 999 /ffaudio/policy/unlisted")
    return {
        "name": name,
        "result": "OK",
        "stdout": ("\n".join(lines) + "\n") if lines else "",
        "stderr": "",
    }

quarantine_tests = sorted(
    item["test"] for item in inventory.get("quarantine", {}).get("entries", [])
)

# Pytest case accountability modes (xmms-classic-tzkp.3.2): every malformed,
# skipped, failed, duplicated or missing pytest-shaped result must fail the
# strict PR result check through the real consumer.
pytest_cases = [
    "ok 1 /cli/help/long",
    "ok 2 /cli/help/short",
    "ok 3 /cli/version/long",
    "ok 4 /cli/version/short",
]

def pytest_entry(mode):
    if mode == "pytest-skip-required":
        lines = [
            line + " # SKIP audio hardware busy"
            if line.endswith(" /cli/help/long") else line
            for line in pytest_cases
        ]
        return {"name": "test-pytest-cli-cases", "result": "OK",
                "stdout": "\n".join(lines) + "\n", "stderr": ""}
    if mode == "pytest-duplicate":
        dup = pytest_cases[0]
        lines = [dup, dup] + pytest_cases[1:]
        return {"name": "test-pytest-cli-cases", "result": "OK",
                "stdout": "\n".join(lines) + "\n", "stderr": ""}
    if mode == "pytest-failed-case":
        lines = [
            line.replace("ok ", "not ok ", 1)
            if line.endswith(" /cli/help/short") else line
            for line in pytest_cases
        ]
        return {"name": "test-pytest-cli-cases", "result": "OK",
                "stdout": "\n".join(lines) + "\n", "stderr": ""}
    if mode == "pytest-provision":
        return {"name": "test-pytest-cli-cases", "result": "FAIL",
                "stdout": "",
                "stderr": "run-cases.sh: no pytest environment at "
                          "/home/xmms/.venv; run tools/"
                          "provision-pytest-env.sh first\n"}
    if mode == "pytest-timeout":
        return {"name": "test-pytest-cli-cases", "result": "TIMEOUT",
                "stdout": pytest_cases[0] + "\n",
                "stderr": "test timed out\n"}
    if mode == "pytest-interrupted":
        return {"name": "test-pytest-cli-cases", "result": "INTERRUPT",
                "stdout": "", "stderr": "interrupted by the runner\n"}
    if mode == "pytest-empty":
        return {"name": "test-pytest-cli-cases", "result": "OK",
                "stdout": "", "stderr": ""}
    if mode == "pytest-collection-error":
        return {"name": "test-pytest-cli-cases", "result": "FAIL",
                "stdout": "",
                "stderr": "ERROR tests/pytest/test_cli.py: collection "
                          "failed: ImportError while importing conftest\n"}
    return None

for filename, names in (
    ("pr-core.json", core),
    ("pr-audio-fast.json", suite_tests),
    ("pr-quarantine.json", quarantine_tests),
):
    with (logs / filename).open("w", encoding="utf-8") as stream:
        for index, name in enumerate(names):
            if mode.startswith("pytest-") and \
                    name == "test-pytest-cli-cases":
                if mode == "pytest-missing-result":
                    continue
                special = pytest_entry(mode)
                if special is not None:
                    stream.write(json.dumps(special) + "\n")
                    continue
            drop = mode == "missing-case" and filename == "pr-core.json" and index == 0
            skip = mode == "skip" and filename == "pr-core.json" and index == 0
            extra = mode == "extra-case" and filename == "pr-audio-fast.json" and name == "test-ffaudio"
            stream.write(json.dumps(entry(name, drop, skip, extra)) + "\n")
PY
	}

	write_pr_logs "$sel_build"
	rc=0
	out=$(PATH="$realbin" sh "$tools/meson-test-selection.sh" \
		"$sel_build" pr --check-results 2>&1) || rc=$?
	if [ "$rc" -eq 0 ] &&
		printf '%s\n' "$out" | grep -q "PR results OK: $exp_core core tests, $exp_suite fast-audio tests" &&
		printf '%s\n' "$out" | grep -q 'no skips'; then
		ok 'strict PR result check accepts complete required results'
	else
		not_ok "strict PR result check accepts complete required results (rc $rc)"
		printf '%s\n' "$out" >&2
	fi

	missing_case_build=$dir/selection-missing-case
	write_pr_logs "$missing_case_build" missing-case
	rc=0
	out=$(PATH="$realbin" sh "$tools/meson-test-selection.sh" \
		"$missing_case_build" pr --check-results 2>&1) || rc=$?
	if [ "$rc" -ne 0 ] &&
		printf '%s\n' "$out" | grep -q 'omitted required TAP case'; then
		ok 'strict PR result check rejects an omitted required case'
	else
		not_ok "strict PR result check rejects an omitted required case (rc $rc)"
		printf '%s\n' "$out" >&2
	fi

	extra_case_build=$dir/selection-extra-case
	write_pr_logs "$extra_case_build" extra-case
	rc=0
	out=$(PATH="$realbin" sh "$tools/meson-test-selection.sh" \
		"$extra_case_build" pr --check-results 2>&1) || rc=$?
	if [ "$rc" -ne 0 ] &&
		printf '%s\n' "$out" | grep -q 'unlisted executed TAP case /ffaudio/policy/unlisted'; then
		ok 'strict PR result check rejects an extra unlisted exact case'
	else
		not_ok "strict PR result check rejects an extra unlisted exact case (rc $rc)"
		printf '%s\n' "$out" >&2
	fi

	pytest_reject()
	{
		mode=$1
		needle=$2
		description=$3
		build=$dir/selection-$mode
		write_pr_logs "$build" "$mode"
		rc=0
		out=$(PATH="$realbin" sh "$tools/meson-test-selection.sh" \
			"$build" pr --check-results 2>&1) || rc=$?
		if [ "$rc" -ne 0 ] &&
			printf '%s\n' "$out" | grep -qF -- "$needle"; then
			ok "$description"
		else
			not_ok "$description (rc $rc)"
			printf '%s\n' "$out" >&2
		fi
	}

	pytest_reject pytest-skip-required \
		'unexpected skipped TAP case /cli/help/long' \
		'strict PR result check rejects a skipped required pytest case'
	pytest_reject pytest-duplicate \
		'duplicate TAP case /cli/help/long' \
		'strict PR result check rejects a duplicate pytest case'
	pytest_reject pytest-failed-case \
		'failed TAP case /cli/help/short' \
		'strict PR result check rejects a failed pytest case'
	pytest_reject pytest-provision \
		"required PR test test-pytest-cli-cases result is 'FAIL'" \
		'strict PR result check rejects a pytest provisioning failure'
	pytest_reject pytest-timeout \
		"result is 'TIMEOUT'" \
		'strict PR result check rejects a timed out pytest test'
	pytest_reject pytest-interrupted \
		"result is 'INTERRUPT'" \
		'strict PR result check rejects an interrupted pytest test'
	pytest_reject pytest-empty \
		'omitted required TAP case /cli/help/long' \
		'strict PR result check rejects an empty pytest log'
	pytest_reject pytest-collection-error \
		"result is 'FAIL'" \
		'strict PR result check rejects a pytest collection error'
	pytest_reject pytest-missing-result \
		'omitted required PR core test result: test-pytest-cli-cases' \
		'strict PR result check rejects a missing pytest result'

	extra_test_build=$dir/selection-extra-test
	write_pr_logs "$extra_test_build"
	printf '%s\n' '{"name":"test-extra-result","result":"OK","stdout":"","stderr":""}' \
		>> "$extra_test_build/meson-logs/pr-core.json"
	rc=0
	out=$(PATH="$realbin" sh "$tools/meson-test-selection.sh" \
		"$extra_test_build" pr --check-results 2>&1) || rc=$?
	if [ "$rc" -ne 0 ] &&
		printf '%s\n' "$out" | grep -q 'unexpected PR core test result: test-extra-result'; then
		ok 'strict PR result check rejects an extra result outside the selection'
	else
		not_ok "strict PR result check rejects an extra result outside the selection (rc $rc)"
		printf '%s\n' "$out" >&2
	fi

	skip_build=$dir/selection-skip
	write_pr_logs "$skip_build" skip
	rc=0
	out=$(PATH="$realbin" sh "$tools/meson-test-selection.sh" \
		"$skip_build" pr --check-results 2>&1) || rc=$?
	if [ "$rc" -ne 0 ] &&
		printf '%s\n' "$out" | grep -q 'unexpected skip for test-charset-repair'; then
		ok 'strict PR result check rejects an unexpected skip'
	else
		not_ok "strict PR result check rejects an unexpected skip (rc $rc)"
		printf '%s\n' "$out" >&2
	fi

	write_full_log()
	{
		target=$1
		mode=${2:-ok}
		mkdir -p "$target/meson-logs" "$target/meson-info"
		if [ "$target" != "$sel_build" ]; then
			cp "$sel_build/meson-info/intro-tests.json" \
				"$target/meson-info/intro-tests.json"
		fi
		"$python_bin" - "$srcdir/tests/expected-inventory.json" \
			"$target/meson-logs/testlog.json" "$mode" <<'PY'
import json
import sys
from pathlib import Path

inventory = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8"))
path = Path(sys.argv[2])
mode = sys.argv[3]
tests = inventory["tests"]
with path.open("w", encoding="utf-8") as stream:
    for name, entry_data in tests.items():
        if mode == "missing-window" and name == "test-scale-seams":
            continue
        if mode == "skipped-window" and name == "test-first-drag-e2e":
            entry = {
                "name": name,
                "result": "SKIP",
                "stdout": "",
                "stderr": "test-first-drag-e2e: SKIP (coverviewerxp plugin not built)\n",
            }
        elif mode == "documented-skip" and name == "test-alsa-mixer-probe":
            reason = next(
                item["reason"]
                for item in entry_data["skip_policies"]
                if "ALSA development files not available" in item["reason"]
            )
            entry = {
                "name": name,
                "result": "SKIP",
                "stdout": "",
                "stderr": reason + "\n",
            }
        else:
            cases = list(entry_data.get("required_cases", []))
            if mode == "allowed-executed" and name == "test-profile-coexistence":
                cases.extend(
                    item["case"]
                    for item in entry_data.get("allowed_case_skips", [])
                    if item["case"] not in cases
                )
            lines = [
                f"ok {number} {case}"
                for number, case in enumerate(cases, 1)
            ]
            entry = {
                "name": name,
                "result": "OK",
                "stdout": ("\n".join(lines) + "\n") if lines else "",
                "stderr": "",
            }
        stream.write(json.dumps(entry) + "\n")
PY
	}

	full_build=$dir/selection-full
	write_full_log "$full_build"
	rc=0
	out=$(PATH="$realbin" sh "$tools/meson-test-selection.sh" \
		"$full_build" full --check-deferred 2>&1) || rc=$?
	if [ "$rc" -eq 0 ] &&
		printf '%s\n' "$out" | grep -q "deferred coverage OK: $exp_deferred deferred tests" &&
		printf '%s\n' "$out" | grep -q "pr-deferred windows $exp_windows/$exp_windows OK" &&
		printf '%s\n' "$out" | grep -q "ui full matrices $exp_ui_sets/$exp_ui_sets OK"; then
		ok 'deferred coverage check proves the PR-deferred scenarios execute in full'
	else
		not_ok "deferred coverage check proves the PR-deferred scenarios execute in full (rc $rc)"
		printf '%s\n' "$out" >&2
	fi

	documented_skip_build=$dir/selection-documented-skip
	write_full_log "$documented_skip_build" documented-skip
	rc=0
	out=$(PATH="$realbin" sh "$tools/meson-test-selection.sh" \
		"$documented_skip_build" full --check-deferred 2>&1) || rc=$?
	if [ "$rc" -eq 0 ] &&
		printf '%s\n' "$out" | grep -q '1 documented optional skips'; then
		ok 'deferred coverage accepts a documented optional feature skip'
	else
		not_ok "deferred coverage accepts a documented optional feature skip (rc $rc)"
		printf '%s\n' "$out" >&2
	fi

	allowed_case_build=$dir/selection-allowed-executed
	write_full_log "$allowed_case_build" allowed-executed
	rc=0
	out=$(PATH="$realbin" sh "$tools/meson-test-selection.sh" \
		"$allowed_case_build" full --check-deferred 2>&1) || rc=$?
	if [ "$rc" -eq 0 ] &&
		printf '%s\n' "$out" | grep -q "deferred coverage OK: $exp_deferred deferred tests" &&
		! printf '%s\n' "$out" | grep -q 'unlisted executed TAP case'; then
		ok 'deferred coverage accepts an executed allowed case under exact cases'
	else
		not_ok "deferred coverage accepts an executed allowed case under exact cases (rc $rc)"
		printf '%s\n' "$out" >&2
	fi

	missing_window_build=$dir/selection-missing-window
	write_full_log "$missing_window_build" missing-window
	rc=0
	out=$(PATH="$realbin" sh "$tools/meson-test-selection.sh" \
		"$missing_window_build" full --check-deferred 2>&1) || rc=$?
	if [ "$rc" -ne 0 ] &&
		printf '%s\n' "$out" | grep -q 'deferred test did not execute: test-scale-seams'; then
		ok 'deferred coverage check rejects a deferred scenario that did not run'
	else
		not_ok "deferred coverage check rejects a deferred scenario that did not run (rc $rc)"
		printf '%s\n' "$out" >&2
	fi

	skipped_window_build=$dir/selection-skipped-window
	write_full_log "$skipped_window_build" skipped-window
	rc=0
	out=$(PATH="$realbin" sh "$tools/meson-test-selection.sh" \
		"$skipped_window_build" full --check-deferred 2>&1) || rc=$?
	if [ "$rc" -ne 0 ] &&
		printf '%s\n' "$out" | grep -q 'unexpected skip for test-first-drag-e2e'; then
		ok 'deferred coverage check rejects a skipped PR-deferred scenario'
	else
		not_ok "deferred coverage check rejects a skipped PR-deferred scenario (rc $rc)"
		printf '%s\n' "$out" >&2
	fi

	unmapped_root=$dir/selection-unmapped
	mkdir -p "$unmapped_root/tools" "$unmapped_root/tests"
	cp "$tools/meson-test-selection.sh" "$unmapped_root/tools/meson-test-selection.sh"
	"$python_bin" - "$srcdir/tests/expected-inventory.json" \
		"$unmapped_root/tests/expected-inventory.json" <<'PY'
import json
import sys
from pathlib import Path

data = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8"))
data["pr"]["core"].remove("test-bare-launch")
Path(sys.argv[2]).write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")
PY
	rc=0
	out=$(PATH="$realbin" sh "$unmapped_root/tools/meson-test-selection.sh" \
		"$sel_build" pr --list 2>&1) || rc=$?
	if [ "$rc" -ne 0 ] &&
		printf '%s\n' "$out" | grep -q 'maps unselected test: test-bare-launch'; then
		ok 'selection report rejects a mapped behaviour missing from the selection'
	else
		not_ok "selection report rejects a mapped behaviour missing from the selection (rc $rc)"
		printf '%s\n' "$out" >&2
	fi

	fail_selection_bin=$dir/selection-fail-bin
	mkdir -p "$fail_selection_bin"
	printf '%s\n' '#!/bin/sh' 'exit 1' > "$fail_selection_bin/meson"
	chmod +x "$fail_selection_bin/meson"
	rc=0
	out=$(PATH="$fail_selection_bin:$realbin" sh "$tools/meson-test-selection.sh" \
		"$sel_build" pr --no-rebuild 2>&1) || rc=$?
	if [ "$rc" -ne 0 ] &&
		printf '%s\n' "$out" | grep -q 'meson-test-selection: pr core' &&
		! printf '%s\n' "$out" | grep -q 'pr audio-fast'; then
		ok 'a failing PR selection worker stops the remaining selection'
	else
		not_ok "a failing PR selection worker stops the remaining selection (rc $rc)"
		printf '%s\n' "$out" >&2
	fi

	for fallback_path in unknown/file.bin libxmms/configfile.c \
		tests/meson.build tools/classify-changes.sh \
		tests/expected-inventory.json
	do
		rc=0
		scope=$(PATH="$realbin" sh "$tools/classify-changes.sh" --scope \
			pull_request "$fallback_path" 2>&1) || rc=$?
		code=$(PATH="$realbin" sh "$tools/classify-changes.sh" \
			pull_request "$fallback_path" 2>&1) || rc=$?
		if [ "$rc" -eq 0 ] && [ "$scope" = player ] && [ "$code" = true ]; then
			ok "shared or unclassified path $fallback_path takes the player fallback"
		else
			not_ok "shared or unclassified path $fallback_path takes the player fallback (scope=$scope code=$code rc=$rc)"
		fi
	done
else
	ok 'selection report prints and compares the PR and full selections (skipped: selection tools not available)'
	ok 'strict PR result check accepts complete required results (skipped: selection tools not available)'
	ok 'strict PR result check rejects an omitted required case (skipped: selection tools not available)'
	ok 'strict PR result check rejects an unexpected skip (skipped: selection tools not available)'
	ok 'strict PR result check rejects a skipped required pytest case (skipped: selection tools not available)'
	ok 'strict PR result check rejects a duplicate pytest case (skipped: selection tools not available)'
	ok 'strict PR result check rejects a failed pytest case (skipped: selection tools not available)'
	ok 'strict PR result check rejects a pytest provisioning failure (skipped: selection tools not available)'
	ok 'strict PR result check rejects a timed out pytest test (skipped: selection tools not available)'
	ok 'strict PR result check rejects an interrupted pytest test (skipped: selection tools not available)'
	ok 'strict PR result check rejects an empty pytest log (skipped: selection tools not available)'
	ok 'strict PR result check rejects a pytest collection error (skipped: selection tools not available)'
	ok 'strict PR result check rejects a missing pytest result (skipped: selection tools not available)'
	ok 'deferred coverage check proves the PR-deferred scenarios execute in full (skipped: selection tools not available)'
	ok 'deferred coverage check rejects a deferred scenario that did not run (skipped: selection tools not available)'
	ok 'deferred coverage check rejects a skipped PR-deferred scenario (skipped: selection tools not available)'
	ok 'selection report rejects a mapped behaviour missing from the selection (skipped: selection tools not available)'
	ok 'a failing PR selection worker stops the remaining selection (skipped: selection tools not available)'
fi

if test "$failures" -ne 0; then
	echo "$failures verification gate checks failed" >&2
	exit 1
fi
