#!/bin/sh
set -u

xvfb=0
geometry=1280x1024x24
keep_wayland=0
skip_reason=
skip_message=
requires=
runner_timeout=

while [ "$#" -gt 0 ]; do
	case "$1" in
	--xvfb)
		xvfb=1
		shift
		;;
	--geometry)
		geometry=$2
		shift 2
		;;
	--keep-wayland)
		keep_wayland=1
		shift
		;;
	--timeout)
		runner_timeout=$2
		shift 2
		;;
	--require)
		requires="${requires}
$2"
		shift 2
		;;
	--skip-message)
		skip_message=$2
		shift 2
		;;
	--skip)
		skip_reason=$2
		shift 2
		;;
	--)
		shift
		break
		;;
	-*)
		echo "run-test.sh: unknown option: $1" >&2
		exit 2
		;;
	*)
		# The first non-option begins the test command; `--` stays accepted.
		break
		;;
	esac
done

if [ -z "$runner_timeout" ]; then
	runner_timeout=170
fi
case "$runner_timeout" in
*[!0-9]*)
	echo "run-test.sh: invalid timeout: $runner_timeout" >&2
	exit 2
	;;
esac

if [ -n "$skip_reason" ]; then
	echo "$skip_reason" >&2
	exit 77
fi

old_ifs=$IFS
IFS='
'
for required in $requires; do
	if [ ! -e "$required" ]; then
		if [ -n "$skip_message" ]; then
			echo "$skip_message" >&2
		else
			echo "SKIP: required path was not built: $required" >&2
		fi
		IFS=$old_ifs
		exit 77
	fi
done
IFS=$old_ifs

if [ "$#" -eq 0 ]; then
	echo "run-test.sh: missing command" >&2
	exit 2
fi

# Provision the offline pytest environment on demand so pytest-backed
# selections work from a fresh worktree without a manual setup step.
pytest_root=$(CDPATH='' cd -- "$(dirname "$0")/../.." && pwd -P) || pytest_root=
pytest_venv=${XMMS_PYTEST_VENV_DIR:-$pytest_root/.venv}
for pytest_arg in "$@"; do
	case $pytest_arg in
		*/pytest/run-cases.sh)
			if [ ! -x "$pytest_venv/bin/python" ] &&
				[ -f "$pytest_root/tools/provision-pytest-env.sh" ]; then
				echo "run-test.sh: provisioning the offline pytest environment at $pytest_venv" >&2
				sh "$pytest_root/tools/provision-pytest-env.sh" --offline >&2 || {
					echo "run-test.sh: offline pytest provisioning failed; warm the uv cache once with tools/provision-pytest-env.sh (needs network) and retry" >&2
					exit 1
				}
			fi
			break
			;;
	esac
done

xvfb_pid=
watchdog_pid=
test_pid=
timed_out=0
tmpdir=
runner_tmp=
phase_file=
test_pid_file=
deadline_file=
token_file=
xvfb_pid_file=
lock_fd_open=0
lock_held=0
test_started_at=0
test_token=
lock_file="/tmp/xmms-classic-xvfb-$(id -u).lock"
command_label=$(printf '%s ' "$@" | cut -c1-300)
result_kind=
result_status=

fail_environment()
{
	echo "run-test.sh: cannot establish isolated test environment: $1" >&2
	exit 1
}

release_lock()
{
	if [ "$lock_held" -eq 1 ]; then
		flock -u 9 2>/dev/null || :
		lock_held=0
	fi
	if [ "$lock_fd_open" -eq 1 ]; then
		exec 9>&- || :
		lock_fd_open=0
	fi
}

