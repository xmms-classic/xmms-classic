"""Recovery behavior scenarios (ports test-window-recovery-behavior-e2e.c)."""
import os
import time

from window_support import (
    CVR_IDX, EQ_IDX, MAIN_IDX, PL_IDX, assert_config_int,
    assert_no_config_int, check_no_x_errors, open_display, player_env,
    quit_cleanly, reg_find_windows, spawn_player, trigger_bring_into_view,
    wait_stable, wait_stable_box, write_home_config,
)


def reg_env(home):
    return player_env(
        os.environ, HOME=str(home), WAYLAND_DISPLAY=None,
        XMMS_SOCKET_ABSTRACT=None, XMMS_USER_DIR=None, GDK_SCALE=None,
        GDK_BACKEND="x11", GSK_RENDERER="cairo",
    )


def launch_windows(display, home):
    player = spawn_player(reg_env(home), root=home)
    wins = reg_find_windows(display)
    boxes = wait_stable(display, wins)
    return player, wins, boxes


def drag_from_to(display, window, start, grab_x, grab_y, to_x, to_y):
    display.pointer(start.x + grab_x, start.y + grab_y)
    display.button(True)
    time.sleep(0.1)
    display.pointer(to_x, to_y)
    time.sleep(0.15)
    display.button(False)
    return wait_stable_box(display, window, stable_needed=8, attempts=500,
                           delay=0.02)


def test_offscreen_drag_command_restart(tmp_path):
    base_config = (
        "[xmms]\n"
        "enabled_gplugins=libcoverviewerxp.so\n"
        "save_window_positions=TRUE\n"
        "snap_windows=FALSE\n"
        "player_x=20\nplayer_y=20\nplayer_visible=TRUE\n"
        "equalizer_x=20\nequalizer_y=136\nequalizer_visible=TRUE\n"
        "playlist_x=600\nplaylist_y=200\n"
        "playlist_width=400\nplaylist_height=260\n"
        "playlist_visible=TRUE\n"
        "skin_scale=1.0\nskin_autoscale=FALSE\n"
        "skin_enlarge=FALSE\nwindow_scale=1\n"
        "[coverviewerxp]\n"
        "coverviewerxp_default_applied=TRUE\n"
        "window_x=900\nwindow_y=500\n"
        "window_width=240\nwindow_height=250\n"
    )
    home = tmp_path / "drag"
    write_home_config(home, base_config)
    display = open_display()
    try:
        screen_w = display.width
        player, wins, boxes = launch_windows(display, home)
        before_x = boxes[PL_IDX].x
        dragged = drag_from_to(
            display, wins[PL_IDX], boxes[PL_IDX], 20, 6,
            screen_w - 1, boxes[PL_IDX].y + 6,
        )
        assert dragged.x > screen_w - 32
        assert dragged.width == 400
        time.sleep(0.5)
        after = display.measure(wins[PL_IDX])
        assert after is not None
        assert after.x == dragged.x
        assert after.y == dragged.y
        trigger_bring_into_view(display, wins[MAIN_IDX])
        boxes = wait_stable(display, wins)
        recovery_x = screen_w - 32
        assert boxes[PL_IDX].x == recovery_x
        assert boxes[PL_IDX].y == dragged.y
        quit_cleanly(player)
        path = home / ".xmms" / "config"
        assert_config_int(path, "xmms", "playlist_x", dragged.x)
        assert_config_int(path, "xmms", "playlist_y", dragged.y)
        assert_config_int(path, "xmms", "playlist_recovery_x", recovery_x)
        assert dragged.x != before_x
        player, wins, boxes = launch_windows(display, home)
        assert boxes[PL_IDX].x == recovery_x
        assert boxes[PL_IDX].y == dragged.y
        assert boxes[PL_IDX].width == 400
        quit_cleanly(player)
        assert_config_int(path, "xmms", "playlist_x", dragged.x)
        assert_config_int(path, "xmms", "playlist_recovery_x", recovery_x)
        check_no_x_errors()
    finally:
        display.close()


