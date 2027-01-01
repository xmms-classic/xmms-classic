"""Dock resnap and enlarge toggle scenarios (ports test-dock-resnap.c)."""
import ctypes
import os
import time

import pytest

from window_support import (
    Box, check_no_x_errors, open_display, player_env, send_ctrl_d,
    write_home_config,
)
from x11_support import (
    XA_STRING, Xvfb, install_error_handler, reset_errors, xvfb_available,
)

VERTICAL_CHAIN_CONFIG = (
    "[xmms]\n"
    "player_x=20\n"
    "player_y=20\n"
    "equalizer_x=20\n"
    "equalizer_y=136\n"
    "playlist_x=20\n"
    "playlist_y=252\n"
    "playlist_width=300\n"
    "playlist_height=232\n"
    "playlist_visible=TRUE\n"
    "equalizer_visible=TRUE\n"
    "window_scale=1\n"
)
SINGLE_CHAIN_CONFIG = (
    VERTICAL_CHAIN_CONFIG + "skin_scale=1.0\nskin_autoscale=FALSE\n"
)
TRIPLE_CHAIN_CONFIG = (
    "[xmms]\n"
    "player_x=20\nplayer_y=20\n"
    "equalizer_x=20\nequalizer_y=136\n"
    "playlist_x=20\nplaylist_y=252\n"
    "playlist_width=300\nplaylist_height=232\n"
    "skin_scale=3.0\n"
    "window_scale=1\n"
    "playlist_visible=TRUE\n"
    "equalizer_visible=TRUE\n"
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


def read_resource_manager(display):
    atom = display.intern_atom("RESOURCE_MANAGER")
    data = display.get_property_bytes(display.root, atom, XA_STRING, 8192)
    if data is None:
        return None
    return data.decode("utf-8", "replace")


def write_resource_manager(display, value):
    atom = display.intern_atom("RESOURCE_MANAGER")
    if value is None:
        display.delete_property(display.root, atom)
    else:
        raw = value.encode()
        buf = ctypes.create_string_buffer(raw, len(raw))
        display.change_property(display.root, atom, XA_STRING, 8, buf,
                                len(raw))
    display.sync(False)


def wait_settled_layout(display, wins):
    previous = [None, None, None]
    stable = 0
    last = [None, None, None]
    for _ in range(100):
        same = True
        current = []
        for index, window in enumerate(wins):
            box = display.measure(window)
            if box is None:
                same = False
                current.append(None)
                continue
            if previous[index] is not None and box != previous[index]:
                same = False
            previous[index] = box
            current.append(box)
        if all(box is not None for box in current):
            last = current
        stable = stable + 1 if same else 0
        if stable >= 10:
            return current
        time.sleep(0.02)
    return last


def launch_and_measure(tmp_path, name, config, dpi=None, display_name=None):
    runtime = tmp_path / name
    write_home_config(runtime, pinned_config(config))
    if display_name is None:
        display = open_display()
        spawn_display = None
    else:
        display = open_display(display_name)
        spawn_display = display_name
    install_error_handler()
    backup = read_resource_manager(display)
    if dpi:
        write_resource_manager(display, "Xft.dpi: %s\n" % dpi)
    else:
        write_resource_manager(display, None)
    changes = {
        "HOME": str(runtime), "TMPDIR": str(runtime),
        "GDK_BACKEND": "x11",
    }
    if spawn_display is not None:
        changes["DISPLAY"] = spawn_display
    env = player_env(os.environ, **changes)
    from window_support import spawn_player
    player = spawn_player(env, root=runtime)
    titles = ("XMMS", "XMMS Equalizer", "XMMS Playlist")
    windows = []
    for title in titles:
        window = display.wait_for_window(title, attempts=100, delay=0.02)
        assert window, "missing window %r" % title
        windows.append(window)
    boxes = wait_settled_layout(display, windows)
    write_resource_manager(display, backup)
    return player, display, windows, boxes, runtime


def assert_flush_single_stack(main, eq, playlist):
    assert (main.x, main.y, main.width, main.height) == (20, 20, 275, 116)
    assert (eq.x, eq.y, eq.width, eq.height) == (
        20, main.y + main.height, 275, 116)
    assert (playlist.x, playlist.y, playlist.width, playlist.height) == (
        20, eq.y + eq.height, 300, 232)


def assert_flush_doubled_stack(main, eq, playlist):
    assert (main.x, main.y, main.width, main.height) == (20, 20, 550, 232)
    assert (eq.x, eq.y, eq.width, eq.height) == (
        20, main.y + main.height, 550, 232)
    assert (playlist.x, playlist.y, playlist.width, playlist.height) == (
        20, eq.y + eq.height, 600, 464)


def assert_flush_triple_stack(main, eq, playlist):
    assert (main.x, main.y, main.width, main.height) == (20, 20, 825, 348)
    assert (eq.x, eq.y, eq.width, eq.height) == (
        20, main.y + main.height, 825, 348)
    assert (playlist.x, playlist.y, playlist.width, playlist.height) == (
        20, eq.y + eq.height, 900, 696)


def assert_default_enlarged_stack(main, eq, playlist, scale):
    assert main.x != 20
    assert main.width == 275 * scale
    assert main.height == 116 * scale
    assert eq.x == main.x
    assert eq.y == main.y + main.height
    assert eq.width == 275 * scale
    assert eq.height == 116 * scale
    assert playlist.x == main.x
    assert playlist.y == eq.y + eq.height
    assert playlist.width == 550 * scale
    assert playlist.height == 232 * scale


def terminate(player):
    player.terminate()


def test_enlarge_toggle_from_single_baseline(tmp_path):
    if not xvfb_available():
        pytest.skip("Xvfb is not available")
    server = Xvfb("1280x1024x24")
    server.start()
    try:
        player, display, wins, boxes, _runtime = launch_and_measure(
            tmp_path, "single", SINGLE_CHAIN_CONFIG,
            display_name=server.display)
        try:
            check_no_x_errors()
            assert_flush_single_stack(*boxes)
            send_ctrl_d(display, wins[0])
            boxes = wait_settled_layout(display, wins)
            check_no_x_errors()
            assert_default_enlarged_stack(*boxes, 2)
            send_ctrl_d(display, wins[0])
            boxes = wait_settled_layout(display, wins)
            check_no_x_errors()
            assert_flush_single_stack(*boxes)
            terminate(player)
        finally:
            if player.alive():
                player.terminate()
            display.close()
    finally:
        server.stop()


def test_enlarge_toggle_from_double_baseline(tmp_path):
    if not xvfb_available():
        pytest.skip("Xvfb is not available")
    server = Xvfb("2560x1440x24")
    server.start()
    try:
        player, display, wins, boxes, _runtime = launch_and_measure(
            tmp_path, "double", VERTICAL_CHAIN_CONFIG, dpi="192",
            display_name=server.display)
        try:
            check_no_x_errors()
            assert_flush_doubled_stack(*boxes)
            send_ctrl_d(display, wins[0])
            boxes = wait_settled_layout(display, wins)
            check_no_x_errors()
            assert_default_enlarged_stack(*boxes, 3)
            send_ctrl_d(display, wins[0])
            boxes = wait_settled_layout(display, wins)
            check_no_x_errors()
            assert_flush_doubled_stack(*boxes)
            terminate(player)
        finally:
            if player.alive():
                player.terminate()
            display.close()
    finally:
        server.stop()


def test_triple_start_and_toggle_stay_flush(tmp_path):
    if not xvfb_available():
        pytest.skip("Xvfb is not available")
    server = Xvfb("2560x1440x24")
    server.start()
    try:
        player, display, wins, boxes, _runtime = launch_and_measure(
            tmp_path, "triple", TRIPLE_CHAIN_CONFIG,
            display_name=server.display)
        try:
            check_no_x_errors()
            assert_flush_triple_stack(*boxes)
            send_ctrl_d(display, wins[0])
            boxes = wait_settled_layout(display, wins)
            check_no_x_errors()
            assert_flush_triple_stack(*boxes)
            send_ctrl_d(display, wins[0])
            boxes = wait_settled_layout(display, wins)
            check_no_x_errors()
            assert_flush_triple_stack(*boxes)
            terminate(player)
        finally:
            if player.alive():
                player.terminate()
            display.close()
    finally:
        server.stop()


def drag_playlist_resize_grip(display, playlist_window):
    box = display.measure(playlist_window)
    assert box is not None
    display.pointer(box.x + box.width - 12, box.y + box.height - 12)
    display.button(True)
    display.pointer(box.x + box.width + 138, box.y + box.height + 75)
    time.sleep(0.3)
    display.button(False)
    time.sleep(0.2)


def test_playlist_drag_resize_at_triple_scale(tmp_path):
    if not xvfb_available():
        pytest.skip("Xvfb is not available")
    server = Xvfb("2560x1600x24")
    server.start()
    try:
        player, display, wins, boxes, _runtime = launch_and_measure(
            tmp_path, "resize", TRIPLE_CHAIN_CONFIG,
            display_name=server.display)
        try:
            check_no_x_errors()
            assert_flush_triple_stack(*boxes)
            drag_playlist_resize_grip(display, wins[2])
            boxes = wait_settled_layout(display, wins)
            check_no_x_errors()
            main_box, eq_box, playlist_box = boxes
            assert playlist_box.width == 1050
            assert playlist_box.height == 783
            assert playlist_box.x == 20
            assert playlist_box.y == eq_box.y + eq_box.height
            assert main_box.width == 825
            assert main_box.height == 348
            terminate(player)
        finally:
            if player.alive():
                player.terminate()
            display.close()
    finally:
        server.stop()
