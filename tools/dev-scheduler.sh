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
# request for the same slot class is queued. Jobs caps are hard caps; an
# override may lower them, never raise them.
#
# Bounds come from dev-bounds.sh, which must be sourced first; the slot
# wait is the approved 10-minute bound, enforced here as a real deadline.
# Locks are kernel flock: the slot is released on cancellation, timeout
# and crash because the fd closes with the process. Pending markers are
# pruned by owner-pid liveness and age, so a killed waiter leaves nothing
# behind that could misroute priority. Nothing here ever retries.
set -u

: "${XMMS_SLOT_WAIT_SECS:?dev-bounds.sh must be sourced before dev-scheduler.sh}"

XMMS_SCHED_DIR=${XMMS_SCHED_DIR:-${XDG_CACHE_HOME:-$HOME/.cache}/xmms-classic/build-scheduler}
XMMS_NATIVE_MAX_JOBS=${XMMS_NATIVE_MAX_JOBS:-6}
XMMS_CONTAINER_MAX_JOBS=${XMMS_CONTAINER_MAX_JOBS:-4}
XMMS_CONTAINER_CPUS=${XMMS_CONTAINER_CPUS:-4}
XMMS_SCHED_POLL_SECS=${XMMS_SCHED_POLL_SECS:-0.2}
XMMS_SCHED_MARKER_TTL=${XMMS_SCHED_MARKER_TTL:-3600}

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

# _marker_pid <path>: the owner pid recorded in a queue marker, or empty.
_marker_pid()
{
	sed -n 's/^pid=//p' "$1/pid" 2>/dev/null
}

# _marker_live <path>: a marker is live while its owner process is; a
# marker older than the TTL is stale whatever its pid says.
_marker_live()
{
	age=$(( $(date +%s) - $(date -r "$1" +%s 2>/dev/null || echo 0) ))
	if [ "$age" -gt "$XMMS_SCHED_MARKER_TTL" ]; then
		return 1
	fi
	pid=$(_marker_pid "$1")
	[ -n "$pid" ] && kill -0 "$pid" 2>/dev/null
}

# Drop markers left by dead or expired owners so a killed waiter cannot
# misroute priority or haunt the queue. Safe to run concurrently: removal
# of another process's live marker is impossible under the liveness check,
# and worst case a live waiter still times out under its own bound.
_sched_prune()
{
	for marker in "$XMMS_SCHED_DIR/queue/$1"/*/; do
		[ -d "$marker" ] || continue
		if ! _marker_live "${marker%/}"; then
			rm -rf "$marker"
			sched_log "prune $1 marker=${marker%/}"
		fi
	done
}

# True when another, live interactive marker is queued in this class.
_sched_interactive_ahead()
{
	for marker in "$XMMS_SCHED_DIR/queue/$1"/interactive.*/; do
		[ -d "$marker" ] || continue
		if [ "${marker%/}" != "$2" ] && _marker_live "${marker%/}"; then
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
	class=$1
	prio=$2
	owner=$3
	budget=${4:-$XMMS_SLOT_WAIT_SECS}

	case $prio in
		interactive | background) ;;
		*)
		echo "dev-scheduler: unknown priority '$prio'" >&2
		return 2
		;;
	esac
	case $class in
		native) sched_fd=8 ;;
		container) sched_fd=7 ;;
		*)
		echo "dev-scheduler: unknown slot class '$class'" >&2
		return 2
		;;
	esac

	mkdir -p "$XMMS_SCHED_DIR/queue/$class"
	_sched_prune "$class"

	# mkdir is atomic: concurrent registrations cannot collide or tear.
	marker=$XMMS_SCHED_DIR/queue/$class/$prio.$(date +%s%N).$$
	mkdir "$marker" || return 2
	echo "pid=$$" > "$marker/pid"
	echo "owner=$owner" > "$marker/owner"
	echo "since=$(date -u +%Y-%m-%dT%H:%M:%SZ)" > "$marker/since"

	start=$(date +%s)
	deadline=$(( start + budget ))
	exec "$sched_fd" >> "$XMMS_SCHED_DIR/$class.lock"
	while :; do
		if flock -n "$sched_fd"; then
			rm -rf "$marker"
			waited=$(( $(date +%s) - start ))
			sched_note_holder "$class" "$owner"
			sched_log "acquire $class prio=$prio owner=$owner waited=${waited}s"
			if [ "$class" = native ]; then
				sched_owner_native=$owner
			else
				sched_owner_container=$owner
			fi
			return 0
		fi
		# Interactive priority is enforced here, as code: a background
		# waiter steps aside while an interactive request is queued.
		if [ "$prio" = background ] &&
			_sched_interactive_ahead "$class" "$marker"; then
			:
		elif [ "$(date +%s)" -ge "$deadline" ]; then
			rm -rf "$marker"
			eval "exec $sched_fd>&-"
			sched_log "timeout $class prio=$prio owner=$owner budget=${budget}s"
			echo "dev-scheduler: timed out after ${budget}s waiting for the $class build slot" >&2
			sched_fd=
			return 124
		fi
		sleep "$XMMS_SCHED_POLL_SECS"
	done
}

# sched_release <class>: let go of the slot. Never blocks; the kernel
# drops the flock even if this never runs (cancellation, timeout, crash).
sched_release()
{
	class=$1
	case $class in
		native) sched_fd=8 ;;
		container) sched_fd=7 ;;
		*) return 2 ;;
	esac
	if [ -n "${sched_fd:-}" ]; then
		eval "exec $sched_fd>&-"
		if [ "$class" = native ]; then
			owner=${sched_owner_native:-unknown}
			sched_owner_native=
		else
			owner=${sched_owner_container:-unknown}
			sched_owner_container=
		fi
		sched_log "release $class owner=$owner"
		rm -f "$XMMS_SCHED_DIR/$class.holder"
		sched_fd=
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
	for class in native container; do
		if [ -f "$XMMS_SCHED_DIR/$class.holder" ]; then
			owner=$(sed -n 's/^owner=//p' "$XMMS_SCHED_DIR/$class.holder")
			since=$(sed -n 's/^since=//p' "$XMMS_SCHED_DIR/$class.holder")
			echo "$class: held by ${owner:-?} since ${since:-?}"
		else
			echo "$class: free"
		fi
		count=0
		for marker in "$XMMS_SCHED_DIR/queue/$class"/*/; do
			[ -d "$marker" ] || continue
			if _marker_live "${marker%/}"; then
				mowner=$(sed -n 's/^owner=//p' "$marker/owner" 2>/dev/null)
				echo "$class: queued $(basename "${marker%/}") ${mowner:-?}"
				count=$(( count + 1 ))
			fi
		done
		[ "$count" -eq 0 ] && echo "$class: queue empty"
	done
}