kill_xvfb()
{
	if [ -n "$xvfb_pid" ]; then
		kill "$xvfb_pid" 2>/dev/null || :
		_xk_tries=0
		while [ "$_xk_tries" -lt 5 ] &&
			kill -0 "$xvfb_pid" 2>/dev/null; do
			sleep 0.2
			_xk_tries=$((_xk_tries + 1))
		done
		if [ "$(ps -o ppid= -p "$xvfb_pid" 2>/dev/null | tr -d ' ')" = "$$" ]; then
			kill -9 "$xvfb_pid" 2>/dev/null || :
		fi
		wait "$xvfb_pid" 2>/dev/null || :
		xvfb_pid=
	fi
	[ -z "$xvfb_pid_file" ] || rm -f "$xvfb_pid_file"
}

descendant_pids()
{
	_root=$1
	[ -n "$_root" ] || return 0
	command -v ps >/dev/null 2>&1 || return 0
	ps -eo pid=,ppid= 2>/dev/null | awk -v root="$_root" '
		{ parent[$1] = $2 }
		END {
			tree[root] = 1
			changed = 1
			while (changed) {
				changed = 0
				for (p in parent)
					if (!(p in tree) &&
					    (parent[p] in tree)) {
						tree[p] = 1
						changed = 1
					}
			}
			for (p in tree)
				if (p != root)
					print p
		}'
}

session_pids()
{
	_sid=$1
	[ -n "$_sid" ] || return 0
	command -v ps >/dev/null 2>&1 || return 0
	ps -eo pid=,sid= 2>/dev/null | awk -v sid="$_sid" -v self="$$" '
		$2 == sid && $1 != self { print $1 }'
}

token_pids()
{
	_token=$1
	[ -n "$_token" ] || return 0
	grep -alsF "XMMS_RUNNER_TEST_TOKEN=$_token" \
		/proc/[0-9]*/environ 2>/dev/null |
		sed -n 's|^/proc/\([0-9][0-9]*\)/environ$|\1|p'
}

collect_tree_pids()
{
	_root=$1
	_token=$2
	{
		if [ -n "$_root" ]; then
			descendant_pids "$_root"
			session_pids "$_root"
		fi
		token_pids "$_token"
	} | sort -nu
}

process_summary()
{
	_root=$1
	_token=${2:-}
	if [ -z "$_token" ] && [ -n "$token_file" ] &&
		[ -r "$token_file" ]; then
		_token=$(tr -d '\r\n' <"$token_file" 2>/dev/null || :)
	fi
	_list="$_root $(collect_tree_pids "$_root" "$_token" | tr '\n' ' ')"
	_seen=
	for _pid in $_list; do
		case " $_seen " in
		*" $_pid "*) continue ;;
		esac
		_seen="$_seen $_pid"
		_comm=$(cat "/proc/$_pid/comm" 2>/dev/null || printf '?')
		printf '%s(%s) ' "$_pid" "$_comm"
	done
}

root_is_child()
{
	_root=$1
	[ -n "$_root" ] || return 1
	[ "$(ps -o ppid= -p "$_root" 2>/dev/null | tr -d ' ')" = "$$" ]
}

pid_alive()
{
	_pid=$1
	[ -n "$_pid" ] || return 1
	_state=$(ps -o stat= -p "$_pid" 2>/dev/null | tr -d ' ')
	[ -n "$_state" ] || return 1
	case "$_state" in
	Z*) return 1 ;;
	esac
	return 0
}

pid_starttime()
{
	_pst_pid=$1
	[ -n "$_pst_pid" ] || return 0
	_pst_line=$(sed -n 's/^.*) //p' "/proc/$_pst_pid/stat" 2>/dev/null || :)
	[ -n "$_pst_line" ] || return 0
	printf '%s\n' "$_pst_line" | awk '{ print $20 }'
}

add_tree_records()
{
	_atr_root=$1
	_atr_token=$2
	_atr_ids=$(collect_tree_pids "$_atr_root" "$_atr_token")
	if root_is_child "$_atr_root"; then
		_atr_ids="$_atr_root $_atr_ids"
	fi
	for _atr_pid in $_atr_ids; do
		_atr_start=$(pid_starttime "$_atr_pid")
		[ -n "$_atr_start" ] || continue
		_atr_rec="$_atr_pid:$_atr_start"
		_seen=0
		for _existing in $_records; do
			if [ "$_existing" = "$_atr_rec" ]; then
				_seen=1
				break
			fi
		done
		if [ "$_seen" -eq 0 ]; then
			_records="${_records}${_atr_rec} "
		fi
	done
}

