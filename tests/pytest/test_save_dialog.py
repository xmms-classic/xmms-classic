"""Playlist save dialog cancel flow (xmms-classic-tzkp.3.7).

Covers the former native dialog scenario: choosing SAVE from the playlist popup opens
a single "Save playlist" dialog; cancelling it with Escape unmaps the
dialog without killing the player across repeated cycles, and the player
log stays free of GTK criticals.

TAP paths: /save/dialog/popup/save/cancel/keeps/player.
"""
import os
import time
from pathlib import Path

import pytest

from x11_support import (
    X11, classic_binary, launch_mini_wm, reset_x_errors, spawn,
    terminate_process, write_config, x_error_count,
)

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

POPUP_WAIT_ATTEMPTS = 100
CANCEL_WATCH_ATTEMPTS = 400
SAVE_DIALOG_SETTLE = 0.5
CYCLES = 4
WINDOW_WAIT_DELAY = 0.02


def spawn_player(display, runtime, log_path):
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
        lines = Path(path).read_text(errors="replace").splitlines()[-40:]
        return "--- %s\n%s" % (path, "\n".join(lines))
    except OSError:
        return "--- %s unreadable" % path


def test_popup_save_cancel_keeps_player(tmp_path):
    display = os.environ.get("DISPLAY")
    if not display:
        pytest.fail("DISPLAY is not set; the registration must run under Xvfb")
    reset_x_errors()
    log_path = tmp_path / "xmms.log"
    write_config(tmp_path, CONFIG)
    wm = launch_mini_wm(display, tmp_path)
    player = None
    x = None
    failed = []
    try:
        if wm.poll() is not None:
            failed.append("mini-wm exited immediately")
        player = spawn_player(display, tmp_path, log_path)
        x = X11(display)
        playlist = x.wait_for_window("XMMS Playlist")
        if not playlist:
            failed.append("xmms-classic playlist window never appeared")
        else:
            time.sleep(0.5)
            attributes = x.attrs(playlist)
            assert attributes is not None
            playlist_w = attributes.width
            playlist_h = attributes.height
            wx, wy = x.root_origin(playlist)
            for cycle in range(CYCLES):
                if failed:
                    break
                before = x.root_children()
                button_x = wx + playlist_w - 34
                button_y = wy + playlist_h - 17
                x.fake_pointer(button_x, button_y)
                x.fake_button(1, True)
                popup = 0
                for _ in range(POPUP_WAIT_ATTEMPTS):
                    popup = find_new_popup(x, before, 25, 54)
                    if popup:
                        break
                    time.sleep(WINDOW_WAIT_DELAY)
                if not popup:
                    failed.append("cycle %d: popup did not appear" % (cycle + 1))
                    break
                time.sleep(0.5)
                popup_x, popup_y = x.root_origin(popup)
                x.fake_pointer(popup_x + 12, popup_y + 27)
                time.sleep(0.2)
                x.fake_button(1, False)
                save_dialog = x.wait_for_window("Save playlist", attempts=150)
                if not save_dialog:
                    failed.append("cycle %d: save dialog never appeared"
                                  % (cycle + 1))
                if cycle == 0 and x.wait_for_window("Save options",
                                                     attempts=25):
                    failed.append("extra type-picker dialog appeared")
                if save_dialog:
                    time.sleep(SAVE_DIALOG_SETTLE)
                    x.fake_escape(save_dialog)
                    closed = False
                    for attempt in range(CANCEL_WATCH_ATTEMPTS):
                        if player.poll() is not None:
                            failed.append(
                                "player exited after Escape (status=%s)"
                                % player.returncode)
                            break
                        if not closed:
                            closed = not x.window_viewable(save_dialog)
                        if closed and cycle + 1 < CYCLES:
                            break
                        time.sleep(WINDOW_WAIT_DELAY)
                    if not failed and not closed:
                        failed.append(
                            "Save playlist stayed open after Escape")
                for _ in range(POPUP_WAIT_ATTEMPTS):
                    if popup_gone(x, before):
                        break
                    time.sleep(WINDOW_WAIT_DELAY)
        if log_path.exists():
            log_text = log_path.read_text(errors="replace")
            if "CRITICAL" in log_text:
                failed.append("criticals in player log")
        if x is not None:
            x.sync()
        assert x_error_count() == 0, "unexpected X errors"
        assert not failed, "\n".join(failed) + "\n" + log_tail(log_path)
    finally:
        if player is not None:
            terminate_process(player)
        if x is not None:
            x.close()
        terminate_process(wm)
