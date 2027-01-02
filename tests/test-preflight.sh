#!/bin/sh
# Contract tests for `just preflight`: static wiring, focused/routine/final
# guidance, incremental feature-enabled build, selected PR and packaging
# suites, result/skip verification, prerequisite and failure propagation, and
# user-profile isolation. Dynamic scenarios use stubs in a throwaway Git
# repository and report as skipped when host tools are unavailable.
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
	_file=$1
	_text=$2
	_description=$3
	if test -f "$srcdir/$_file" &&
		grep -F -- "$_text" "$srcdir/$_file" >/dev/null; then
		ok "$_description"
	else
		not_ok "$_description"
	fi
}

require_absent_text()
{
	_file=$1
	_text=$2
	_description=$3
	if test -f "$srcdir/$_file" &&
		! grep -F -- "$_text" "$srcdir/$_file" >/dev/null; then
		ok "$_description"
	else
		not_ok "$_description"
	fi
}

for file in \
	Justfile \
	tools/preflight.sh \
	tools/dev-bounds.sh \
	tools/dev-scheduler.sh \
	tools/dev-meson.sh \
	tools/ci-steps.sh \
	tools/meson-test-selection.sh \
	tools/ensure-test-artifacts.sh \
	tools/test-selection-targets.py \
	tests/expected-inventory.json \
	tests/test-preflight.sh \
	docs/dev-profiles.md \
	docs/parallel-development.md \
	AGENTS.md \
	README.md
do
	require_file "$file"
done

require_text Justfile 'preflight *args:' 'exposes just preflight'
require_text Justfile 'tools/preflight.sh' \
	'routes just preflight through the deterministic helper'
require_text tools/preflight.sh '--build-profile' \
	'configures and compiles the incremental preflight profile'
require_text tools/preflight.sh '--reconfigure' \
	'reconfigures an existing preflight build incrementally'
require_text tools/preflight.sh '-Dffaudio=enabled' \
	'enables required FFmpeg feature explicitly'
require_text tools/preflight.sh '-Dgtk-mcp=disabled' \
	'keeps gtk-mcp disabled in the preflight profile'
require_text tools/preflight.sh 'encoding-guard' \
	'runs the encoding guard'
require_text tools/preflight.sh 'comment-ratio-guard' \
	'runs the comment ratio guard'
require_text tools/preflight.sh 'file-length-guard' \
	'runs the file length guard'
require_text tools/preflight.sh 'architecture-guard' \
	'runs the architecture guard'
require_text tools/preflight.sh 'ci-steps.sh" lint' \
	'runs the mandatory Cppcheck baseline'
require_text tools/preflight.sh 'run-quality.py" lint' \
	'runs changed-code quality checks'
require_text tools/preflight.sh 'meson-test-selection.sh' \
	'uses the shared PR test selection'
require_text tools/preflight.sh '--suite packaging' \
	'runs the offline packaging contract suite'
require_text tools/preflight.sh 'missing required prerequisites' \
	'fails on missing prerequisites instead of skipping them'
require_text tools/preflight.sh 'required test was skipped' \
	'rejects skips of required tests'
require_text tools/preflight.sh 'enabled prerequisite is built' \
	'rejects skips when an enabled feature artifact exists'
require_text tools/preflight.sh 'documented optional feature skips' \
	'reports documented optional feature skips'
require_text tools/preflight.sh 'slowest tests' \
	'reports slowest checks'
require_text tools/preflight.sh 'XMMS_PREFLIGHT_PROFILE' \
	'allows an isolated preflight profile override'
require_text docs/dev-profiles.md 'just preflight' \
	'documents just preflight in the command reference'
require_text docs/dev-profiles.md 'repeat only affected checks' \
	'documents focused iteration before final preflight'
require_text docs/parallel-development.md 'just preflight' \
	'documents preflight in the parallel development workflow'
require_text AGENTS.md 'just preflight' \
	'points agents to just preflight before pushing player changes'
require_text README.md 'just preflight' \
	'documents just preflight for contributors'
require_absent_text tools/preflight.sh 'test-audio-hardware' \
	'keeps audible hardware validation out of preflight'