signal_tree_records()
{
	_sig=$1
	for _rec in $_records; do
		_rp=${_rec%%:*}
		_rs=${_rec#*:}
		_rnow=$(pid_starttime "$_rp")
		[ -n "$_rnow" ] && [ "$_rnow" = "$_rs" ] || continue
		kill "-$_sig" "$_rp" 2>/dev/null || :
	done
}

terminate_test_tree()
{
	_root=${1:-$test_pid}
	_token=${2:-}
	if [ -z "$_token" ] && [ -n "$token_file" ] &&
		[ -r "$token_file" ]; then
		_token=$(tr -d '\r\n' <"$token_file" 2>/dev/null || :)
	fi
	_records=
	add_tree_records "$_root" "$_token"
	signal_tree_records TERM
	_tries=0
	while [ "$_tries" -lt 10 ]; do
		add_tree_records "$_root" "$_token"
		_alive=0
		for _rec in $_records; do
			_rp=${_rec%%:*}
			_rs=${_rec#*:}
			if pid_alive "$_rp"; then
				_rnow=$(pid_starttime "$_rp")
				if [ "$_rnow" = "$_rs" ]; then
					_alive=1
					break
				fi
			fi
		done
		[ "$_alive" -eq 0 ] && break
		sleep 0.1
		_tries=$((_tries + 1))
	done
	add_tree_records "$_root" "$_token"
	signal_tree_records KILL
}

current_phase()
{
	if [ -n "$phase_file" ] && [ -s "$phase_file" ]; then
		_phase=$(tr -d '\r\n' <"$phase_file" | cut -c1-200)
		if [ -n "$_phase" ]; then
			printf '%s' "$_phase"
			return
		fi
	fi
	printf 'unknown'
}

current_load()
{
	if [ -r /proc/loadavg ]; then
		cut -d' ' -f1-3 /proc/loadavg 2>/dev/null || printf 'unknown'
	else
		printf 'unknown'
	fi
}

runner_profile()
{
	if [ -n "${XMMS_PROFILE:-}" ]; then
		printf '%s' "$XMMS_PROFILE"
	elif [ -n "${MESON_BUILD_ROOT:-}" ]; then
		basename "$MESON_BUILD_ROOT"
	else
		basename "$(dirname "$PWD")"
	fi
}

log_diagnostic()
{
	_kind=$1
	_status_field=$2
	result_kind=$_kind
	result_status=$3
	_now=$(date +%s)
	_elapsed=$((_now - test_started_at))
	printf 'run-test.sh: %s: %scommand=%s phase=%s elapsed=%ss limit=%ss display=%s profile=%s load=%s processes=%s\n' \
		"$_kind" "$_status_field" "$command_label" "$(current_phase)" \
		"$_elapsed" "$runner_timeout" \
		"${DISPLAY:-none}" "$(runner_profile)" "$(current_load)" \
		"$(process_summary "$test_pid")" >&2
}

log_stuck()
{
	_kind=$1
	case $_kind in
	TIMEOUT) _status=124 ;;
	SIGINT) _status=130 ;;
	SIGTERM) _status=143 ;;
	*) _status=1 ;;
	esac
	log_diagnostic "$_kind" "" "$_status"
}

log_failure()
{
	log_diagnostic FAILURE "status=$1 " "$1"
}

