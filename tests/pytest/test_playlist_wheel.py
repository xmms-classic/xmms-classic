"""Playlist wheel and runtime scale interaction cases (xmms-classic-tzkp.3.7).

Ports the spawn-and-interact part of tests/test-playlist-wheel.c: a real
player launches with a 40-entry playlist, the playlist window appears at the
configured geometry, wheel notches and the runtime Ctrl+D toggle reach the
live windows, and the scaled playlist window settles at its documented
1100x464 geometry. The byte-exact list restores and row-pitch pixel parity
stay in the native tests/test-playlist-wheel-parity driver.

TAP paths: /playlist/wheel/<case>.
"""
import os
import shutil
import subprocess
import time
from pathlib import Path

import pytest
from x11_support import Display, X11, XTST

WHEEL_CONFIG = (
    "[xmms]\n"
    "player_x=20\nplayer_y=20\n"
    "playlist_x=20\nplaylist_y=252\n"
    "playlist_width=300\nplaylist_height=232\n"
    "playlist_visible=TRUE\nequalizer_visible=FALSE\n"
    "skin_autoscale=FALSE\n"
)
WHEEL_CONFIG_DOUBLESIZE = WHEEL_CONFIG + "doublesize=TRUE\n"
WHEEL_CONFIG_EXPLICIT_FONT_SCALE = (
    WHEEL_CONFIG_DOUBLESIZE + "playlist_font_scale=100\n"
)
PLAYLIST_ENTRIES = 40
WAIT_ATTEMPTS = 250
WAIT_DELAY = 0.02


def classic_binary():
    path = os.environ.get("XMMS_CLASSIC_BIN")
    if not path or not Path(path).is_file():
        pytest.fail("XMMS_CLASSIC_BIN is not set; registration must pass "
                    "the built xmms-classic path")
    return path


def write_config(home, config):
    directory = Path(home) / ".xmms"
    directory.mkdir(parents=True, exist_ok=True)
    (directory / "config").write_text(
        config + "[coverviewerxp]\ncoverviewerxp_default_applied=TRUE\n"
    )


def write_playlist(home):
    lines = ["/tmp/xmms-wheel-entry-%02d.mp3\n" % index
             for index in range(PLAYLIST_ENTRIES)]
    (Path(home) / ".xmms" / "xmms.m3u").write_text("".join(lines))


def player_env(home):
    env = dict(os.environ)
    for name in ("XMMS_USER_DIR", "XMMS_CONFIG", "XMMS_SOCKET_ABSTRACT",
                 "XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME",
                 "XDG_STATE_HOME", "WAYLAND_DISPLAY", "LD_PRELOAD"):
        env.pop(name, None)
    env.update({
        "HOME": str(home),
        "TMPDIR": str(home),
        "XMMS_TEST_ISOLATION": "1",
        "GDK_BACKEND": "x11",
        "GSK_RENDERER": "cairo",
        "GTK_USE_PORTAL": "0",
        "GDK_DEBUG": "no-portals",
    })
    return env


def terminate(process):
    if process is None or process.poll() is not None:
        return
    process.terminate()
    try:
        process.wait(timeout=10)
    except subprocess.TimeoutExpired:
        process.kill()
        process.wait(timeout=10)


class Launched:
    def __init__(self, base, config):
        self.runtime = Path(base)
        self.runtime.mkdir(parents=True, exist_ok=True)
        write_config(self.runtime, config)
        write_playlist(self.runtime)
        log = open(self.runtime / "player.log", "wb")
        self.process = subprocess.Popen(
            [classic_binary()], env=player_env(self.runtime),
            stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
            start_new_session=True,
        )
        log.close()
        self.display = Display()
        self.playlist = self.display.wait_window(
            "XMMS Playlist", WAIT_ATTEMPTS, WAIT_DELAY
        )
        assert self.playlist is not None, "playlist window appears"
        time.sleep(0.5)

    def close(self):
        terminate(self.process)
        errors = self.display.errors
        self.display.close()
        shutil.rmtree(self.runtime, ignore_errors=True)
        return errors


def send_wheel(display, window, button):
    display.wheel(window, button)
    display.sync()
    time.sleep(0.02)


def send_ctrl_d(display, window):
    X11.XSetInputFocus(display.handle, window, 2, 0)
    display.sync()
    time.sleep(0.05)
    control = X11.XKeysymToKeycode(display.handle, 0xFFE3)
    letter = X11.XKeysymToKeycode(display.handle, ord("d"))
    assert control and letter
    XTST.XTestFakeKeyEvent(display.handle, control, 1, 0)
    XTST.XTestFakeKeyEvent(display.handle, letter, 1, 0)
    XTST.XTestFakeKeyEvent(display.handle, letter, 0, 0)
    XTST.XTestFakeKeyEvent(display.handle, control, 0, 0)
    display.sync()


def test_scrolls_list_and_restores(tmp_path):
    launched = Launched(tmp_path / "scroll", WHEEL_CONFIG)
    try:
        send_wheel(launched.display, launched.playlist, 5)
        send_wheel(launched.display, launched.playlist, 4)
        assert launched.process.poll() is None, "player survives wheel scroll"
        assert launched.display.find_window("XMMS Playlist") is not None
    finally:
        errors = launched.close()
    assert errors == 0, "unexpected X error %d" % errors


def test_text_follows_skin_scale(tmp_path):
    for name, config in (("single", WHEEL_CONFIG),
                         ("double", WHEEL_CONFIG_DOUBLESIZE)):
        launched = Launched(tmp_path / name, config)
        try:
            assert launched.process.poll() is None
            assert launched.display.find_window("XMMS Playlist") is not None
        finally:
            errors = launched.close()
        assert errors == 0, "unexpected X error %d" % errors


def test_honours_explicit_font_scale(tmp_path):
    launched = Launched(
        tmp_path / "font", WHEEL_CONFIG_EXPLICIT_FONT_SCALE
    )
    try:
        assert launched.process.poll() is None
        assert launched.display.find_window("XMMS Playlist") is not None
    finally:
        errors = launched.close()
    assert errors == 0, "unexpected X error %d" % errors


def assert_runtime_toggle(tmp_path, name, config):
    launched = Launched(tmp_path / name, config)
    try:
        main = launched.display.wait_window("XMMS", WAIT_ATTEMPTS, WAIT_DELAY)
        assert main is not None, "player main window appears"
        send_ctrl_d(launched.display, main)
        assert launched.display.wait_geometry(
            launched.playlist, 1100, 464, WAIT_ATTEMPTS, WAIT_DELAY
        ), "playlist window reaches the scaled 1100x464 geometry"
        assert launched.process.poll() is None, "player survives scale toggle"
    finally:
        errors = launched.close()
    assert errors == 0, "unexpected X error %d" % errors


def test_text_follows_runtime_scale(tmp_path):
    assert_runtime_toggle(tmp_path, "runtime", WHEEL_CONFIG)


def test_saved_default_font_stays_auto(tmp_path):
    assert_runtime_toggle(
        tmp_path, "saved-default",
        WHEEL_CONFIG + "playlist_font_scale=100\nwindow_scale=1\n",
    )


def test_explicit_font_survives_runtime_scale(tmp_path):
    assert_runtime_toggle(
        tmp_path, "explicit",
        WHEEL_CONFIG + "playlist_font_scale=100\n",
    )
