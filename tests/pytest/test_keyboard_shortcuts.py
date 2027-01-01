"""Keyboard shortcut scenarios through XTest (xmms-classic-tzkp.3.7).

Ports tests/test-keyboard-shortcuts.c: main window menu shortcuts open
Preferences and quit, global shortcuts work from the playlist and
equalizer windows, equalizer keys adjust gain, and keyboard input stays
responsive while a control-socket SET_VOLUME flood runs.

TAP paths: /keyboard/shortcuts/main/window/activates/menu/shortcuts,
/keyboard/shortcuts/global/shortcuts/work/from/playlist,
/keyboard/shortcuts/global/shortcuts/work/from/equalizer,
/keyboard/shortcuts/equalizer/keys/adjust/gain and
/keyboard/shortcuts/input/fair/during/control/flood.
"""
import os
import pwd
import re
import select
import socket
import struct
import threading
import time
from pathlib import Path

import pytest

from x11_support import (
    X11, classic_binary, reset_x_errors, spawn, terminate_process,
    write_config, x_error_count,
)

WINDOW_WAIT_ATTEMPTS = 100
WINDOW_WAIT_DELAY = 0.02
CMD_SET_VOLUME = 14

SHORTCUT_CONFIG = (
    "[xmms]\n"
    "playlist_visible=TRUE\n"
    "equalizer_visible=TRUE\n"
    "[coverviewerxp]\n"
    "coverviewerxp_default_applied=TRUE\n"
)


def spawn_xmms(runtime, trace):
    runtime = Path(runtime)
    write_config(runtime, SHORTCUT_CONFIG)
    log_path = runtime / "xmms.log"
    trace_path = runtime / "trace"
    env = dict(os.environ)
    env.update({
        "XMMS_TRACE": "1" if trace else "0",
        "XMMS_TRACE_FILE": str(trace_path),
        "XMMS_TRACE_CORRELATION": "keyboard",
        "HOME": str(runtime),
        "TMPDIR": str(runtime),
        "GDK_BACKEND": "x11",
    })
    env.pop("XMMS_USER_DIR", None)
    env.pop("XMMS_SOCKET_ABSTRACT", None)
    return spawn([classic_binary()], runtime, log_path, env), trace_path


def wait_for_child_exit(player, attempts=WINDOW_WAIT_ATTEMPTS):
    for _ in range(attempts):
        if player.poll() is not None:
            return True
        time.sleep(WINDOW_WAIT_DELAY)
    return False


def config_has_key(runtime, needle):
    try:
        return needle in (Path(runtime) / ".xmms" / "config").read_text()
    except OSError:
        return False


def config_read_float(runtime, key):
    try:
        text = (Path(runtime) / ".xmms" / "config").read_text()
    except OSError:
        return None
    marker = key + "="
    start = text.find(marker)
    if start < 0:
        return None
    match = re.match(
        r"[-+]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][-+]?\d+)?",
        text[start + len(marker):],
    )
    return float(match.group(0)) if match else None


def test_main_window_activates_menu_shortcuts(tmp_path):
    display = os.environ.get("DISPLAY")
    if not display:
        pytest.fail("DISPLAY is not set; the registration must run under Xvfb")
    reset_x_errors()
    player, trace_path = spawn_xmms(tmp_path, False)
    x = None
    try:
        x = X11(display)
        main_window = x.wait_for_window("XMMS")
        preferences = 0
        exited = False
        if main_window:
            x.send_key(main_window, "p", ("Control_L",))
            preferences = x.wait_for_window("Preferences")
            x.send_key(main_window, "q", ("Control_L",))
            exited = wait_for_child_exit(player)
        terminate_process(player)
        x.sync()
        assert trace_path.exists() is False, "trace file created while disabled"
        assert x_error_count() == 0, "unexpected X errors"
        assert main_window, "main window never appeared"
        assert preferences, "Preferences never appeared"
        assert exited, "player did not exit after Ctrl+Q"
    finally:
        terminate_process(player)
        if x is not None:
            x.close()


