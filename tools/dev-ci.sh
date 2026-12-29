#!/bin/sh
# `just ci`: run the required verification locally with the same commands
# GitHub Actions runs (xmms-classic-9bj.9.3, Meson-only after the
# xmms-classic-9bj.11.1 cutover). Both required CI paths are covered: the
# ci.yml guards and the release-gates workers (C lint, offline source
# archive verification, the Meson dual build with GCC and Clang, and the
# FFmpeg enabled/minimal build checks).
# Every step delegates to tools/ci-steps.sh, so a local run and the
# workflows cannot drift apart.
#
# XMMS_TEST_SELECTION=pr|full chooses the shared test path (full by default).
# Runs natively on the host. Each heavy step holds the shared native build slot and runs
# under the approved wall-clock bound (docs/parallel-development.md);
# a missing Clang or a missing optional tool is an honest skip, never an
# install. Credentials, artifact uploads and publishing stay in the
# workflows: nothing here reads a token.
set -u

test_selection=${XMMS_TEST_SELECTION:-full}
case $test_selection in
	pr | full) ;;
	*)
		echo "dev-ci: unsupported XMMS_TEST_SELECTION: $test_selection" >&2
		exit 2
		;;
esac

root=$(git rev-parse --show-toplevel 2>/dev/null) || {
	echo "dev-ci: not inside a Git worktree" >&2
	exit 1
}
cd "$root" || exit 1
here=$(dirname "$0")
# The bounds and scheduler helpers are sourced, not executed; their
# paths are computed, so shellcheck cannot follow them statically.
# shellcheck disable=SC1090,SC1091
. "$here/dev-bounds.sh"
# shellcheck disable=SC1090,SC1091
. "$here/dev-scheduler.sh"

[ "$#" -eq 0 ] || {
	echo "usage: dev-ci.sh" >&2
	exit 2
}

profile=$("$here/worktree-profile.sh" ensure) || exit 1
eval "$profile"

# The native slot's approved job cap applies to every build step here;
# an override may lower it, never raise it.
XMMS_CI_JOBS=$(cap_jobs "${XMMS_CI_JOBS:-$(nproc)}" "$XMMS_NATIVE_MAX_JOBS")
export XMMS_CI_JOBS

stamp=$(date -u +%Y%m%dT%H%M%SZ)
run_id=$stamp-$$
# runs_dir comes from the evaluated worktree profile above.
# shellcheck disable=SC2154
run_dir=$runs_dir/$run_id
log_dir=$run_dir/logs
mkdir -p "$log_dir"

