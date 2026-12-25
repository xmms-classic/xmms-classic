#!/bin/sh
# Opt-in Preferences responsiveness baseline harness.
#
# Runs the Options -> Preferences interaction end to end against an
# isolated session: disposable HOME, XDG and XMMS_USER_DIR, a private
# socket identity (fresh TMPDIR per run) and a private Xvfb display.
# Every run records monotonic stage traces through XMMS_TRACE. This
# script sequences scenarios and records wall-clock boundaries; tools/
# summarize-prefs-trace.py computes the report numbers from the JSONL
# afterwards. No timing gates: numbers are recorded, never asserted.
#
# Usage: sh tools/measure-prefs.sh [iterations]
#   XMMS_MEASURE_BUILD   build root relative to the repo (default build/debug)
#   XMMS_MEASURE_OUT     output directory
#                        (default docs/measurements/data/prefs-<timestamp>)
set -eu

iterations=${1:-10}
case "$iterations" in
	''|*[!0-9]*)
		echo "usage: measure-prefs.sh [iterations]" >&2
		exit 2
		;;
esac

build_root=${XMMS_MEASURE_BUILD:-build/debug}
top_dir=$(CDPATH='' cd -- "$(dirname "$0")/.." && pwd -P)
build_dir=$top_dir/$build_root
out_dir=${XMMS_MEASURE_OUT:-$top_dir/docs/measurements/data/prefs-$(date +%Y%m%d-%H%M%S)}

core=$build_dir/xmms/xmms-classic
trigger=$build_dir/tools/xmms-prefs-trigger
keytool=$build_dir/tools/xmms-xtest-key

for tool in "$core" "$trigger" "$keytool"; do
	if [ ! -e "$tool" ]; then
		echo "missing $tool; run just build first" >&2
		exit 1
	fi
done

mkdir -p "$out_dir"
meta=$out_dir/runs.tsv
printf 'run\tboundary\twall_ns\n' > "$meta"

# One shared private display for the whole invocation, guarded like the
# test runner so parallel harness invocations do not collide.
lock_file=/tmp/xmms-classic-measure-$(id -u).lock
exec 9>>"$lock_file"
flock 9

xvfb_dir=$(mktemp -d "${TMPDIR:-/tmp}/xmms-measure-xvfb.XXXXXX")
cleanup()
{
	if [ -n "${core_pid:-}" ]; then
		kill "$core_pid" 2>/dev/null || :
		wait "$core_pid" 2>/dev/null || :
	fi
	if [ -n "${xvfb_pid:-}" ]; then
		kill "$xvfb_pid" 2>/dev/null || :
		wait "$xvfb_pid" 2>/dev/null || :
	fi
	if [ -d "$xvfb_dir" ]; then
		rm -rf "$xvfb_dir"
	fi
}
trap cleanup EXIT INT TERM

Xvfb -displayfd 3 -screen 0 1280x1024x24 -nolisten tcp \
	3>"$xvfb_dir/display" >"$xvfb_dir/xvfb.log" 2>&1 &
xvfb_pid=$!
attempts=0
while [ ! -s "$xvfb_dir/display" ] && [ "$attempts" -lt 200 ]; do
	sleep 0.05
	attempts=$((attempts + 1))
done
display_num=$(tr -d '\r\n ' <"$xvfb_dir/display")
case "$display_num" in
	''|*[!0-9]*) echo "Xvfb did not report a display" >&2; exit 1 ;;
esac
DISPLAY=":$display_num"
export DISPLAY

window_present()
{
	xwininfo -root -tree -display "$DISPLAY" 2>/dev/null |
		grep -q "$1"
}

wait_for_window()
{
	attempt=0
	while [ "$attempt" -lt 500 ]; do
		if window_present "$1"; then
			return 0
		fi
		sleep 0.02
		attempt=$((attempt + 1))
	done
	echo "timed out waiting for window: $1" >&2
	return 1
}

wait_window_gone()
{
	attempt=0
	while [ "$attempt" -lt 500 ]; do
		if ! window_present "$1"; then
			return 0
		fi
		sleep 0.02
		attempt=$((attempt + 1))
	done
	echo "timed out waiting for window to close: $1" >&2
	return 1
}

window_id_of()
{
	xwininfo -root -tree -display "$DISPLAY" 2>/dev/null |
		grep "$1" |
		head -1 |
		sed 's/^ *\([0-9a-fx]*\).*/\1/'
}

note()
{
	printf '%s\t%s\t%s\n' "$run" "$1" "$2" >> "$meta"
}

