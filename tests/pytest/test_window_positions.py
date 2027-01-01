"""Window position save-disabled defaults (ports test-window-positions.c).

With save_window_positions=FALSE the player lays out the default docked
layout centred on the screen at scales 1-3 without overwriting the saved
positions or CoverViewerXP geometry.
"""
import os
import time
from pathlib import Path

import pytest

from window_support import (
    assert_config_int, check_no_x_errors, find_windows, open_display,
    player_env, quit_cleanly, require_display, spawn_player,
    write_home_config,
)
from x11_support import Box


def write_config(home, scale):
    content = (
        "[xmms]\n"
        "enabled_gplugins=libcoverviewerxp.so\n"
        "save_window_positions=FALSE\n"
        "player_x=50\nplayer_y=60\n"
        "equalizer_x=350\nequalizer_y=60\n"
        "playlist_x=50\nplaylist_y=200\n"
        "playlist_width=400\nplaylist_height=260\n"
        "playlist_visible=TRUE\nequalizer_visible=TRUE\n"
        "skin_scale=%d.0\nskin_autoscale=FALSE\n"
        "skin_enlarge=FALSE\nwindow_scale=%d\n"
        "[coverviewerxp]\n"
        "coverviewerxp_default_applied=TRUE\n"
        "window_x=700\nwindow_y=300\n"
        "window_width=320\nwindow_height=280\n" % (scale, scale)
    )
    write_home_config(home, content)


def expected_layout(display, scale):
    main_x = max(0, (display.width - 550 * scale) // 2)
    main_y = max(0, (display.height - 464 * scale) // 2)
    return [
        Box(main_x, main_y, 275 * scale, 116 * scale),
        Box(main_x, main_y + 116 * scale, 275 * scale, 116 * scale),
        Box(main_x + 275 * scale, main_y, 275 * scale, 232 * scale),
        Box(main_x, main_y + 232 * scale, 550 * scale, 232 * scale),
    ]


def wait_layout(display, wins, scale):
    want = expected_layout(display, scale)
    last = [None, None, None, None]
    stable = 0
    for _ in range(500):
        boxes = [display.measure(window) for window in wins]
        if all(box is not None for box in boxes):
            last = boxes
        if boxes == want:
            stable += 1
            if stable >= 8:
                return boxes
        else:
            stable = 0
        time.sleep(0.02)
    pytest.fail("layout at scale %d did not settle; last=%r want=%r"
                % (scale, last, want))


def assert_saved_positions_preserved(home, scale):
    path = Path(home) / ".xmms" / "config"
    expected = {
        ("xmms", "player_x"): 50,
        ("xmms", "player_y"): 60,
        ("xmms", "equalizer_x"): 350,
        ("xmms", "equalizer_y"): 60,
        ("xmms", "playlist_x"): 50,
        ("xmms", "playlist_y"): 200,
        ("xmms", "playlist_width"): 400,
        ("xmms", "playlist_height"): 260,
        ("xmms", "window_scale"): scale,
        ("coverviewerxp", "window_x"): 700,
        ("coverviewerxp", "window_y"): 300,
        ("coverviewerxp", "window_width"): 320,
        ("coverviewerxp", "window_height"): 280,
    }
    for (section, key), value in expected.items():
        assert_config_int(path, section, key, value)


def test_disabled_save_default_layout(tmp_path):
    require_display()
    display = open_display()
    try:
        for scale in (1, 2, 3):
            home = tmp_path / ("home-%d" % scale)
            write_config(home, scale)
            env = player_env(
                os.environ, HOME=str(home), WAYLAND_DISPLAY=None,
                XMMS_SOCKET_ABSTRACT=None, XMMS_USER_DIR=None, GDK_SCALE=None,
                GDK_BACKEND="x11", GSK_RENDERER="cairo",
            )
            player = spawn_player(env, root=home)
            try:
                wins = find_windows(display)
                boxes = wait_layout(display, wins, scale)
                time.sleep(0.4)
                after = wait_layout(display, wins, scale)
                assert after == boxes, "layout is stable after settling"
                quit_cleanly(player)
            finally:
                if player.alive():
                    player.terminate()
            assert_saved_positions_preserved(home, scale)
        check_no_x_errors()
    finally:
        display.close()
