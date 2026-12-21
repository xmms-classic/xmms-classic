#!/bin/sh
# Quit contract: with the in-process OpenGL plugin enabled, a graceful quit
# must exit cleanly. The plugin used putenv() with a string literal from its
# own module; dlclose() left that pointer in environ, and the next getenv()
# during exit crashed.
set -eu

top_builddir=$(cd "${1:?usage: test-opengl-quit.sh <top_builddir>}" && pwd -P)
xmms=$top_builddir/xmms/xmms-classic
plugin=$top_builddir/Visualization/opengl_spectrum/.libs/libogl_spectrum.so
if test ! -f "$plugin" && test -f "$top_builddir/Visualization/libogl_spectrum.so"; then
	plugin=$top_builddir/Visualization/libogl_spectrum.so
elif test ! -f "$plugin" && test -f "$top_builddir/plugins/Visualization/libogl_spectrum.so"; then
	plugin=$top_builddir/plugins/Visualization/libogl_spectrum.so
fi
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

if test ! -f "$plugin"; then
	echo "ok - opengl quit (plugin not built, skipped)"
	exit 0
fi
if ! command -v xwininfo >/dev/null 2>&1; then
	echo "ok - opengl quit (xwininfo missing, skipped)"
	exit 0
fi

home=$(mktemp -d)
child=

cleanup()
{
	if test -n "$child"; then
		kill "$child" 2>/dev/null || :
		wait "$child" 2>/dev/null || :
	fi
	rm -rf "$home"
}
trap cleanup EXIT INT TERM

mkdir -p "$home/.xmms"
printf '%s\n' \
	'[xmms]' \
	'allow_multiple_instances=FALSE' \
	'enabled_vplugins=libogl_spectrum.so' >"$home/.xmms/config"

env -u LD_LIBRARY_PATH -u GDK_BACKEND HOME="$home" TMPDIR="$home" \
	GSK_RENDERER=cairo "$xmms" >"$home/xmms.log" 2>&1 &
child=$!

wins=0
deadline=30
while test "$deadline" -gt 0; do
	if ! kill -0 "$child" 2>/dev/null; then
		break
	fi
	wins=$(xwininfo -root -children 2>/dev/null |
		grep -ci 'OpenGL Spectrum analyzer' || :)
	if test "$wins" -gt 0; then
		break
	fi
	sleep 1
	deadline=$((deadline - 1))
done
if test "$wins" -gt 0; then
	ok "opengl plugin window appears"
else
	not_ok "opengl plugin window appears (windows=$wins)"
	cat "$home/xmms.log" >&2 || :
fi

env -u LD_LIBRARY_PATH HOME="$home" TMPDIR="$home" \
	"$xmms" -q >/dev/null 2>&1 || :

deadline=30
while kill -0 "$child" 2>/dev/null && test "$deadline" -gt 0; do
	sleep 1
	deadline=$((deadline - 1))
done

if kill -0 "$child" 2>/dev/null; then
	not_ok "xmms-classic exits after a remote quit"
else
	status=0
	wait "$child" || status=$?
	child=
	if test "$status" -eq 0; then
		ok "xmms-classic exits cleanly with the opengl plugin enabled"
	else
		not_ok "xmms-classic exits cleanly with the opengl plugin enabled (status=$status)"
		cat "$home/xmms.log" >&2 || :
	fi
fi

if test "$failures" -ne 0; then
	echo "$failures opengl quit checks failed" >&2
	exit 1
fi
