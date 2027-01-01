#!/bin/sh
# Regression tests for the freshness caller paths (xmms-classic-tzkp.2.4):
# every --no-rebuild caller must prove freshness before launching. The
# dev-just focused-test path freshens the selected tests' on-demand artifacts,
# refuses to run anything when a rebuild fails, stays a no-op for Python-only
# selections, keeps build/run free of test-only artifacts, and gives two
# concurrent worktrees their own binaries; tools/meson-test-selection.sh
# freshens before its bounded --no-rebuild run and refuses on build failure.
# Stub ninja and meson record an ordered call log so assertions are exact and
# free of timing.
#
# Run from just test or directly: tests/test-fresh-callers.sh <top_srcdir>
set -eu

srcdir=$(cd "${1:?usage: tests/test-fresh-callers.sh <top_srcdir>}" && pwd -P)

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

if ! command -v git >/dev/null 2>&1 ||
	! command -v python3 >/dev/null 2>&1 ||
	! command -v flock >/dev/null 2>&1 ||
	! command -v timeout >/dev/null 2>&1; then
	ok "just test freshens the selected tests' artifacts before --no-rebuild (skipped: git, python3 or host utilities unavailable)"
	ok "a failed rebuild stops just test before launching stale binaries (skipped: git, python3 or host utilities unavailable)"
	ok "a Python-only selection runs with zero native target builds (skipped: git, python3 or host utilities unavailable)"
	ok "concurrent worktrees freshen and run their own binaries (skipped: git, python3 or host utilities unavailable)"
	ok "just build produces no test-only artifacts (skipped: git, python3 or host utilities unavailable)"
	ok "just run produces no test-only artifacts (skipped: git, python3 or host utilities unavailable)"
	ok "meson-test-selection freshens before the bounded --no-rebuild run (skipped: git, python3 or host utilities unavailable)"
	ok "a failed rebuild stops meson-test-selection before launching (skipped: git, python3 or host utilities unavailable)"
	exit "$failures"
fi

dir=$(mktemp -d "${TMPDIR:-/tmp}/xmms-fresh-callers.XXXXXX")
trap 'rm -rf "$dir"' EXIT HUP INT TERM

fakebin=$dir/fakebin
mkdir -p "$fakebin"

cat > "$fakebin/ninja" <<'EOF'
#!/bin/sh
line=ninja
skip=0
dir=.
for a in "$@"; do
	if [ "$skip" -eq 1 ]; then
		line="$line $a"
		dir=$a
		skip=0
		continue
	fi
	case $a in
		-C) line="$line $a"; skip=1 ;;
		-*) line="$line $a" ;;
		*)
			line="$line $a"
			if [ "${NINJA_FAIL:-0}" != 1 ]; then
				mkdir -p "$dir/$(dirname "$a")"
				printf 'built\n' > "$dir/$a"
			fi
			;;
	esac
done
printf '%s\n' "$line" >> "$CALL_LOG"
[ "${NINJA_FAIL:-0}" = 1 ] && exit 1
exit 0
EOF

cat > "$fakebin/meson" <<'EOF'
#!/bin/sh
line=meson
for a in "$@"; do
	line="$line $a"
done
printf '%s\n' "$line" >> "$CALL_LOG"
case ${1:-} in
	setup)
		shift
		case ${1:-} in
			--reconfigure) shift ;;
		esac
		bdir=${1%% *}
		mkdir -p "$bdir/meson-info" "$bdir/xmms"
		: > "$bdir/build.ninja"
		printf '/* #undef HAVE_GTK_MCP */\n' > "$bdir/config.h"
		if [ -n "${FIXTURE_TESTS:-}" ]; then
			cp "$FIXTURE_TESTS" "$bdir/meson-info/intro-tests.json"
			cp "$FIXTURE_TARGETS" "$bdir/meson-info/intro-targets.json"
		fi
		cat > "$bdir/xmms/xmms-classic" <<'PLAYER'
#!/bin/sh
printf 'player args=%s user_dir=%s\n' "$*" "${XMMS_USER_DIR:-}" \
	>> "${CALL_LOG:-/dev/null}"
exit 0
PLAYER
		chmod +x "$bdir/xmms/xmms-classic"
		;;
esac
exit 0
EOF