require_absent_text tools/preflight.sh 'test-radio-live' \
	'keeps live radio validation out of preflight'
require_text tests/test-dev-just.sh 'tests/test-preflight.sh' \
	'runs the preflight contract tests from the tooling test entry point'

if ! command -v git >/dev/null 2>&1 ||
	! command -v python3 >/dev/null 2>&1 ||
	! command -v flock >/dev/null 2>&1 ||
	! command -v timeout >/dev/null 2>&1; then
	ok "preflight runs static guards, lint, incremental build, PR and packaging selections (skipped: git, python3 or host utilities unavailable)"
	ok "preflight fails on missing prerequisites before building (skipped: git, python3 or host utilities unavailable)"
	ok "preflight rejects a required test skip (skipped: git, python3 or host utilities unavailable)"
	ok "preflight rejects a skip for a built enabled feature (skipped: git, python3 or host utilities unavailable)"
	ok "preflight accepts a documented skip for an absent optional feature (skipped: git, python3 or host utilities unavailable)"
	ok "preflight accepts an executed allowed case under exact cases (skipped: git, python3 or host utilities unavailable)"
	ok "preflight rejects failed tests and missing required cases (skipped: git, python3 or host utilities unavailable)"
	ok "preflight stops on a failed check and keeps failure logs (skipped: git, python3 or host utilities unavailable)"
	ok "preflight leaves user profiles untouched on pass and failure (skipped: git, python3 or host utilities unavailable)"
	exit "$failures"
fi

dir=$(mktemp -d "${TMPDIR:-/tmp}/xmms-preflight-test.XXXXXX")
trap 'rm -rf "$dir"' EXIT HUP INT TERM

repo=$dir/repo
fakebin=$dir/bin
mkdir -p "$repo/tools" "$repo/tests" "$fakebin"

cp "$tools/preflight.sh" "$repo/tools/preflight.sh"
cp "$tools/dev-bounds.sh" "$repo/tools/dev-bounds.sh"
cp "$tools/dev-scheduler.sh" "$repo/tools/dev-scheduler.sh"
cp "$tools/worktree-profile.sh" "$repo/tools/worktree-profile.sh"
cp "$tools/ensure-test-artifacts.sh" "$repo/tools/ensure-test-artifacts.sh"
cp "$tools/test-selection-targets.py" "$repo/tools/test-selection-targets.py"
cp "$srcdir/tests/expected-inventory.json" "$repo/tests/expected-inventory.json"
python3 - "$repo/tests/expected-inventory.json" <<'PY'
import json
import sys
from pathlib import Path

path = Path(sys.argv[1])
inventory = json.loads(path.read_text(encoding="utf-8"))
inventory["tests"]["test-bare-launch"].setdefault("allowed_case_skips", []).append({
    "case": "/profile/launch/archive-only",
    "reason": "source is not a Git worktree",
})
path.write_text(json.dumps(inventory, indent=2) + "\n", encoding="utf-8")
PY
chmod +x "$repo/tools/preflight.sh" "$repo/tools/worktree-profile.sh"

for _tool in sh git python3 flock timeout date mkdir rm cat dirname basename \
	mktemp cp sed awk tr od mv chmod cut wc sleep kill pwd find head tail \
	printf touch ln readlink env nproc
do
	_where=$(command -v "$_tool" 2>/dev/null || true)
	if [ -n "$_where" ]; then
		ln -s "$_where" "$fakebin/$_tool"
	fi
done

write_stub()
{
	_name=$1
	cat >"$fakebin/$_name"
	chmod +x "$fakebin/$_name"
}

for _stub in ninja cc pkg-config cppcheck ffmpeg ffprobe Xvfb xauth just tar \
	gzip sha256sum nm
do
	write_stub "$_stub" <<'EOF'
#!/bin/sh
exit 0
EOF
done

cat >"$repo/tools/ffmpeg-build-check.sh" <<'EOF'
#!/bin/sh
printf 'ffmpeg-build-check %s\n' "$*" >> "${STUB_LOG:?}"
if [ "${PREFLIGHT_FAIL_FFMPEG:-0}" = 1 ]; then
	exit 1
