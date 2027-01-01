"""Startup scale history and resnap scenarios (ports test-window-startup-scale-e2e.c)."""
import os

import pytest

from window_support import (
    Box, CVR_IDX, EQ_IDX, MAIN_IDX, PL_IDX, assert_config_int,
    assert_no_config_int, open_display, player_env, quit_cleanly,
    reg_find_windows, spawn_player, wait_boxes, wait_stable, write_home_config,
)
from x11_support import Xvfb


def reg_env(home, display_name=None):
    changes = {
        "HOME": str(home), "WAYLAND_DISPLAY": None,
        "XMMS_SOCKET_ABSTRACT": None, "XMMS_USER_DIR": None,
        "GDK_SCALE": None, "GDK_BACKEND": "x11", "GSK_RENDERER": "cairo",
    }
    if display_name is not None:
        changes["DISPLAY"] = display_name
    return player_env(os.environ, **changes)


def test_without_scale_history(tmp_path):
    config = (
        "[xmms]\n"
        "enabled_gplugins=libcoverviewerxp.so\n"
        "save_window_positions=TRUE\n"
        "snap_windows=FALSE\n"
        "snap_distance=10\n"
        "player_x=40\nplayer_y=40\nplayer_visible=TRUE\n"
        "equalizer_x=40\nequalizer_y=156\nequalizer_visible=TRUE\n"
        "playlist_x=40\nplaylist_y=480\n"
        "playlist_width=300\nplaylist_height=120\n"
        "playlist_visible=TRUE\n"
        "skin_scale=2.0\nskin_autoscale=FALSE\n"
        "skin_enlarge=FALSE\n"
        "[coverviewerxp]\n"
        "coverviewerxp_default_applied=TRUE\n"
        "auto_hide=FALSE\n"
        "window_x=700\nwindow_y=40\n"
        "window_width=250\nwindow_height=230\n"
    )
    home = tmp_path / "no-scale-history"
    write_home_config(home, config)
    display = open_display()
    try:
        player = spawn_player(reg_env(home), root=home)
        try:
            wins = reg_find_windows(display)
            wait_stable(display, wins)
            quit_cleanly(player)
        finally:
            if player.alive():
                player.terminate()
        path = home / ".xmms" / "config"
        for key, value in (
            ("player_x", 40), ("player_y", 40),
            ("equalizer_x", 40), ("equalizer_y", 156),
            ("playlist_x", 40), ("playlist_y", 480),
        ):
            assert_config_int(path, "xmms", key, value)
        assert_config_int(path, "coverviewerxp", "window_x", 700)
        assert_config_int(path, "coverviewerxp", "window_y", 40)
    finally:
        display.close()


def test_known_scale_resnaps_cover(tmp_path):
    config = (
        "[xmms]\n"
        "enabled_gplugins=libcoverviewerxp.so\n"
        "save_window_positions=TRUE\n"
        "snap_windows=FALSE\n"
        "snap_distance=10\n"
        "player_x=20\nplayer_y=20\nplayer_visible=TRUE\n"
        "equalizer_x=20\nequalizer_y=136\nequalizer_visible=TRUE\n"
        "playlist_x=600\nplaylist_y=700\n"
        "playlist_width=275\nplaylist_height=116\n"
        "playlist_visible=TRUE\n"
        "skin_scale=2.0\nskin_autoscale=FALSE\n"
        "skin_enlarge=FALSE\nwindow_scale=1\n"
        "[coverviewerxp]\n"
        "coverviewerxp_default_applied=TRUE\n"
        "auto_hide=FALSE\n"
        "window_x=295\nwindow_y=20\n"
        "window_width=275\nwindow_height=232\n"
    )
    home = tmp_path / "resnap-cover"
    write_home_config(home, config)
    display = open_display()
    try:
        player = spawn_player(reg_env(home), root=home)
        try:
            wins = reg_find_windows(display)
            want = [
                Box(20, 20, 550, 232),
                Box(20, 252, 550, 232),
                Box(570, 20, 550, 464),
                Box(600, 700, 550, 232),
            ]
            wait_boxes(display, wins, want)
            quit_cleanly(player)
        finally:
            if player.alive():
                player.terminate()
        path = home / ".xmms" / "config"
        for key, value in (
            ("player_x", 20), ("player_y", 20),
            ("equalizer_x", 20), ("equalizer_y", 252),
        ):
            assert_config_int(path, "xmms", key, value)
        assert_config_int(path, "coverviewerxp", "window_x", 570)
        assert_config_int(path, "coverviewerxp", "window_y", 20)
    finally:
        display.close()