chmod +x "$fakebin/ninja" "$fakebin/meson"

data=$dir/data
cache=$dir/cache
sched=$dir/sched
mkdir -p "$data" "$cache" "$sched"

# Register the fixture introspection a stub `meson setup` installs into the
# profile: five build outputs (helper binary, two test binaries, plugin
# staging stamp, generated fixture) and the tests referencing them. The
# variant selects which tests exist: a, b, py or all.
make_repo()
{
	_mr_repo=$1
	_mr_variant=$2
	mkdir -p "$_mr_repo/build/debug/meson-info"
	: > "$_mr_repo/build/debug/build.ninja"
	git init -q -b main "$_mr_repo"
	ln -s "$srcdir/tools" "$_mr_repo/tools"
	ln -s "$srcdir/tests" "$_mr_repo/tests"
	_mr_bd=$(CDPATH='' cd -- "$_mr_repo/build/debug" && pwd -P)
	mkdir -p "$_mr_bd/xmms"
	cat > "$_mr_bd/xmms/xmms-classic" <<'PLAYER'
#!/bin/sh
printf 'player args=%s user_dir=%s\n' "$*" "${XMMS_USER_DIR:-}" \
	>> "${CALL_LOG:-/dev/null}"
exit 0
PLAYER
	chmod +x "$_mr_bd/xmms/xmms-classic"
	FIXTURE_BD=$_mr_bd FIXTURE_VARIANT=$_mr_variant ROOT_DIR="$srcdir" \
		OUT_DIR="$_mr_bd/meson-info" python3 - <<'PY'
import json
import os
import pathlib

bd = pathlib.Path(os.environ["FIXTURE_BD"])
variant = os.environ["FIXTURE_VARIANT"]
src = pathlib.Path(os.environ["ROOT_DIR"])
out = pathlib.Path(os.environ["OUT_DIR"])
targets = [
    {"id": 1, "filename": [str(bd / "tests/helper-tool")]},
    {"id": 2, "filename": [str(bd / "tests/test-native-a")]},
    {"id": 3, "filename": [str(bd / "tests/test-native-b")]},
    {"id": 4, "filename": [str(bd / "tests/staged-plugin.stamp")]},
    {"id": 5, "filename": [str(bd / "tests/generated-fixture.h")]},
]
tests = [
    {"name": "test-a", "suite": ["xmms-classic:unit"], "depends": [2],
     "cmd": [str(bd / "tests/test-native-a"), str(bd / "tests/helper-tool")]},
    {"name": "test-b", "suite": ["xmms-classic:integration"], "depends": [3],
     "cmd": [str(bd / "tests/test-native-b")]},
    {"name": "test-plugin", "suite": ["xmms-classic:integration"],
     "depends": [4], "cmd": [str(bd / "tests/test-plugin")]},
    {"name": "test-fixture", "suite": ["xmms-classic:integration"],
     "depends": [5], "cmd": [str(bd / "tests/test-fixture")]},
    {"name": "test-py", "suite": ["xmms-classic:unit"], "depends": [],
     "cmd": [str(src / "tests/pytest/run-cases.sh")]},
]
if variant == "a":
    tests = [tests[0]]
elif variant == "b":
    tests = [tests[1]]
elif variant == "py":
    tests = [tests[4]]
(out / "intro-tests.json").write_text(json.dumps(tests))
(out / "intro-targets.json").write_text(json.dumps(targets))
# Keep copies for the stub `meson setup` flow, which copies these into a
# profile it creates itself.
(out.parent / ".fixture-tests.json").write_text(json.dumps(tests))
(out.parent / ".fixture-targets.json").write_text(json.dumps(targets))
PY
}

dev_just()
{
	_dj_repo=$1
	shift
	(
		cd "$_dj_repo" || exit 1
		PATH="$fakebin:$PATH" \
		XDG_DATA_HOME="$data" \
		XDG_CACHE_HOME="$cache" \
		XMMS_SCHED_DIR="$sched" \
		XMMS_CCACHE=0 \
		FIXTURE_TESTS="$_dj_repo/.fixture-tests.json" \
		FIXTURE_TARGETS="$_dj_repo/.fixture-targets.json" \
		sh tools/dev-just.sh "$@"
	)
}

