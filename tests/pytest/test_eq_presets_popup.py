"""Equalizer presets flyout anchoring at scale 2 (xmms-classic-tzkp.3.7).

Covers the former native popup scenario: with GDK_SCALE=2 the press of the
equalizer PRESETS button opens a skinned flyout near the button rather
than away from the window.

TAP paths: /eq/presets/popup/hidpi/anchor.
"""
import os
import time

import pytest

from x11_support import (
    X11, classic_binary, reset_x_errors, spawn, terminate_process,
    write_config, x_error_count,
)

CONFIG = (
    "[xmms]\n"
    "player_x=20\n"
    "player_y=20\n"
    "equalizer_x=20\n"
    "equalizer_y=150\n"
    "equalizer_visible=TRUE\n"
    "playlist_visible=FALSE\n"
    "skin_autoscale=FALSE\n"
)

POPUP_WAIT_ATTEMPTS = 100
POPUP_WAIT_DELAY = 0.02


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
        "GDK_SCALE": "2",
    })
    return spawn([classic_binary()], runtime, log_path, env)


def find_new_large_popup(x, before):
    for window in x.root_children():
        if window in before:
            continue
        attributes = x.attrs(window)
        if not attributes or attributes.map_state != 2:
            continue
        if attributes.width < 50 or attributes.height < 50:
            continue
        return window
    return 0


def test_hidpi_anchor(tmp_path):
    display = os.environ.get("DISPLAY")
    if not display:
        pytest.fail("DISPLAY is not set; the registration must run under Xvfb")
    reset_x_errors()
    log_path = tmp_path / "xmms.log"
    write_config(tmp_path, CONFIG)
    player = None
    x = None
    failed = []
    try:
        player = spawn_player(display, tmp_path, log_path)
        x = X11(display)
        eq_window = x.wait_for_window("XMMS Equalizer")
        if not eq_window:
            failed.append("equalizer window never appeared")
        else:
            time.sleep(0.5)
            attributes = x.attrs(eq_window)
            assert attributes is not None
            wx, wy = x.root_origin(eq_window)
            button_x = wx + int((217.0 + 22.0) * attributes.width / 275.0)
            button_y = wy + int((18.0 + 6.0) * attributes.height / 116.0)
            before = x.root_children()
            x.fake_pointer(button_x, button_y)
            x.fake_button(1, True)
            x.fake_button(1, False)
            popup = 0
            for _ in range(POPUP_WAIT_ATTEMPTS):
                popup = find_new_large_popup(x, before)
                if popup:
                    break
                time.sleep(POPUP_WAIT_DELAY)
            if not popup:
                failed.append("presets popup did not appear")
            else:
                popup_x, _ = x.root_origin(popup)
                if popup_x < wx - 16 or popup_x > wx + attributes.width:
                    failed.append("presets popup placed away from button")
        if x is not None:
            x.sync()
        assert x_error_count() == 0, "unexpected X errors"
        assert not failed, "\n".join(failed)
    finally:
        if player is not None:
            terminate_process(player)
        if x is not None:
            x.close()
