#!/bin/sh
# Shared build-slot scheduler for the worktree dev tools. Sourced, not
# executed. All worktrees on one host coordinate through one state
# directory outside every worktree:
#
#   ~/.cache/xmms-classic/build-scheduler/
#     native.lock      the one foreground native build slot (flock)
#     container.lock   the one background container build slot (flock)
#     queue/<class>/   pending requests, one atomic marker directory each
#     native.holder    owner note for the current holder (diagnostics)
#     container.holder
#     events.log       acquire/release/timeout/prune events
#
# Host limits approved in docs/parallel-development.md: one foreground
# native build with up to six jobs and one background container build with
# up to four jobs under a four-CPU quota. Interactive requests take
# priority: a background waiter never grabs the slot while an interactive
# request for the same slot class is queued, and a deferring waiter still
# times out under its own budget. Jobs caps are hard caps; an override may
# lower them, never raise them.
#
# Bounds come from dev-bounds.sh, which must be sourced first; the slot
# wait is the approved 10-minute bound, enforced here as a real deadline.
# Locks are kernel flock: the slot is released on cancellation, timeout
# and crash because the fd closes with the process. Pending markers are
# pruned by owner-pid liveness and age, so a killed waiter leaves nothing
# behind that could misroute priority. Nothing here ever retries.
#
# Every scheduler-internal variable is prefixed _s_: POSIX sh has no
# local variables, and a helper that clobbers a caller's variable breaks
# the caller's bookkeeping.
set -u

: "${XMMS_SLOT_WAIT_SECS:?dev-bounds.sh must be sourced before dev-scheduler.sh}"

XMMS_SCHED_DIR=${XMMS_SCHED_DIR:-${XDG_CACHE_HOME:-$HOME/.cache}/xmms-classic/build-scheduler}
XMMS_NATIVE_MAX_JOBS=${XMMS_NATIVE_MAX_JOBS:-6}
XMMS_CONTAINER_MAX_JOBS=${XMMS_CONTAINER_MAX_JOBS:-4}
XMMS_CONTAINER_CPUS=${XMMS_CONTAINER_CPUS:-4}
XMMS_SCHED_POLL_SECS=${XMMS_SCHED_POLL_SECS:-0.2}
XMMS_SCHED_MARKER_TTL=${XMMS_SCHED_MARKER_TTL:-3600}

_s_owner_native=
_s_owner_container=

# cap_jobs <requested> <cap>: the approved host limits are upper bounds.
cap_jobs()
{
	if [ "$1" -gt "$2" ]; then
		echo "$2"
	else
		echo "$1"
	fi
}

sched_log()
{
	mkdir -p "$XMMS_SCHED_DIR"
	# Keep the diagnostics bounded: rotate once past a megabyte.
	if [ -f "$XMMS_SCHED_DIR/events.log" ] &&
		[ "$(wc -c < "$XMMS_SCHED_DIR/events.log")" -gt 1048576 ]; then
		mv "$XMMS_SCHED_DIR/events.log" "$XMMS_SCHED_DIR/events.log.old"
	fi
	echo "$(date -u +%Y-%m-%dT%H:%M:%SZ) $*" >> "$XMMS_SCHED_DIR/events.log"
}

# The holder note is diagnostics, not the lock itself: the flock is the
# only truth about who owns the slot.
sched_note_holder()
{
	mkdir -p "$XMMS_SCHED_DIR"
	{
		echo "owner=$2"
		echo "pid=$$"
		echo "since=$(date -u +%Y-%m-%dT%H:%M:%SZ)"
	} > "$XMMS_SCHED_DIR/$1.holder.$$"
	mv "$XMMS_SCHED_DIR/$1.holder.$$" "$XMMS_SCHED_DIR/$1.holder"
}

# _s_marker_pid <path>: the owner pid recorded in a queue marker.
_s_marker_pid()
{
	sed -n 's/^pid=//p' "$1/pid" 2>/dev/null
}

# _s_marker_live <path>: a marker is live while its owner process is; a
# marker older than the TTL is stale whatever its pid says.
_s_marker_live()
{
	_s_age=$(( $(date +%s) - $(date -r "$1" +%s 2>/dev/null || echo 0) ))
	if [ "$_s_age" -gt "$XMMS_SCHED_MARKER_TTL" ]; then
		return 1
	fi
	_s_pid=$(_s_marker_pid "$1")
	[ -n "$_s_pid" ] && kill -0 "$_s_pid" 2>/dev/null
}

# Drop markers left by dead or expired owners so a killed waiter cannot
# misroute priority or haunt the queue. Removal of another process's live
# marker is impossible under the liveness check; a live waiter that loses
# its marker by bad luck still holds its own deadline and fails cleanly.
_s_prune()
{
	for _s_m in "$XMMS_SCHED_DIR/queue/$1"/*/; do
		[ -d "$_s_m" ] || continue
		if ! _s_marker_live "${_s_m%/}"; then
			rm -rf "$_s_m"
			sched_log "prune $1 marker=${_s_m%/}"
		fi
	done
}

# _s_interactive_ahead <class> <my marker>: true when another, live
# interactive marker is queued in this class.
_s_interactive_ahead()
{
	for _s_m in "$XMMS_SCHED_DIR/queue/$1"/interactive.*/; do
		[ -d "$_s_m" ] || continue
		if [ "${_s_m%/}" != "$2" ] && _s_marker_live "${_s_m%/}"; then
			return 0
		fi
	done
	return 1
}