preserve_runner_evidence()
{
	[ -n "${XMMS_TEST_EVIDENCE_DIR:-}" ] || return 0
	case "${result_kind:-}" in
	'' | OK | SKIP) return 0 ;;
	esac
	mkdir -p "$XMMS_TEST_EVIDENCE_DIR" 2>/dev/null || return 0
	_ev=$XMMS_TEST_EVIDENCE_DIR/runner-$$.log
	{
		printf 'command=%s\nphase=%s\nresult=%s\nstatus=%s\nelapsed=%ss\nlimit=%ss\ndisplay=%s\nprofile=%s\nload=%s\n' \
			"$command_label" "$(current_phase)" "${result_kind:-unknown}" \
			"${result_status:-unknown}" \
			"$(($(date +%s) - test_started_at))" "$runner_timeout" \
			"${DISPLAY:-none}" "$(runner_profile)" "$(current_load)"
		if [ -n "$tmpdir" ] && [ -s "$tmpdir/xvfb.log" ]; then
			printf '%s\n' '--- xvfb.log ---'
			cat "$tmpdir/xvfb.log" 2>/dev/null || :
		fi
	} > "$_ev" 2>/dev/null || :
}

setup_timeout_expired()
{
	[ "$runner_timeout" -gt 0 ] || return 1
	[ "$(($(date +%s) - test_started_at))" -ge "$runner_timeout" ]
}

check_setup_timeout()
{
	if setup_timeout_expired; then
		log_stuck "TIMEOUT"
		exit 124
	fi
}

probe_xwininfo()
{
	if command -v timeout >/dev/null 2>&1; then
		env XMMS_RUNNER_TEST_TOKEN="$test_token" \
			timeout -k 1 1 xwininfo -root -display ":$1" \
			>/dev/null 2>&1 9>&-
	else
		env XMMS_RUNNER_TEST_TOKEN="$test_token" \
			xwininfo -root -display ":$1" >/dev/null 2>&1 9>&-
	fi
}

cleanup()
{
	if [ -n "$test_pid" ]; then
		terminate_test_tree "$test_pid"
		wait "$test_pid" 2>/dev/null || :
		test_pid=
	elif [ -n "$token_file" ] && [ -s "$token_file" ]; then
		terminate_test_tree ""
	fi
	if [ -n "$xvfb_pid" ]; then
		kill_xvfb
	fi
	if [ -n "$watchdog_pid" ]; then
		kill -9 "$watchdog_pid" 2>/dev/null || :
		wait "$watchdog_pid" 2>/dev/null || :
	fi
	preserve_runner_evidence
	if [ -n "$tmpdir" ]; then
		rm -rf "$tmpdir"
	fi
	if [ -n "$runner_tmp" ]; then
		rm -rf "$runner_tmp"
	fi
	release_lock
}
trap cleanup EXIT
trap 'if [ -n "$test_pid" ] && [ "$timed_out" -eq 0 ]; then log_stuck "SIGINT"; fi; exit 130' INT
trap 'if [ -n "$test_pid" ] && [ "$timed_out" -eq 0 ]; then log_stuck "SIGTERM"; fi; exit 143' TERM

watchdog_cleanup_paths()
{
	_xvfb=$(cat "$xvfb_pid_file" 2>/dev/null || :)
	rm -rf "$tmpdir" "$runner_tmp" 2>/dev/null || :
	if [ -n "$_xvfb" ] &&
		[ "$(cat "/proc/$_xvfb/comm" 2>/dev/null || :)" = Xvfb ]; then
		kill "$_xvfb" 2>/dev/null || :
		sleep 0.2
		kill -9 "$_xvfb" 2>/dev/null || :
	fi
}

watchdog_recover()
{
	_pid=$(cat "$test_pid_file" 2>/dev/null || :)
	_token=$(cat "$token_file" 2>/dev/null || :)
	_now=$(date +%s)
	printf 'run-test.sh: WATCHDOG: command=%s phase=%s elapsed=%ss limit=%ss display=%s profile=%s load=%s processes=%s\n' \
		"$command_label" "$(current_phase)" \
		"$((_now - test_started_at))" "$runner_timeout" \
		"${DISPLAY:-none}" "$(runner_profile)" "$(current_load)" \
		"$(process_summary "$_pid" "$_token")" >&2
	terminate_test_tree "$_pid" "$_token"
	watchdog_cleanup_paths
}