selection_full()
{
	_sf_repo=$1
	(
		cd "$_sf_repo" || exit 1
		PATH="$fakebin:$PATH" \
		sh tools/meson-test-selection.sh build/debug full --no-rebuild
	)
}

log_line()
{
	_ll_log=$1
	shift
	grep -n -E -- "$1" "$_ll_log" | head -n 1 | cut -d: -f1
}

has_line()
{
	grep -q -E -- "$2" "$1"
}

order_ok()
{
	_o_log=$1
	_o_first=$2
	_o_second=$3
	_o_a=$(log_line "$_o_log" "$_o_first")
	_o_b=$(log_line "$_o_log" "$_o_second")
	[ -n "$_o_a" ] && [ -n "$_o_b" ] && [ "$_o_a" -lt "$_o_b" ]
}

# The dev-just focused path builds the player default target without test
# artifacts, freshens exactly the selected tests' outputs and only then runs
# the bounded --no-rebuild test command.
repo_a=$dir/repo-a
make_repo "$repo_a" a
CALL_LOG=$dir/call-a.log
export CALL_LOG
: > "$CALL_LOG"
rc=0
dev_just "$repo_a" test test-a > "$dir/a.out" 2>&1 || rc=$?
if [ "$rc" -eq 0 ] &&
	has_line "$CALL_LOG" '^meson compile -C .*build/debug -j [0-9]+$' &&
	has_line "$CALL_LOG" \
		'^ninja -C .*build/debug -j [0-9]+ tests/helper-tool tests/test-native-a$' &&
	! grep -q -E 'tests/.*(test-native-b|staged-plugin.stamp|generated-fixture.h)' "$CALL_LOG" &&
	order_ok "$CALL_LOG" '^ninja -C .*tests/helper-tool' \
		'^meson test -C .* --no-rebuild .* test-a$'; then
	ok "just test freshens the selected tests' artifacts before --no-rebuild"
else
	not_ok "just test freshens the selected tests' artifacts before --no-rebuild (rc $rc; log $(cat "$CALL_LOG" 2>/dev/null))"
fi

# A forced failed rebuild stops the focused path before any test launch even
# though a stale binary exists from an earlier build.
mkdir -p "$repo_a/build/debug/tests"
printf 'stale\n' > "$repo_a/build/debug/tests/test-native-a"
CALL_LOG=$dir/call-fail.log
export CALL_LOG
: > "$CALL_LOG"
rc=0
(
	NINJA_FAIL=1
	export NINJA_FAIL
	dev_just "$repo_a" test test-a
) > "$dir/fail.out" 2>&1 || rc=$?
if [ "$rc" -ne 0 ] && ! grep -q '^meson test ' "$CALL_LOG"; then
	ok "a failed rebuild stops just test before launching stale binaries"
else
	not_ok "a failed rebuild stops just test before launching stale binaries (rc $rc)"
fi

# A Python-only selection resolves no build products: the freshen pass never
# names a test target, and the selected pytest-backed case still runs.
repo_py=$dir/repo-py
make_repo "$repo_py" py
CALL_LOG=$dir/call-py.log
export CALL_LOG
: > "$CALL_LOG"
rc=0
dev_just "$repo_py" test test-py > "$dir/py.out" 2>&1 || rc=$?
if [ "$rc" -eq 0 ] &&
	has_line "$CALL_LOG" '^meson test -C .* --no-rebuild .* test-py$' &&
	! grep -q -E '^ninja -C .* tests/' "$CALL_LOG"; then
	ok "a Python-only selection runs with zero native target builds"
else
	not_ok "a Python-only selection runs with zero native target builds (rc $rc)"
fi

