"""Playlist editor popup hold, highlight and selection (xmms-classic-tzkp.3.7).

Ports tests/test-popup-interaction.c: holding the playlist SUB button opens
a skinned popup at the requested spot, Escape and right click dismiss it
without clearing tracks, pointer movement over a partly covered popup
moves the highlight, and releasing on SUB_ALL clears the playlist. Runs
with and without the mini window manager and at window scale 2.

TAP paths: /popup/interaction/highlight/and/select/with/wm,
/popup/interaction/highlight/and/select/wm/less and
/popup/interaction/highlight/and/select/scale2.
"""
import os
import time

import pytest

from x11_support import (
    X11, classic_binary, launch_mini_wm, pixel_diffs, reset_x_errors,
    spawn, terminate_process, write_config, write_playlist, x_error_count,
)

PLAYLIST_ENTRIES = 40
SUB_POPUP_ITEMS = 4
SUB_POPUP_WIDTH = 25
SUB_POPUP_HEIGHT = SUB_POPUP_ITEMS * 18
SUB_BUTTON_LOGICAL_X = 53
SUB_ITEM1_LOGICAL_Y = 27
POPUP_WAIT_ATTEMPTS = 100
HIGHLIGHT_DIFF_THRESHOLD = 50
PLAYLIST_CLEAR_DIFF_THRESHOLD = 500
WINDOW_WAIT_DELAY = 0.02
CONFIG = (
    "[xmms]\n"
    "player_x=20\n"
    "player_y=20\n"
    "playlist_x=20\n"
    "playlist_y=252\n"
    "playlist_width=300\n"
    "playlist_height=232\n"
    "playlist_visible=TRUE\n"
    "equalizer_visible=FALSE\n"
    "skin_autoscale=FALSE\n"
)


def spawn_player(display, runtime, log_path, scale):
    env = dict(os.environ)
    env.pop("XDG_CURRENT_DESKTOP", None)
    env.pop("XMMS_USER_DIR", None)
    env.pop("XMMS_SOCKET_ABSTRACT", None)
    env.update({
        "GTK_USE_PORTAL": "0",
        "GDK_DEBUG": "no-portals",
        "GSK_RENDERER": "cairo",
        "DISPLAY": display,
        "HOME": str(runtime),
        "TMPDIR": str(runtime),
    })
    config = (
        CONFIG
        + "skin_scale=%d.0\nwindow_scale=%d\nskin_enlarge=FALSE\n"
        % (scale, scale)
    )
    write_config(runtime, config)
    write_playlist(runtime, PLAYLIST_ENTRIES)
    return spawn([classic_binary()], runtime, log_path, env)


def find_new_popup(x, before, width, height):
    for window in x.root_children():
        if window in before:
            continue
        attributes = x.attrs(window)
        if not attributes or attributes.map_state != 2:
            continue
        if abs(attributes.width - width) > 2:
            continue
        if abs(attributes.height - height) > 2:
            continue
        return window
    return 0


def wait_for_popup(x, before, scale):
    for _ in range(POPUP_WAIT_ATTEMPTS):
        popup = find_new_popup(
            x, before, SUB_POPUP_WIDTH * scale, SUB_POPUP_HEIGHT * scale
        )
        if popup:
            return popup
        time.sleep(WINDOW_WAIT_DELAY)
    return 0


def popup_gone(x, before):
    for window in x.root_children():
        if window in before:
            continue
        attributes = x.attrs(window)
        if attributes and attributes.map_state != 0:
            return False
    return True


def log_tail(path):
    try:
        lines = path.read_text(errors="replace").splitlines()[-40:]
        return "--- %s\n%s" % (path, "\n".join(lines))
    except OSError:
        return "--- %s unreadable" % path


