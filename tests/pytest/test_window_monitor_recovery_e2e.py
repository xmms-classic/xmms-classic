"""Monitor recovery and placement metadata scenarios (ports test-window-monitor-recovery-e2e.c)."""
import os
import time

from window_support import (
    Box, CVR_IDX, EQ_IDX, MAIN_IDX, PL_IDX, assert_config_bool,
    assert_config_int, assert_config_string, assert_no_config_int,
    config_get, open_display, player_env, quit_cleanly, reg_find_windows,
    send_ctrl_d, spawn_player, wait_boxes, wait_stable, write_home_config,
)
from x11_support import Xvfb

BASE_CONFIG = (
    "[xmms]\n"
    "enabled_gplugins=libcoverviewerxp.so\n"
    "save_window_positions=TRUE\n"
    "snap_windows=FALSE\n"
    "snap_distance=10\n"
    "player_x=950\nplayer_y=764\nplayer_visible=TRUE\n"
    "equalizer_x=950\nequalizer_y=880\nequalizer_visible=TRUE\n"
    "playlist_x=40\nplaylist_y=40\n"
    "playlist_width=300\nplaylist_height=120\nplaylist_visible=TRUE\n"
    "skin_scale=1.0\nskin_autoscale=FALSE\n"
    "skin_enlarge=FALSE\nwindow_scale=1\n"
    "[coverviewerxp]\n"
    "coverviewerxp_default_applied=TRUE\n"
    "auto_hide=FALSE\n"
    "window_x=40\nwindow_y=700\n"
    "window_width=250\nwindow_height=230\n"
)


def expected_large():
    return [
        Box(950, 764, 275, 116),
        Box(950, 880, 275, 116),
        Box(40, 700, 250, 230),
        Box(40, 40, 300, 120),
    ]


def expected_small():
    return [
        Box(753, 477, 275, 116),
        Box(753, 593, 275, 116),
        Box(40, 580, 250, 230),
        Box(40, 40, 300, 120),
    ]


def reg_env(home, display_name=None):
    changes = {
        "HOME": str(home), "WAYLAND_DISPLAY": None,
        "XMMS_SOCKET_ABSTRACT": None, "XMMS_USER_DIR": None,
        "GDK_SCALE": None, "GDK_BACKEND": "x11", "GSK_RENDERER": "cairo",
    }
    if display_name is not None:
        changes["DISPLAY"] = display_name
    return player_env(os.environ, **changes)


def assert_recovered_intent(home):
    path = home / ".xmms" / "config"
    for section, key, value in (
        ("xmms", "player_x", 950), ("xmms", "player_y", 764),
        ("xmms", "player_recovery_x", 753), ("xmms", "player_recovery_y", 477),
        ("xmms", "equalizer_x", 950), ("xmms", "equalizer_y", 880),
        ("xmms", "equalizer_recovery_x", 753),
        ("xmms", "equalizer_recovery_y", 593),
        ("coverviewerxp", "window_x", 40), ("coverviewerxp", "window_y", 700),
        ("coverviewerxp", "window_recovery_x", 40),
        ("coverviewerxp", "window_recovery_y", 580),
    ):
        assert_config_int(path, section, key, value)


def assert_restored_intent(home):
    path = home / ".xmms" / "config"
    for section, key, value in (
        ("xmms", "player_x", 950), ("xmms", "player_y", 764),
        ("xmms", "equalizer_x", 950), ("xmms", "equalizer_y", 880),
        ("coverviewerxp", "window_x", 40), ("coverviewerxp", "window_y", 700),
    ):
        assert_config_int(path, section, key, value)
    for section, key in (
        ("xmms", "player_recovery_x"), ("xmms", "player_recovery_y"),
        ("xmms", "equalizer_recovery_x"), ("xmms", "equalizer_recovery_y"),
        ("coverviewerxp", "window_recovery_x"),
        ("coverviewerxp", "window_recovery_y"),
    ):
        assert_no_config_int(path, section, key)


