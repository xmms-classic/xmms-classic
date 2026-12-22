#!/bin/sh
# Backend for the optional Just commands (Justfile). Meson profiles live
# under build/<profile>/ and keep the worktree development profile separate.
# Builds and runs use the same scheduler, bounds, per-worktree lock and
# bounded logs as make build/run; cleanup is limited to generated profile
# artifacts or known profile directories.
set -u

case $0 in
	*/*) _script_dir=${0%/*} ;;
	*) _script_dir=. ;;
esac
here=$(CDPATH= cd -- "$_script_dir" && pwd) || exit 1

case ${1:-} in
	doctor)
		# shellcheck disable=SC1090
		. "$here/dev-doctor.sh"
		;;
esac

root=$(git rev-parse --show-toplevel 2>/dev/null) || {
	echo "dev-just: not inside a Git worktree" >&2
	exit 1
}
cd "$root" || exit 1
export XMMS_REPO_ROOT="$root"
# shellcheck disable=SC1090
. "$here/dev-bounds.sh"
# shellcheck disable=SC1090
. "$here/dev-scheduler.sh"
# shellcheck disable=SC1090
. "$here/dev-meson.sh"

wt_locked=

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

prepare_worktree_profile()
{
	_profile_out=$("$here/worktree-profile.sh" ensure) || exit 1
	eval "$_profile_out"
}

acquire_worktree_state()
{
	_owner=$1
	_with_slot=$2
	_prio=${XMMS_BUILD_PRIORITY:-interactive}
	exec 9>> "$cache_dir/native-build.lock"
	if ! flock -w "$XMMS_SLOT_WAIT_SECS" 9; then
		echo "dev-just: timed out after ${XMMS_SLOT_WAIT_SECS}s waiting for the native build lock" >&2
		return 1
	fi
	wt_locked=1
	if [ "$_with_slot" = 1 ]; then
		if sched_acquire native "$_prio" "$_owner"; then
			:
		else
			_rc=$?
			if [ "$_rc" -eq 124 ]; then
				echo "dev-just: timed out after ${XMMS_SLOT_WAIT_SECS}s waiting for the native build slot; see $XMMS_SCHED_DIR/events.log" >&2
			else
				echo "dev-just: cannot request the native build slot (priority '$_prio' is interactive or background)" >&2
			fi
			release_build_state
			return "$_rc"
		fi
	fi
	return 0
}

make_log_path()
{
	_log_action=$1
	_log_profile=$2
	mkdir -p "$logs_dir" || return 1
	_stamp=$(date -u +%Y%m%dT%H%M%SZ)
	if [ -n "$_log_profile" ]; then
		printf '%s/%s-meson-%s-%s.log\n' \
			"$logs_dir" "$_stamp" "$_log_profile" "$_log_action"
	else
		printf '%s/%s-meson-%s.log\n' "$logs_dir" "$_stamp" "$_log_action"
	fi
}

report_operation_failure()
{
	_label=$1
	_log=$2
	_rc=$3
	_secs=$4
	if [ "$_rc" -eq 124 ]; then
		echo "dev-just: $_label exceeded ${_secs}s; killed; see $_log" >&2
	else
		echo "dev-just: $_label failed; see $_log" >&2
	fi
}

build_jobs()
{
	_requested=${XMMS_BUILD_JOBS:-$XMMS_NATIVE_MAX_JOBS}
	case $_requested in
		''|*[!0-9]*|0)
			echo "dev-just: XMMS_BUILD_JOBS must be a positive integer" >&2
			exit 2
			;;
	esac
	cap_jobs "$_requested" "$XMMS_NATIVE_MAX_JOBS"
}

cmd_setup()
{
	if [ "$#" -gt 1 ]; then
		echo "dev-just: setup takes at most one profile argument" >&2
		exit 2
	fi
	_profile=${1:-debug}
	dev_meson_require_profile "$_profile" || exit 2
	prepare_worktree_profile
	trap release_build_state EXIT
	trap 'exit 130' INT
	trap 'exit 143' TERM
	_log=$(make_log_path setup "$_profile") || exit 1
	acquire_worktree_state "just-setup:$id:$_profile" 1 || exit $?
	dev_meson_configure_ccache "$root" "$_profile" || exit $?
	_op="meson setup ($_profile)"
	if bounded_log "$XMMS_NATIVE_BUILD_SECS" "$_op" "$_log" \
		"$here/dev-meson.sh" setup "$_profile"; then
		sched_release native
		release_worktree_lock
		echo "dev-just: configured build/$_profile (log: $_log)"
	else
		_rc=$?
		sched_release native
		release_worktree_lock
		report_operation_failure "$_op" "$_log" "$_rc" \
			"$XMMS_NATIVE_BUILD_SECS"
		exit 1
	fi
}

cmd_build()
{
	if [ "$#" -gt 1 ]; then
		echo "dev-just: build takes at most one profile argument" >&2
		exit 2
	fi
	_profile=${1:-debug}
	dev_meson_require_profile "$_profile" || exit 2
	prepare_worktree_profile
	trap release_build_state EXIT
	trap 'exit 130' INT
	trap 'exit 143' TERM
	_log=$(make_log_path build "$_profile") || exit 1
	acquire_worktree_state "just-build:$id:$_profile" 1 || exit $?
	dev_meson_configure_ccache "$root" "$_profile" || exit $?
	_jobs=$(build_jobs)
	_op="meson build ($_profile)"
	if bounded_log "$XMMS_NATIVE_BUILD_SECS" "$_op" "$_log" \
		"$here/dev-meson.sh" build "$_profile" "$_jobs"; then
		sched_release native
		release_worktree_lock
		echo "dev-just: build is up to date (profile: $_profile, log: $_log)"
	else
		_rc=$?
		sched_release native
		release_worktree_lock
		report_operation_failure "$_op" "$_log" "$_rc" \
			"$XMMS_NATIVE_BUILD_SECS"
		exit 1
	fi
}

cmd_run()
{
	_profile=debug
	if [ "$#" -gt 0 ] && [ "$1" = -- ]; then
		shift
	fi
	if [ "$#" -gt 0 ] && dev_meson_profile_valid "$1"; then
		_profile=$1
		shift
	fi
	dev_meson_require_profile "$_profile" || exit 2
	prepare_worktree_profile
	trap release_build_state EXIT
	trap 'exit 130' INT
	trap 'exit 143' TERM
	_log=$(make_log_path build "$_profile") || exit 1
	acquire_worktree_state "just-run:$id:$_profile" 1 || exit $?
	dev_meson_configure_ccache "$root" "$_profile" || exit $?
	_jobs=$(build_jobs)
	_op="meson build ($_profile)"
	if bounded_log "$XMMS_NATIVE_BUILD_SECS" "$_op" "$_log" \
		"$here/dev-meson.sh" build "$_profile" "$_jobs"; then
		:
	else
		_rc=$?
		sched_release native
		release_worktree_lock
		report_operation_failure "$_op" "$_log" "$_rc" \
			"$XMMS_NATIVE_BUILD_SECS"
		exit 1
	fi
	_player=$root/build/$_profile/xmms/xmms-classic
	if [ ! -x "$_player" ]; then
		sched_release native
		release_worktree_lock
		echo "dev-just: $_player is missing after the build; see $_log" >&2
		exit 1
	fi
	sched_release native
	release_worktree_lock
	exec env -u XMMS_SOCKET_ABSTRACT \
		XMMS_USER_DIR="$user_dir" \
		TMPDIR="$tmp_dir" \
		"$_player" "$@"
}

cmd_clean()
{
	if [ "$#" -gt 1 ]; then
		echo "dev-just: clean takes at most one profile argument" >&2
		exit 2
	fi
	_profile=${1:-debug}
	dev_meson_require_profile "$_profile" || exit 2
	prepare_worktree_profile
	trap release_build_state EXIT
	trap 'exit 130' INT
	trap 'exit 143' TERM
	_log=$(make_log_path clean "$_profile") || exit 1
	acquire_worktree_state "just-clean:$id:$_profile" 0 || exit $?
	_op="meson clean ($_profile)"
	if bounded_log "$XMMS_NATIVE_BUILD_SECS" "$_op" "$_log" \
		"$here/dev-meson.sh" clean "$_profile"; then
		release_worktree_lock
		echo "dev-just: cleaned generated artifacts in build/$_profile (log: $_log)"
	else
		_rc=$?
		release_worktree_lock
		report_operation_failure "$_op" "$_log" "$_rc" \
			"$XMMS_NATIVE_BUILD_SECS"
		exit 1
	fi
}

cmd_distclean()
{
	if [ "$#" -ne 0 ]; then
		echo "dev-just: distclean takes no arguments" >&2
		exit 2
	fi
	prepare_worktree_profile
	trap release_build_state EXIT
	trap 'exit 130' INT
	trap 'exit 143' TERM
	_log=$(make_log_path distclean '') || exit 1
	acquire_worktree_state "just-distclean:$id" 0 || exit $?
	_op='meson distclean'
	if bounded_log "$XMMS_NATIVE_BUILD_SECS" "$_op" "$_log" \
		"$here/dev-meson.sh" distclean; then
		release_worktree_lock
		echo "dev-just: removed known profile build directories (log: $_log)"
	else
		_rc=$?
		release_worktree_lock
		report_operation_failure "$_op" "$_log" "$_rc" \
			"$XMMS_NATIVE_BUILD_SECS"
		exit 1
	fi
}

command=${1:-}
case $command in
	setup) shift; cmd_setup "$@" ;;
	build) shift; cmd_build "$@" ;;
	run) shift; cmd_run "$@" ;;
	clean) shift; cmd_clean "$@" ;;
	distclean) shift; cmd_distclean "$@" ;;
	*)
		echo "usage: dev-just.sh doctor|setup|build|run|clean|distclean ..." >&2
		exit 2
		;;
esac
