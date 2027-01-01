"""Playlist resize snapping scenarios (ports test-playlist-snap.c)."""
import os
import time

import pytest

from window_support import (
    Box, check_no_x_errors, open_display, player_env, spawn_player,
    write_home_config,
)


def pinned_config(content):
    section = "[coverviewerxp]\n"
    mark = "coverviewerxp_default_applied=TRUE\n"
    if "coverviewerxp_default_applied=" in content:
        return content
    if section in content:
        head, _, tail = content.partition(section)
        return head + section + mark + tail
    suffix = "" if content.endswith("\n") else "\n"
    return content + suffix + section + mark


def make_config_scale(scale, snap, playlist_w, playlist_h):
    return (
        "[xmms]\n"
        "player_visible=TRUE\nplayer_x=20\nplayer_y=20\n"
        "equalizer_visible=TRUE\n"
        "equalizer_x=20\nequalizer_y=%d\n"
        "playlist_visible=TRUE\n"
        "playlist_x=20\nplaylist_y=%d\n"
        "playlist_width=%d\nplaylist_height=%d\n"
        "skin_scale=%d.0\nskin_autoscale=FALSE\nskin_enlarge=FALSE\n"
        "window_scale=%d\nsave_window_position=TRUE\n"
        "snap_windows=%s\nsnap_distance=10\n"
        % (20 + 116 * scale, 20 + 232 * scale, playlist_w, playlist_h,
           scale, scale, "TRUE" if snap else "FALSE")
    )


def make_config(snap, playlist_w, playlist_h):
    return make_config_scale(1, snap, playlist_w, playlist_h)


def make_neighbor_config_scale(scale):
    return (
        "[xmms]\n"
        "player_visible=TRUE\nplayer_x=20\nplayer_y=20\n"
        "equalizer_visible=TRUE\n"
        "equalizer_x=%d\nequalizer_y=%d\n"
        "playlist_visible=TRUE\n"
        "playlist_x=20\nplaylist_y=%d\n"
        "playlist_width=300\nplaylist_height=232\n"
        "skin_scale=%d.0\nskin_autoscale=FALSE\nskin_enlarge=FALSE\n"
        "window_scale=%d\nsave_window_position=TRUE\n"
        "snap_windows=TRUE\nsnap_distance=10\n"
        % (20 + 300 * scale, 20 + 232 * scale, 20 + 232 * scale,
           scale, scale)
    )


class SnapFixture:
    def __init__(self, tmp_path, name, config):
        self.runtime = tmp_path / name
        self.user_dir = self.runtime / ".xmms"
        write_home_config(self.runtime, pinned_config(config))
        env = player_env(
            os.environ, HOME=str(self.runtime), TMPDIR=str(self.runtime),
            XMMS_USER_DIR=str(self.user_dir), GDK_BACKEND="x11",
            GSK_RENDERER="cairo", GDK_DEBUG="no-portals",
            GTK_USE_PORTAL="0", WAYLAND_DISPLAY=None,
            XMMS_SOCKET_ABSTRACT=None,
        )
        self.player = spawn_player(env, root=self.runtime)
        self.display = open_display()
        self.main_win = self.display.wait_for_window("XMMS", 250, 0.02)
        self.eq_win = self.display.wait_for_window("XMMS Equalizer", 250,
                                                   0.02)
        assert self.main_win, "main window did not appear"
        assert self.eq_win, "equalizer window did not appear"
        self.playlist_win = 0
        if "playlist_visible=TRUE" in config:
            self.playlist_win = self.display.wait_for_window(
                "XMMS Playlist", 250, 0.02)
            assert self.playlist_win, "playlist window did not appear"
        self.display.button(False)
        time.sleep(0.1)

    def stop(self):
        self.player.terminate()
        self.display.close()


def fixture_measure(display, window):
    for _ in range(250):
        box = display.measure(window)
        if box is not None:
            return box
        time.sleep(0.02)
    pytest.fail("window could not be measured")


def wait_box(display, window, expect, timeout_ms=3000):
    elapsed = 0
    got = None
    while elapsed <= timeout_ms:
        got = display.measure(window)
        if got == expect:
            return
        time.sleep(0.02)
        elapsed += 20
    pytest.fail("window box %r, expect %r" % (got, expect))


def playlist_grip_point(display, window):
    box = fixture_measure(display, window)
    return box.x + box.width - 12, box.y + box.height - 12


def press(display, x, y):
    display.pointer(x, y)
    time.sleep(0.06)
    display.button(True)
    time.sleep(0.06)


def drag_to(display, x, y):
    display.pointer(x, y)
    time.sleep(0.12)


def release(display):
    display.button(False)
    time.sleep(0.12)


