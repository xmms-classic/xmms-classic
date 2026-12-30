#!/bin/sh
# Regression tests for run-test.sh timeouts, stuck-phase reporting and
# process-tree cleanup, including Xvfb teardown and watchdog recovery.
set -eu

script_dir=$(CDPATH='' cd -- "$(dirname "$0")" && pwd -P)
runner=$script_dir/meson/run-test.sh
base=$(mktemp -d "${TMPDIR:-/tmp}/xmms-runner-timeout-test.XXXXXX")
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

cat > "$base/stuck.sh" <<'EOF'
#!/bin/sh
printf 'waiting-for-child' > "$XMMS_TEST_PHASE_FILE"
sh -c 'trap "" TERM; sleep 30 & echo $! >> "$1"; wait' sh "$1" &
child=$!
printf '%s\n' "$child" >> "$1"
wait "$child"
EOF
cat > "$base/leak.sh" <<'EOF'
#!/bin/sh
sh -c 'sleep 30' &
printf '%s\n' "$!" > "$1"
exit 0
EOF
chmod 600 "$base/stuck.sh" "$base/leak.sh"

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
		sleep 0.2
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
		sleep 0.2
		attempt=$((attempt + 1))
	done
	echo "Xvfb lock file is still held after the run" >&2
	exit 1
}

assert_pid_dead()
{
	pid=$1
	label=$2
	attempt=0
	while [ "$attempt" -lt 30 ]; do
		if ! kill -0 "$pid" 2>/dev/null; then
			return 0
		fi
		sleep 0.1
		attempt=$((attempt + 1))
	done
	echo "$label: process $pid outlived the runner" >&2
	exit 1
}

assert_pids_dead()
{
	file=$1
	label=$2
	if [ ! -s "$file" ]; then
		echo "$label: fake test recorded no child pid" >&2
		exit 1
	fi
	while IFS= read -r pid; do
		assert_pid_dead "$pid" "$label"
	done < "$file"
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

wait_for_file()
{
	file=$1
	attempt=0
	while [ ! -s "$file" ] && [ "$attempt" -lt 100 ]; do
		sleep 0.1
		attempt=$((attempt + 1))
	done
	if [ ! -s "$file" ]; then
		echo "runner timeout test: timed out waiting for $file" >&2
		exit 1
	fi
}

status=0
run_bounded "$runner" --timeout 2 -- \
	sh "$base/stuck.sh" "$base/stuck.pids" \
	> "$base/stuck.out" 2> "$base/stuck.err" || status=$?
if [ "$status" -ne 124 ]; then
	echo "stuck test returned status $status instead of 124" >&2
	exit 1
fi
if ! grep -q 'TIMEOUT' "$base/stuck.err" ||
	! grep -q 'phase=waiting-for-child' "$base/stuck.err" ||
	! grep -q 'limit=2s' "$base/stuck.err"; then
	echo "stuck test did not report timeout phase/limit:" >&2
	cat "$base/stuck.err" >&2
	exit 1
fi
assert_pids_dead "$base/stuck.pids" "stuck test"

if ! run_bounded timeout 10 sh -c \
	'"$1" --timeout 2 -- sh "$2" "$3" | cat >/dev/null' \
	sh "$runner" "$base/leak.sh" "$base/leak.pids"; then
	echo "leaked child held the runner output pipe open" >&2
	exit 1
fi
assert_pids_dead "$base/leak.pids" "leaking test"

status=0
run_bounded "$runner" --xvfb --timeout 2 -- \
	sh -c 'printf "%s\n" "$DISPLAY" > "$1"; exec sh "$2" "$3"' \
	sh "$base/xvfb.display" "$base/stuck.sh" "$base/xvfb.pids" \
	> "$base/xvfb.out" 2> "$base/xvfb.err" || status=$?
if [ "$status" -ne 124 ]; then
	echo "stuck Xvfb test returned status $status instead of 124" >&2
	exit 1
fi
if ! grep -q 'TIMEOUT' "$base/xvfb.err" ||
	! grep -q 'phase=waiting-for-child' "$base/xvfb.err"; then
	echo "stuck Xvfb test did not report timeout phase:" >&2
	cat "$base/xvfb.err" >&2
	exit 1
fi
assert_pids_dead "$base/xvfb.pids" "stuck Xvfb test"
assert_display_dead_soon "$(cat "$base/xvfb.display")" "stuck Xvfb test"
assert_lock_free
assert_no_leftovers "stuck Xvfb test"

"$runner" --xvfb --timeout 0 -- \
	sh -c 'printf "%s\n" "$DISPLAY" > "$1"; exec sh "$2" "$3"' \
	sh "$base/killed.display" "$base/stuck.sh" "$base/killed.pids" \
	> /dev/null 2>&1 &
runner_pid=$!
wait_for_file "$base/killed.display"
wait_for_file "$base/killed.pids"
kill -KILL "$runner_pid" 2>/dev/null || :
wait "$runner_pid" 2>/dev/null || :
assert_pids_dead "$base/killed.pids" "killed runner"
assert_display_dead_soon "$(cat "$base/killed.display")" "killed runner"
assert_lock_free
assert_no_leftovers "killed runner"

echo "test-runner-timeout: timeout, phase, Xvfb and process-tree cleanup verified"
