#!/bin/sh
# Regression tests for the on-demand freshness machinery (xmms-classic-tzkp.2.4):
# tools/test-selection-targets.py and tools/ensure-test-artifacts.sh must build
# exactly the artifacts a selection needs, rebuild deleted or missing staged
# outputs, refuse to launch stale binaries when a rebuild fails, resolve the
# full dependency union of a suite and stay a no-op for Python-only
# selections. A stub ninja records every invocation so assertions are exact
# and free of timing; a stub meson would launch the stale binary, proving the
# refusal happens before any test launch.
#
# Run from just test or directly: tests/test-fresh-artifacts.sh <top_srcdir>
set -eu

srcdir=$(cd "${1:?usage: tests/test-fresh-artifacts.sh <top_srcdir>}" && pwd -P)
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

if ! command -v python3 >/dev/null 2>&1; then
	ok "an empty profile builds exactly the named test's targets (skipped: python3 unavailable)"
	ok "a suite resolves the dependency union of plugins, helpers and fixtures (skipped: python3 unavailable)"
	ok "a player-only edit rebuilds only the required targets (skipped: python3 unavailable)"
	ok "a deleted staged file is rebuilt before the run (skipped: python3 unavailable)"
	ok "a failed rebuild refuses to launch the stale binary (skipped: python3 unavailable)"
	ok "an unknown test name is refused without building (skipped: python3 unavailable)"
	ok "a missing build directory is refused with setup guidance (skipped: python3 unavailable)"
	ok "a Python-only selection needs zero native builds (skipped: python3 unavailable)"
	ok "run-test.sh provisions the offline pytest environment on demand (skipped: python3 unavailable)"
	ok "run-test.sh skips provisioning when the pytest environment exists (skipped: python3 unavailable)"
	exit "$failures"
fi

dir=$(mktemp -d "${TMPDIR:-/tmp}/xmms-fresh-artifacts.XXXXXX")
trap 'rm -rf "$dir"' EXIT HUP INT TERM

fakebin=$dir/fakebin
mkdir -p "$fakebin"

# The ninja stub records each invocation on the shared call log and creates
# each requested output, so "built" is observable without a real toolchain.
# NINJA_FAIL=1 simulates a failed rebuild while outputs stay absent.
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

# The meson stub records invocations; run_selection-style launches would reach
# the test binaries, so any meson line during a refusal scenario means the
# stale binary was allowed to launch.
cat > "$fakebin/meson" <<'EOF'
#!/bin/sh
printf 'meson %s\n' "$*" >> "$CALL_LOG"
exit 0
EOF

chmod +x "$fakebin/ninja" "$fakebin/meson"

CALL_LOG=$dir/call.log
: > "$CALL_LOG"
export CALL_LOG

# Register five build outputs and six tests; filenames must be absolute and
# inside the profile so the resolver maps them to build-relative outputs.
# helper-tool is an executable referenced only through test-a's command, the
# stamp and header are custom-target outputs (plugin staging, generated
# fixture), and test-py resolves to nothing because its command lives in the
# source tree.
make_profile()
{
	_p=$1
	mkdir -p "$_p/meson-info"
	: > "$_p/build.ninja"
	bd=$(CDPATH='' cd -- "$_p" && pwd -P)
	FIXTURE_BD=$bd FIXTURE_SRC="$srcdir" python3 - "$bd/meson-info" <<'PY'
import json
import os
import pathlib
import sys

out = pathlib.Path(sys.argv[1])
bd = pathlib.Path(os.environ["FIXTURE_BD"])
src = pathlib.Path(os.environ["FIXTURE_SRC"])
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
(out / "intro-tests.json").write_text(json.dumps(tests))
(out / "intro-targets.json").write_text(json.dumps(targets))
PY
}

run_ensure()
{
	_e_profile=$1
	shift
	PATH="$fakebin:$PATH" sh "$tools/ensure-test-artifacts.sh" \
		"$_e_profile" "$@"
}

last_target_pass()
{
	grep '^ninja -C [^ ]* tests/' "$CALL_LOG" | tail -n 1 || :
}

has_call()
{
	grep -F -x -q -- "$1" "$CALL_LOG"
}

