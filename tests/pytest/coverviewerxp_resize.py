"""Shared CoverViewerXP grip resize scenario bodies."""
import os
import time
from pathlib import Path

from scale_scenario import require_display
from x11_support import (
    X11, reset_x_errors, terminate_process, write_config, x_error_count,
)

WAIT_ATTEMPTS = 250
WAIT_DELAY = 0.02
WAIT_DELAY_US = 20

SEEDED_CONFIG = (
    "[xmms]\n"
    "enabled_gplugins=libcoverviewerxp.so\n"
    "player_x=30\n"
    "player_y=30\n"
    "equalizer_x=30\n"
    "equalizer_y=146\n"
    "playlist_x=30\n"
    "playlist_y=262\n"
    "playlist_width=300\n"
    "playlist_height=232\n"
    "playlist_visible=TRUE\n"
    "equalizer_visible=TRUE\n"
    "skin_scale=1.0\n"
    "skin_autoscale=FALSE\n"
    "skin_enlarge=FALSE\n"
    "window_scale=1\n"
    "[coverviewerxp]\n"
    "window_x=700\n"
    "window_y=300\n"
    "window_width=275\n"
    "window_height=230\n"
    "skinned=TRUE\n"
    "fullscreen=FALSE\n"
)


class PlayerInstance:
    def __init__(self, runtime, socket_dir):
        self.runtime = runtime
        self.socket_dir = socket_dir
        self.child = None
        self.x = None
        self.main_win = 0
        self.cvr_win = 0
        self.log_path = runtime / "player.log"
        self.trace_path = runtime / "trace"


def move_pointer(fixture, px, py):
    fixture.x.fake_pointer(px, py)
    fixture.x.sync()


def button_event(fixture, press):
    fixture.x.fake_button(1, press)
    fixture.x.sync()


def window_size_is(fixture, window, width, height):
    attributes = fixture.x.attrs(window)
    if attributes is None:
        return False
    return attributes.width == width and attributes.height == height


def wait_for_size(fixture, window, width, height, timeout_ms):
    elapsed = 0
    while elapsed <= timeout_ms:
        if window_size_is(fixture, window, width, height):
            return True
        time.sleep(WAIT_DELAY)
        elapsed += WAIT_DELAY_US
    return window_size_is(fixture, window, width, height)


def current_size(fixture, window):
    attributes = fixture.x.attrs(window)
    return attributes.width, attributes.height


def wait_for_stable_initial_size(fixture, window):
    for _ in range(WAIT_ATTEMPTS):
        if window_size_is(fixture, window, 275, 230):
            time.sleep(0.4)
            return window_size_is(fixture, window, 275, 230)
        time.sleep(WAIT_DELAY)
    return False


def start_player(runtime, socket_dir):
    display = require_display()
    runtime = Path(runtime)
    socket_dir = Path(socket_dir)
    runtime.mkdir(parents=True, exist_ok=True)
    socket_dir.mkdir(parents=True, exist_ok=True)
    write_config(runtime, SEEDED_CONFIG)
    fixture = PlayerInstance(runtime, socket_dir)
    extra = {
        "XMMS_TRACE": "1",
        "XMMS_TRACE_FILE": str(fixture.trace_path),
        "XMMS_USER_DIR": str(runtime / ".xmms"),
        "TMPDIR": str(socket_dir),
    }
    env = dict(os.environ)
    env.pop("XDG_CURRENT_DESKTOP", None)
    env.pop("WAYLAND_DISPLAY", None)
    env.pop("XMMS_SOCKET_ABSTRACT", None)
    env.pop("G_DEBUG", None)
    env.update({
        "DISPLAY": display,
        "GDK_BACKEND": "x11",
        "GSK_RENDERER": "cairo",
        "GDK_DEBUG": "no-portals",
        "GTK_USE_PORTAL": "0",
        "HOME": str(runtime),
        "TMPDIR": str(socket_dir),
        "XMMS_USER_DIR": str(runtime / ".xmms"),
        "XMMS_TRACE": "1",
        "XMMS_TRACE_FILE": str(fixture.trace_path),
    })
    from x11_support import classic_binary, spawn
    fixture.child = spawn(
        [classic_binary()], runtime, fixture.log_path, env)
    fixture.x = X11(display)
    reset_x_errors()
    fixture.main_win = fixture.x.wait_for_window(
        "XMMS", attempts=WAIT_ATTEMPTS, delay=WAIT_DELAY)
    fixture.cvr_win = fixture.x.wait_for_window(
        "CoverViewerXP", attempts=WAIT_ATTEMPTS, delay=WAIT_DELAY)
    assert fixture.main_win != 0, "main window did not appear"
    assert fixture.cvr_win != 0, "cover window did not appear"
    assert wait_for_stable_initial_size(fixture, fixture.cvr_win)
    button_event(fixture, False)
    time.sleep(0.1)
    return fixture