fi
exit 0
EOF
chmod +x "$repo/tools/ffmpeg-build-check.sh"

cat >"$repo/tools/ci-steps.sh" <<'EOF'
#!/bin/sh
printf 'ci-steps %s\n' "$*" >> "${STUB_LOG:?}"
if [ "${PREFLIGHT_FAIL_STEP:-}" = "${1:-}" ]; then
	echo "stub failure in $1" >&2
	exit 1
fi
echo "stub ci-steps $* ok"
exit 0
EOF
chmod +x "$repo/tools/ci-steps.sh"

cat >"$repo/tools/run-quality.py" <<'EOF'
import os
import sys

with open(os.environ["STUB_LOG"], "a", encoding="utf-8") as stream:
    stream.write("run-quality " + " ".join(sys.argv[1:]) + "\n")
if os.environ.get("PREFLIGHT_FAIL_STEP") == "run-quality":
    raise SystemExit(1)
print("stub run-quality ok")
EOF

cat >"$repo/tools/write-fixture.py" <<'EOF'
import argparse
import json
from pathlib import Path

parser = argparse.ArgumentParser()
parser.add_argument("--inventory", required=True)
parser.add_argument("--build-dir", required=True)
parser.add_argument("--kind", choices=["pr", "packaging"], required=True)
parser.add_argument("--mode", default="ok")
args = parser.parse_args()

inventory = json.loads(Path(args.inventory).read_text(encoding="utf-8"))
tests = inventory["tests"]
pr = inventory["pr"]
logs = Path(args.build_dir) / "meson-logs"
logs.mkdir(parents=True, exist_ok=True)


def core_names():
    return list(pr["core"])


def suite_names():
    return sorted(
        name
        for name, entry in tests.items()
        if any(suite in entry.get("suites", []) for suite in pr["suites"])
    )


def packaging_names():
    return sorted(
        name
        for name, entry in tests.items()
        if "packaging" in entry.get("suites", [])
    )


def entry(name, index):
    baseline = tests[name]
    mode = args.mode
    if mode == "allowed-executed" and name == "test-bare-launch":
        cases = list(baseline.get("required_cases", []))
        cases.extend(
            item["case"]
            for item in baseline.get("allowed_case_skips", [])
            if item["case"] not in cases
        )
        lines = [f"ok {number} {case}" for number, case in enumerate(cases, 1)]
        return {
            "name": name,
            "result": "OK",
            "stdout": "\n".join(lines) + "\n",
            "stderr": "",
            "duration": 0.01,
        }
    if mode == "required-skip" and name == "test-charset-repair":
        return {
            "name": name,
            "result": "SKIP",
            "stdout": "",
            "stderr": "test-charset-repair: SKIP (required dependency missing)\n",
            "duration": 0.01,
        }
    if mode == "enabled-skip" and name == "test-ffaudio":
        return {
            "name": name,
            "result": "SKIP",
            "stdout": "",
            "stderr": "test-ffaudio: SKIP (ffaudio plugin omitted)\n",
            "duration": 0.01,
        }
    if mode == "optional-skip" and name == "test-vorbis-comments":
        return {
            "name": name,
            "result": "SKIP",
            "stdout": "",
            "stderr": "test-vorbis-comments: SKIP (Vorbis comments unavailable)\n",
            "duration": 0.01,
        }
    if mode == "failed-test" and name == "test-xentry":
        return {
            "name": name,
            "result": "FAIL",
            "stdout": "not ok 1 /xentry/basic\n",
            "stderr": "",
            "duration": 0.01,
        }
    if mode == "missing-case" and name == "test-xentry":
        return {
            "name": name,
            "result": "OK",
            "stdout": "",
            "stderr": "",
            "duration": 0.01,
        }
    cases = baseline.get("required_cases", [])
    lines = [f"ok {number} {case}" for number, case in enumerate(cases, 1)]
    duration = 12.34 if name == "test-golden-parity" else 0.5 + index * 0.01
    return {
        "name": name,
        "result": "OK",
        "stdout": ("\n".join(lines) + "\n") if lines else "",
        "stderr": "",
        "duration": duration,
    }