def test_disconnect_reconnect_restores(tmp_path):
    home = tmp_path / "cycle"
    write_home_config(home, BASE_CONFIG)
    large = open_display()
    small_vfb = Xvfb("800x600x24")
    small = None
    try:
        assert large.width == 1280
        assert large.height == 1024
        want = expected_large()
        player = spawn_player(reg_env(home), root=home)
        try:
            wins = reg_find_windows(large)
            wait_boxes(large, wins, want)
            quit_cleanly(player)
        finally:
            if player.alive():
                player.terminate()
        path = home / ".xmms" / "config"
        assert_config_int(path, "xmms", "player_x", 950)
        assert_config_int(path, "xmms", "player_y", 764)
        assert_no_config_int(path, "xmms", "player_recovery_x")
        assert_config_bool(path, "xmms", "player_relative", True)
        assert_config_int(path, "xmms", "player_rel_x", 950)
        assert_config_int(path, "xmms", "player_rel_y", 764)
        assert_config_int(path, "xmms", "player_hint_x", 950)
        assert_config_int(path, "xmms", "player_hint_y", 764)
        assert_config_string(path, "xmms", "player_monitor", "screen")

        small_vfb.start()
        small = open_display(small_vfb.display)
        want = expected_small()
        player = spawn_player(reg_env(home, small_vfb.display), root=home)
        try:
            wins = reg_find_windows(small)
            wait_boxes(small, wins, want)
            quit_cleanly(player)
        finally:
            if player.alive():
                player.terminate()
        assert_recovered_intent(home)

        player = spawn_player(reg_env(home, small_vfb.display), root=home)
        try:
            wins = reg_find_windows(small)
            wait_boxes(small, wins, want)
            quit_cleanly(player)
        finally:
            if player.alive():
                player.terminate()
        assert_recovered_intent(home)

        want = expected_large()
        player = spawn_player(reg_env(home), root=home)
        try:
            wins = reg_find_windows(large)
            wait_boxes(large, wins, want)
            quit_cleanly(player)
        finally:
            if player.alive():
                player.terminate()
        assert_restored_intent(home)
    finally:
        if small:
            small.close()
        large.close()
        small_vfb.stop()


def drag_pointer(display, start, dx, dy):
    display.pointer(start.x + 20, start.y + 6)
    time.sleep(0.1)
    display.button(True)
    time.sleep(0.15)
    display.pointer(start.x + 20 + dx, start.y + 6 + dy)
    time.sleep(0.25)
    display.button(False)


def test_new_placement_supersedes(tmp_path):
    home = tmp_path / "move"
    write_home_config(home, BASE_CONFIG)
    large = open_display()
    small_vfb = Xvfb("800x600x24")
    small = None
    try:
        want = expected_large()
        player = spawn_player(reg_env(home), root=home)
        try:
            wins = reg_find_windows(large)
            wait_boxes(large, wins, want)
            quit_cleanly(player)
        finally:
            if player.alive():
                player.terminate()

        small_vfb.start()
        small = open_display(small_vfb.display)
        want = expected_small()
        player = spawn_player(reg_env(home, small_vfb.display), root=home)
        try:
            wins = reg_find_windows(small)
            wait_boxes(small, wins, want)
            drag_pointer(small, want[MAIN_IDX], 300 - 753, 300 - 477)
            moved = list(want)
            moved[MAIN_IDX] = Box(300, 300, 275, 116)
            moved[EQ_IDX] = Box(300, 416, 275, 116)
            wait_boxes(small, wins, moved)
            quit_cleanly(player)
        finally:
            if player.alive():
                player.terminate()
        path = home / ".xmms" / "config"
        assert_config_int(path, "xmms", "player_x", 300)
        assert_config_int(path, "xmms", "player_y", 300)
        assert_config_int(path, "xmms", "equalizer_x", 300)
        assert_config_int(path, "xmms", "equalizer_y", 416)
        assert_no_config_int(path, "xmms", "player_recovery_x")
        assert_no_config_int(path, "xmms", "equalizer_recovery_x")

        moved[PL_IDX] = Box(40, 40, 300, 120)
        moved[CVR_IDX] = Box(40, 700, 250, 230)
        player = spawn_player(reg_env(home), root=home)
        try:
            wins = reg_find_windows(large)
            wait_boxes(large, wins, moved)
            quit_cleanly(player)
        finally:
            if player.alive():
                player.terminate()
        assert_config_int(path, "xmms", "player_x", 300)
        assert_config_int(path, "xmms", "player_y", 300)
        assert_no_config_int(path, "xmms", "player_recovery_x")
        assert_config_int(path, "coverviewerxp", "window_x", 40)
        assert_config_int(path, "coverviewerxp", "window_y", 700)
    finally:
        if small:
            small.close()
        large.close()
        small_vfb.stop()