def test_global_shortcuts_work_from_playlist(tmp_path):
    display = os.environ.get("DISPLAY")
    if not display:
        pytest.fail("DISPLAY is not set; the registration must run under Xvfb")
    reset_x_errors()
    player, trace_path = spawn_xmms(tmp_path, True)
    x = None
    obstacle = None
    try:
        x = X11(display)
        main_window = x.wait_for_window("XMMS")
        playlist = x.wait_for_window("XMMS Playlist")
        assert main_window, "main window never appeared"
        assert playlist, "playlist window never appeared"
        attributes = x.attrs(playlist)
        wx, wy = x.root_origin(playlist)
        obstacle = x.map_obstacle(
            wx + attributes.width // 2, wy,
            attributes.width // 2, attributes.height // 2,
        )
        x.send_key(playlist, "Down")
        x.send_key(playlist, "s")
        x.send_key(playlist, "w", ("Alt_L",))
        hidden = x.wait_for_window_gone("XMMS", attempts=WINDOW_WAIT_ATTEMPTS)
        x.send_key(playlist, "q", ("Control_L",))
        exited = wait_for_child_exit(player)
        terminate_process(player)
        x.destroy_window(obstacle)
        obstacle = None
        x.sync()
        assert x_error_count() == 0, "unexpected X errors"
        assert hidden, "main window stayed mapped after Alt+W"
        text = trace_path.read_text(errors="replace")
        marker = text.find('"corr":"keyboard","stage":"input.arrive"')
        assert marker >= 0, "trace has no keyboard input.arrive stage"
        begin = text.find("playlist.key.begin", marker)
        assert begin >= 0, "trace has no playlist.key.begin stage"
        assert text.find("playlist.key.end", begin) >= 0, (
            "trace has no playlist.key.end stage"
        )
        assert text.find("shortcut.end", begin) >= 0, (
            "trace has no shortcut.end stage"
        )
        assert exited, "player did not exit after Ctrl+Q"
        assert config_has_key(tmp_path, "shuffle=TRUE"), (
            "shuffle shortcut did not persist"
        )
    finally:
        if obstacle is not None and x is not None:
            x.destroy_window(obstacle)
        terminate_process(player)
        if x is not None:
            x.close()


def test_global_shortcuts_work_from_equalizer(tmp_path):
    display = os.environ.get("DISPLAY")
    if not display:
        pytest.fail("DISPLAY is not set; the registration must run under Xvfb")
    reset_x_errors()
    player, _ = spawn_xmms(tmp_path, True)
    x = None
    try:
        x = X11(display)
        equalizer = x.wait_for_window("XMMS Equalizer")
        assert equalizer, "equalizer window never appeared"
        x.send_key(equalizer, "s")
        x.send_key(equalizer, "w", ("Control_L",))
        x.send_key(equalizer, "q", ("Control_L",))
        exited = wait_for_child_exit(player)
        terminate_process(player)
        x.sync()
        assert x_error_count() == 0, "unexpected X errors"
        assert exited, "player did not exit after Ctrl+Q"
        assert config_has_key(tmp_path, "shuffle=TRUE"), (
            "shuffle shortcut did not persist"
        )
        assert config_has_key(tmp_path, "player_shaded=TRUE"), (
            "shade shortcut did not persist"
        )
    finally:
        terminate_process(player)
        if x is not None:
            x.close()