# An empty profile followed by a named test: the regen pass is followed by a
# target pass naming exactly the named test's dependencies, nothing else.
profile=$dir/profile-named
make_profile "$profile"
rc=0
run_ensure "$profile" test-a > "$dir/named.out" 2>&1 || rc=$?
if [ "$rc" -eq 0 ] &&
	has_call "ninja -C $profile" &&
	[ "$(last_target_pass)" = "ninja -C $profile tests/helper-tool tests/test-native-a" ] &&
	[ -f "$profile/tests/helper-tool" ] &&
	[ -f "$profile/tests/test-native-a" ] &&
	! grep -q 'test-native-b\|staged-plugin.stamp\|generated-fixture.h' "$CALL_LOG"; then
	ok "an empty profile builds exactly the named test's targets"
else
	not_ok "an empty profile builds exactly the named test's targets (rc $rc; $(cat "$dir/named.out"))"
fi

# A suite resolves the dependency union of plugin staging, generated fixtures
# and helper binaries across all of its members.
: > "$CALL_LOG"
profile=$dir/profile-suite
make_profile "$profile"
rc=0
run_ensure "$profile" --suite integration > "$dir/suite.out" 2>&1 || rc=$?
if [ "$rc" -eq 0 ] &&
	[ "$(last_target_pass)" = "ninja -C $profile tests/generated-fixture.h tests/staged-plugin.stamp tests/test-native-b" ]; then
	ok "a suite resolves the dependency union of plugins, helpers and fixtures"
else
	not_ok "a suite resolves the dependency union of plugins, helpers and fixtures (rc $rc; got $(last_target_pass))"
fi

# A player-only edit: both products of the edited code are missing while an
# unrelated test binary is also stale, but only the required targets build.
: > "$CALL_LOG"
profile=$dir/profile-edit
make_profile "$profile"
mkdir -p "$profile/tests"
printf 'stale-b\n' > "$profile/tests/test-native-b"
rm -f "$profile/tests/helper-tool" "$profile/tests/test-native-a"
rc=0
run_ensure "$profile" test-a > "$dir/edit.out" 2>&1 || rc=$?
if [ "$rc" -eq 0 ] &&
	[ "$(last_target_pass)" = "ninja -C $profile tests/helper-tool tests/test-native-a" ] &&
	[ "$(cat "$profile/tests/test-native-b")" = stale-b ]; then
	ok "a player-only edit rebuilds only the required targets"
else
	not_ok "a player-only edit rebuilds only the required targets (rc $rc; got $(last_target_pass))"
fi

# A deleted staged file is rebuilt before the run instead of failing or being
# skipped.
: > "$CALL_LOG"
profile=$dir/profile-deleted
make_profile "$profile"
mkdir -p "$profile/tests"
printf 'old\n' > "$profile/tests/staged-plugin.stamp"
rm -f "$profile/tests/staged-plugin.stamp"
rc=0
run_ensure "$profile" --suite integration > "$dir/deleted.out" 2>&1 || rc=$?
last_pass=$(last_target_pass)
case $last_pass in
	*tests/staged-plugin.stamp*) : ;;
	*) last_pass= ;;
esac
if [ "$rc" -eq 0 ] &&
	[ -n "$last_pass" ] &&
	[ -f "$profile/tests/staged-plugin.stamp" ]; then
	ok "a deleted staged file is rebuilt before the run"
else
	not_ok "a deleted staged file is rebuilt before the run (rc $rc)"
fi

# A forced failed rebuild while an older binary exists: the command fails and
# the stub meson never runs, so the stale binary cannot be launched. This is
# the failing control for the old launch-stale behavior.
: > "$CALL_LOG"
profile=$dir/profile-stale
make_profile "$profile"
mkdir -p "$profile/tests"
printf 'stale\n' > "$profile/tests/test-native-a"
rc=0
NINJA_FAIL=1 run_ensure "$profile" test-a > "$dir/stale.out" 2>&1 || rc=$?
if [ "$rc" -ne 0 ] &&
	! grep -q '^meson ' "$CALL_LOG" &&
	[ "$(cat "$profile/tests/test-native-a")" = stale ]; then
	ok "a failed rebuild refuses to launch the stale binary"
else
	not_ok "a failed rebuild refuses to launch the stale binary (rc $rc)"
fi

# Unknown selections are refused with status 2 before any target build.
: > "$CALL_LOG"
profile=$dir/profile-unknown
make_profile "$profile"
rc=0
run_ensure "$profile" no-such-test > "$dir/unknown.out" 2>&1 || rc=$?
if [ "$rc" -eq 2 ] &&
	grep -q 'no-such-test' "$dir/unknown.out" &&
	grep -q 'ninja -C' "$CALL_LOG" &&
	! grep -q '^ninja -C [^ ]* tests/' "$CALL_LOG"; then
	ok "an unknown test name is refused without building"