# Two concurrent worktrees with distinct edits freshen and run their own
# binaries; neither worktree's invocation touches the other's outputs.
repo_w1=$dir/repo-w1
repo_w2=$dir/repo-w2
make_repo "$repo_w1" a
make_repo "$repo_w2" b
CALL_LOG=$dir/call-w1.log
export CALL_LOG
: > "$CALL_LOG"
CALL_LOG=$dir/call-w2.log
export CALL_LOG
: > "$CALL_LOG"
(
	CALL_LOG=$dir/call-w1.log
	export CALL_LOG
	dev_just "$repo_w1" test test-a
) > "$dir/w1.out" 2>&1 &
pid_w1=$!
(
	CALL_LOG=$dir/call-w2.log
	export CALL_LOG
	dev_just "$repo_w2" test test-b
) > "$dir/w2.out" 2>&1 &
pid_w2=$!
rc_w1=0
wait "$pid_w1" || rc_w1=$?
rc_w2=0
wait "$pid_w2" || rc_w2=$?
if [ "$rc_w1" -eq 0 ] && [ "$rc_w2" -eq 0 ] &&
	has_line "$dir/call-w1.log" \
		'^ninja -C .*repo-w1/build/debug -j [0-9]+ tests/helper-tool tests/test-native-a$' &&
	has_line "$dir/call-w2.log" \
		'^ninja -C .*repo-w2/build/debug -j [0-9]+ tests/test-native-b$' &&
	has_line "$dir/call-w1.log" '^meson test -C .*repo-w1/build/debug --no-rebuild' &&
	has_line "$dir/call-w2.log" '^meson test -C .*repo-w2/build/debug --no-rebuild' &&
	! grep -q 'test-native-b' "$dir/call-w1.log" &&
	! grep -q 'test-native-a' "$dir/call-w2.log"; then
	ok "concurrent worktrees freshen and run their own binaries"
else
	not_ok "concurrent worktrees freshen and run their own binaries (rc $rc_w1/$rc_w2)"
fi

# The default player build and launch never produce test-only artifacts even
# when the profile registers test targets.
repo_build=$dir/repo-build
make_repo "$repo_build" a
CALL_LOG=$dir/call-build.log
export CALL_LOG
: > "$CALL_LOG"
rc=0
dev_just "$repo_build" build debug > "$dir/build.out" 2>&1 || rc=$?
if [ "$rc" -eq 0 ] &&
	has_line "$CALL_LOG" '^meson compile -C .*build/debug -j [0-9]+$' &&
	! grep -q -E '^ninja -C .* tests/' "$CALL_LOG" &&
	! grep -q '^meson test ' "$CALL_LOG"; then
	ok "just build produces no test-only artifacts"
else
	not_ok "just build produces no test-only artifacts (rc $rc)"
fi

CALL_LOG=$dir/call-run.log
export CALL_LOG
: > "$CALL_LOG"
rc=0
dev_just "$repo_build" run debug --version > "$dir/run.out" 2>&1 || rc=$?
if [ "$rc" -eq 0 ] &&
	grep -q '^player args=--version ' "$CALL_LOG" &&
	! grep -q -E '^ninja -C .* tests/' "$CALL_LOG" &&
	! grep -q '^meson test ' "$CALL_LOG"; then
	ok "just run produces no test-only artifacts"
else
	not_ok "just run produces no test-only artifacts (rc $rc)"
fi

# The full selection tool freshens all selected artifacts before its
# bounded --no-rebuild run and refuses to launch anything on build failure.
repo_sel=$dir/repo-sel
make_repo "$repo_sel" all
CALL_LOG=$dir/call-sel.log
export CALL_LOG
: > "$CALL_LOG"
rc=0
selection_full "$repo_sel" > "$dir/sel.out" 2>&1 || rc=$?
if [ "$rc" -eq 0 ] &&
	has_line "$CALL_LOG" \
		'^ninja -C .*build/debug tests/generated-fixture.h tests/helper-tool tests/staged-plugin.stamp tests/test-native-a tests/test-native-b$' &&
	order_ok "$CALL_LOG" '^ninja -C .*tests/generated-fixture.h' \
		'^meson test -C .*build/debug --no-rebuild'; then
	ok "meson-test-selection freshens before the bounded --no-rebuild run"
else
	not_ok "meson-test-selection freshens before the bounded --no-rebuild run (rc $rc)"
fi

: > "$CALL_LOG"
rc=0
(
	NINJA_FAIL=1
	export NINJA_FAIL
	selection_full "$repo_sel"
) > "$dir/sel-fail.out" 2>&1 || rc=$?
if [ "$rc" -ne 0 ] && ! grep -q '^meson test ' "$CALL_LOG"; then
	ok "a failed rebuild stops meson-test-selection before launching"
else
	not_ok "a failed rebuild stops meson-test-selection before launching (rc $rc)"
fi

if test "$failures" -ne 0; then
	echo "$failures freshness caller checks failed" >&2
	exit 1
fi
