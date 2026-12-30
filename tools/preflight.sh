#!/bin/sh
# Deterministic offline preflight for the final player revision.
# Runs static guards, lint, an incremental feature-enabled build, the shared
# PR test selection and the offline packaging contract suite, then verifies
# required results and documented optional feature skips.
set -u

case $0 in
	*/*) script_dir=${0%/*} ;;
	*) script_dir=. ;;
esac
here=$(CDPATH='' cd -- "$script_dir" && pwd -P) || exit 1

# Internal bounded build worker: configure/reconfigure the preflight profile
# with explicit feature options, then compile incrementally.
if [ "${1:-}" = --build-profile ]; then
	shift
	[ "$#" -eq 3 ] || exit 2
	_bp_dir=$1
	_bp_root=$2
	_bp_jobs=$3
	_bp_setup_args='-Dgtk-mcp=disabled --buildtype=debugoptimized --wrap-mode=nodownload -Daac=enabled -Dffaudio=enabled'
	export CCACHE_DISABLE=1
	_bp_rc=0
	if [ -f "$_bp_dir/build.ninja" ] ||
		[ -f "$_bp_dir/meson-private/build.dat" ]; then
		# shellcheck disable=SC2086
		meson setup --reconfigure "$_bp_dir" "$_bp_root" $_bp_setup_args ||
			_bp_rc=$?
	else
		# shellcheck disable=SC2086
		meson setup "$_bp_dir" "$_bp_root" $_bp_setup_args ||
			_bp_rc=$?
	fi
	if [ "$_bp_rc" -ne 0 ]; then
		exit "$_bp_rc"
	fi
	meson compile -C "$_bp_dir" -j"$_bp_jobs"
	exit $?
fi

usage()
{
	cat >&2 <<'EOF'
usage: preflight.sh [--help]
Run the deterministic offline final-revision preflight on an incremental build.
EOF
	exit 2
}

case ${1:-} in
	'') ;;
	-h | --help)
		usage
		;;
	*)
		usage
		;;
esac

root=$(git rev-parse --show-toplevel 2>/dev/null) || {
	echo "preflight: not inside a Git worktree" >&2
	exit 1
}
cd "$root" || exit 1

# shellcheck disable=SC1090,SC1091
. "$here/dev-bounds.sh"
# shellcheck disable=SC1090,SC1091
. "$here/dev-scheduler.sh"

profile=${XMMS_PREFLIGHT_PROFILE:-preflight}
case $profile in
	'' | . | .. | *[!A-Za-z0-9._-]*)
		echo "preflight: invalid XMMS_PREFLIGHT_PROFILE '$profile'" >&2
		exit 2
		;;
esac
build_dir=$root/build/$profile

# Required tools for a complete local preflight. Missing tools fail before
# any check runs; nothing is installed and no optional tool is silently skipped.
required_tools='git meson ninja python3 pkg-config cppcheck ffmpeg ffprobe
	Xvfb xauth just flock timeout tar gzip sha256sum nm awk sed dirname
	mkdir rm cat date mktemp cp'
missing_tools=
# shellcheck disable=SC2086
for _tool in $required_tools; do
	if ! command -v "$_tool" >/dev/null 2>&1; then
		missing_tools="$missing_tools $_tool"
	fi
done
_cc=${CC:-}
if [ -n "$_cc" ]; then
	# shellcheck disable=SC2086
	set -- $_cc
	while [ "$#" -gt 0 ]; do
		case $1 in
			ccache) shift ;;
			*)
				_cc=$1
				break
				;;
		esac
	done
else
	_cc=
	for _candidate in cc gcc clang; do
		if command -v "$_candidate" >/dev/null 2>&1; then
			_cc=$_candidate
			break
		fi
	done
fi
if [ -z "$_cc" ] || ! command -v "$_cc" >/dev/null 2>&1; then
	missing_tools="$missing_tools compiler"
fi
if [ -n "$missing_tools" ]; then
	echo "preflight: missing required prerequisites:$missing_tools" >&2
	echo "preflight: nothing was installed; install the missing tools and rerun" >&2
	echo "preflight: FAILED (missing prerequisites)" >&2
	exit 1
fi
if ! sh "$here/ffmpeg-build-check.sh" versions >/dev/null 2>&1; then
	echo "preflight: FFmpeg prerequisite check failed; run 'sh tools/ffmpeg-build-check.sh versions' for details" >&2
	echo "preflight: FAILED (missing prerequisites)" >&2
	exit 1
fi
echo "preflight: prerequisites OK"

# Keep logs under this worktree's private run directory; never touch ~/.xmms.
profile_out=$("$here/worktree-profile.sh" ensure) || {
	echo "preflight: cannot create the worktree run profile" >&2
	exit 1
}
eval "$profile_out"
if [ -z "${id:-}" ] || [ -z "${runs_dir:-}" ] || [ -z "${cache_dir:-}" ]; then
	echo "preflight: incomplete worktree profile from worktree-profile.sh" >&2
	exit 1
fi
case $runs_dir:$cache_dir in
	/*:/*) ;;
	*)
		echo "preflight: worktree profile paths must be absolute" >&2
		exit 1
		;;
esac

run_id=$(date -u +%Y%m%dT%H%M%SZ)-$$
run_dir=$runs_dir/preflight-$run_id
log_dir=$run_dir/logs
mkdir -p "$log_dir" || exit 1

preflight_bound=${XMMS_PREFLIGHT_SECS:-$XMMS_GATE_SECS}
deadline=$(( $(date +%s) + preflight_bound ))
started_at=$(date +%s)
step_num=0
total_steps=10
wt_locked=
current_leader=

remaining()
{
	_left=$(( deadline - $(date +%s) ))
	[ "$_left" -lt 0 ] && _left=0
	echo "$_left"
}

release_worktree_lock()
{
	if [ "${wt_locked:-0}" = 1 ]; then
		exec 9>&-
		wt_locked=
	fi
}

release_build_state()
{
	sched_release_all
	release_worktree_lock
}

cleanup()
{
	_rc=$?
	set +e
	release_build_state
	if [ -n "$current_leader" ] && kill -0 "$current_leader" 2>/dev/null; then
		kill -TERM "$current_leader" 2>/dev/null
		sleep 2
		kill -KILL "$current_leader" 2>/dev/null
	fi
	if [ "$_rc" -eq 0 ] && [ -d "$run_dir" ]; then
		rm -rf "$run_dir"
	else
		echo "preflight: logs kept in $log_dir" >&2
	fi
	exit "$_rc"
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

acquire_build_state()
{
	_owner=$1
	_prio=${XMMS_BUILD_PRIORITY:-interactive}
	exec 9>> "$cache_dir/preflight-build.lock"
	if ! flock -w "$XMMS_SLOT_WAIT_SECS" 9; then
		echo "preflight: timed out after ${XMMS_SLOT_WAIT_SECS}s waiting for the worktree build lock" >&2
		return 1
	fi
	wt_locked=1
	if ! sched_acquire native "$_prio" "$_owner"; then
		_rc=$?
		release_build_state
		echo "preflight: cannot take the native build slot (exit $_rc)" >&2
		return "$_rc"
	fi
	return 0
}

run_step()
{
	_rs_label=$1
	_rs_slot=$2
	shift 2
	step_num=$((step_num + 1))
	_rs_log=$log_dir/step-$step_num.log
	echo "preflight: step $step_num/$total_steps: $_rs_label"
	if [ "$_rs_slot" = slot ]; then
		acquire_build_state "preflight:$id:$step_num" || return $?
	fi
	_rs_rc=0
	_rs_started=$(date +%s)
	bounded_log "$(remaining)" "preflight: $_rs_label" "$_rs_log" "$@" ||
		_rs_rc=$?
	_rs_elapsed=$(( $(date +%s) - _rs_started ))
	if [ "$_rs_slot" = slot ]; then
		sched_release native
		release_worktree_lock
	fi
	if [ "$_rs_rc" -eq 0 ]; then
		[ -f "$_rs_log" ] && cat "$_rs_log"
		echo "preflight: step $step_num/$total_steps passed: $_rs_label (elapsed ${_rs_elapsed}s)"
		return 0
	fi
	[ -f "$_rs_log" ] && cat "$_rs_log" >&2
	if [ "$_rs_rc" -eq 124 ]; then
		echo "preflight: step $step_num/$total_steps timed out after ${_rs_elapsed}s: $_rs_label" >&2
	else
		echo "preflight: step $step_num/$total_steps failed (exit $_rs_rc): $_rs_label" >&2
	fi
	echo "preflight: FAILED at step $step_num/$total_steps" >&2
	return "$_rs_rc"
}

jobs=${XMMS_BUILD_JOBS:-$XMMS_NATIVE_MAX_JOBS}
case $jobs in
	'' | *[!0-9]* | 0)
		echo "preflight: XMMS_BUILD_JOBS must be a positive integer" >&2
		exit 2
		;;
esac
jobs=$(cap_jobs "$jobs" "$XMMS_NATIVE_MAX_JOBS")

run_step 'encoding guard' noslot \
	sh "$here/ci-steps.sh" encoding-guard || exit $?
run_step 'comment ratio guard' noslot \
	sh "$here/ci-steps.sh" comment-ratio-guard || exit $?
run_step 'file length guard' noslot \
	sh "$here/ci-steps.sh" file-length-guard || exit $?
run_step 'architecture guard' noslot \
	sh "$here/ci-steps.sh" architecture-guard || exit $?
run_step 'Cppcheck baseline' noslot \
	sh "$here/ci-steps.sh" lint || exit $?
run_step 'changed-code quality checks' noslot \
	python3 "$here/run-quality.py" lint || exit $?
run_step "incremental feature-enabled build (build/$profile)" slot \
	sh "$here/preflight.sh" --build-profile \
	"$build_dir" "$root" "$jobs" || exit $?
run_step 'PR test selection (core and audio-fast)' noslot \
	env -u XMMS_PR_REQUIRE_RESULTS -u XMMS_TEST_SELECTION -u XMMS_CHANGE_AREAS \
	sh "$here/meson-test-selection.sh" "$build_dir" pr --no-rebuild ||
	exit $?
run_step 'offline packaging contract suite' noslot \
	meson test -C "$build_dir" --no-rebuild --suite packaging \
	--print-errorlogs --logbase preflight-packaging || exit $?

step_num=$((step_num + 1))
_verify_started=$(date +%s)
echo "preflight: step $step_num/$total_steps: verify selected results and enabled features"
_verify_rc=0
python3 - "$root" "$build_dir" <<'PY' || _verify_rc=$?
import json
import re
import shutil
import sys
import textwrap
from pathlib import Path

root = Path(sys.argv[1])
build_dir = Path(sys.argv[2])
inventory = json.loads((root / "tests" / "expected-inventory.json").read_text(encoding="utf-8"))
tests = inventory["tests"]
pr = inventory["pr"]
tap_re = re.compile(
    r"^(ok|not ok)\s+\d+\s+(/\S+)(?:\s+#\s*(SKIP|TODO)\b\s*(.*))?$"
)
errors = []


def fail(message):
    errors.append(message)


def normalize(name):
    if " - " in name:
        name = name.split(" - ", 1)[1]
    if ":" in name:
        name = name.split(":", 1)[1]
    if " / " in name:
        name = name.rsplit(" / ", 1)[1]
    return name.strip()


def load_log(path):
    results = {}
    if not path.is_file():
        fail(f"missing test result log: {path.relative_to(root)}")
        return results
    for lineno, raw in enumerate(path.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
        line = raw.strip()
        if not line:
            continue
        try:
            entry = json.loads(line)
        except json.JSONDecodeError as exc:
            fail(f"{path}:{lineno}: invalid test log JSON: {exc}")
            continue
        name = normalize(str(entry.get("name", "")))
        if not name:
            fail(f"{path}:{lineno}: test entry has no name")
            continue
        if name in results:
            fail(f"{path}:{lineno}: duplicate result for {name}")
            continue
        results[name] = entry
    if not results and not errors:
        fail(f"result log is empty: {path}")
    return results


def parse_tap(entry):
    cases = {}
    failures = []
    duplicates = []
    for raw in (entry.get("stdout") or "").splitlines():
        match = tap_re.match(raw.strip())
        if not match:
            continue
        status, case, directive, reason = match.groups()
        if case in cases:
            duplicates.append(case)
        if status == "not ok":
            failures.append(case)
        if directive == "SKIP":
            cases[case] = ("skip", (reason or "").strip())
        else:
            cases[case] = ("ok", "")
    return cases, failures, duplicates


def skip_reason(entry):
    text = (entry.get("stderr") or "").strip() or (entry.get("stdout") or "").strip()
    lines = text.splitlines()
    return lines[-1].strip() if lines else ""


feature_gated_required_cases = {
    (
        "test-ffaudio",
        "/ffaudio/vorbis/replaygain-legacy-parity",
    ): (
        "Vorbis plugin",
        ("Input/libvorbis.so", "plugins/Input/libvorbis.so"),
    ),
}
feature_gated_omissions = []


def feature_enabled(artifacts):
    return any((build_dir / relative).exists() for relative in artifacts)


def check_ok(name, entry, baseline):
    cases, failures, duplicates = parse_tap(entry)
    for case in duplicates:
        fail(f"{name}: duplicate TAP case {case}")
    for case in failures:
        fail(f"{name}: failed TAP case {case}")
    allowed = {
        item["case"]: item["reason"]
        for item in baseline.get("allowed_case_skips", [])
    }
    for case, (status, reason) in cases.items():
        if status != "skip":
            continue
        if case not in allowed:
            fail(f"{name}: unexpected skipped TAP case {case}: {reason}")
        elif allowed[case] != reason:
            fail(
                f"{name}: skip reason changed for {case}: expected "
                f"{allowed[case]!r}, got {reason!r}"
            )
    for case in baseline.get("required_cases", []):
        if case not in cases:
            gate = feature_gated_required_cases.get((name, case))
            if gate and not feature_enabled(gate[1]):
                feature_gated_omissions.append(
                    f"{name} {case} ({gate[0]} not built)"
                )
                continue
            fail(f"{name}: omitted required TAP case {case}")
        elif cases[case][0] == "skip":
            fail(f"{name}: required TAP case skipped {case}")
    if baseline.get("exact_cases"):
        for case in sorted(set(cases) - set(baseline.get("required_cases", []))):
            fail(f"{name}: unlisted executed TAP case {case}")


def check_skip(name, entry, baseline):
    reason = skip_reason(entry)
    if baseline.get("policy") != "optional":
        fail(f"{name}: required test was skipped: {reason}")
        return False
    matched = next(
        (
            item
            for item in baseline.get("skip_policies", [])
            if item.get("reason") == reason
        ),
        None,
    )
    if matched is None:
        fail(f"{name}: undocumented skip reason: {reason!r}")
        return False
    command = matched.get("missing_command")
    if command and shutil.which(command):
        fail(f"{name}: skipped although {command} is available: {reason}")
        return False
    artifacts = matched.get("absent_artifacts", [])
    for relative in artifacts:
        if (build_dir / relative).exists():
            fail(
                f"{name}: skipped although enabled prerequisite is built "
                f"({relative}): {reason}"
            )
            return False
    return True


core = list(pr["core"])
suite_names = list(pr.get("suites", []))
audio_fast = sorted(
    name
    for name, entry in tests.items()
    if any(suite in entry.get("suites", []) for suite in suite_names)
)
packaging = sorted(
    name for name, entry in tests.items() if "packaging" in entry.get("suites", [])
)
groups = [
    ("pr core", core, build_dir / "meson-logs" / "pr-core.json"),
    ("pr audio-fast", audio_fast, build_dir / "meson-logs" / "pr-audio-fast.json"),
    ("packaging", packaging, build_dir / "meson-logs" / "preflight-packaging.json"),
]
for label, names, path in groups:
    wrapped = textwrap.wrap(" ".join(names), width=100, break_long_words=False,
                            break_on_hyphens=False) or [""]
    print(f"preflight: selected {label} ({len(names)} tests):")
    for line in wrapped:
        print(f"  {line}")

durations = {}
documented_skips = []
required_cases = 0
for label, names, path in groups:
    results = load_log(path)
    expected = set(names)
    for name in sorted(expected - set(results)):
        fail(f"{name}: missing executed result in {label} selection")
    for name in sorted(set(results) - expected):
        fail(f"{name}: unexpected executed result in {label} selection")
    for name in names:
        if name not in results or name not in tests:
            continue
        baseline = tests[name]
        entry = results[name]
        status = str(entry.get("result", "")).upper()
        duration = entry.get("duration")
        if isinstance(duration, (int, float)):
            durations[name] = float(duration)
        if status == "OK":
            check_ok(name, entry, baseline)
            required_cases += len(baseline.get("required_cases", []))
        elif status == "SKIP":
            if check_skip(name, entry, baseline):
                documented_skips.append(f"{name} ({skip_reason(entry)})")
        else:
            fail(f"{name}: test result is {status or 'missing'}")

for feature, candidates in (
    ("AAC", ("Input/libaac.so", "plugins/Input/libaac.so")),
    ("ffaudio", ("Input/libffaudio.so", "plugins/Input/libffaudio.so")),
):
    if not any((build_dir / relative).exists() for relative in candidates):
        fail(f"enabled feature {feature} has no built artifact under {build_dir}")

if durations:
    slowest = sorted(durations.items(), key=lambda item: (-item[1], item[0]))[:5]
    print(
        "preflight: slowest tests: "
        + ", ".join(f"{name} {seconds:.2f}s" for name, seconds in slowest)
    )
if documented_skips:
    print("preflight: documented optional feature skips:")
    for item in documented_skips:
        print(f"  {item}")
if feature_gated_omissions:
    print("preflight: required cases gated by absent optional features:")
    for item in feature_gated_omissions:
        print(f"  {item}")
print(
    f"preflight: selected {sum(len(names) for _, names, _ in groups)} tests "
    f"({len(core)} core, {len(audio_fast)} audio-fast, {len(packaging)} packaging), "
    f"{required_cases} required TAP cases, {len(documented_skips)} documented "
    f"optional skips"
)

if errors:
    for message in errors:
        print(f"preflight: error: {message}", file=sys.stderr)
    print(
        f"preflight: result check FAILED with {len(errors)} problem"
        f"{'' if len(errors) == 1 else 's'}",
        file=sys.stderr,
    )
    raise SystemExit(1)
print("preflight: result check OK: no required failures or unexpected skips")
PY
_verify_elapsed=$(( $(date +%s) - _verify_started ))
if [ "$_verify_rc" -ne 0 ]; then
	echo "preflight: step $step_num/$total_steps failed (exit $_verify_rc): verify selected results and enabled features" >&2
	echo "preflight: FAILED at step $step_num/$total_steps" >&2
	exit "$_verify_rc"
fi
echo "preflight: step $step_num/$total_steps passed: verify selected results and enabled features (elapsed ${_verify_elapsed}s)"

total_elapsed=$(( $(date +%s) - started_at ))
echo "preflight: PASSED (profile: $profile, elapsed ${total_elapsed}s)"
exit 0