def test_equalizer_keys_adjust_gain(tmp_path):
    display = os.environ.get("DISPLAY")
    if not display:
        pytest.fail("DISPLAY is not set; the registration must run under Xvfb")
    reset_x_errors()
    player, _ = spawn_xmms(tmp_path, False)
    x = None
    try:
        x = X11(display)
        equalizer = x.wait_for_window("XMMS Equalizer")
        assert equalizer, "equalizer window never appeared"
        x.send_key(equalizer, "1")
        x.send_key(equalizer, "grave")
        x.send_key(equalizer, "q", ("Control_L",))
        exited = wait_for_child_exit(player)
        terminate_process(player)
        x.sync()
        assert x_error_count() == 0, "unexpected X errors"
        assert exited, "player did not exit after Ctrl+Q"
        band0 = config_read_float(tmp_path, "equalizer_band0")
        preamp = config_read_float(tmp_path, "equalizer_preamp")
        assert band0 is not None, "equalizer_band0 not saved"
        assert preamp is not None, "equalizer_preamp not saved"
        assert abs(band0 - 0.96) < 1e-3, "band0=%s expected 0.96" % band0
        assert abs(preamp - 0.96) < 1e-3, "preamp=%s expected 0.96" % preamp
    finally:
        terminate_process(player)
        if x is not None:
            x.close()


def _recv_exact(sock, length):
    chunks = []
    remaining = length
    while remaining > 0:
        chunk = sock.recv(remaining)
        if not chunk:
            return b""
        chunks.append(chunk)
        remaining -= len(chunk)
    return b"".join(chunks)


def _control_flood(runtime, stop, state, lock):
    username = pwd.getpwuid(os.getuid()).pw_name
    socket_path = str(Path(runtime) / ("xmms_%s.0" % username))
    request = struct.pack("<HHI", 1, CMD_SET_VOLUME, 8) + struct.pack(
        "<II", 50, 50
    )
    while not stop.is_set():
        sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        sock.settimeout(1.0)
        try:
            sock.connect(socket_path)
        except OSError:
            sock.close()
            time.sleep(0.001)
            continue
        ok = False
        try:
            sock.sendall(request)
            ready, _, _ = select.select([sock], [], [], 1.0)
            if ready:
                header = _recv_exact(sock, 8)
                if len(header) == 8:
                    length = struct.unpack_from("<I", header, 4)[0]
                    payload = _recv_exact(sock, length) if length else b""
                    ok = length == 0 or len(payload) == length
        except OSError:
            ok = False
        finally:
            sock.close()
        if not ok:
            if stop.is_set():
                break
            time.sleep(0.001)
            continue
        with lock:
            state[0] += 1


def test_input_fair_during_control_flood(tmp_path):
    display = os.environ.get("DISPLAY")
    if not display:
        pytest.fail("DISPLAY is not set; the registration must run under Xvfb")
    reset_x_errors()
    player, _ = spawn_xmms(tmp_path, False)
    x = None
    stop = threading.Event()
    lock = threading.Lock()
    state = [0]
    thread = None
    try:
        x = X11(display)
        main_window = x.wait_for_window("XMMS")
        assert main_window, "main window never appeared"
        thread = threading.Thread(
            target=_control_flood, args=(tmp_path, stop, state, lock),
            daemon=True,
        )
        thread.start()
        deadline = time.monotonic() + 2.0
        while True:
            with lock:
                sent = state[0]
            if sent >= 5 or time.monotonic() >= deadline:
                break
            time.sleep(0.001)
        assert sent >= 5, "control flood sent only %d requests" % sent
        x.send_key(main_window, "p", ("Control_L",))
        preferences = x.wait_for_window("Preferences")
        x.send_key(main_window, "q", ("Control_L",))
        exited = wait_for_child_exit(player)
        stop.set()
        thread.join(timeout=5)
        terminate_process(player)
        x.sync()
        with lock:
            sent = state[0]
        assert x_error_count() == 0, "unexpected X errors"
        assert preferences, "Preferences never appeared during flood"
        assert sent > 0, "no flooded requests succeeded"
        assert exited, "player did not exit during flood"
    finally:
        stop.set()
        if thread is not None:
            thread.join(timeout=5)
        terminate_process(player)
        if x is not None:
            x.close()
