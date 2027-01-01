"""Detached cover drag and top-bar scenarios (ports test-window-drag.c TEST_COVER_ONLY)."""
import ctypes
import time

import pytest

from window_support import (
    Box, check_continuous_drag, check_no_x_errors, drag_config,
    fast_drag, open_display, slow_drag, spawn_drag_player,
    wait_drag_settled,
)
from x11_support import (
    XA_ATOM, XA_CARDINAL, XA_WINDOW, Xvfb, xvfb_available,
)


def test_detached_cover_scales(tmp_path):
    if not xvfb_available():
        pytest.skip("Xvfb is not available")
    server = Xvfb("2560x2048x24")
    server.start()
    try:
        for scale in (1, 2, 3):
            root = tmp_path / ("cover-%d" % scale)
            player = spawn_drag_player(
                root, drag_config(scale, cover_only=True), server.display)
            display = open_display(server.display)
            try:
                cover = display.wait_for_window("CoverViewerXP", 200, 0.02)
                assert cover, "cover window did not appear"
                main_win = display.wait_for_window("XMMS", 200, 0.02)
                assert main_win, "main window did not appear"
                wait_drag_settled(display, main_win)
                start = wait_drag_settled(display, cover)
                slow = slow_drag(display, cover, start, 40, 30)
                fast = fast_drag(display, cover, slow, -40, -30)
                assert fast == start
                if scale == 1:
                    check_continuous_drag(display, cover, start)
                check_no_x_errors()
                player.terminate()
            finally:
                if player.alive():
                    player.terminate()
                display.close()
    finally:
        server.stop()


def reserve_top_bar(display, height):
    wm = display.create_simple_window(0, 0, 1, 1)
    check = display.intern_atom("_NET_SUPPORTING_WM_CHECK")
    supported = display.intern_atom("_NET_SUPPORTED")
    area = display.intern_atom("_NET_WORKAREA")
    window_value = (ctypes.c_ulong * 1)(wm)
    display.change_property(wm, check, XA_WINDOW, 32, window_value, 1)
    display.change_property(display.root, check, XA_WINDOW, 32, window_value, 1)
    atom_value = (ctypes.c_ulong * 1)(area)
    display.change_property(display.root, supported, XA_ATOM, 32,
                            atom_value, 1)
    rect = (ctypes.c_ulong * 4)(0, height, display.width,
                                display.height - height)
    display.change_property(display.root, area, XA_CARDINAL, 32, rect, 4)
    display.sync(False)


def test_group_at_top_bar(tmp_path):
    if not xvfb_available():
        pytest.skip("Xvfb is not available")
    server = Xvfb("2560x2048x24")
    server.start()
    try:
        config = (
            "[xmms]\nwindow_scale=2\nskin_autoscale=FALSE\nskin_scale=2.0\n"
            "snap_windows=TRUE\nsnap_distance=10\nsave_window_position=TRUE\n"
            "player_visible=TRUE\nplayer_x=100\nplayer_y=200\n"
            "equalizer_visible=TRUE\nequalizer_x=100\nequalizer_y=432\n"
            "playlist_visible=TRUE\nplaylist_x=100\nplaylist_y=664\n"
            "playlist_width=550\nplaylist_height=145\n"
            "enabled_gplugins=libcoverviewerxp.so\n[coverviewerxp]\n"
            "coverviewerxp_default_applied=TRUE\nauto_hide=FALSE\n"
            "window_x=650\nwindow_y=200\nwindow_width=275\nwindow_height=232\n"
        )
        root = tmp_path / "top-bar"
        player = spawn_drag_player(root, config, server.display, gdk_scale="2")
        display = open_display(server.display)
        try:
            reserve_top_bar(display, 64)
            titles = ("XMMS", "XMMS Equalizer", "CoverViewerXP",
                      "XMMS Playlist")
            windows = []
            for title in titles:
                window = display.wait_for_window(title, 200, 0.02)
                assert window, "missing window %r" % title
                windows.append(window)
            boxes = [
                Box(100, 200, 550, 232),
                Box(100, 432, 550, 232),
                Box(650, 200, 550, 464),
                Box(100, 664, 1100, 290),
            ]
            from window_support import wait_stable
            actual = wait_stable(display, windows, stable_needed=4,
                                 attempts=200, delay=0.02)
            assert actual == boxes
            display.pointer(300, 212)
            time.sleep(0.06)
            display.button(True)
            time.sleep(0.06)
            path = [(80, 64), (76, 64), (20, 64), (1, 64), (212, 200)]
            for pointer_y, player_y in path:
                dy = player_y - boxes[0].y
                display.pointer(300, pointer_y)
                actual = wait_stable(display, windows, stable_needed=4,
                                     attempts=200, delay=0.02)
                for index in range(4):
                    assert actual[index].y == boxes[index].y + dy
                    assert actual[index].x == boxes[index].x
            display.button(False)
            player.terminate()
        finally:
            if player.alive():
                player.terminate()
            display.close()
    finally:
        server.stop()
