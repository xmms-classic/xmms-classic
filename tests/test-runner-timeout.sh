#!/bin/sh
# Regression tests for run-test.sh timeouts, stuck-phase reporting and
# process-tree cleanup, including Xvfb timeout teardown and frozen runners.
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
cat > "$base/escape.sh" <<'EOF'
#!/bin/sh
setsid sh -c 'echo $$ >> "$1"; exec sleep 30' sh "$1" &
exit 0
EOF
cat > "$base/clean-env-escape.sh" <<'EOF'
#!/bin/sh
setsid env -i sh -c 'echo $$ > "$1"; trap "" TERM; exec /bin/sleep 30' sh "$1" &
wait
EOF
cat > "$base/pgrp-escape.sh" <<'EOF'
#!/bin/sh
bash -c 'set -m; sleep 30 & echo $! >> "$1"' bash "$1" &
bash_pid=$!
wait "$bash_pid"
exit 0
EOF
chmod 600 "$base/stuck.sh" "$base/leak.sh" "$base/escape.sh"
chmod 600 "$base/clean-env-escape.sh" "$base/pgrp-escape.sh"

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

if ! run_bounded "$runner" --timeout 5 -- \
	sh "$base/escape.sh" "$base/escape.pids" \
	> "$base/escape.out" 2> "$base/escape.err"; then
	echo "escaped-session test failed:" >&2
	cat "$base/escape.err" >&2
	exit 1
fi
assert_pids_dead "$base/escape.pids" "escaped-session test"
assert_no_leftovers "escaped-session test"

status=0
run_bounded "$runner" --timeout 2 -- \
	sh "$base/clean-env-escape.sh" "$base/clean-env-escape.pids" \
	> "$base/clean-env-escape.out" 2> "$base/clean-env-escape.err" || status=$?
if [ "$status" -ne 124 ]; then
	echo "clean-environment escape test returned status $status instead of 124" >&2
	exit 1
fi
assert_pids_dead "$base/clean-env-escape.pids" "clean-environment escape test"
assert_no_leftovers "clean-environment escape test"

if command -v bash >/dev/null 2>&1; then
	if ! run_bounded "$runner" --timeout 5 -- \
		sh "$base/pgrp-escape.sh" "$base/pgrp-escape.pids" \
		> "$base/pgrp-escape.out" 2> "$base/pgrp-escape.err"; then
		echo "process-group escape test failed:" >&2
		cat "$base/pgrp-escape.err" >&2
		exit 1
	fi
	assert_pids_dead "$base/pgrp-escape.pids" "process-group escape test"
	assert_no_leftovers "process-group escape test"
fi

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

"$runner" --xvfb --timeout 2 -- \
	sh -c 'printf "%s\n" "$DISPLAY" > "$1"; exec sh "$2" "$3"' \
	sh "$base/stopped.display" "$base/stuck.sh" "$base/stopped.pids" \
	> "$base/stopped.out" 2> "$base/stopped.err" &
runner_pid=$!
wait_for_file "$base/stopped.pids"
kill -STOP "$runner_pid" 2>/dev/null || :
attempt=0
while kill -0 "$runner_pid" 2>/dev/null && [ "$attempt" -lt 200 ]; do
	sleep 0.1
	attempt=$((attempt + 1))
done
if kill -0 "$runner_pid" 2>/dev/null; then
	kill -KILL "$runner_pid" 2>/dev/null || :
	echo "stopped runner was not recovered by the watchdog" >&2
	exit 1
fi
status=0
wait "$runner_pid" 2>/dev/null || status=$?
if [ "$status" -eq 0 ]; then
	echo "stopped runner exited with success instead of being killed" >&2
	exit 1
fi
if ! grep -q 'WATCHDOG' "$base/stopped.err" ||
	! grep -q 'command=' "$base/stopped.err" ||
	! grep -q 'phase=waiting-for-child' "$base/stopped.err" ||
	! grep -q 'limit=2s' "$base/stopped.err"; then
	echo "stopped runner watchdog did not report command/phase:" >&2
	cat "$base/stopped.err" >&2
	exit 1
fi
assert_pids_dead "$base/stopped.pids" "stopped runner"
assert_display_dead_soon "$(cat "$base/stopped.display")" "stopped runner"
assert_lock_free
assert_no_leftovers "stopped runner"

if command -v timeout >/dev/null 2>&1; then
	mkdir -p "$base/xwininfo-bin"
	cat > "$base/xwininfo-bin/xwininfo" <<'EOF'
#!/bin/sh
printf '%s\n' "$$" > "$XWININFO_PID_FILE"
trap '' TERM
sleep 30 &
printf '%s\n' "$!" >> "$XWININFO_PID_FILE"
wait
EOF
	chmod +x "$base/xwininfo-bin/xwininfo"
	status=0
	PATH="$base/xwininfo-bin:$PATH" \
		XWININFO_PID_FILE="$base/probe.pids" \
		run_bounded "$runner" --xvfb --timeout 2 -- true \
		> "$base/probe.out" 2> "$base/probe.err" || status=$?
	if [ "$status" -ne 124 ]; then
		echo "stuck readiness probe returned status $status instead of 124" >&2
		cat "$base/probe.err" >&2
		exit 1
	fi
	if ! grep -q 'TIMEOUT' "$base/probe.err" ||
		! grep -q 'phase=xvfb-start' "$base/probe.err"; then
		echo "stuck readiness probe did not report timeout phase:" >&2
		cat "$base/probe.err" >&2
		exit 1
	fi
	assert_pids_dead "$base/probe.pids" "stuck readiness probe"
	assert_lock_free
	assert_no_leftovers "stuck readiness probe"
