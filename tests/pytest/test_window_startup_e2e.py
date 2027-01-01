"""Startup geometry and recovery scenarios (ports test-window-startup-e2e.c).

Covers saved coordinates, negative coordinates, malformed coordinates,
malformed dimensions and legacy unset positions across scales 1-3, or only
scale 1 with XMMS_UI_CASE_SET=representative. The representative registration
uses the same source and hides the two full-only cases.
"""
import os
import time
from pathlib import Path

import pytest

from window_support import (
    Box, CVR_IDX, EQ_IDX, MAIN_IDX, PL_IDX, assert_config_int,
    assert_no_config_int, open_display, player_env, quit_cleanly, reg_find_windows,
    spawn_player, ui_case_scale_limit, ui_case_set_representative,
    wait_boxes, wait_stable, write_home_config,
)
from x11_support import reset_errors, install_error_handler

SCREEN_W = 2560
SCREEN_H = 1440
FULL_ONLY = {
    "test_negative_coordinates_preserved",
    "test_malformed_dimensions_recover_safely",
}


def pytest_collection_modifyitems(config, items):
    if not ui_case_set_representative():
        return
    selected = []
    deselected = []
    for item in items:
        if item.name in FULL_ONLY:
            deselected.append(item)
        else:
            selected.append(item)
    if deselected:
        config.hook.pytest_deselected(items=deselected)
    items[:] = selected


def _apply_case_set():
    if ui_case_set_representative():
        for name in FULL_ONLY:
            func = globals().get(name)
            if func is not None:
                func.__test__ = False


def config_text(scale, player_xy, equalizer_xy, playlist, cover):
    return (
        "[xmms]\n"
        "enabled_gplugins=libcoverviewerxp.so\n"
        "save_window_positions=TRUE\n"
        "snap_windows=FALSE\n"
        "snap_distance=10\n"
        "eq_doublesize_linked=TRUE\n"
        "%s%s%s"
        "player_visible=TRUE\n"
        "equalizer_visible=TRUE\n"
        "playlist_visible=TRUE\n"
        "skin_scale=%d.0\nskin_autoscale=FALSE\n"
        "skin_enlarge=FALSE\nwindow_scale=%d\n"
        "[coverviewerxp]\n"
        "coverviewerxp_default_applied=TRUE\n"
        "auto_hide=FALSE\n%s"
        % (player_xy, equalizer_xy, playlist, scale, scale, cover)
    )


def slot(prefix, x, y):
    return "%s_x=%s\n%s_y=%s\n" % (prefix, x, prefix, y)


def playlist_slot(x, y, w, h):
    return ("playlist_x=%s\nplaylist_y=%s\n"
            "playlist_width=%s\nplaylist_height=%s\n") % (x, y, w, h)


def cover_slot(x, y, w, h):
    return ("window_x=%s\nwindow_y=%s\n"
            "window_width=%s\nwindow_height=%s\n") % (x, y, w, h)