def write(group, names):
    with (logs / group).open("w", encoding="utf-8") as stream:
        for index, name in enumerate(names):
            stream.write(json.dumps(entry(name, index)) + "\n")


if args.kind == "pr":
    write("pr-core.json", core_names())
    write("pr-audio-fast.json", suite_names())
else:
    write("preflight-packaging.json", packaging_names())
EOF

cat >"$repo/tools/meson-test-selection.sh" <<'EOF'
#!/bin/sh
printf 'meson-test-selection %s\n' "$*" >> "${STUB_LOG:?}"
build_dir=$1
python3 "$(dirname "$0")/write-fixture.py" \
	--inventory "$(dirname "$0")/../tests/expected-inventory.json" \
	--build-dir "$build_dir" --kind pr \
	--mode "${PREFLIGHT_FIXTURE_MODE:-ok}" || exit 1
exit 0
EOF
chmod +x "$repo/tools/meson-test-selection.sh"

cat >"$fakebin/meson" <<EOF
#!/bin/sh
{
	printf 'meson'
	for arg in "\$@"; do
		printf ' %s' "\$arg"
	done
	printf '\n'
} >> "\${STUB_LOG:?}"
action=\${1:-}
shift || :
case \$action in
	setup)
		bdir=
		while [ "\$#" -gt 0 ]; do
			case \$1 in
				--reconfigure)
					shift
					;;
				-D*|--*)
					shift
					;;
				*)
					[ -n "\$bdir" ] || bdir=\$1
					shift
					;;
			esac
		done
		[ -n "\$bdir" ] || exit 2
		mkdir -p "\$bdir/Input" "\$bdir/plugins/Input" "\$bdir/meson-logs"
		: > "\$bdir/build.ninja"
		: > "\$bdir/config.h"
		: > "\$bdir/Input/libffaudio.so"
		: > "\$bdir/Input/libinput-ffmpeg.a"
		mkdir -p "\$bdir/meson-info"
		printf '[{"name": "test-xentry", "suite": ["xmms-classic:packaging"], "depends": []}]\n' \\
			> "\$bdir/meson-info/intro-tests.json"
		printf '[]\n' > "\$bdir/meson-info/intro-targets.json"
		;;
	compile)
		;;
	test)
		bdir=
		logbase=testlog
		suite=
		while [ "\$#" -gt 0 ]; do
			case \$1 in
				-C)
					bdir=\$2
					shift 2
					;;
				--logbase)
					logbase=\$2
					shift 2
					;;
				--suite)
					suite=\$2
					shift 2
					;;
				*)
					shift
					;;
			esac
		done
		[ -n "\$bdir" ] || exit 2
		[ "\$suite" = packaging ] || exit 2
		python3 "$repo/tools/write-fixture.py" \\
			--inventory "$repo/tests/expected-inventory.json" \\
			--build-dir "\$bdir" --kind packaging \\
			--mode "\${PREFLIGHT_FIXTURE_MODE:-ok}" || exit 1
		;;
esac
exit 0
EOF
chmod +x "$fakebin/meson"

(
	cd "$repo" || exit 1
	git init -q
	git config user.email test@example.com
	git config user.name Test
	git add .
	git commit -qm initial
) || {
	not_ok "creates the temporary preflight fixture repository"
	exit "$failures"
}

home_dir=$dir/home
mkdir -p "$home_dir/.xmms" "$home_dir/.config" "$dir/data" "$dir/cache"
printf 'user-profile-sentinel\n' > "$home_dir/.xmms/config"
printf 'xdg-sentinel\n' > "$home_dir/.config/xmms-classic"
profile_snapshot()
{
	{
		ls -la "$home_dir/.xmms"
		cat "$home_dir/.xmms/config"
		cat "$home_dir/.config/xmms-classic"
	} 2>&1
}
before_profile=$(profile_snapshot)