def test_metadata_relative_absolute(tmp_path):
    relative_config = (
        "[xmms]\n"
        "enabled_gplugins=libcoverviewerxp.so\n"
        "save_window_positions=TRUE\n"
        "snap_windows=FALSE\n"
        "player_x=200\nplayer_y=200\n"
        "player_visible=TRUE\n"
        "player_monitor=screen\n"
        "player_relative=TRUE\n"
        "player_rel_x=900\nplayer_rel_y=700\n"
        "player_hint_x=200\nplayer_hint_y=200\n"
        "equalizer_x=1000\nequalizer_y=40\nequalizer_visible=TRUE\n"
        "playlist_x=40\nplaylist_y=40\n"
        "playlist_width=300\nplaylist_height=120\nplaylist_visible=TRUE\n"
        "skin_scale=1.0\nskin_autoscale=FALSE\n"
        "skin_enlarge=FALSE\nwindow_scale=1\n"
        "[coverviewerxp]\n"
        "coverviewerxp_default_applied=TRUE\n"
        "window_x=40\nwindow_y=400\n"
        "window_width=250\nwindow_height=230\n"
    )
    absolute_config = (
        "[xmms]\n"
        "enabled_gplugins=libcoverviewerxp.so\n"
        "save_window_positions=TRUE\n"
        "snap_windows=FALSE\n"
        "player_x=200\nplayer_y=200\n"
        "player_visible=TRUE\n"
        "player_monitor=HDMI-9\n"
        "player_relative=TRUE\n"
        "player_rel_x=900\nplayer_rel_y=700\n"
        "player_hint_x=200\nplayer_hint_y=200\n"
        "equalizer_x=1000\nequalizer_y=40\nequalizer_visible=TRUE\n"
        "playlist_x=40\nplaylist_y=40\n"
        "playlist_width=300\nplaylist_height=120\nplaylist_visible=TRUE\n"
        "skin_scale=1.0\nskin_autoscale=FALSE\n"
        "skin_enlarge=FALSE\nwindow_scale=1\n"
        "[coverviewerxp]\n"
        "coverviewerxp_default_applied=TRUE\n"
        "window_x=40\nwindow_y=400\n"
        "window_width=250\nwindow_height=230\n"
    )
    home = tmp_path / "meta"
    display = open_display()
    try:
        write_home_config(home, relative_config)
        want = [
            Box(900, 700, 275, 116),
            Box(1000, 40, 275, 116),
            Box(40, 400, 250, 230),
            Box(40, 40, 300, 120),
        ]
        player = spawn_player(reg_env(home), root=home)
        try:
            wins = reg_find_windows(display)
            wait_boxes(display, wins, want)
            quit_cleanly(player)
        finally:
            if player.alive():
                player.terminate()
        path = home / ".xmms" / "config"
        assert_config_int(path, "xmms", "player_x", 900)
        assert_config_int(path, "xmms", "player_y", 700)
        assert_config_bool(path, "xmms", "player_relative", True)
        assert_config_int(path, "xmms", "player_rel_x", 900)
        assert_config_int(path, "xmms", "player_rel_y", 700)

        write_home_config(home, absolute_config)
        want[MAIN_IDX] = Box(200, 200, 275, 116)
        player = spawn_player(reg_env(home), root=home)
        try:
            wins = reg_find_windows(display)
            wait_boxes(display, wins, want)
            quit_cleanly(player)
        finally:
            if player.alive():
                player.terminate()
        assert_config_int(path, "xmms", "player_x", 200)
        assert_config_int(path, "xmms", "player_y", 200)
    finally:
        display.close()