current_leader=
cleanup()
{
	rc=$?
	set +e
	sched_release_all
	if [ -n "$current_leader" ] && kill -0 "$current_leader" 2>/dev/null; then
		kill -TERM "$current_leader" 2>/dev/null
		sleep 2
		kill -KILL "$current_leader" 2>/dev/null
	fi
	if [ "$rc" -eq 0 ] && [ -d "$run_dir" ]; then
		rm -rf "$run_dir"
	else
		echo "dev-ci: logs kept in $log_dir" >&2
	fi
	exit "$rc"
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

deadline=$(( $(date +%s) + XMMS_GATE_SECS ))
remaining()
{
	left=$(( deadline - $(date +%s) ))
	[ "$left" -lt 0 ] && left=0
	echo "$left"
}

total=15

# run_step <num> <label> <slot|noslot> <command...>
# One gated step: hold the shared native slot only for the step itself,
# so another worktree's build can interleave between steps; the step
# itself runs against the remaining overall bound and is never retried.
run_step()
{
	_rs_num=$1
	_rs_label=$2
	_rs_slot=$3
	shift 3
	_rs_log=$log_dir/step-$_rs_num.log
	echo "dev-ci: step $_rs_num/$total: $_rs_label"
	if [ "$_rs_slot" = slot ]; then
		prio=${XMMS_BUILD_PRIORITY:-interactive}
		# id comes from the evaluated worktree profile above.
		# shellcheck disable=SC2154
		if sched_acquire native "$prio" "dev-ci:$id:$_rs_num"; then
			:
		else
			_rs_rc=$?
			echo "dev-ci: step $_rs_num/$total could not take the native slot (exit $_rs_rc): $_rs_label" >&2
			return "$_rs_rc"
		fi
	fi
	_rs_rc=0
	bounded_log "$(remaining)" "dev-ci: $_rs_label" "$_rs_log" \
		"$@" || _rs_rc=$?
	if [ "$_rs_slot" = slot ]; then
		sched_release native
	fi
	if [ "$_rs_rc" -eq 0 ]; then
		[ -f "$_rs_log" ] && cat "$_rs_log"
		echo "dev-ci: step $_rs_num/$total passed: $_rs_label"
		return 0
	fi
	[ -f "$_rs_log" ] && cat "$_rs_log" >&2
	if [ "$_rs_rc" -eq 124 ]; then
		echo "dev-ci: step $_rs_num/$total hit a wall-clock bound: $_rs_label" >&2
	else
		echo "dev-ci: step $_rs_num/$total failed (exit $_rs_rc): $_rs_label" >&2
	fi
	return "$_rs_rc"
}

steps()
{
	run_step 1 'text encoding guard' noslot \
		sh tools/ci-steps.sh encoding-guard || return $?
	run_step 2 'comment ratio guard' noslot \
		sh tools/ci-steps.sh comment-ratio-guard || return $?
	run_step 3 'file length guard' noslot \
		sh tools/ci-steps.sh file-length-guard || return $?
	run_step 4 'architecture guard' noslot \
		sh tools/ci-steps.sh architecture-guard || return $?

	run_step 5 'C lint' slot \
		sh tools/ci-steps.sh lint || return $?
	run_step 6 'Meson GCC offline setup' slot \
		sh tools/ci-steps.sh meson-setup build/ci || return $?
	run_step 7 'Meson GCC build' slot \
		sh tools/ci-steps.sh meson-build build/ci || return $?
	run_step 8 'Meson GCC incremental rebuild' slot \
		sh tools/ci-steps.sh meson-rebuild build/ci || return $?
	run_step 9 'Meson GCC test suite' slot \
		sh tools/ci-steps.sh meson-test build/ci "$test_selection" || return $?
	run_step 10 'offline source archive verification' slot \
		env XMMS_ARCHIVE_TEST_SELECTION="$test_selection" \
		sh tools/source-archive.sh || return $?

	# The Clang half of the dual build: an absent compiler is an
	# honest skip, never an install (the same policy as warning-policy).
	if command -v clang >/dev/null 2>&1; then
		run_step 11 'Meson Clang offline setup' slot \
			sh tools/ci-steps.sh meson-setup build/ci-clang clang ||
			return $?
		run_step 12 'Meson Clang build' slot \
			sh tools/ci-steps.sh meson-build build/ci-clang ||
			return $?
		run_step 13 'Meson Clang test suite' slot \
			sh tools/ci-steps.sh meson-test build/ci-clang "$test_selection" ||
			return $?
	else
		echo "dev-ci: steps 11-13 skipped: clang is not in PATH; nothing was installed"
	fi
	run_step 14 'FFmpeg enabled build and tests' slot \
		sh tools/ci-steps.sh ffmpeg-enabled build/ci-ffmpeg || return $?
	run_step 15 'FFmpeg minimal build and tests' slot \
		sh tools/ci-steps.sh ffmpeg-minimal build/ci-ffmpeg-minimal || return $?
}

if steps; then
	echo "dev-ci: passed (guards, lint, Meson GCC/Clang build and test, offline archive, FFmpeg enabled/minimal)"
else
	rc=$?
	echo "dev-ci: failed (exit $rc); see $log_dir" >&2
	exit "$rc"
fi