wait_stage_ts()
{
	# Print the monotonic timestamp of the nth stage occurrence once
	# the trace holds it; fail the run if it never appears.
	trace=$1
	stage=$2
	minimum=${3:-1}
	attempt=0
	while [ "$attempt" -lt 750 ]; do
		ts=$(python3 "$top_dir/tools/trace-stage-ts.py" \
			"$trace" "$stage" "$minimum" 2>/dev/null || :)
		if [ -n "$ts" ]; then
			printf '%s\n' "$ts"
			return 0
		fi
		sleep 0.02
		attempt=$((attempt + 1))
	done
	echo "timed out waiting for stage $stage in $trace" >&2
	return 1
}

run=0
while [ "$run" -lt "$iterations" ]; do
	run=$((run + 1))
	staging=$out_dir/run-$(printf '%03d' "$run")
	home=$staging/home
	mkdir -p "$home/cache" "$home/config"
	printf '[xmms]\nplaylist_visible=FALSE\nequalizer_visible=FALSE\n' \
		> "$home/config/xmms.conf"

	trace=$staging/trace.jsonl
	# Disposable HOME, XDG and XMMS_USER_DIR; a fresh TMPDIR per run
	# gives each core its own control socket identity.
	env HOME="$home" TMPDIR="$staging" \
		XDG_CONFIG_HOME="$home/config" XDG_CACHE_HOME="$home/cache" \
		XDG_DATA_HOME="$home/share" XMMS_USER_DIR="$home/config" \
		GDK_BACKEND=x11 GSK_RENDERER=cairo GTK_A11Y=none \
		XMMS_TRACE=1 XMMS_TRACE_FILE="$trace" \
		"$core" >"$staging/core.log" 2>&1 &
	core_pid=$!
	wait_for_window '"XMMS"' || exit 1
	sleep 1

	# Cold open: the first Preferences interaction of this core.
	t0=$(date +%s%N)
	note cold.trigger $t0
	env TMPDIR="$staging" HOME="$home" XMMS_USER_DIR="$home/config" \
		"$trigger" -s 0 >"$staging/trigger.log" 2>&1
	wait_for_window '"Preferences"' || exit 1
	# The window maps before its first usable paint; the OK key must
	# wait for the traced first frame so the spans stay attributable.
	wait_stage_ts "$trace" prefs.first-frame 1 >/dev/null || exit 1
	t1=$(date +%s%N)
	note cold.window-mapped $t1

	# Unchanged OK: Return activates the default OK button.
	prefs_win=$(window_id_of '"Preferences"')
	t0=$(date +%s%N)
	note ok.key $t0
	"$keytool" --focus "$prefs_win" "$DISPLAY" Return
	wait_window_gone '"Preferences"' || exit 1
	t1=$(date +%s%N)
	note ok.window-gone $t1

	# Warm open: the second Preferences interaction of this core.
	t0=$(date +%s%N)
	note warm.trigger $t0
	env TMPDIR="$staging" HOME="$home" XMMS_USER_DIR="$home/config" \
		"$trigger" -s 0 >"$staging/trigger.log" 2>&1
	wait_for_window '"Preferences"' || exit 1
	wait_stage_ts "$trace" prefs.first-frame 2 >/dev/null || exit 1
	t1=$(date +%s%N)
	note warm.window-mapped $t1

	# Already-open presentation: the request while the warm session
	# is still open records core.prefs-already-open and spawns nothing.
	t0=$(date +%s%N)
	note already.trigger $t0
	env TMPDIR="$staging" HOME="$home" XMMS_USER_DIR="$home/config" \
		"$trigger" -s 0 >"$staging/trigger.log" 2>&1
	wait_stage_ts "$trace" core.prefs-already-open 1 >/dev/null || exit 1
	t1=$(date +%s%N)
	note already.recorded $t1

	# Escape cancels the warm session.
	prefs_win=$(window_id_of '"Preferences"')
	t0=$(date +%s%N)
	note escape.key $t0
	"$keytool" --focus "$prefs_win" "$DISPLAY" Escape
	wait_window_gone '"Preferences"' || exit 1
	t1=$(date +%s%N)
	note escape.window-gone $t1
	# The core records core.prefs-already-open for this request;
	# nothing appears on screen, so only the trace holds the result.

	kill "$core_pid" 2>/dev/null || :
	wait "$core_pid" 2>/dev/null || :
	core_pid=

	echo "run $run done" >&2
done

flock -u 9

echo "summarizing $out_dir" >&2
python3 "$top_dir/tools/summarize-prefs-trace.py" "$out_dir"