def test_scale_toggle_recovery(tmp_path):
    home = tmp_path / "scale"
    write_home_config(home, BASE_CONFIG)
    large = open_display()
    small_vfb = Xvfb("800x600x24")
    small = None
    try:
        want = expected_large()
        player = spawn_player(reg_env(home), root=home)
        try:
            wins = reg_find_windows(large)
            wait_boxes(large, wins, want)
            quit_cleanly(player)
        finally:
            if player.alive():
                player.terminate()

        small_vfb.start()
        small = open_display(small_vfb.display)
        want = expected_small()
        player = spawn_player(reg_env(home, small_vfb.display), root=home)
        try:
            wins = reg_find_windows(small)
            wait_boxes(small, wins, want)
            send_ctrl_d(small, wins[MAIN_IDX])
            wait_stable(small, wins)
            quit_cleanly(player)
        finally:
            if player.alive():
                player.terminate()
        assert_recovered_intent(home)

        player = spawn_player(reg_env(home, small_vfb.display), root=home)
        try:
            wins = reg_find_windows(small)
            stable = wait_stable(small, wins)
            assert stable[MAIN_IDX].width == 550
            assert stable[MAIN_IDX].height == 232
            assert stable[EQ_IDX].width == 550
            assert stable[EQ_IDX].height == 232
            assert stable[EQ_IDX].x == stable[MAIN_IDX].x
            assert stable[EQ_IDX].y == (
                stable[MAIN_IDX].y + stable[MAIN_IDX].height)
            quit_cleanly(player)
        finally:
            if player.alive():
                player.terminate()
        path = home / ".xmms" / "config"
        for section, key, value in (
            ("xmms", "player_x", 950), ("xmms", "player_y", 764),
            ("xmms", "equalizer_x", 950), ("xmms", "equalizer_y", 996),
            ("coverviewerxp", "window_x", 40),
            ("coverviewerxp", "window_y", 700),
        ):
            assert_config_int(path, section, key, value)
        for section, key in (
            ("xmms", "player_recovery_x"),
            ("xmms", "equalizer_recovery_x"),
            ("coverviewerxp", "window_recovery_x"),
        ):
            assert config_get(path, section, key) is not None
    finally:
        if small:
            small.close()
        large.close()
        small_vfb.stop()


def test_preserves_intended_all_scales(tmp_path):
    display = open_display()
    try:
        for scale in (2, 3):
            home = tmp_path / ("scale-all-%d" % scale)
            eq_y = 100 + 116 * scale
            cover_y = 100 + 232 * scale
            config = (
                "[xmms]\n"
                "enabled_gplugins=libcoverviewerxp.so\n"
                "save_window_positions=TRUE\n"
                "snap_windows=FALSE\n"
                "snap_distance=10\n"
                "player_x=-800\nplayer_y=100\n"
                "player_visible=TRUE\n"
                "equalizer_x=-800\nequalizer_y=%d\n"
                "equalizer_visible=TRUE\n"
                "playlist_x=400\nplaylist_y=40\n"
                "playlist_width=300\nplaylist_height=120\n"
                "playlist_visible=TRUE\n"
                "skin_scale=%d.0\nskin_autoscale=FALSE\n"
                "skin_enlarge=FALSE\nwindow_scale=%d\n"
                "[coverviewerxp]\n"
                "coverviewerxp_default_applied=TRUE\n"
                "auto_hide=FALSE\n"
                "window_x=-800\nwindow_y=%d\n"
                "window_width=250\nwindow_height=230\n"
                % (eq_y, scale, scale, cover_y)
            )
            write_home_config(home, config)
            path = home / ".xmms" / "config"
            player = spawn_player(reg_env(home), root=home)
            try:
                wins = reg_find_windows(display)
                wait_stable(display, wins)
                quit_cleanly(player)
            finally:
                if player.alive():
                    player.terminate()
            for section, key, value in (
                ("xmms", "player_x", -800), ("xmms", "player_y", 100),
                ("xmms", "equalizer_x", -800), ("xmms", "equalizer_y", eq_y),
                ("coverviewerxp", "window_x", -800),
                ("coverviewerxp", "window_y", cover_y),
            ):
                assert_config_int(path, section, key, value)
            for section, key in (
                ("xmms", "player_recovery_x"),
                ("xmms", "equalizer_recovery_x"),
                ("coverviewerxp", "window_recovery_x"),
            ):
                assert config_get(path, section, key) is not None

            player = spawn_player(reg_env(home), root=home)
            try:
                wins = reg_find_windows(display)
                wait_stable(display, wins)
                quit_cleanly(player)
            finally:
                if player.alive():
                    player.terminate()
            for section, key, value in (
                ("xmms", "player_x", -800), ("xmms", "player_y", 100),
                ("xmms", "equalizer_x", -800), ("xmms", "equalizer_y", eq_y),
                ("coverviewerxp", "window_x", -800),
                ("coverviewerxp", "window_y", cover_y),
            ):
                assert_config_int(path, section, key, value)
    finally:
        display.close()
