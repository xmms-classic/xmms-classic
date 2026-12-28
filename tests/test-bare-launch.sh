#!/bin/sh
# Bare dev launch contract: ./xmms/xmms-classic must start from the build tree
# with no LD_LIBRARY_PATH and no GDK_BACKEND prefix, come up with its
# windows on the X server, and resolve the in-tree libxmms rather than
# the stale system copy.
#
# Both launches point HOME at a temp dir so the probes cannot touch the
# real config.
#
# WAYLAND_DISPLAY is deliberately left alone: the ambient Wayland
# signals of a dev session are exactly what the X11 backend default in
# main.c exists to override. Scrubbing them here would hide the startup
# segfault the default prevents. On an X11-only host (CI, xvfb) GTK
# would pick X11 with or without that default, so there this check
# guards the bare-launch contract while the backend default itself is
# discriminated only on a Wayland session.
set -eu

top_builddir=$(cd "${1:?usage: test-bare-launch.sh <top_builddir>}" && pwd -P)
xmms=$top_builddir/xmms/xmms-classic
failures=0

ok()
{
	echo "ok - $1"
}

not_ok()
{
	echo "not ok - $1" >&2
	failures=$((failures + 1))
}

home=$(mktemp -d)
child=

cleanup()
{
	if test -n "$child"; then
		kill "$child" 2>/dev/null || :
	fi
	rm -rf "$home"
}
trap cleanup EXIT INT TERM

# 1. --version with no environment prefixes: the wrapper must find its
# libraries and run without any help from LD_LIBRARY_PATH.
if version=$(env -u LD_LIBRARY_PATH -u GDK_BACKEND HOME="$home" TMPDIR="$home" \
	"$xmms" --version 2>&1) &&
	printf '%s\n' "$version" | grep '^xmms-classic ' >/dev/null; then
	ok "bare --version runs and prints the version"
else
	not_ok "bare --version runs and prints the version: $version"
fi

# 2. Full launch with the ambient session environment: the app must
# stay alive, map its windows on the X server, and load the build
# tree's libxmms. Without the X11 backend default a Wayland session
# segfaults here and no window ever appears; without the wrapper's
# RUNPATH the process loads the system's stale, GTK2-era libxmms.
if test -z "${DISPLAY:-}"; then
	not_ok "DISPLAY is set (run just test under Xvfb)"
elif ! command -v xwininfo >/dev/null 2>&1; then
	not_ok "xwininfo is installed (package x11-utils)"
else
	# Launched directly instead of through run_bare: under dash a
	# backgrounded function leaves $! at the wrapper subshell, and the
	# maps check below would then read the wrong process.
	env -u LD_LIBRARY_PATH -u GDK_BACKEND HOME="$home" TMPDIR="$home" "$xmms" &
	child=$!
	wins=0
	deadline=30
	while test "$deadline" -gt 0; do
		if ! kill -0 "$child" 2>/dev/null; then
			break
		fi
		wins=$(xwininfo -root -children 2>/dev/null |
			grep -ci 'xmms\|playlist\|equalizer' || :)
		if test "$wins" -gt 0; then
			break
		fi
		sleep 1
		deadline=$((deadline - 1))
	done
	if test "$wins" -gt 0; then
		ok "bare launch maps its windows on the X server"
	else
		not_ok "bare launch maps its windows on the X server (windows=$wins)"
	fi
	if kill -0 "$child" 2>/dev/null; then
		ok "bare launch process stays alive"
		if grep -F "$top_builddir/libxmms/libxmms.so" \
			"/proc/$child/maps" >/dev/null 2>&1; then
			ok "running process resolved the in-tree libxmms"
		else
			not_ok "running process resolved the in-tree libxmms"
		fi
	else
		not_ok "bare launch process stays alive"
	fi
	kill "$child" 2>/dev/null || :
	wait "$child" 2>/dev/null || :
	child=
fi

# 3. Main player defaults GSK_RENDERER to cairo (like the Snap and AppImage
# launchers, avoiding GL/Vulkan black bands on async X11 resize), while an
# explicit GSK_RENDERER from the caller still wins.
renderer_probe()
{
	slug=$1
	label=$2
	expected=$3
	renderer_env=$4
	probe_home="$home/renderer-$slug"
	log="$probe_home/renderer.log"
	mkdir -p "$probe_home"

	if test "$renderer_env" = unset; then
		env -u GSK_RENDERER -u LD_LIBRARY_PATH -u GDK_BACKEND \
			GSK_DEBUG=renderer LIBGL_ALWAYS_SOFTWARE=1 \
			HOME="$probe_home" TMPDIR="$probe_home" "$xmms" >"$log" 2>&1 &
	else
		env -u LD_LIBRARY_PATH -u GDK_BACKEND \
			GSK_RENDERER="$renderer_env" \
			GSK_DEBUG=renderer LIBGL_ALWAYS_SOFTWARE=1 \
			HOME="$probe_home" TMPDIR="$probe_home" "$xmms" >"$log" 2>&1 &
	fi
	child=$!

	tries=100
	while test "$tries" -gt 0; do
		if grep -q 'Using renderer' "$log" 2>/dev/null ||
			! kill -0 "$child" 2>/dev/null; then
			break
		fi
		sleep 0.1
		tries=$((tries - 1))
	done

	if grep 'Using renderer' "$log" 2>/dev/null |
		grep -Fq "'$expected'"; then
		ok "GSK renderer with $label is $expected"
	else
		not_ok "GSK renderer with $label is $expected"
		grep 'Using renderer' "$log" >&2 2>/dev/null || :
	fi

	kill "$child" 2>/dev/null || :
	wait "$child" 2>/dev/null || :
	child=
}

renderer_probe unset "GSK_RENDERER unset" "GskCairoRenderer" "unset"
renderer_probe gl-override "GSK_RENDERER=gl" "GskGLRenderer" "gl"

if test "$failures" -ne 0; then
	echo "$failures bare launch checks failed" >&2
	exit 1
fi
