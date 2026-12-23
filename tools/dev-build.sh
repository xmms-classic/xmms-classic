#!/bin/sh
# Bounded native Meson debug build without launching the player.
# The launch-time companion of tools/dev-run.sh, used when only a fresh
# build is wanted — for example when validating the shared scheduler or
# preparing a debugger session.
#
# Coordination and bounds are identical to just run: the per-worktree
# build lock serializes writes, the host-wide foreground native slot caps
# concurrency at one build with up to six jobs, the slot wait and the
# build are each bounded by 10 minutes, the owned process tree is killed
# on timeout with the stalled operation named in the log, and cancellation,
# timeout and crash release the slot. Nothing retries.
set -u

root=$(git rev-parse --show-toplevel 2>/dev/null) || {
	echo "dev-build: not inside a Git worktree" >&2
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
owner="dev-build:$id"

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

exec 9>> "$cache_dir/native-build.lock"
if ! flock -w "$XMMS_SLOT_WAIT_SECS" 9; then
	echo "dev-build: timed out after ${XMMS_SLOT_WAIT_SECS}s waiting for the native build lock" >&2
	exit 1
fi
wt_locked=1

prio=${XMMS_BUILD_PRIORITY:-interactive}
if sched_acquire native "$prio" "$owner"; then
	:
else
	rc=$?
	if [ "$rc" -eq 124 ]; then
		echo "dev-build: timed out after ${XMMS_SLOT_WAIT_SECS}s waiting for the native build slot; see $XMMS_SCHED_DIR/events.log" >&2
	else
		echo "dev-build: cannot request the native build slot (priority '$prio' is interactive or background)" >&2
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
	echo "dev-build: build is up to date (log: $log_dir/$stamp-build.log)"
else
	rc=$?
	sched_release native
	if [ "$rc" -eq 124 ]; then
		echo "dev-build: native incremental build exceeded ${XMMS_NATIVE_BUILD_SECS}s; killed; see $log_dir/$stamp-build.log" >&2
	else
		echo "dev-build: build failed; see $log_dir/$stamp-build.log" >&2
	fi
	exit 1
fi

[ -x "$root/build/debug/xmms/xmms-classic" ] || {
	echo "dev-build: $root/build/debug/xmms/xmms-classic is missing after the build" >&2
	exit 1
}
