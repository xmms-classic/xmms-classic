#!/bin/sh
# Shared wall-clock bounds and the bounded-run watchdog for the worktree
# dev tools. Sourced, not executed. The numbers are the approved epic
# acceptance limits (xmms-classic-bli):
#   slot wait 10 min, native build 10 min, focused container run 10 min,
#   2 min per test executable, full local gate 45 min.
# Manual playback and debugger sessions are exempt by design.

XMMS_SLOT_WAIT_SECS=${XMMS_SLOT_WAIT_SECS:-600}
XMMS_NATIVE_BUILD_SECS=${XMMS_NATIVE_BUILD_SECS:-600}
XMMS_FOCUSED_RUN_SECS=${XMMS_FOCUSED_RUN_SECS:-600}
XMMS_TEST_EXEC_SECS=${XMMS_TEST_EXEC_SECS:-120}
XMMS_GATE_SECS=${XMMS_GATE_SECS:-2700}
XMMS_IMAGE_PULL_SECS=${XMMS_IMAGE_PULL_SECS:-600}
XMMS_KILL_GRACE_SECS=${XMMS_KILL_GRACE_SECS:-30}

# bounded_log <seconds> <operation> <logfile> <command...>
# Run <command> in its own session, kill the whole tree on timeout
# (TERM, then KILL after a short grace), append output to <logfile>, and
# return 124 on timeout. Never retries.
bounded_log()
{
	secs=$1
	op=$2
	log=$3
	shift 3

	mkdir -p "$(dirname "$log")"
	{
		echo "[$(date -u +%Y-%m-%dT%H:%M:%SZ)] start: $op (bound ${secs}s)"
	} >> "$log"

	setsid "$@" >> "$log" 2>&1 &
	leader=$!
	(
		sleep "$secs"
		kill -TERM "-$leader" 2>/dev/null
		sleep "$XMMS_KILL_GRACE_SECS"
		kill -KILL "-$leader" 2>/dev/null
	) &
	watchdog=$!

	rc=0
	wait "$leader" || rc=$?
	if kill -0 "$watchdog" 2>/dev/null; then
		kill "$watchdog" 2>/dev/null
		wait "$watchdog" 2>/dev/null
	else
		# The watchdog exited early, so the bound elapsed first.
		rc=124
		wait "$watchdog" 2>/dev/null
	fi
	{
		if [ "$rc" -eq 124 ]; then
			echo "[$(date -u +%Y-%m-%dT%H:%M:%SZ)] TIMEOUT after ${secs}s: $op"
		else
			echo "[$(date -u +%Y-%m-%dT%H:%M:%SZ)] exit $rc: $op"
		fi
	} >> "$log"
	return "$rc"
}