start_watchdog()
{
	(
		trap '' HUP INT TERM
		while pid_alive "$$"; do
			if [ -n "$deadline_file" ] &&
				[ -s "$deadline_file" ]; then
				_deadline=$(cat "$deadline_file" 2>/dev/null || :)
				_now=$(date +%s)
				case "$_deadline" in
				''|*[!0-9]*) ;;
				*)
					if [ "$_now" -ge "$_deadline" ]; then
						watchdog_recover
						kill -9 "$$" 2>/dev/null || :
						exit 0
					fi
					;;
				esac
			fi
			sleep 1
		done
		watchdog_recover
	) >/dev/null &
	watchdog_pid=$!
}

runner_tmp=$(mktemp -d "${TMPDIR:-/tmp}/xmms-test.XXXXXX") ||
	fail_environment "could not create a temporary directory"
phase_file=$runner_tmp/.runner-phase
test_pid_file=$runner_tmp/.runner-test-pid
deadline_file=$runner_tmp/.runner-deadline
token_file=$runner_tmp/.runner-token
xvfb_pid_file=$runner_tmp/.runner-xvfb-pid
printf 'starting\n' >"$phase_file" ||
	fail_environment "could not create phase file"
test_token="xmms-runner-$$-$(basename "$runner_tmp")"
printf '%s\n' "$test_token" >"$token_file" ||
	fail_environment "could not write token file"
: >"$xvfb_pid_file" || fail_environment "could not create Xvfb pid file"
test_started_at=$(date +%s)
if [ "$runner_timeout" -gt 0 ]; then
	printf '%s\n' "$((test_started_at + runner_timeout + 5))" >"$deadline_file" ||
		fail_environment "could not create deadline file"
fi
start_watchdog

if [ "$xvfb" -eq 1 ]; then
	if ! command -v Xvfb >/dev/null 2>&1; then
		echo "SKIP: Xvfb is not available" >&2
		exit 77
	fi
	started=0
	attempt=1
	while [ "$attempt" -le 3 ] && [ "$started" -eq 0 ]; do
		check_setup_timeout
		printf 'xvfb-start\n' >"$phase_file"
		tmpdir=$(mktemp -d "$runner_tmp/xmms-meson-xvfb.XXXXXX") ||
			exit 1
		exec 9>>"$lock_file" || exit 1
		lock_fd_open=1
		if command -v flock >/dev/null 2>&1; then
			printf 'xvfb-lock\n' >"$phase_file"
			_lock_tries=0
			while ! flock -n 9; do
				check_setup_timeout
				if [ "$_lock_tries" -ge 600 ]; then
					echo "run-test.sh: cannot lock Xvfb lock file" >&2
					exit 1
				fi
				sleep 0.2 9>&-
				_lock_tries=$((_lock_tries + 1))
			done
			lock_held=1
		fi
		printf 'xvfb-start\n' >"$phase_file"
		Xvfb -noreset -displayfd 3 -screen 0 "$geometry" -nolisten tcp \
			3>"$tmpdir/display" >"$tmpdir/xvfb.log" 2>&1 9>&- &
		xvfb_pid=$!
		printf '%s\n' "$xvfb_pid" >"$xvfb_pid_file"
		attempts=0
		while [ ! -s "$tmpdir/display" ]; do
			check_setup_timeout
			if ! kill -0 "$xvfb_pid" 2>/dev/null; then
				break
			fi
			attempts=$((attempts + 1))
			if [ "$attempts" -gt 200 ]; then
				break
			fi
			sleep 0.05 9>&-
		done
		check_setup_timeout
		display_num=
		if kill -0 "$xvfb_pid" 2>/dev/null &&
			[ -s "$tmpdir/display" ]; then
			display_num=$(tr -d '\r\n ' <"$tmpdir/display")
			case "$display_num" in
			''|*[!0-9]*)
				display_num=
				;;
			esac
		fi
		ready=0
		if [ -n "$display_num" ]; then
			if command -v xwininfo >/dev/null 2>&1; then
				attempts=0
				while [ "$attempts" -lt 200 ]; do
					check_setup_timeout
					if ! kill -0 "$xvfb_pid" 2>/dev/null; then
						break
					fi
					if probe_xwininfo "$display_num"; then
						ready=1
						break
					fi
					attempts=$((attempts + 1))
					sleep 0.05 9>&-
				done
			else
				ready=1
			fi
		fi
		release_lock
		if [ "$ready" -eq 1 ]; then
			started=1
			DISPLAY=":$display_num"
			export DISPLAY
			if [ "$keep_wayland" -eq 0 ]; then
				unset WAYLAND_DISPLAY
				GDK_BACKEND=x11
				export GDK_BACKEND
			fi
		else
			kill_xvfb
			if [ -s "$tmpdir/xvfb.log" ]; then
				cat "$tmpdir/xvfb.log" >&2 || :
			fi
			rm -rf "$tmpdir"
			tmpdir=
			attempt=$((attempt + 1))
		fi
	done
	if [ "$started" -ne 1 ]; then
		echo "run-test.sh: failed to start Xvfb" >&2
		exit 1
	fi
