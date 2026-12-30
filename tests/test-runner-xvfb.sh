#!/bin/sh
# Regression tests for run-test.sh's Xvfb lifecycle: the display dies
# with the runner, aborted commands leave nothing behind, and the Xvfb
# lock file is never left held.
set -eu

script_dir=$(CDPATH='' cd -- "$(dirname "$0")" && pwd -P)
runner=$script_dir/meson/run-test.sh
base=$(mktemp -d "${TMPDIR:-/tmp}/xmms-runner-xvfb-test.XXXXXX")
lock_file="/tmp/xmms-classic-xvfb-$(id -u).lock"
trap 'rm -rf "$base"' EXIT HUP INT TERM
TMPDIR=$base
export TMPDIR

command -v Xvfb >/dev/null 2>&1 || {
	echo "SKIP: Xvfb is not available" >&2
	exit 77
}

if command -v timeout >/dev/null 2>&1; then
	run_bounded() { timeout 30 "$@"; }
else
	run_bounded() { "$@"; }
fi

display_alive()
{
	if command -v xwininfo >/dev/null 2>&1; then
		xwininfo -root -display "$1" >/dev/null 2>&1
	else
		[ -e "/tmp/.X11-unix/X${1#:}" ]
	fi
}

assert_display_dead_soon()
{
	attempt=0
	while [ "$attempt" -lt 20 ]; do
		if ! display_alive "$1"; then
			return 0
		fi
		sleep 0.5
		attempt=$((attempt + 1))
	done
	echo "$2: Xvfb on $1 outlived the runner" >&2
	exit 1
}

assert_lock_free()
{
	command -v flock >/dev/null 2>&1 || return 0
	attempt=0
	while [ "$attempt" -lt 60 ]; do
		if (exec 9>>"$lock_file"; flock -n 9) 2>/dev/null; then
			return 0
		fi
		sleep 0.5
		attempt=$((attempt + 1))
	done
	echo "Xvfb lock file is still held after the run" >&2
	exit 1
}

assert_no_leftovers()
{
	for leftover in "$base"/xmms-test.* "$base"/xmms-meson-xvfb.*; do
		if [ -e "$leftover" ]; then
			echo "$1: runner left temporary path $leftover" >&2
			exit 1
		fi
	done
}

# A normal run passes its status and stderr through and releases everything.
if ! run_bounded "$runner" --xvfb -- \
	sh -c 'printf "%s\n" "$DISPLAY" > "$1"; echo runner-stderr >&2' \
	sh "$base/normal" 2> "$base/normal.err"; then
	echo "normal run did not exit with status 0" >&2
	exit 1
fi
if ! grep -qx 'runner-stderr' "$base/normal.err"; then
	echo "normal run swallowed test stderr" >&2
	exit 1
fi
normal_display=$(cat "$base/normal")
assert_display_dead_soon "$normal_display" "normal run"
assert_lock_free
assert_no_leftovers "normal run"

# An aborted test command must not hang the runner or leak its Xvfb.
status=0
run_bounded "$runner" --xvfb -- \
	sh -c 'printf "%s\n" "$DISPLAY" > "$1"; kill -ABRT $$' \
	sh "$base/abort" >/dev/null 2>&1 || status=$?
if [ "$status" -ne 134 ]; then
	echo "aborted run returned status $status instead of 134" >&2
	exit 1
fi
abort_display=$(cat "$base/abort")
assert_display_dead_soon "$abort_display" "aborted run"
assert_lock_free
assert_no_leftovers "aborted run"

# A SIGKILLed runner shell cannot run cleanup; Xvfb must still die and
# must not keep the startup lock or temporary directories behind.
"$runner" --xvfb -- \
	sh -c 'printf "%s\n" "$DISPLAY" > "$1"; sleep 8' \
	sh "$base/killed" >/dev/null 2>&1 &
runner_pid=$!
attempt=0
while [ ! -s "$base/killed" ] && [ "$attempt" -lt 200 ]; do
	sleep 0.1
	attempt=$((attempt + 1))
done
if [ ! -s "$base/killed" ]; then
	echo "killed run never started its display" >&2
	kill "$runner_pid" 2>/dev/null || :
	exit 1
fi
kill -KILL "$runner_pid" 2>/dev/null || :
wait "$runner_pid" 2>/dev/null || :
killed_display=$(cat "$base/killed")
assert_display_dead_soon "$killed_display" "killed run"
assert_lock_free
assert_no_leftovers "killed run"

echo "test-runner-xvfb: Xvfb lifecycle and cleanup verified"