else
	not_ok "an unknown test name is refused without building (rc $rc)"
fi

# An unconfigured directory is refused with setup guidance instead of running
# against missing artifacts.
profile=$dir/profile-unconfigured
mkdir -p "$profile"
rc=0
run_ensure "$profile" test-a > "$dir/unconf.out" 2>&1 || rc=$?
if [ "$rc" -eq 2 ] && grep -q 'meson setup' "$dir/unconf.out"; then
	ok "a missing build directory is refused with setup guidance"
else
	not_ok "a missing build directory is refused with setup guidance (rc $rc)"
fi

# A Python-only selection resolves to no build products: only the
# introspection regen pass runs, with zero native compiles or links.
: > "$CALL_LOG"
profile=$dir/profile-python
make_profile "$profile"
rc=0
run_ensure "$profile" test-py > "$dir/python.out" 2>&1 || rc=$?
targets=$(run_ensure "$profile" test-py 2>/dev/null || :)
if [ "$rc" -eq 0 ] &&
	[ -z "$targets" ] &&
	! grep -q '^ninja -C [^ ]* tests/' "$CALL_LOG"; then
	ok "a Python-only selection needs zero native builds"
else
	not_ok "a Python-only selection needs zero native builds (rc $rc; targets $targets)"
fi

# run-test.sh provisions the offline pytest environment when a pytest-backed
# selection runs without one, and skips provisioning when it already exists.
pytest_root=$dir/pytest-root
mkdir -p "$pytest_root/tools" "$pytest_root/tests/pytest" "$pytest_root/tests/meson"
cp "$srcdir/tests/meson/run-test.sh" "$pytest_root/tests/meson/run-test.sh"
cat > "$pytest_root/tools/provision-pytest-env.sh" <<'EOF'
#!/bin/sh
printf 'provisioned\n' >> "$PROVISION_LOG"
mkdir -p "$XMMS_PYTEST_VENV_DIR/bin"
printf '#!/bin/sh\nexec "$REAL_PYTHON" "$@"\n' > "$XMMS_PYTEST_VENV_DIR/bin/python"
chmod +x "$XMMS_PYTEST_VENV_DIR/bin/python"
EOF
cat > "$pytest_root/tests/pytest/run-cases.sh" <<'EOF'
#!/bin/sh
printf '%s\n' "$*" >> "$PYCASE_LOG"
EOF
chmod +x "$pytest_root/tools/provision-pytest-env.sh" \
	"$pytest_root/tests/pytest/run-cases.sh"
venv=$dir/venv
plog=$dir/provision.log
clog=$dir/pycase.log
REAL_PYTHON=$(command -v python3)
export REAL_PYTHON
rc=0
PATH="$fakebin:$PATH" XMMS_PYTEST_VENV_DIR="$venv" PROVISION_LOG="$plog" \
	PYCASE_LOG="$clog" \
	sh "$pytest_root/tests/meson/run-test.sh" \
	"$pytest_root/tests/pytest/run-cases.sh" case-one \
	> "$dir/rt1.out" 2>&1 || rc=$?
if [ "$rc" -eq 0 ] &&
	grep -q provisioned "$plog" &&
	grep -q -F case-one "$clog" &&
	[ -x "$venv/bin/python" ]; then
	ok "run-test.sh provisions the offline pytest environment on demand"
else
	not_ok "run-test.sh provisions the offline pytest environment on demand (rc $rc)"
fi
rc=0
: > "$plog"
PATH="$fakebin:$PATH" XMMS_PYTEST_VENV_DIR="$venv" PROVISION_LOG="$plog" \
	PYCASE_LOG="$clog" \
	sh "$pytest_root/tests/meson/run-test.sh" \
	"$pytest_root/tests/pytest/run-cases.sh" case-two \
	> "$dir/rt2.out" 2>&1 || rc=$?
if [ "$rc" -eq 0 ] &&
	! grep -q provisioned "$plog" &&
	grep -q -F case-two "$clog"; then
	ok "run-test.sh skips provisioning when the pytest environment exists"
else
	not_ok "run-test.sh skips provisioning when the pytest environment exists (rc $rc)"
fi

if test "$failures" -ne 0; then
	echo "$failures freshness artifact checks failed" >&2
	exit 1
fi