def drag_playlist_grip(display, window, dx, dy):
    gx, gy = playlist_grip_point(display, window)
    press(display, gx, gy)
    drag_to(display, gx + dx, gy + dy)
    release(display)


def test_workarea_axes_independent(tmp_path):
    for scale in (1, 2, 3):
        config = make_config_scale(scale, True, 300, 232)
        fixture = SnapFixture(tmp_path, "axes-%d" % scale, config)
        try:
            display = fixture.display
            screen_w = display.width
            screen_h = display.height
            pl_y = 20 + 232 * scale
            pl_w = 300 * scale
            pl_h = 232 * scale
            initial = Box(20, pl_y, pl_w, pl_h)
            max_w = ((screen_w - 20 + scale // 2) // scale) * scale
            max_h = ((screen_h - pl_y + scale // 2) // scale) * scale
            width_snap = Box(20, pl_y, max_w, pl_h)
            height_snap = Box(20, pl_y, max_w, max_h)
            wait_box(display, fixture.playlist_win, initial)
            drag_playlist_grip(display, fixture.playlist_win,
                               screen_w - 20 - pl_w + 2, 0)
            wait_box(display, fixture.playlist_win, width_snap)
            drag_playlist_grip(display, fixture.playlist_win, 0,
                               screen_h - pl_y - pl_h + 2)
            wait_box(display, fixture.playlist_win, height_snap)
            check_no_x_errors()
        finally:
            fixture.stop()


def test_disabled(tmp_path):
    config = make_config(False, 300, 232)
    fixture = SnapFixture(tmp_path, "disabled", config)
    try:
        display = fixture.display
        wait_box(display, fixture.playlist_win, Box(20, 252, 300, 232))
        drag_playlist_grip(display, fixture.playlist_win, 955, 0)
        wait_box(display, fixture.playlist_win, Box(20, 252, 1250, 232))
        check_no_x_errors()
    finally:
        fixture.stop()


def test_beyond_distance_and_min(tmp_path):
    config = make_config(True, 300, 232)
    fixture = SnapFixture(tmp_path, "beyond", config)
    try:
        display = fixture.display
        screen_w = display.width
        snap_w = screen_w - 20
        almost = snap_w - 300 - 5
        raw_beyond = snap_w - 15
        stepped_w = 275 + ((raw_beyond - 275) // 25) * 25
        snapped = Box(20, 252, snap_w, 232)
        wait_box(display, fixture.playlist_win, Box(20, 252, 300, 232))
        gx, gy = playlist_grip_point(display, fixture.playlist_win)
        press(display, gx, gy)
        drag_to(display, gx + almost, gy)
        wait_box(display, fixture.playlist_win, snapped)
        drag_to(display, gx + almost - 15, gy)
        wait_box(display, fixture.playlist_win, Box(20, 252, stepped_w, 232))
        drag_to(display, gx - 200, gy - 200)
        wait_box(display, fixture.playlist_win, Box(20, 252, 275, 116))
        release(display)
        check_no_x_errors()
    finally:
        fixture.stop()


def test_move_preserves_size(tmp_path):
    config = make_config(True, 300, 232)
    fixture = SnapFixture(tmp_path, "move", config)
    try:
        display = fixture.display
        wait_box(display, fixture.playlist_win, Box(20, 252, 300, 232))
        box = fixture_measure(display, fixture.playlist_win)
        press(display, box.x + 60, box.y + 6)
        drag_to(display, box.x + 100, box.y + 36)
        release(display)
        wait_box(display, fixture.playlist_win, Box(60, 282, 300, 232))
        check_no_x_errors()
    finally:
        fixture.stop()


def test_width_moves_right_neighbor(tmp_path):
    for scale in (1, 2, 3):
        config = make_neighbor_config_scale(scale)
        fixture = SnapFixture(tmp_path, "neighbor-%d" % scale, config)
        try:
            display = fixture.display
            pl_y = 20 + 232 * scale
            main_box = Box(20, 20, 275 * scale, 116 * scale)
            exact = Box(20, pl_y, 300 * scale, 232 * scale)
            resized = Box(20, pl_y, 325 * scale, 232 * scale)
            eq_before = Box(20 + 300 * scale, pl_y, 275 * scale,
                            116 * scale)
            eq_after = Box(20 + 325 * scale, pl_y, 275 * scale, 116 * scale)
            wait_box(display, fixture.playlist_win, exact)
            wait_box(display, fixture.eq_win, eq_before)
            drag_playlist_grip(display, fixture.playlist_win, 25 * scale, 0)
            wait_box(display, fixture.playlist_win, resized)
            wait_box(display, fixture.eq_win, eq_after)
            wait_box(display, fixture.main_win, main_box)
            check_no_x_errors()
        finally:
            fixture.stop()