fi

check_setup_timeout
printf 'environment\n' >"$phase_file"
profile_home=$runner_tmp/home
profile_runtime=$runner_tmp/runtime
mkdir -p "$profile_home/.xmms" "$profile_runtime" ||
	fail_environment "could not create private home and runtime directories"
chmod 700 "$profile_home" "$profile_home/.xmms" "$profile_runtime" ||
	fail_environment "could not secure private home and runtime directories"
unset XMMS_USER_DIR XMMS_CONFIG XMMS_DATA_DIR XMMS_PLUGIN_DIR \
	XMMS_LOCALE_DIR XMMS_SOCKET_ABSTRACT SNAP_INSTANCE_NAME \
	XDG_CONFIG_HOME XDG_DATA_HOME XDG_CACHE_HOME XDG_STATE_HOME
HOME=$profile_home
TMPDIR=$runner_tmp
XDG_RUNTIME_DIR=$profile_runtime
XMMS_TEST_PHASE_FILE=$phase_file
export HOME TMPDIR XDG_RUNTIME_DIR XMMS_TEST_PHASE_FILE
printf 'starting\n' >"$phase_file" ||
	fail_environment "could not reset phase file"

if command -v setsid >/dev/null 2>&1; then
	setsid env XMMS_RUNNER_TEST_TOKEN="$test_token" "$@" &
else
	env XMMS_RUNNER_TEST_TOKEN="$test_token" "$@" &
fi
test_pid=$!
printf '%s\n' "$test_pid" >"$test_pid_file"
while :; do
	if ! pid_alive "$test_pid"; then
		break
	fi
	if [ "$runner_timeout" -gt 0 ]; then
		elapsed=$(($(date +%s) - test_started_at))
		if [ "$elapsed" -ge "$runner_timeout" ]; then
			log_stuck "TIMEOUT"
			timed_out=1
			break
		fi
	fi
	sleep 0.2
done
if [ "$timed_out" -eq 1 ]; then
	terminate_test_tree "$test_pid"
fi
status=0
wait "$test_pid" 2>/dev/null || status=$?
if [ "$timed_out" -eq 1 ]; then
	result_kind=TIMEOUT
	result_status=124
	terminate_test_tree "$test_pid"
	test_pid=
	exit 124
fi
result_status=$status
if [ "$status" -eq 77 ]; then
	result_kind=SKIP
elif [ "$status" -ne 0 ]; then
	log_failure "$status"
else
	result_kind=OK
fi
terminate_test_tree "$test_pid"
test_pid=
exit "$status"