def test_reconnect_all_scales(tmp_path):
    cases = [
        (2, 1600, 1200, 800, 600, 900, 700, 900, 20),
        (3, 2560, 1600, 1280, 1024, 1600, 700, 1600, 20),
    ]
    for index, (scale, large_w, large_h, small_w, small_h,
                px, py, cx, cy) in enumerate(cases):
        eq_y = py + 116 * scale
        config = (
            "[xmms]\n"
            "enabled_gplugins=libcoverviewerxp.so\n"
            "save_window_positions=TRUE\n"
            "snap_windows=FALSE\n"
            "snap_distance=10\n"
            "player_x=%d\nplayer_y=%d\nplayer_visible=TRUE\n"
            "equalizer_x=%d\nequalizer_y=%d\n"
            "equalizer_visible=TRUE\n"
            "playlist_x=40\nplaylist_y=40\n"
            "playlist_width=275\nplaylist_height=116\n"
            "playlist_visible=TRUE\n"
            "skin_scale=%d.0\nskin_autoscale=FALSE\n"
            "skin_enlarge=FALSE\nwindow_scale=%d\n"
            "[coverviewerxp]\n"
            "coverviewerxp_default_applied=TRUE\n"
            "auto_hide=FALSE\n"
            "window_x=%d\nwindow_y=%d\n"
            "window_width=250\nwindow_height=230\n"
            % (px, py, px, eq_y, scale, scale, cx, cy)
        )
        home = tmp_path / ("reconnect-%d" % index)
        write_home_config(home, config)
        large = Xvfb("%dx%dx24" % (large_w, large_h))
        small = Xvfb("%dx%dx24" % (small_w, small_h))
        large.start()
        small.start()
        large_display = small_display = None
        try:
            large_display = open_display(large.display)
            small_display = open_display(small.display)
            want = [
                Box(px, py, 275 * scale, 116 * scale),
                Box(px, eq_y, 275 * scale, 116 * scale),
                Box(cx, cy, 250 * scale, 230 * scale),
                Box(40, 40, 275 * scale, 116 * scale),
            ]
            path = home / ".xmms" / "config"

            player = spawn_player(reg_env(home, large.display), root=home)
            try:
                wins = reg_find_windows(large_display)
                wait_boxes(large_display, wins, want)
                quit_cleanly(player)
            finally:
                if player.alive():
                    player.terminate()

            player = spawn_player(reg_env(home, small.display), root=home)
            try:
                wins = reg_find_windows(small_display)
                wait_stable(small_display, wins)
                quit_cleanly(player)
            finally:
                if player.alive():
                    player.terminate()
            for key, value in (
                ("player_x", px), ("player_y", py),
                ("equalizer_x", px), ("equalizer_y", eq_y),
            ):
                assert_config_int(path, "xmms", key, value)
            assert_config_int(path, "coverviewerxp", "window_x", cx)
            assert_config_int(path, "coverviewerxp", "window_y", cy)
            from window_support import config_get
            for section, key in (
                ("xmms", "player_recovery_x"),
                ("xmms", "equalizer_recovery_x"),
                ("coverviewerxp", "window_recovery_x"),
            ):
                assert config_get(path, section, key) is not None, (
                    "%s.%s recovery key recorded" % (section, key)
                )

            player = spawn_player(reg_env(home, small.display), root=home)
            try:
                wins = reg_find_windows(small_display)
                wait_stable(small_display, wins)
                quit_cleanly(player)
            finally:
                if player.alive():
                    player.terminate()
            assert_config_int(path, "xmms", "player_x", px)
            assert_config_int(path, "xmms", "player_y", py)

            player = spawn_player(reg_env(home, large.display), root=home)
            try:
                wins = reg_find_windows(large_display)
                wait_boxes(large_display, wins, want)
                quit_cleanly(player)
            finally:
                if player.alive():
                    player.terminate()
            assert_config_int(path, "xmms", "player_x", px)
            assert_config_int(path, "xmms", "player_y", py)
            assert_no_config_int(path, "xmms", "player_recovery_x")
            assert_no_config_int(path, "xmms", "equalizer_recovery_x")
            assert_no_config_int(path, "coverviewerxp", "window_recovery_x")
        finally:
            if large_display:
                large_display.close()
            if small_display:
                small_display.close()
            small.stop()
            large.stop()


def test_resnap_unlinked_eq_shade(tmp_path):
    config = (
        "[xmms]\n"
        "enabled_gplugins=libcoverviewerxp.so\n"
        "save_window_positions=TRUE\n"
        "snap_windows=FALSE\n"
        "snap_distance=10\n"
        "player_x=20\nplayer_y=136\nplayer_visible=TRUE\n"
        "player_shaded=TRUE\n"
        "equalizer_x=20\nequalizer_y=20\nequalizer_visible=TRUE\n"
        "eq_doublesize_linked=FALSE\n"
        "playlist_x=700\nplaylist_y=700\n"
        "playlist_width=275\nplaylist_height=116\n"
        "playlist_visible=TRUE\n"
        "skin_scale=2.0\nskin_autoscale=FALSE\n"
        "skin_enlarge=FALSE\nwindow_scale=1\n"
        "[coverviewerxp]\n"
        "coverviewerxp_default_applied=TRUE\n"
        "auto_hide=FALSE\n"
        "window_x=700\nwindow_y=200\n"
        "window_width=250\nwindow_height=230\n"
    )
    home = tmp_path / "resnap-unlinked"
    write_home_config(home, config)
    display = open_display()
    try:
        player = spawn_player(reg_env(home), root=home)
        try:
            wins = reg_find_windows(display)
            want = [
                Box(20, 136, 550, 28),
                Box(20, 20, 275, 116),
                Box(700, 200, 500, 460),
                Box(700, 700, 550, 232),
            ]
            wait_boxes(display, wins, want)
            quit_cleanly(player)
        finally:
            if player.alive():
                player.terminate()
        path = home / ".xmms" / "config"
        for key, value in (
            ("player_x", 20), ("player_y", 136),
            ("equalizer_x", 20), ("equalizer_y", 20),
        ):
            assert_config_int(path, "xmms", key, value)
    finally:
        display.close()
