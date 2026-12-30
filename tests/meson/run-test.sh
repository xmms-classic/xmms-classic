#!/bin/sh
set -u

xvfb=0
geometry=1280x1024x24
keep_wayland=0
skip_reason=
skip_message=
requires=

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
	*)
		echo "run-test.sh: unknown option: $1" >&2
		exit 2
		;;
	esac
done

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

xvfb_pid=
watchdog_pid=
tmpdir=
runner_tmp=
lock_fd_open=0
lock_held=0
lock_file="/tmp/xmms-classic-xvfb-$(id -u).lock"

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
	kill "$xvfb_pid" 2>/dev/null || :
	_xk_tries=0
	while [ "$_xk_tries" -lt 5 ] && kill -0 "$xvfb_pid" 2>/dev/null; do
		sleep 0.2
		_xk_tries=$((_xk_tries + 1))
	done
	# Escalate to SIGKILL only while the pid is still our unreaped
	# child; a reaped pid may already belong to another process.
	if [ "$(awk '{print $4}' "/proc/$xvfb_pid/stat" 2>/dev/null || :)" = "$$" ]; then
		kill -9 "$xvfb_pid" 2>/dev/null || :
	fi
	wait "$xvfb_pid" 2>/dev/null || :
	xvfb_pid=
}

cleanup()
{
	if [ -n "$xvfb_pid" ]; then
		kill_xvfb
	fi
	if [ -n "$watchdog_pid" ]; then
		# The watchdog ignores TERM so it outlives a dying runner;
		# only SIGKILL stops it, and wait reaps it.
		kill -9 "$watchdog_pid" 2>/dev/null || :
		wait "$watchdog_pid" 2>/dev/null || :
	fi
	if [ -n "$tmpdir" ]; then
		rm -rf "$tmpdir"
	fi
	if [ -n "$runner_tmp" ]; then
		rm -rf "$runner_tmp"
	fi
	release_lock
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

start_watchdog()
{
	# A runner killed without cleanup must not leave Xvfb or its
	# temporary directories behind, with or without an Xvfb display.
	(
		trap '' HUP INT TERM
		while kill -0 "$$" 2>/dev/null; do
			if [ -n "$xvfb_pid" ] && ! kill -0 "$xvfb_pid" 2>/dev/null; then
				# Xvfb is gone; the living runner cleans up.
				exit 0
			fi
			sleep 1
		done
		# Remove leftovers before the kill sequence so nothing can
		# observe a dead display while the temporary paths remain.
		rm -rf "$tmpdir" "$runner_tmp" 2>/dev/null || :
		if [ -n "$xvfb_pid" ] &&
			[ "$(cat "/proc/$xvfb_pid/comm" 2>/dev/null || :)" = Xvfb ]; then
			kill "$xvfb_pid" 2>/dev/null || :
			sleep 0.2
			kill -9 "$xvfb_pid" 2>/dev/null || :
		fi
	) >/dev/null 2>&1 &
	watchdog_pid=$!
}

if [ "$xvfb" -eq 1 ]; then
	if ! command -v Xvfb >/dev/null 2>&1; then
		echo "SKIP: Xvfb is not available" >&2
		exit 77
	fi
	started=0
	attempt=1
	while [ "$attempt" -le 3 ] && [ "$started" -eq 0 ]; do
		tmpdir=$(mktemp -d "${TMPDIR:-/tmp}/xmms-meson-xvfb.XXXXXX") || exit 1
		exec 9>>"$lock_file" || exit 1
		lock_fd_open=1
		if command -v flock >/dev/null 2>&1; then
			if ! flock -w 120 9; then
				echo "run-test.sh: cannot lock Xvfb lock file" >&2
				exit 1
			fi
			lock_held=1
		fi
		Xvfb -noreset -displayfd 3 -screen 0 "$geometry" -nolisten tcp \
			3>"$tmpdir/display" >"$tmpdir/xvfb.log" 2>&1 9>&- &
		xvfb_pid=$!
		attempts=0
		while [ ! -s "$tmpdir/display" ]; do
			if ! kill -0 "$xvfb_pid" 2>/dev/null; then
				break
			fi
			attempts=$((attempts + 1))
			if [ "$attempts" -gt 200 ]; then
				break
			fi
			sleep 0.05
		done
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
					if ! kill -0 "$xvfb_pid" 2>/dev/null; then
						break
					fi
					if xwininfo -root \
						-display ":$display_num" \
						>/dev/null 2>&1; then
						ready=1
						break
					fi
					attempts=$((attempts + 1))
					sleep 0.05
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

# Environment isolation: every test gets a fresh private profile with
# its own home, default settings, temporary directory, runtime directory
# and filesystem control sockets. Clear inherited profile, XDG and
# socket overrides first; nested fixtures can still replace these paths
# for their own players.
fail_environment()
{
	echo "run-test.sh: cannot establish isolated test environment: $1" >&2
	exit 1
}

runner_tmp=$(mktemp -d "${TMPDIR:-/tmp}/xmms-test.XXXXXX") ||
	fail_environment "could not create a temporary directory"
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
export HOME TMPDIR XDG_RUNTIME_DIR
start_watchdog
"$@"
status=$?
exit "$status"
