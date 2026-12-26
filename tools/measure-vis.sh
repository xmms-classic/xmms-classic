#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=${XMMS_MEASURE_OUT:-$PWD/docs/measurements/data/vis-$(date +%s)}
mkdir -p "$out"
out=$(realpath "$out")
b=$PWD/${XMMS_MEASURE_BUILD:-build/debug}
for mode in classic direct egl; do
    home=$(mktemp -d /tmp/xmms-vis.XXXXXXXX)
    trap 'rm -rf "$home"' EXIT
    mkdir "$home/Plugins"
    cp "$b/tools/libvis_sink.so" "$home/Plugins/"
    printf '[xmms]\noutput_plugin=%s/Plugins/libvis_sink.so\nplaylist_visible=FALSE\n' "$home" > "$home/config"
    if [ "$mode" = classic ]; then echo enabled_vplugins=libbscope.so >> "$home/config"; fi
    : > "$home/alsa"
    : > "$out/$mode.jsonl"
    env -i PATH=/usr/bin:/bin HOME="$home" TMPDIR="$home" XMMS_USER_DIR="$home" \
        XDG_RUNTIME_DIR="$home" XDG_CONFIG_HOME="$home" XDG_CACHE_HOME="$home" \
        XDG_DATA_HOME="$home" XDG_STATE_HOME="$home" ALSA_CONFIG_PATH="$home/alsa" \
        GSETTINGS_BACKEND=memory GTK_A11Y=none GDK_BACKEND=x11 GSK_RENDERER=cairo LIBGL_ALWAYS_SOFTWARE=1 \
        XMMS_TRACE=1 XMMS_TRACE_FILE="$out/$mode.jsonl" XMMS_TRACE_CORRELATION="$mode" \
        sh tests/meson/run-test.sh --xvfb --geometry 1024x768x24 -- \
        sh tools/vis-session.sh "$b" "$mode" > "$out/$mode.log" 2>&1 || { cat "$out/$mode.log"; exit 1; }
    rm -rf "$home"
done
python3 tools/summarize-vis-trace.py "$out"
