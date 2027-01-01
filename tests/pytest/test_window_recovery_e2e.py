"""Bring-into-view recovery scenarios (ports test-window-recovery-e2e.c)."""
import os

from window_support import (
    CVR_IDX, EQ_IDX, MAIN_IDX, PL_IDX, assert_config_int,
    assert_no_config_int, check_no_x_errors, open_display, player_env,
    quit_cleanly, reg_find_windows, spawn_player, trigger_bring_into_view,
    wait_stable, write_home_config,
)


def reg_env(home):
    return player_env(
        os.environ, HOME=str(home), WAYLAND_DISPLAY=None,
        XMMS_SOCKET_ABSTRACT=None, XMMS_USER_DIR=None, GDK_SCALE=None,
        GDK_BACKEND="x11", GSK_RENDERER="cairo",
    )


def test_recovers_inaccessible(tmp_path):
    content = (
        "[xmms]\n"
        "enabled_gplugins=libcoverviewerxp.so\n"
        "save_window_positions=TRUE\n"
        "snap_windows=FALSE\n"
        "player_x=50\nplayer_y=60\nplayer_visible=TRUE\n"
        "equalizer_x=500\nequalizer_y=60\nequalizer_visible=TRUE\n"
        "playlist_x=1400\nplaylist_y=400\n"
        "playlist_width=400\nplaylist_height=260\n"
        "playlist_visible=TRUE\n"
        "skin_scale=1.0\nskin_autoscale=FALSE\n"
        "skin_enlarge=FALSE\nwindow_scale=1\n"
        "[coverviewerxp]\n"
        "coverviewerxp_default_applied=TRUE\n"
        "window_x=-500\nwindow_y=300\n"
        "window_width=300\nwindow_height=250\n"
    )
    home = tmp_path / "recovery"
    write_home_config(home, content)
    display = open_display()
    try:
        player = spawn_player(reg_env(home), root=home)
        try:
            wins = reg_find_windows(display)
            before = wait_stable(display, wins)
            assert before[MAIN_IDX].x == 50
            assert before[EQ_IDX].x == 500
            assert before[PL_IDX].x == 1248
            assert before[PL_IDX].width == 400
            assert before[PL_IDX].height == 260
            assert before[CVR_IDX].x == -229
            assert before[CVR_IDX].width == 300
            assert before[CVR_IDX].height == 250
            trigger_bring_into_view(display, wins[MAIN_IDX])
            after = wait_stable(display, wins)
            assert after[MAIN_IDX].x == before[MAIN_IDX].x
            assert after[MAIN_IDX].y == before[MAIN_IDX].y
            assert after[EQ_IDX].x == before[EQ_IDX].x
            assert after[EQ_IDX].y == before[EQ_IDX].y
            assert after[PL_IDX].width == 400
            assert after[PL_IDX].height == 260
            assert after[PL_IDX].x == 1248
            assert after[PL_IDX].y == 400
            assert after[CVR_IDX].width == 300
            assert after[CVR_IDX].height == 250
            assert after[CVR_IDX].x == -229
            assert after[CVR_IDX].y == 300
            quit_cleanly(player)
        finally:
            if player.alive():
                player.terminate()
        path = home / ".xmms" / "config"
        assert_config_int(path, "xmms", "playlist_x", 1400)
        assert_config_int(path, "xmms", "playlist_recovery_x", 1248)
        assert_config_int(path, "coverviewerxp", "window_x", -500)
        assert_config_int(path, "coverviewerxp", "window_recovery_x", -229)
        check_no_x_errors()
    finally:
        display.close()


def test_moves_docked_group(tmp_path):
    content = (
        "[xmms]\n"
        "enabled_gplugins=libcoverviewerxp.so\n"
        "save_window_positions=TRUE\n"
        "snap_windows=FALSE\n"
        "player_x=50\nplayer_y=-80\nplayer_visible=TRUE\n"
        "equalizer_x=50\nequalizer_y=36\nequalizer_visible=TRUE\n"
        "playlist_x=50\nplaylist_y=300\n"
        "playlist_width=550\nplaylist_height=232\n"
        "playlist_visible=TRUE\n"
        "skin_scale=1.0\nskin_autoscale=FALSE\n"
        "skin_enlarge=FALSE\nwindow_scale=1\n"
        "[coverviewerxp]\n"
        "coverviewerxp_default_applied=TRUE\n"
        "window_x=650\nwindow_y=60\n"
        "window_width=300\nwindow_height=250\n"
    )
    home = tmp_path / "group"
    write_home_config(home, content)
    display = open_display()
    try:
        player = spawn_player(reg_env(home), root=home)
        try:
            wins = reg_find_windows(display)
            before = wait_stable(display, wins)
            assert before[MAIN_IDX].y == -7
            assert before[EQ_IDX].y == 109
            trigger_bring_into_view(display, wins[MAIN_IDX])
            after = wait_stable(display, wins)
            assert after[MAIN_IDX].x == 50
            assert after[MAIN_IDX].y == -7
            assert after[EQ_IDX].x == 50
            assert after[EQ_IDX].y == 109
            assert after[PL_IDX].x == 50
            assert after[PL_IDX].y == 300
            assert after[CVR_IDX].x == 650
            assert after[CVR_IDX].y == 60
            quit_cleanly(player)
        finally:
            if player.alive():
                player.terminate()
        check_no_x_errors()
    finally:
        display.close()


def test_startup_restores_intended(tmp_path):
    content = (
        "[xmms]\n"
        "enabled_gplugins=libcoverviewerxp.so\n"
        "save_window_positions=TRUE\n"
        "snap_windows=FALSE\n"
        "player_x=50\nplayer_y=60\nplayer_visible=TRUE\n"
        "player_recovery_x=900\nplayer_recovery_y=900\n"
        "equalizer_x=500\nequalizer_y=60\nequalizer_visible=TRUE\n"
        "playlist_x=1400\nplaylist_y=400\n"
        "playlist_recovery_x=600\nplaylist_recovery_y=700\n"
        "playlist_width=400\nplaylist_height=260\n"
        "playlist_visible=TRUE\n"
        "skin_scale=1.0\nskin_autoscale=FALSE\n"
        "skin_enlarge=FALSE\nwindow_scale=1\n"
        "[coverviewerxp]\n"
        "coverviewerxp_default_applied=TRUE\n"
        "window_x=650\nwindow_y=300\n"
        "window_width=300\nwindow_height=250\n"
    )
    home = tmp_path / "restore"
    write_home_config(home, content)
    display = open_display()
    try:
        player = spawn_player(reg_env(home), root=home)
        try:
            wins = reg_find_windows(display)
            boxes = wait_stable(display, wins)
            assert boxes[MAIN_IDX].x == 50
            assert boxes[MAIN_IDX].y == 60
            assert boxes[PL_IDX].x == 600
            assert boxes[PL_IDX].y == 700
            assert boxes[PL_IDX].width == 400
            assert boxes[PL_IDX].height == 260
            quit_cleanly(player)
        finally:
            if player.alive():
                player.terminate()
        path = home / ".xmms" / "config"
        assert_no_config_int(path, "xmms", "player_recovery_x")
        assert_config_int(path, "xmms", "player_x", 50)
        assert_config_int(path, "xmms", "playlist_recovery_x", 600)
        assert_config_int(path, "xmms", "playlist_x", 1400)
        check_no_x_errors()
    finally:
        display.close()