fi

if command -v flock >/dev/null 2>&1; then
	(
		exec 9>>"$lock_file"
		flock -x 9
		printf 'locked\n' > "$base/lock.ready"
		sleep 20
	) &
	lock_holder=$!
	wait_for_file "$base/lock.ready"
	status=0
	run_bounded "$runner" --xvfb --timeout 2 -- true \
		> "$base/setup.out" 2> "$base/setup.err" || status=$?
	kill "$lock_holder" 2>/dev/null || :
	wait "$lock_holder" 2>/dev/null || :
	if [ "$status" -ne 124 ]; then
		echo "locked Xvfb setup returned status $status instead of 124" >&2
		cat "$base/setup.err" >&2
		exit 1
	fi
	if ! grep -q 'TIMEOUT' "$base/setup.err" ||
		! grep -q 'phase=xvfb-lock' "$base/setup.err" ||
		! grep -q 'limit=2s' "$base/setup.err"; then
		echo "locked Xvfb setup did not report timeout phase:" >&2
		cat "$base/setup.err" >&2
		exit 1
	fi
	assert_no_leftovers "locked Xvfb setup"
fi

if command -v mkfifo >/dev/null 2>&1; then
	mkfifo "$base/died.pipe"
	cat "$base/died.pipe" > "$base/died.err" &
	cat_pid=$!
	"$runner" --timeout 0 -- sh "$base/stuck.sh" "$base/died.pids" \
		> "$base/died.out" 2> "$base/died.pipe" &
	runner_pid=$!
	wait_for_file "$base/died.pids"
	kill -KILL "$runner_pid" 2>/dev/null || :
	attempt=0
	while kill -0 "$cat_pid" 2>/dev/null && [ "$attempt" -lt 150 ]; do
		sleep 0.1
		attempt=$((attempt + 1))
	done
	if kill -0 "$cat_pid" 2>/dev/null; then
		kill -KILL "$cat_pid" 2>/dev/null || :
		kill -KILL "$runner_pid" 2>/dev/null || :
		echo "killed runner watchdog held stderr open" >&2
		exit 1
	fi
	wait "$cat_pid" 2>/dev/null || :
	wait "$runner_pid" 2>/dev/null || :
	if ! grep -q 'WATCHDOG' "$base/died.err" ||
		! grep -q 'command=' "$base/died.err" ||
		! grep -q 'phase=waiting-for-child' "$base/died.err"; then
		echo "killed runner watchdog did not report command/phase:" >&2
		cat "$base/died.err" >&2
		exit 1
	fi
	assert_pids_dead "$base/died.pids" "killed runner"
	assert_no_leftovers "killed runner"
fi

cat > "$base/failure.sh" <<'EOF'
#!/bin/sh
printf 'drag-check' > "$XMMS_TEST_PHASE_FILE"
printf 'drag diagnostic marker: stationary-press\n' >&2
exit 3
EOF
chmod 600 "$base/failure.sh"
mkdir -p "$base/evidence"
status=0
XMMS_TEST_EVIDENCE_DIR=$base/evidence XMMS_PROFILE=debug \
	run_bounded "$runner" --timeout 5 -- sh "$base/failure.sh" \
	> "$base/failure.out" 2> "$base/failure.err" || status=$?
if [ "$status" -ne 3 ]; then
	echo "failing test returned status $status instead of 3" >&2
	exit 1
fi
if ! grep -q 'run-test.sh: FAILURE: status=3 ' "$base/failure.err" ||
	! grep -q 'phase=drag-check' "$base/failure.err" ||
	! grep -q 'display=' "$base/failure.err" ||
	! grep -q 'profile=debug' "$base/failure.err" ||
	! grep -q 'load=' "$base/failure.err" ||
	! grep -Fq 'drag diagnostic marker: stationary-press' "$base/failure.err"; then
	echo "failing test did not report structured failure diagnostics:" >&2
	cat "$base/failure.err" >&2
	exit 1
fi
if ! grep -q 'result=FAILURE' "$base"/evidence/runner-*.log ||
	! grep -q 'status=3' "$base"/evidence/runner-*.log ||
	! grep -q 'phase=drag-check' "$base"/evidence/runner-*.log; then
	echo "failing test did not preserve runner evidence:" >&2
	cat "$base"/evidence/runner-*.log >&2
	exit 1
fi
assert_no_leftovers "failing test"

sh "$script_dir/test-result-report.sh" "$script_dir/.."
echo "test-runner-timeout: timeout, phase, Xvfb and process-tree cleanup verified"
