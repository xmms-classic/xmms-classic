"""Immediate first-drag scenarios (ports test-first-drag-e2e.c)."""
import time

import pytest

from window_support import (
    Box, CVR_IDX, EQ_IDX, MAIN_IDX, PL_IDX, assert_config_int,
    open_display, quit_cleanly, reg_find_windows, spawn_isolated_player,
    ui_case_scale_limit, wait_box_equal, wait_stable_box, write_config_text,
)

PAINT_DETAILS = ("XMMS_Player", "XMMS_Equalizer", "cover", "XMMS_Playlist")
TARGETS = (MAIN_IDX, EQ_IDX, PL_IDX, CVR_IDX)
PRESS_TARGETS = (PL_IDX, CVR_IDX)


def first_drag_config(scale):
    return (
        "[xmms]\n"
        "save_window_positions=TRUE\n"
        "window_scale=%d\n"
        "skin_autoscale=FALSE\n"
        "skin_enlarge=FALSE\n"
        "skin_scale=%d.0\n"
        "snap_windows=FALSE\n"
        "player_visible=TRUE\n"
        "player_x=20\nplayer_y=20\n"
        "equalizer_visible=TRUE\n"
        "equalizer_x=900\nequalizer_y=20\n"
        "playlist_visible=TRUE\n"
        "playlist_x=20\n"
        "playlist_y=400\n"
        "playlist_width=275\nplaylist_height=120\n"
        "enabled_gplugins=libcoverviewerxp.so\n"
        "[coverviewerxp]\n"
        "coverviewerxp_default_applied=TRUE\n"
        "window_x=900\nwindow_y=400\n"
        "window_width=250\nwindow_height=230\n"
        % (scale, scale)
    )


def spawn_traced_player(root, user_dir, trace_path):
    player = spawn_isolated_player(
        root, user_dir,
        extra_env={
            "XMMS_TRACE": "1",
            "XMMS_TRACE_FILE": str(trace_path),
            "XMMS_TRACE_CORRELATION": "first-drag",
        },
    )
    return player


def wait_paint(trace_path, index):
    needle = '"stage":"input.paint","detail":"%s"' % PAINT_DETAILS[index]
    for _ in range(1000):
        try:
            if needle in trace_path.read_text(errors="replace"):
                return
        except OSError:
            pass
        time.sleep(0.005)
    pytest.fail("missing %s in %s" % (needle, trace_path))


def assert_configured_start(index, scale, box):
    if index == PL_IDX:
        want = Box(20, 400, 275 * scale, 120 * scale)
    elif index == CVR_IDX:
        want = Box(900, 400, 250 * scale, 230 * scale)
    else:
        return
    assert box == want, "configured start for target %d" % index


def test_after_startup_scales(tmp_path):
    display = open_display()
    try:
        for scale in range(1, ui_case_scale_limit() + 1):
            for target in TARGETS:
                root = tmp_path / ("drag-%d-%d" % (scale, target))
                user_dir = root / "profile"
                write_config_text(user_dir, first_drag_config(scale))
                trace = root / "trace.jsonl"
                player = spawn_traced_player(root, user_dir, trace)
                try:
                    wins = reg_find_windows(display)
                    wait_paint(trace, target)
                    start = wait_stable_box(
                        display, wins[target], stable_needed=4,
                        attempts=500, delay=0.005)
                    assert_configured_start(target, scale, start)
                    want = Box(start.x + 40, start.y + 30, start.width,
                               start.height)
                    display.pointer(start.x + 60, start.y + 6)
                    display.button(True)
                    display.pointer(start.x + 60 + 40, start.y + 6 + 30)
                    wait_box_equal(display, wins[target], want,
                                   attempts=400, delay=0.005)
                    display.button(False)
                    settled = wait_stable_box(
                        display, wins[target], stable_needed=4,
                        attempts=500, delay=0.005)
                    assert settled == want
                    time.sleep(0.3)
                    after = wait_stable_box(
                        display, wins[target], stable_needed=4,
                        attempts=500, delay=0.005)
                    assert after == want
                    quit_cleanly(player)
                finally:
                    if player.alive():
                        player.terminate()
    finally:
        display.close()


def test_stationary_press_scales(tmp_path):
    display = open_display()
    try:
        for scale in range(1, ui_case_scale_limit() + 1):
            for target in PRESS_TARGETS:
                root = tmp_path / ("press-%d-%d" % (scale, target))
                user_dir = root / "profile"
                write_config_text(user_dir, first_drag_config(scale))
                trace = root / "trace.jsonl"
                player = spawn_traced_player(root, user_dir, trace)
                try:
                    wins = reg_find_windows(display)
                    wait_paint(trace, target)
                    start = wait_stable_box(
                        display, wins[target], stable_needed=4,
                        attempts=500, delay=0.005)
                    assert_configured_start(target, scale, start)
                    display.pointer(start.x + 60, start.y + 6)
                    display.button(True)
                    time.sleep(0.3)
                    held = wait_stable_box(
                        display, wins[target], stable_needed=4,
                        attempts=500, delay=0.005)
                    assert held == start
                    display.button(False)
                    released = wait_stable_box(
                        display, wins[target], stable_needed=4,
                        attempts=500, delay=0.005)
                    assert released == start
                    quit_cleanly(player)
                finally:
                    if player.alive():
                        player.terminate()
    finally:
        display.close()
