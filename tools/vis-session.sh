#!/bin/sh
set -eu
b=$1
mode=$2
core=$b/xmms/xmms-classic
observe=$b/tools/vis-observe
pids=
trap 'kill $pids 2>/dev/null || :; wait' EXIT
wait_stage() {
    for i in $(seq 200); do
        if grep -q "$1" "$XMMS_TRACE_FILE"; then return; fi
        sleep .05
    done
    echo "missing $1"
    exit 1
}
if [ "$mode" = classic ]; then export GTK_CSD=0; fi
"$core" &
pids=$!
wait_stage vis.draw
sleep .3
"$core" tone://440 tone://880
wait_stage vis.audio-arrival
if [ "$mode" = classic ]; then wait_stage vis.plugin-callback; fi
title="Blur scope"
if [ "$mode" != classic ]; then
    title='Santa DJ Visualization'
    debug=
    if [ "$mode" = egl ]; then debug=gl; fi
    GDK_DISABLE=$debug "$b/vis/xmms-vis" -p "$b/plugins/VisClient/libchristmas_santa_dj_vis.so" &
    pids="$pids $!"
    wait_stage "vis.santa.*$mode"
    wait_stage vis.client.first-frame
fi
sleep .3
win=$(xwininfo -root -tree | awk -F'"' -v t="$title" -v m="$mode" '
    (m == "classic" ? $2 == t : index($2,t) == 1) {print $1;exit}' | awk '{print $1}')
test -n "$win"
if [ "$mode" = classic ]; then
    "$observe" "$win" scope &
else
    "$observe" "$win" &
fi
pids="$pids $!"
sleep 1
"$core" -f
sleep .5
if [ "$mode" != classic ]; then
    "$observe" "$win" resize
    sleep .4
    for state in on off; do
        "$b/tools/xmms-xtest-key" --focus "$win" "$DISPLAY" F11
        sleep .1
        "$observe" "$win" "$state"
        sleep .5
    done
fi
wait_stage vis.pixels
