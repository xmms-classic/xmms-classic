#!/bin/sh
# Bring the native Meson debug build up to date within a bounded window,
# then launch build/debug/xmms/xmms-classic with this worktree's development profile. The
# profile keeps settings, playlists and control sockets private to the
# worktree, so manual playback here never disturbs another worktree's
# player. Direct ./xmms/xmms-classic invocation stays untouched.
#
# Coordination (xmms-classic-bli.3): writes to this worktree's build
# directory are serialized by the per-worktree lock, and the build itself
# holds one of the host-wide slots from tools/dev-scheduler.sh — the single
# foreground native build slot, capped at six jobs. Waiting for the slot
# and building are separately bounded by the approved wall-clock numbers:
#   - 10 minutes to acquire the slot (or the per-worktree lock),
#   - 10 minutes for the native incremental build itself.
# On a timeout the owned process tree is killed, the failure is logged with
# the stalled operation's name, and the command fails explicitly. Cancellation,
# timeout and crash release the slot; the slot fd is closed before the player
# replaces this process, so playback never holds a build slot.
set -u

root=$(git rev-parse --show-toplevel 2>/dev/null) || {
	echo "dev-run: not inside a Git worktree" >&2
	exit 1
}
cd "$root" || exit 1
here=$(dirname "$0")
# shellcheck disable=SC1090
. "$here/dev-bounds.sh"
# shellcheck disable=SC1090
. "$here/dev-scheduler.sh"

profile=$("$here/worktree-profile.sh" ensure) || exit 1
eval "$profile"
log_dir=$logs_dir
mkdir -p "$log_dir"
stamp=$(date -u +%Y%m%dT%H%M%SZ)
owner="dev-run:$id"

wt_locked=
release_build_state()
{
	sched_release_all
	if [ "$wt_locked" = 1 ]; then
		exec 9>&-
		wt_locked=
	fi
}
trap release_build_state EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

# Serialize writes to this worktree's native build directory, then take the
# host-wide foreground native slot. Waiting for each is separately bounded;
# neither is retried.
exec 9>> "$cache_dir/native-build.lock"
if ! flock -w "$XMMS_SLOT_WAIT_SECS" 9; then
	echo "dev-run: timed out after ${XMMS_SLOT_WAIT_SECS}s waiting for the native build lock" >&2
	exit 1
fi
wt_locked=1

prio=${XMMS_BUILD_PRIORITY:-interactive}
if sched_acquire native "$prio" "$owner"; then
	:
else
	rc=$?
	if [ "$rc" -eq 124 ]; then
		echo "dev-run: timed out after ${XMMS_SLOT_WAIT_SECS}s waiting for the native build slot; see $XMMS_SCHED_DIR/events.log" >&2
	else
		echo "dev-run: cannot request the native build slot (priority '$prio' is interactive or background)" >&2
	fi
	exit "$rc"
fi

jobs=$(cap_jobs "${XMMS_BUILD_JOBS:-$XMMS_NATIVE_MAX_JOBS}" "$XMMS_NATIVE_MAX_JOBS")
export XMMS_REPO_ROOT="$root"
if bounded_log "$XMMS_NATIVE_BUILD_SECS" "native incremental build" \
	"$log_dir/$stamp-build.log" \
	sh "$here/dev-meson.sh" build debug "$jobs"
then
	sched_release native
else
	rc=$?
	sched_release native
	if [ "$rc" -eq 124 ]; then
		echo "dev-run: native incremental build exceeded ${XMMS_NATIVE_BUILD_SECS}s; killed; see $log_dir/$stamp-build.log" >&2
	else
		echo "dev-run: rebuild failed; see $log_dir/$stamp-build.log" >&2
	fi
	exit 1
fi

[ -x "$root/build/debug/xmms/xmms-classic" ] || {
	echo "dev-run: $root/build/debug/xmms/xmms-classic is missing after the build" >&2
	exit 1
}

# Close the per-worktree build lock before the player replaces this process:
# playback must never hold a build slot, and the slot is already released.
exec 9>&-
wt_locked=

# The player core and every control client it spawns inherit this private
# profile; XMMS_SOCKET_ABSTRACT is cleared so the control socket is a
# filesystem socket inside the private TMPDIR rather than a shared
# abstract name. Display and audio stay whatever the caller set.
exec env -u XMMS_SOCKET_ABSTRACT \
	XMMS_USER_DIR="$user_dir" \
	TMPDIR="$tmp_dir" \
	"$root/build/debug/xmms/xmms-classic" "$@"