def box_accessible(box, scale):
    drag_x = box.x + 15 * scale
    drag_w = box.width - (15 + 31) * scale
    drag_h = 14 * scale
    x0 = max(drag_x, 0)
    x1 = min(drag_x + drag_w, SCREEN_W)
    y0 = max(box.y, 0)
    y1 = min(box.y + drag_h, SCREEN_H)
    return (x1 - x0 >= 32 * scale
            and y1 - y0 >= (drag_h + 1) // 2)


def assert_safe_placement(box, valid, scale):
    assert box.width == 275 * scale
    assert box.height == 116 * scale
    assert box.x >= 0
    assert box.y >= 0
    assert box.x + box.width <= SCREEN_W
    assert box.y + box.height <= SCREEN_H
    assert box_accessible(box, scale), "main window drag strip is accessible"
    for other in valid:
        assert not box.overlaps(other), "main window does not overlap %r" % other


def expected_custom(scale):
    return [
        Box(40, 40, 275 * scale, 116 * scale),
        Box(900, 40, 275 * scale, 116 * scale),
        Box(1300, 450, 260 * scale, 230 * scale),
        Box(40, 450, 400 * scale, 200 * scale),
    ]


def custom_config(scale):
    return config_text(
        scale,
        slot("player", "40", "40"),
        slot("equalizer", "900", "40"),
        playlist_slot("40", "450", "400", "200"),
        cover_slot("1300", "450", "260", "230"),
    )


def reg_env(home, display_name=None):
    changes = {
        "HOME": str(home), "WAYLAND_DISPLAY": None,
        "XMMS_SOCKET_ABSTRACT": None, "XMMS_USER_DIR": None,
        "GDK_SCALE": None, "GDK_BACKEND": "x11", "GSK_RENDERER": "cairo",
    }
    if display_name is not None:
        changes["DISPLAY"] = display_name
    return player_env(os.environ, **changes)


def spawn_for(tmp_path, name):
    home = tmp_path / name
    return home


def scenario_existing(display, home, scale):
    write_home_config(home, custom_config(scale))
    want = expected_custom(scale)
    env = reg_env(home)
    player = spawn_player(env, root=home)
    try:
        wins = reg_find_windows(display)
        wait_boxes(display, wins, want)
        quit_cleanly(player)
    finally:
        if player.alive():
            player.terminate()
    path = home / ".xmms" / "config"
    for key, value in (
        ("player_x", 40), ("player_y", 40), ("equalizer_x", 900),
        ("equalizer_y", 40), ("playlist_x", 40), ("playlist_y", 450),
        ("playlist_width", 400), ("playlist_height", 200),
        ("window_scale", scale),
    ):
        assert_config_int(path, "xmms", key, value)
    for key, value in (
        ("window_x", 1300), ("window_y", 450),
        ("window_width", 260), ("window_height", 230),
    ):
        assert_config_int(path, "coverviewerxp", key, value)
    player = spawn_player(env, root=home)
    try:
        wins = reg_find_windows(display)
        wait_boxes(display, wins, want)
        quit_cleanly(player)
    finally:
        if player.alive():
            player.terminate()


def test_existing_session_preserves_coordinates(tmp_path):
    display = open_display()
    try:
        for scale in range(1, ui_case_scale_limit() + 1):
            home = tmp_path / ("keep-%d" % scale)
            scenario_existing(display, home, scale)
    finally:
        display.close()


def test_negative_coordinates_preserved(tmp_path):
    display = open_display()
    try:
        for scale in range(1, ui_case_scale_limit() + 1):
            home = tmp_path / ("neg-%d" % scale)
            config = config_text(
                scale,
                slot("player", "-20", "-5"),
                slot("equalizer", "900", "40"),
                playlist_slot("40", "450", "400", "200"),
                cover_slot("1300", "450", "260", "230"),
            )
            write_home_config(home, config)
            want = expected_custom(scale)
            want[MAIN_IDX] = Box(-20, -5, want[MAIN_IDX].width,
                                 want[MAIN_IDX].height)
            env = reg_env(home)
            player = spawn_player(env, root=home)
            try:
                wins = reg_find_windows(display)
                wait_boxes(display, wins, want)
                quit_cleanly(player)
            finally:
                if player.alive():
                    player.terminate()
            path = home / ".xmms" / "config"
            assert_config_int(path, "xmms", "player_x", -20)
            assert_config_int(path, "xmms", "player_y", -5)
            player = spawn_player(env, root=home)
            try:
                wins = reg_find_windows(display)
                wait_boxes(display, wins, want)
                quit_cleanly(player)
            finally:
                if player.alive():
                    player.terminate()
    finally:
        display.close()


def test_malformed_coordinates_recover_safely(tmp_path):
    display = open_display()
    try:
        for scale in range(1, ui_case_scale_limit() + 1):
            home = tmp_path / ("badxy-%d" % scale)
            config = config_text(
                scale,
                slot("player", "oops", "120"),
                slot("equalizer", "900", "40"),
                playlist_slot("40", "450", "400", "200"),
                cover_slot("1300", "450", "260", "230"),
            )
            write_home_config(home, config)
            want = expected_custom(scale)
            valid = [want[EQ_IDX], want[PL_IDX], want[CVR_IDX]]
            env = reg_env(home)
            player = spawn_player(env, root=home)
            try:
                wins = reg_find_windows(display)
                got = wait_stable(display, wins)
                assert got[EQ_IDX] == want[EQ_IDX]
                assert got[PL_IDX] == want[PL_IDX]
                assert got[CVR_IDX] == want[CVR_IDX]
                assert_safe_placement(got[MAIN_IDX], valid, scale)
                quit_cleanly(player)
            finally:
                if player.alive():
                    player.terminate()
            path = home / ".xmms" / "config"
            assert_config_int(path, "xmms", "player_x", got[MAIN_IDX].x)
            assert_config_int(path, "xmms", "player_y", got[MAIN_IDX].y)
            want[MAIN_IDX] = got[MAIN_IDX]
            player = spawn_player(env, root=home)
            try:
                wins = reg_find_windows(display)
                wait_boxes(display, wins, want)
                quit_cleanly(player)
            finally:
                if player.alive():
                    player.terminate()
    finally:
        display.close()


def test_malformed_dimensions_recover_safely(tmp_path):
    display = open_display()
    try:
        for scale in range(1, ui_case_scale_limit() + 1):
            home = tmp_path / ("baddim-%d" % scale)
            config = config_text(
                scale,
                slot("player", "40", "40"),
                slot("equalizer", "900", "40"),
                playlist_slot("40", "450", "0", "200"),
                cover_slot("1300", "450", "260", "230"),
            )
            write_home_config(home, config)
            want = expected_custom(scale)
            valid = [want[MAIN_IDX], want[EQ_IDX], want[CVR_IDX]]
            env = reg_env(home)
            player = spawn_player(env, root=home)
            try:
                wins = reg_find_windows(display)
                got = wait_stable(display, wins)
                assert got[MAIN_IDX] == want[MAIN_IDX]
                assert got[EQ_IDX] == want[EQ_IDX]
                assert got[CVR_IDX] == want[CVR_IDX]
                playlist = got[PL_IDX]
                assert playlist.width == 300 * scale
                assert playlist.height == 232 * scale
                assert playlist.x >= 0
                assert playlist.y >= 0
                assert playlist.x + playlist.width <= SCREEN_W
                assert playlist.y + playlist.height <= SCREEN_H
                for other in valid:
                    assert not playlist.overlaps(other)
                quit_cleanly(player)
            finally:
                if player.alive():
                    player.terminate()
            path = home / ".xmms" / "config"
            assert_config_int(path, "xmms", "playlist_width", 300)
            assert_config_int(path, "xmms", "playlist_height", 232)
            want[PL_IDX] = got[PL_IDX]
            player = spawn_player(env, root=home)
            try:
                wins = reg_find_windows(display)
                wait_boxes(display, wins, want)
                quit_cleanly(player)
            finally:
                if player.alive():
                    player.terminate()
    finally:
        display.close()


def test_legacy_unset_migrates_cleanly(tmp_path):
    display = open_display()
    try:
        for scale in range(1, ui_case_scale_limit() + 1):
            home = tmp_path / ("unset-%d" % scale)
            config = config_text(
                scale,
                slot("player", "-1", "-1"),
                slot("equalizer", "900", "40"),
                playlist_slot("40", "450", "400", "200"),
                cover_slot("1300", "450", "260", "230"),
            )
            write_home_config(home, config)
            want = expected_custom(scale)
            valid = [want[EQ_IDX], want[PL_IDX], want[CVR_IDX]]
            env = reg_env(home)
            player = spawn_player(env, root=home)
            try:
                wins = reg_find_windows(display)
                got = wait_stable(display, wins)
                assert got[EQ_IDX] == want[EQ_IDX]
                assert got[PL_IDX] == want[PL_IDX]
                assert got[CVR_IDX] == want[CVR_IDX]
                assert_safe_placement(got[MAIN_IDX], valid, scale)
                quit_cleanly(player)
            finally:
                if player.alive():
                    player.terminate()
            path = home / ".xmms" / "config"
            assert_config_int(path, "xmms", "player_x", got[MAIN_IDX].x)
            assert_config_int(path, "xmms", "player_y", got[MAIN_IDX].y)
            want[MAIN_IDX] = got[MAIN_IDX]
            player = spawn_player(env, root=home)
            try:
                wins = reg_find_windows(display)
                wait_boxes(display, wins, want)
                quit_cleanly(player)
            finally:
                if player.alive():
                    player.terminate()
    finally:
        display.close()


_apply_case_set()
