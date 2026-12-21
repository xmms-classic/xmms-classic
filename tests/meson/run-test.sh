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
tmpdir=

cleanup()
{
	if [ -n "$xvfb_pid" ]; then
		kill "$xvfb_pid" 2>/dev/null || :
		wait "$xvfb_pid" 2>/dev/null || :
	fi
	if [ -n "$tmpdir" ]; then
		rm -rf "$tmpdir"
	fi
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

if [ "$xvfb" -eq 1 ]; then
	if ! command -v Xvfb >/dev/null 2>&1; then
		echo "SKIP: Xvfb is not available" >&2
		exit 77
	fi
	tmpdir=$(mktemp -d "${TMPDIR:-/tmp}/xmms-meson-xvfb.XXXXXX")
	Xvfb -displayfd 3 -screen 0 "$geometry" -nolisten tcp \
		3>"$tmpdir/display" >"$tmpdir/xvfb.log" 2>&1 &
	xvfb_pid=$!
	attempts=0
	while [ ! -s "$tmpdir/display" ]; do
		if ! kill -0 "$xvfb_pid" 2>/dev/null; then
			echo "run-test.sh: Xvfb exited during startup" >&2
			cat "$tmpdir/xvfb.log" >&2 || :
			exit 1
		fi
		attempts=$((attempts + 1))
		if [ "$attempts" -gt 200 ]; then
			echo "run-test.sh: timed out starting Xvfb" >&2
			exit 1
		fi
		sleep 0.05
	done
	display_num=$(tr -d '\r\n ' <"$tmpdir/display")
	case "$display_num" in
	''|*[!0-9]*)
		echo "run-test.sh: Xvfb returned an invalid display: $display_num" >&2
		exit 1
		;;
	esac
	DISPLAY=":$display_num"
	export DISPLAY
	if [ "$keep_wayland" -eq 0 ]; then
		unset WAYLAND_DISPLAY
		GDK_BACKEND=x11
		export GDK_BACKEND
	fi
fi

"$@"
status=$?
exit "$status"