@pytest.mark.parametrize(
    "label,with_window_manager,scale",
    [("with-wm", True, 1), ("wm-less", False, 1), ("scale2", False, 2)],
    ids=["with-wm", "wm-less", "scale2"],
)
def test_highlight_and_select(tmp_path, label, with_window_manager, scale):
    display = os.environ.get("DISPLAY")
    if not display:
        pytest.fail("DISPLAY is not set; the registration must run under Xvfb")
    reset_x_errors()
    log_path = tmp_path / "xmms.log"
    wm = None
    player = None
    x = None
    obstacle = None
    failed = []
    try:
        if with_window_manager:
            wm = launch_mini_wm(display, tmp_path)
            if wm.poll() is not None:
                failed.append("%s: mini-wm exited immediately" % label)
        player = spawn_player(display, tmp_path, log_path, scale)
        x = X11(display)
        playlist = x.wait_for_window("XMMS Playlist")
        if not playlist:
            failed.append("%s: playlist window never appeared" % label)
        else:
            time.sleep(0.5)
            baseline = x.wait_for_stable_frame(playlist)
            attributes = x.attrs(playlist)
            assert attributes is not None
            playlist_h = attributes.height
            wx, wy = x.root_origin(playlist)
            button_x = wx + SUB_BUTTON_LOGICAL_X * scale
            button_y = wy + playlist_h - 20 * scale
            expect_x = wx + 40 * scale
            expect_y = wy + playlist_h - (SUB_POPUP_HEIGHT + 12) * scale
            before = x.root_children()

            for index in range(2):
                x.fake_pointer(button_x, button_y)
                x.fake_button(1, True)
                popup = wait_for_popup(x, before, scale)
                assert popup, "%s: popup did not appear during cancel" % label
                popup_x, popup_y = x.root_origin(popup)
                x.fake_pointer(
                    popup_x + 12 * scale, popup_y + SUB_ITEM1_LOGICAL_Y * scale
                )
                time.sleep(0.1)
                if index == 0:
                    x.send_key(playlist, "Escape")
                else:
                    x.fake_button(3, True)
                    x.fake_button(3, False)
                gone = False
                for _ in range(POPUP_WAIT_ATTEMPTS):
                    if popup_gone(x, before):
                        gone = True
                        break
                    time.sleep(WINDOW_WAIT_DELAY)
                x.fake_button(1, False)
                if not gone:
                    failed.append(
                        "%s: popup stayed open after %s"
                        % (label, "Escape" if index == 0 else "right click")
                    )
                after = x.wait_for_stable_frame(playlist)
                clear_diffs = pixel_diffs(baseline, after)
                assert clear_diffs <= PLAYLIST_CLEAR_DIFF_THRESHOLD, (
                    "%s: playlist changed during cancel (diff=%d)"
                    % (label, clear_diffs)
                )

            x.fake_pointer(button_x, button_y)
            x.fake_button(1, True)
            popup = wait_for_popup(x, before, scale)
            if not popup:
                failed.append("%s: popup did not appear" % label)
            if popup:
                popup_initial = x.wait_for_stable_frame(popup)
                popup_x, popup_y = x.root_origin(popup)
                if (abs(popup_x - expect_x) > 2
                        or abs(popup_y - expect_y) > 2):
                    failed.append(
                        "%s: popup placement off at %d,%d expected %d,%d"
                        % (label, popup_x, popup_y, expect_x, expect_y)
                    )
                obstacle = x.map_obstacle(
                    popup_x + 22 * scale, popup_y, 120,
                    SUB_POPUP_HEIGHT * scale,
                )
                x.fake_pointer(wx + 10, wy + 10)
                time.sleep(0.06)
                x.fake_pointer(
                    popup_x + 12 * scale, popup_y + SUB_ITEM1_LOGICAL_Y * scale
                )
                popup_moved = x.wait_for_stable_frame(popup)
                highlight_diffs = pixel_diffs(popup_initial, popup_moved)
                if highlight_diffs <= HIGHLIGHT_DIFF_THRESHOLD:
                    failed.append(
                        "%s: highlight does not track (diff=%d)"
                        % (label, highlight_diffs)
                    )
                x.destroy_window(obstacle)
                obstacle = None

            x.fake_button(1, False)
            gone = False
            for _ in range(POPUP_WAIT_ATTEMPTS):
                if popup_gone(x, before):
                    gone = True
                    break
                time.sleep(WINDOW_WAIT_DELAY)
            if not gone:
                failed.append("%s: popup stuck after release" % label)

            if popup:
                after = x.wait_for_stable_frame(playlist)
                clear_diffs = pixel_diffs(baseline, after)
                if clear_diffs <= PLAYLIST_CLEAR_DIFF_THRESHOLD:
                    failed.append(
                        "%s: popup action not applied (diff=%d)"
                        % (label, clear_diffs)
                    )

            if player.poll() is not None:
                failed.append("%s: xmms-classic died during interaction" % label)
        if x is not None:
            x.sync()
        assert x_error_count() == 0, "unexpected X errors"
        assert not failed, "\n".join(failed) + "\n" + log_tail(log_path)
    finally:
        if obstacle is not None and x is not None:
            x.destroy_window(obstacle)
        if player is not None:
            terminate_process(player)
        if x is not None:
            x.close()
        if wm is not None:
            terminate_process(wm)