export STUB_LOG=$dir/stub.log
export HOME=$home_dir
export XDG_DATA_HOME=$dir/data
export XDG_CACHE_HOME=$dir/cache
export PREFLIGHT_INVENTORY=$repo/tests/expected-inventory.json
unset XMMS_USER_DIR TMPDIR XMMS_CONFIG XMMS_DATA_DIR XMMS_PLUGIN_DIR

run_preflight()
{
	rc=0
	out=$(cd "$repo" && PATH="${1:-$fakebin}" sh tools/preflight.sh 2>&1) ||
		rc=$?
	printf '%s\n' "$out" > "$dir/last.out"
	return "$rc"
}

: > "$STUB_LOG"
rc=0
run_preflight || rc=$?
out=$(cat "$dir/last.out")
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'preflight: prerequisites OK' &&
	printf '%s\n' "$out" | grep -q 'preflight: step 1/10 passed: encoding guard' &&
	printf '%s\n' "$out" | grep -q 'preflight: step 5/10 passed: Cppcheck baseline' &&
	printf '%s\n' "$out" | grep -q 'preflight: selected pr core (38 tests):' &&
	printf '%s\n' "$out" | grep -q 'preflight: selected packaging (10 tests):' &&
	printf '%s\n' "$out" | grep -q 'preflight: slowest tests: test-golden-parity 12.34s' &&
	printf '%s\n' "$out" | grep -q 'preflight: PASSED (profile: preflight, elapsed ' &&
	grep -q '^meson setup .*build/preflight .* -Dffaudio=enabled' "$STUB_LOG" &&
	grep -q '^meson compile -C .*build/preflight' "$STUB_LOG" &&
	grep -q '^ci-steps encoding-guard' "$STUB_LOG" &&
	grep -q '^ci-steps lint' "$STUB_LOG" &&
	grep -q '^run-quality lint' "$STUB_LOG" &&
	grep -q '^meson-test-selection .*build/preflight pr$' "$STUB_LOG" &&
	grep -q '^meson test -C .*build/preflight --no-rebuild --suite packaging' "$STUB_LOG"; then
	ok "preflight runs static guards, lint, incremental build, PR and packaging selections"
else
	not_ok "preflight runs static guards, lint, incremental build, PR and packaging selections (rc $rc)"
	printf '%s\n' "$out" >&2
fi

# A warm rerun must reconfigure the existing build incrementally, not clean.
: > "$STUB_LOG"
rc=0
run_preflight || rc=$?
out=$(cat "$dir/last.out")
if [ "$rc" -eq 0 ] &&
	grep -q '^meson setup --reconfigure .*build/preflight' "$STUB_LOG" &&
	! grep -q 'meson compile .*--clean' "$STUB_LOG" &&
	printf '%s\n' "$out" | grep -q 'preflight: PASSED'; then
	ok "preflight reruns on the existing build with incremental reconfigure"
else
	not_ok "preflight reruns on the existing build with incremental reconfigure (rc $rc)"
	printf '%s\n' "$out" >&2
	grep '^meson' "$STUB_LOG" >&2 || :
fi

: > "$STUB_LOG"
rc=0
PREFLIGHT_FIXTURE_MODE=optional-skip run_preflight || rc=$?
out=$(cat "$dir/last.out")
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'preflight: documented optional feature skips:' &&
	printf '%s\n' "$out" | grep -q 'test-vorbis-comments' &&
	printf '%s\n' "$out" | grep -q '1 documented optional skip' &&
	printf '%s\n' "$out" | grep -q 'preflight: PASSED'; then
	ok "preflight accepts a documented skip for an absent optional feature"
else
	not_ok "preflight accepts a documented skip for an absent optional feature (rc $rc)"
	printf '%s\n' "$out" >&2
fi

: > "$STUB_LOG"
rc=0
PREFLIGHT_FIXTURE_MODE=required-skip run_preflight || rc=$?
out=$(cat "$dir/last.out")
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'required test was skipped' &&
	! printf '%s\n' "$out" | grep -q 'preflight: PASSED' &&
	grep -q 'preflight: logs kept in ' "$dir/last.out"; then
	ok "preflight rejects a required test skip"
