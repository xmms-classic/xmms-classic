"""First-run placement cancellation scenarios (ports test-placement-cancel-e2e.c)."""
import time

import pytest

from window_support import (
    Box, CVR_IDX, EQ_IDX, MAIN_IDX, PL_IDX, assert_config_int,
    check_no_x_errors, open_display, quit_cleanly, reg_find_windows,
    send_ctrl_d, spawn_isolated_player, ui_case_set_representative,
    wait_stable_box, write_config_text,
)

FULL_ONLY = {
    "test_upgrade_resize_cancels_placement",
    "test_upgrade_shade_cancels_placement",
    "test_upgrade_scale_cancels_placement",
    "test_upgrade_fullscreen_cancels_placement",
    "test_upgrade_playback_does_not_cancel",
    "test_upgrade_maximize_cancels_placement",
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


def upgrade_config():
    return (
        "[xmms]\n"
        "save_window_positions=TRUE\n"
        "window_scale=1\ndoublesize=FALSE\n"
        "skin_autoscale=FALSE\nskin_enlarge=FALSE\nskin_scale=1.0\n"
        "snap_windows=FALSE\n"
        "player_visible=TRUE\nplayer_x=450\nplayer_y=90\n"
        "equalizer_visible=TRUE\nequalizer_x=450\nequalizer_y=206\n"
        "playlist_visible=TRUE\nplaylist_x=450\nplaylist_y=322\n"
        "playlist_width=550\nplaylist_height=232\n"
        "[coverviewerxp]\ncoverviewerxp_default_applied=FALSE\n"
    )


def click_at(display, x, y):
    display.pointer(x, y)
    display.button(True)
    display.button(False)


def wait_window(display, window):
    return wait_stable_box(display, window, stable_needed=4, attempts=500,
                           delay=0.005)


def assert_box(display, window, want):
    got = display.measure(window)
    assert got == want, "got %r want %r" % (got, want)


def test_first_run_drag_cancels_pending_layout(tmp_path):
    root = tmp_path / "fresh-drag"
    display = open_display()
    try:
        player = spawn_isolated_player(root)
        try:
            wins = reg_find_windows(display)
            before = display.measure(wins[PL_IDX])
            assert before is not None
            display.pointer(before.x + 60, before.y + 6)
            display.button(True)
            display.pointer(before.x + 100, before.y + 36)
            time.sleep(0.12)
            display.button(False)
            moved = wait_window(display, wins[PL_IDX])
            assert moved.x == before.x + 40
            assert moved.y == before.y + 30
            time.sleep(0.6)
            final = wait_window(display, wins[PL_IDX])
            assert final == moved
            quit_cleanly(player)
        finally:
            if player.alive():
                player.terminate()
    finally:
        display.close()


def test_upgrade_drag_cancels_placement(tmp_path):
    root = tmp_path / "drag"
    user_dir = root / "profile"
    write_config_text(user_dir, upgrade_config())
    display = open_display()
    try:
        player = spawn_isolated_player(root, user_dir)
        try:
            wins = reg_find_windows(display)
            start = wait_window(display, wins[CVR_IDX])
            assert start.w == 360
            assert start.h == 360
            display.pointer(start.x + 80, start.y + 10)
            display.button(True)
            time.sleep(0.25)
            held = wait_window(display, wins[CVR_IDX])
            assert held == start
            display.pointer(start.x + 120, start.y + 40)
            time.sleep(0.15)
            display.button(False)
            moved = wait_window(display, wins[CVR_IDX])
            assert moved.x == start.x + 40
            assert moved.y == start.y + 30
            assert moved.w == 360
            assert moved.h == 360
            time.sleep(0.7)
            final = wait_window(display, wins[CVR_IDX])
            assert final == moved
            quit_cleanly(player)
        finally:
            if player.alive():
                player.terminate()
    finally:
        display.close()


def test_upgrade_resize_cancels_placement(tmp_path):
    root = tmp_path / "resize"
    user_dir = root / "profile"
    write_config_text(user_dir, upgrade_config())
    display = open_display()
    try:
        player = spawn_isolated_player(root, user_dir)
        try:
            wins = reg_find_windows(display)
            start = wait_window(display, wins[CVR_IDX])
            assert start.w == 360
            display.pointer(start.x + start.w - 5, start.y + start.h - 5)
            display.button(True)
            time.sleep(0.25)
            held = wait_window(display, wins[CVR_IDX])
            assert_box(display, wins[CVR_IDX], start)
            assert held == start
            display.pointer(start.x + start.w + 25, start.y + start.h + 24)
            time.sleep(0.1)
            display.button(False)
            resized = wait_window(display, wins[CVR_IDX])
            assert resized.x == start.x
            assert resized.y == start.y
            assert resized.w > start.w
            assert resized.h > start.h
            time.sleep(0.7)
            final = wait_window(display, wins[CVR_IDX])
            assert final == resized
            quit_cleanly(player)
        finally:
            if player.alive():
                player.terminate()
    finally:
        display.close()


def test_upgrade_shade_cancels_placement(tmp_path):
    root = tmp_path / "shade"
    user_dir = root / "profile"
    write_config_text(user_dir, upgrade_config())
    display = open_display()
    try:
        player = spawn_isolated_player(root, user_dir)
        try:
            wins = reg_find_windows(display)
            main_start = wait_window(display, wins[MAIN_IDX])
            cvr_start = wait_window(display, wins[CVR_IDX])
            click_at(display, main_start.x + 258, main_start.y + 7)
            time.sleep(0.7)
            main_start = wait_window(display, wins[MAIN_IDX])
            assert main_start.h == 14
            cvr_final = wait_window(display, wins[CVR_IDX])
            assert cvr_final == cvr_start
            quit_cleanly(player)
        finally:
            if player.alive():
                player.terminate()
    finally:
        display.close()


def test_upgrade_scale_cancels_placement(tmp_path):
    root = tmp_path / "scale"
    user_dir = root / "profile"
    write_config_text(user_dir, upgrade_config())
    display = open_display()
    try:
        player = spawn_isolated_player(root, user_dir)
        try:
            wins = reg_find_windows(display)
            send_ctrl_d(display, wins[MAIN_IDX])
            main_box = None
            for _ in range(100):
                main_box = display.measure(wins[MAIN_IDX])
                if main_box is not None and main_box.w == 550:
                    break
                time.sleep(0.01)
            assert main_box is not None and main_box.w == 550
            cvr_scaled = wait_window(display, wins[CVR_IDX])
            assert cvr_scaled.w == 550
            assert cvr_scaled.h == 464
            time.sleep(0.7)
            cvr_final = wait_window(display, wins[CVR_IDX])
            assert cvr_final == cvr_scaled
            quit_cleanly(player)
        finally:
            if player.alive():
                player.terminate()
    finally:
        display.close()


def test_upgrade_playback_does_not_cancel(tmp_path):
    root = tmp_path / "play"
    user_dir = root / "profile"
    write_config_text(user_dir, upgrade_config())
    display = open_display()
    try:
        player = spawn_isolated_player(root, user_dir)
        try:
            wins = reg_find_windows(display)
            start = wait_window(display, wins[CVR_IDX])
            assert start.w == 360
            click_at(display, start.x + 40, start.y + start.h - 22)
            placed = None
            for _ in range(200):
                placed = display.measure(wins[CVR_IDX])
                if placed is not None and placed.w == 275 and placed.h == 232:
                    break
                time.sleep(0.01)
            assert placed is not None
            assert placed.w == 275
            assert placed.h == 232
            quit_cleanly(player)
        finally:
            if player.alive():
                player.terminate()
        check_no_x_errors()
    finally:
        display.close()


def test_upgrade_maximize_cancels_placement(tmp_path):
    root = tmp_path / "max"
    user_dir = root / "profile"
    write_config_text(user_dir, upgrade_config())
    display = open_display()
    try:
        player = spawn_isolated_player(root, user_dir)
        try:
            wins = reg_find_windows(display)
            start = wait_window(display, wins[CVR_IDX])
            click_at(display, start.x + start.w - 15, start.y + 6)
            time.sleep(0.7)
            path = user_dir / "config"
            assert_config_int(path, "coverviewerxp", "window_width", 360)
            assert_config_int(path, "coverviewerxp", "window_height", 360)
            quit_cleanly(player)
        finally:
            if player.alive():
                player.terminate()
    finally:
        display.close()


def test_upgrade_fullscreen_cancels_placement(tmp_path):
    root = tmp_path / "full"
    user_dir = root / "profile"
    write_config_text(user_dir, upgrade_config())
    display = open_display()
    try:
        player = spawn_isolated_player(root, user_dir)
        try:
            wins = reg_find_windows(display)
            start = wait_window(display, wins[CVR_IDX])
            assert start.w == 360
            assert start.h == 360
            click_at(display, start.x + 80, start.y + start.h // 2)
            display.set_input_focus(wins[CVR_IDX])
            display.key(0x66, True, sync=False)
            display.key(0x66, False, sync=False)
            display.sync(False)
            time.sleep(0.7)
            final = wait_window(display, wins[CVR_IDX])
            assert final == start
            quit_cleanly(player)
        finally:
            if player.alive():
                player.terminate()
    finally:
        display.close()


_apply_case_set()
