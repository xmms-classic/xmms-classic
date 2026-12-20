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
# Run <command> under timeout(1), which places it in its own process group
# and kills the whole tree at the bound: TERM first, KILL after the grace.
# Output is appended to <logfile>; the return code is 124 on timeout.
# An EXIT/INT trap in the sourcing script can kill $current_leader (the
# timeout process) for early cancellation. Never retries.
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

	# The bound itself (already shrunk to the remaining overall budget by
	# gate-local) enforces the deadline; zero means fully elapsed.
	timeout -k "$XMMS_KILL_GRACE_SECS" "$secs" "$@" >> "$log" 2>&1 &
	leader=$!
	current_leader=$leader

	rc=0
	wait "$leader" || rc=$?
	case $rc in
		124 | 137) rc=124 ;;
	esac
	if [ "$rc" -eq 124 ]; then
		echo "[$(date -u +%Y-%m-%dT%H:%M:%SZ)] TIMEOUT after ${secs}s: $op" >> "$log"
	else
		echo "[$(date -u +%Y-%m-%dT%H:%M:%SZ)] exit $rc: $op" >> "$log"
	fi
	return "$rc"
}