else
	not_ok "preflight rejects a required test skip (rc $rc)"
	printf '%s\n' "$out" >&2
fi

: > "$STUB_LOG"
rc=0
PREFLIGHT_FIXTURE_MODE=enabled-skip run_preflight || rc=$?
out=$(cat "$dir/last.out")
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'skipped although enabled prerequisite is built' &&
	! printf '%s\n' "$out" | grep -q 'preflight: PASSED'; then
	ok "preflight rejects a skip for a built enabled feature"
else
	not_ok "preflight rejects a skip for a built enabled feature (rc $rc)"
	printf '%s\n' "$out" >&2
fi

: > "$STUB_LOG"
rc=0
PREFLIGHT_FIXTURE_MODE=allowed-executed run_preflight || rc=$?
out=$(cat "$dir/last.out")
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'preflight: PASSED'; then
	ok "preflight accepts an executed allowed case under exact cases"
else
	not_ok "preflight accepts an executed allowed case under exact cases (rc $rc)"
	printf '%s\n' "$out" >&2
fi

: > "$STUB_LOG"
rc=0
PREFLIGHT_FIXTURE_MODE=failed-test run_preflight || rc=$?
out=$(cat "$dir/last.out")
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'test-xentry: test result is FAIL' &&
	! printf '%s\n' "$out" | grep -q 'preflight: PASSED'; then
	ok "preflight rejects failed tests and missing required cases"
else
	not_ok "preflight rejects failed tests and missing required cases (rc $rc)"
	printf '%s\n' "$out" >&2
fi

: > "$STUB_LOG"
rc=0
PREFLIGHT_FIXTURE_MODE=missing-case run_preflight || rc=$?
out=$(cat "$dir/last.out")
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'test-xentry: omitted required TAP case' &&
	! printf '%s\n' "$out" | grep -q 'preflight: PASSED'; then
	ok "preflight rejects an omitted required TAP case"
else
	not_ok "preflight rejects an omitted required TAP case (rc $rc)"
	printf '%s\n' "$out" >&2
fi

: > "$STUB_LOG"
rc=0
PREFLIGHT_FAIL_STEP=architecture-guard run_preflight || rc=$?
out=$(cat "$dir/last.out")
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'preflight: step 4/10 failed' &&
	printf '%s\n' "$out" | grep -q 'preflight: FAILED at step 4/10' &&
	! printf '%s\n' "$out" | grep -q 'preflight: PASSED' &&
	! grep -q '^meson setup' "$STUB_LOG" &&
	grep -q 'preflight: logs kept in ' "$dir/last.out"; then
	ok "preflight stops on a failed check and keeps failure logs"
else
	not_ok "preflight stops on a failed check and keeps failure logs (rc $rc)"
	printf '%s\n' "$out" >&2
fi

: > "$STUB_LOG"
missing_bin=$dir/bin-missing
mkdir -p "$missing_bin"
for _entry in "$fakebin"/*; do
	_base=${_entry##*/}
	if [ "$_base" = cppcheck ]; then
		continue
	fi
	ln -s "$_entry" "$missing_bin/$_base"
done
rc=0
run_preflight "$missing_bin" || rc=$?
out=$(cat "$dir/last.out")
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'missing required prerequisites' &&
	printf '%s\n' "$out" | grep -q 'cppcheck' &&
	printf '%s\n' "$out" | grep -q 'preflight: FAILED (missing prerequisites)' &&
	! printf '%s\n' "$out" | grep -q 'preflight: PASSED' &&
	! grep -q '^meson setup' "$STUB_LOG"; then
	ok "preflight fails on missing prerequisites before building"
else
	not_ok "preflight fails on missing prerequisites before building (rc $rc)"
	printf '%s\n' "$out" >&2
fi

after_profile=$(profile_snapshot)
if [ "$before_profile" = "$after_profile" ]; then
	ok "preflight leaves user profiles untouched on pass and failure"
else
	not_ok "preflight leaves user profiles untouched on pass and failure"
fi

if test "$failures" -ne 0; then
	echo "$failures preflight checks failed" >&2
	exit 1
fi