# sched_acquire <class> <priority> <owner> [budget]
# Claim the single slot of <class> (native or container). <priority> is
# interactive or background. Blocks up to <budget> seconds (default the
# approved 10-minute slot wait), then fails with status 124 and a logged,
# named timeout. Returns with the fd held open; sched_release closes it.
# The slot fd is 8 for native and 7 for container; a process never holds
# both, and the release is idempotent.
sched_acquire()
{
	_s_class=$1
	_s_prio=$2
	_s_owner=$3
	_s_budget=${4:-$XMMS_SLOT_WAIT_SECS}

	case $_s_prio in
		interactive | background) ;;
		*)
			echo "dev-scheduler: unknown priority '$_s_prio'" >&2
			return 2
			;;
	esac
	case $_s_class in
		native) _s_fd=8 ;;
		container) _s_fd=7 ;;
		*)
			echo "dev-scheduler: unknown slot class '$_s_class'" >&2
			return 2
			;;
	esac

	mkdir -p "$XMMS_SCHED_DIR/queue/$_s_class"
	_s_prune "$_s_class"

	# mkdir is atomic: concurrent registrations cannot collide or tear.
	_s_marker=$XMMS_SCHED_DIR/queue/$_s_class/$_s_prio.$(date +%s%N).$$
	mkdir "$_s_marker" || return 2
	echo "pid=$$" > "$_s_marker/pid"
	echo "owner=$_s_owner" > "$_s_marker/owner"
	echo "since=$(date -u +%Y-%m-%dT%H:%M:%SZ)" > "$_s_marker/since"

	_s_start=$(date +%s)
	_s_deadline=$(( _s_start + _s_budget ))
	# dash parses a variable redirection target as a command, so the
	# fd number must reach exec through eval; the path stays quoted
	# inside the eval string.
	eval "exec $_s_fd>>\"\$XMMS_SCHED_DIR/$_s_class.lock\""
	while :; do
		# Interactive priority is enforced here, as code: a background
		# waiter steps aside and does not even try the lock while an
		# interactive request for this class is queued.
		_s_defer=
		if [ "$_s_prio" = background ] &&
			_s_interactive_ahead "$_s_class" "$_s_marker"; then
			_s_defer=1
		fi
		if [ -z "$_s_defer" ]; then
			if flock -n "$_s_fd"; then
				rm -rf "$_s_marker"
				_s_waited=$(( $(date +%s) - _s_start ))
				sched_note_holder "$_s_class" "$_s_owner"
				sched_log "acquire $_s_class prio=$_s_prio owner=$_s_owner waited=${_s_waited}s"
				if [ "$_s_class" = native ]; then
					_s_owner_native=$_s_owner
				else
					_s_owner_container=$_s_owner
				fi
				_s_held_fd=$_s_fd
				return 0
			fi
		fi
		# The deadline is checked either way, so a deferring waiter
		# still fails under its own budget.
		if [ "$(date +%s)" -ge "$_s_deadline" ]; then
			rm -rf "$_s_marker"
			eval "exec $_s_fd>&-"
			sched_log "timeout $_s_class prio=$_s_prio owner=$_s_owner budget=${_s_budget}s"
			echo "dev-scheduler: timed out after ${_s_budget}s waiting for the $_s_class build slot" >&2
			return 124
		fi
		sleep "$XMMS_SCHED_POLL_SECS"
	done
}

# sched_release <class>: let go of the slot. Never blocks; the kernel
# drops the flock even if this never runs (cancellation, timeout, crash).
sched_release()
{
	_s_class=$1
	case $_s_class in
		native) _s_fd=8 ;;
		container) _s_fd=7 ;;
		*)
			return 2
			;;
	esac
	if [ -n "${_s_held_fd:-}" ] && [ "$_s_held_fd" = "$_s_fd" ]; then
		eval "exec $_s_fd>&-"
		if [ "$_s_class" = native ]; then
			_s_was=${_s_owner_native:-unknown}
			_s_owner_native=
		else
			_s_was=${_s_owner_container:-unknown}
			_s_owner_container=
		fi
		sched_log "release $_s_class owner=$_s_was"
		rm -f "$XMMS_SCHED_DIR/$_s_class.holder"
		_s_held_fd=
	fi
}

# sched_release_all: for EXIT traps in the runners.
sched_release_all()
{
	sched_release native
	sched_release container
}

# sched_status: one line per slot plus queued requests; diagnostics for
# humans and for the validation runs.
sched_status()
{
	for _s_class in native container; do
		if [ -f "$XMMS_SCHED_DIR/$_s_class.holder" ]; then
			_s_h=$(sed -n 's/^owner=//p' "$XMMS_SCHED_DIR/$_s_class.holder")
			_s_since=$(sed -n 's/^since=//p' "$XMMS_SCHED_DIR/$_s_class.holder")
			echo "$_s_class: held by ${_s_h:-?} since ${_s_since:-?}"
		else
			echo "$_s_class: free"
		fi
		_s_count=0
		for _s_m in "$XMMS_SCHED_DIR/queue/$_s_class"/*/; do
			[ -d "$_s_m" ] || continue
			if _s_marker_live "${_s_m%/}"; then
				_s_mo=$(sed -n 's/^owner=//p' "$_s_m/owner" 2>/dev/null)
				echo "$_s_class: queued $(basename "${_s_m%/}") ${_s_mo:-?}"
				_s_count=$(( _s_count + 1 ))
			fi
		done
		[ "$_s_count" -eq 0 ] && echo "$_s_class: queue empty"
	done
}