def clean_quit(fixture):
    if fixture.child is None:
        return
    attributes = fixture.x.attrs(fixture.main_win)
    assert attributes is not None
    mx, my = fixture.x.root_origin(fixture.main_win)
    scale = attributes.width // 275
    move_pointer(fixture, mx + 268 * scale, my + 7 * scale)
    button_event(fixture, True)
    button_event(fixture, False)
    for _ in range(300):
        if fixture.child.poll() is not None:
            fixture.child = None
            return
        time.sleep(WAIT_DELAY)
    terminate_process(fixture.child)
    fixture.child = None


def finish_player(fixture):
    if fixture is None:
        return
    if fixture.child is not None:
        terminate_process(fixture.child)
        fixture.child = None
    if fixture.x is not None:
        fixture.x.sync()
        fixture.x.close()
        fixture.x = None


def count_throttle_warnings(log_path):
    try:
        text = Path(log_path).read_text(errors="replace")
    except OSError:
        return 0
    return text.count("gdk_frame_timings_throttling_hint")


def log_text(path):
    try:
        return Path(path).read_text(errors="replace")
    except OSError:
        return "<unreadable>"


def run_live_stepped(tmp_path, representative):
    require_display()
    runtime = tmp_path / "run"
    socket_dir = tmp_path / "sock"
    fixture = start_player(runtime, socket_dir)
    try:
        wx, wy = fixture.x.root_origin(fixture.cvr_win)
        gx = wx + 275 - 7
        gy = wy + 230 - 7
        move_pointer(fixture, gx, gy)
        time.sleep(0.06)
        button_event(fixture, True)
        time.sleep(0.06)
        move_pointer(fixture, gx + 25, gy + 29)
        assert wait_for_size(fixture, fixture.cvr_win, 300, 259, 3000)
        steps = 16 if representative else 160
        for index in range(steps):
            dx = 30 + (index % 20) * 2
            dy = 35 + (index % 12) * 3
            move_pointer(fixture, gx + dx, gy + dy)
            time.sleep(0.012)
        move_pointer(fixture, gx + 50, gy + 58)
        assert wait_for_size(fixture, fixture.cvr_win, 325, 288, 3000)
        button_event(fixture, False)
        time.sleep(0.25)
        assert window_size_is(fixture, fixture.cvr_win, 325, 288)
        fixture.x.sync()
        assert x_error_count() == 0, "unexpected X errors"
        clean_quit(fixture)
        assert fixture.trace_path.exists(), "trace file missing"
        trace = fixture.trace_path.read_text(errors="replace")
        assert "cover.ipc" not in trace
        assert "role=cover kind=motion" in trace
        assert "input.dispatch" in trace
        assert "cover.motion.end" in trace
        assert 'input.draw","detail":"cover' in trace
        assert 'input.paint","detail":"cover' in trace
        config_path = fixture.runtime / ".xmms" / "config"
        config_text = config_path.read_text()
        assert "window_width=325" in config_text
        assert "window_height=288" in config_text
        warnings = count_throttle_warnings(fixture.log_path)
        assert warnings == 0, (
            "player stderr/stdout:\n%s" % log_text(fixture.log_path))
    finally:
        finish_player(fixture)


def run_outside_release(tmp_path):
    require_display()
    runtime = tmp_path / "run"
    socket_dir = tmp_path / "sock"
    fixture = start_player(runtime, socket_dir)
    try:
        wx, wy = fixture.x.root_origin(fixture.cvr_win)
        move_pointer(fixture, wx + 275 - 7, wy + 230 - 7)
        time.sleep(0.06)
        button_event(fixture, True)
        time.sleep(0.06)
        move_pointer(fixture, wx + 275 - 7 + 25, wy + 230 - 7 + 29)
        assert wait_for_size(fixture, fixture.cvr_win, 300, 259, 3000)
        move_pointer(fixture, wx - 120, wy - 80)
        time.sleep(0.15)
        button_event(fixture, False)
        time.sleep(0.2)
        w_before, h_before = current_size(fixture, fixture.cvr_win)
        for index in range(6):
            ix = wx + 30 + index * 25
            iy = wy + 30 + index * 20
            move_pointer(fixture, ix, iy)
            time.sleep(0.08)
            assert window_size_is(
                fixture, fixture.cvr_win, w_before, h_before)
        w_after, h_after = current_size(fixture, fixture.cvr_win)
        assert w_after == w_before and h_after == h_before
        move_pointer(
            fixture, wx + w_after - 7, wy + h_after - 7)
        time.sleep(0.06)
        button_event(fixture, True)
        time.sleep(0.06)
        move_pointer(
            fixture, wx + w_after - 7 + 25, wy + h_after - 7 + 29)
        assert wait_for_size(
            fixture, fixture.cvr_win, w_after + 25, h_after + 29, 3000)
        button_event(fixture, False)
        time.sleep(0.15)
        fixture.x.sync()
        assert x_error_count() == 0, "unexpected X errors"
        clean_quit(fixture)
        assert count_throttle_warnings(fixture.log_path) == 0
    finally:
        finish_player(fixture)