def test_move_records_intended(tmp_path):
    content = (
        "[xmms]\n"
        "enabled_gplugins=libcoverviewerxp.so\n"
        "save_window_positions=TRUE\n"
        "snap_windows=FALSE\n"
        "player_x=20\nplayer_y=20\nplayer_visible=TRUE\n"
        "equalizer_x=20\nequalizer_y=136\nequalizer_visible=TRUE\n"
        "playlist_x=1400\nplaylist_y=400\n"
        "playlist_width=400\nplaylist_height=260\n"
        "playlist_visible=TRUE\n"
        "skin_scale=1.0\nskin_autoscale=FALSE\n"
        "skin_enlarge=FALSE\nwindow_scale=1\n"
        "[coverviewerxp]\n"
        "coverviewerxp_default_applied=TRUE\n"
        "window_x=900\nwindow_y=500\n"
        "window_width=240\nwindow_height=250\n"
    )
    home = tmp_path / "move"
    write_home_config(home, content)
    display = open_display()
    try:
        player, wins, boxes = launch_windows(display, home)
        assert boxes[PL_IDX].x == 1248
        trigger_bring_into_view(display, wins[MAIN_IDX])
        boxes = wait_stable(display, wins)
        moved = drag_from_to(
            display, wins[PL_IDX], boxes[PL_IDX], 20, 6,
            boxes[PL_IDX].x + 20 - 300, boxes[PL_IDX].y + 6 - 100,
        )
        assert moved.x == boxes[PL_IDX].x - 300
        assert moved.y == boxes[PL_IDX].y - 100
        quit_cleanly(player)
        path = home / ".xmms" / "config"
        assert_config_int(path, "xmms", "playlist_x", moved.x)
        assert_config_int(path, "xmms", "playlist_y", moved.y)
        assert_no_config_int(path, "xmms", "playlist_recovery_x")
        player, wins, boxes = launch_windows(display, home)
        assert boxes[PL_IDX].x == moved.x
        assert boxes[PL_IDX].y == moved.y
        quit_cleanly(player)
        check_no_x_errors()
    finally:
        display.close()


def test_resize_preserves_intended(tmp_path):
    content = (
        "[xmms]\n"
        "enabled_gplugins=libcoverviewerxp.so\n"
        "save_window_positions=TRUE\n"
        "snap_windows=FALSE\n"
        "player_x=20\nplayer_y=20\nplayer_visible=TRUE\n"
        "equalizer_x=20\nequalizer_y=136\nequalizer_visible=TRUE\n"
        "playlist_x=600\nplaylist_y=-200\n"
        "playlist_width=400\nplaylist_height=260\n"
        "playlist_visible=TRUE\n"
        "skin_scale=1.0\nskin_autoscale=FALSE\n"
        "skin_enlarge=FALSE\nwindow_scale=1\n"
        "[coverviewerxp]\n"
        "coverviewerxp_default_applied=TRUE\n"
        "window_x=900\nwindow_y=500\n"
        "window_width=240\nwindow_height=250\n"
    )
    home = tmp_path / "resize"
    write_home_config(home, content)
    display = open_display()
    try:
        player, wins, boxes = launch_windows(display, home)
        assert boxes[PL_IDX].y == -7
        display.pointer(boxes[PL_IDX].x + 20, boxes[PL_IDX].y + 6)
        display.button(True)
        time.sleep(0.1)
        display.button(False)
        boxes[PL_IDX] = wait_stable_box(
            display, wins[PL_IDX], stable_needed=8, attempts=500, delay=0.02)
        assert boxes[PL_IDX].y == -7
        grip_x = boxes[PL_IDX].x + boxes[PL_IDX].width - 10
        grip_y = boxes[PL_IDX].y + boxes[PL_IDX].height - 10
        resized = drag_from_to(
            display, wins[PL_IDX], boxes[PL_IDX],
            boxes[PL_IDX].width - 10, boxes[PL_IDX].height - 10,
            grip_x + 50, grip_y + 30,
        )
        assert resized.width > 400
        assert resized.height > 260
        quit_cleanly(player)
        path = home / ".xmms" / "config"
        assert_config_int(path, "xmms", "playlist_x", 600)
        assert_config_int(path, "xmms", "playlist_y", -200)
        assert_config_int(path, "xmms", "playlist_width", resized.width)
        assert_config_int(path, "xmms", "playlist_height", resized.height)
        player, wins, boxes = launch_windows(display, home)
        assert boxes[PL_IDX].x == 600
        assert boxes[PL_IDX].y == -7
        assert boxes[PL_IDX].width == resized.width
        assert boxes[PL_IDX].height == resized.height
        quit_cleanly(player)
        assert_config_int(path, "xmms", "playlist_y", -200)
        check_no_x_errors()
    finally:
        display.close()
