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
require_text tools/dev-just.sh 'focused tests (debug profile)' 'runs focused tests in check'
require_text tools/dev-just.sh 'lint (Cppcheck and changed-code checks)' 'runs lint in check'
require_text tools/dev-just.sh 'smoke suite (debug profile)' 'runs smoke in check'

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
	tests/Makefile \
	tests/meson.build \
	tests/expected-inventory.json \
	tests/fixture-audio-flags.c \
	tests/test-verification-gates.sh \
	tools/check-warning-policy.py \
	tools/compare-audio-flags.py \
	tools/dev-just.sh \
	tools/dev-meson.sh; do
	require_text Makefile.am "$dist_file" "Makefile.am distributes $dist_file"
	require_text Makefile.in "$dist_file" "Makefile.in ships $dist_file"
done
require_text tests/Makefile 'test-verification-gates:' \
	'registers the verification contract test with Autotools'
require_text tests/Makefile 'test-verification-gates' \
	'lists the verification contract test in the Autotools inventory'
require_text tests/meson.build "'test-verification-gates'" \
	'registers the verification contract test with Meson'
require_text tests/meson.build 'test-verification-gates.sh' \
	'runs the verification contract test from Meson'
require_text tests/expected-inventory.json '"test-verification-gates"' \
	'records the verification contract test in the expected inventory'

if ! command -v just >/dev/null 2>&1 ||
	! command -v git >/dev/null 2>&1 ||
	! command -v flock >/dev/null 2>&1 ||
	! command -v timeout >/dev/null 2>&1 ||
	! command -v python3 >/dev/null 2>&1; then
	ok "just check runs build, focused tests, lint, and smoke in order (skipped: host tools not available)"
	ok "just check propagates step failures and stops early (skipped: host tools not available)"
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
focused_line=$(line_of '^meson test -C .*build/debug --no-rebuild --print-errorlogs test-xentry test-util-header test-xmms-paths$')
lint_line=$(line_of '^python3 .*run-quality.py lint$')
smoke_line=$(line_of '^meson test -C .*build/debug --no-rebuild --print-errorlogs --suite smoke$')
if [ "$rc" -eq 0 ] &&
	[ -n "$first_compile" ] && [ -n "$focused_line" ] &&
	[ -n "$lint_line" ] && [ -n "$smoke_line" ] &&
	[ "$first_compile" -lt "$focused_line" ] &&
	[ "$focused_line" -lt "$lint_line" ] &&
	[ "$lint_line" -lt "$smoke_line" ] &&
	printf '%s\n' "$out" | grep -q 'dev-just: check: step 1/4: build (debug profile)' &&
	printf '%s\n' "$out" | grep -q 'dev-just: check: step 4/4 passed: smoke suite (debug profile)' &&
	printf '%s\n' "$out" | grep -q 'dev-just: check passed'; then
	ok "just check runs build, focused tests, lint, and smoke in order"
else
	not_ok "just check runs build, focused tests, lint, and smoke in order (rc $rc)"
fi

: >"$STUB_LOG"
rc=0
out=$(STUB_FAIL=compile run_just_in "$repo_check" "$fakebin" "$data_check" \
	"$cache_check" "$sched_check" check 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'check failed at step 1/4' &&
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
	printf '%s\n' "$out" | grep -q 'check failed at step 3/4' &&
	grep -q -- '--print-errorlogs test-xentry test-util-header test-xmms-paths' "$STUB_LOG" &&
	! grep -q -- '--suite smoke' "$STUB_LOG"; then
	ok "just check propagates lint failure and stops before smoke"
else
	not_ok "just check propagates lint failure and stops before smoke (rc $rc)"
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

if test "$failures" -ne 0; then
	echo "$failures verification gate checks failed" >&2
	exit 1
fi
