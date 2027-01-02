"""Shared black-box player window fixture for the scale and layout scenarios.

Builds on the process-level helpers in tests/test-spawn-common.c so the
migrated pytest scenarios spawn the real player on the runner display and
observe only X11 windows, X input, process files and the resource manager.
"""
import ctypes
import ctypes.util
import os
import struct
import time
import zlib
from dataclasses import dataclass
from pathlib import Path

import pytest

from x11_support import (
    X11, classic_binary, mini_wm_binary, reset_x_errors, spawn,
    terminate_process, write_config, x_error_count,
)

MAIN_BOX = 0
EQ_BOX = 1
CVR_BOX = 2
PL_BOX = 3

WINDOW_WAIT_ATTEMPTS = 250
WINDOW_WAIT_DELAY = 0.02
WAIT_BOX_TIMEOUT_MS = 3000
SNAP_GATE_BYTES = 256
SNAP_GATE_ATTEMPTS = 5000

WINDOW_TITLES = ("XMMS", "XMMS Equalizer", "CoverViewerXP", "XMMS Playlist")
# Titles in scale_scenario box order: main, equalizer, cover, playlist.
SCALE_TITLES = {
    MAIN_BOX: "XMMS",
    EQ_BOX: "XMMS Equalizer",
    CVR_BOX: "CoverViewerXP",
    PL_BOX: "XMMS Playlist",
}


@dataclass(frozen=True)
class Box:
    x: int = 0
    y: int = 0
    width: int = 0
    height: int = 0
    viewable: bool = False


@dataclass
class Layout:
    scale: int
    ox: int
    oy: int
    main_top: bool
    cover_right: bool
    snap: bool
    eq_linked: bool
    cover_enabled: bool
    auto_hide: bool
    player_shaded: bool
    cover_w: int
    cover_h: int
    cover_gap: int = 0
    playlist_skin_w: int = 0


class Fixture:
    """A running player plus its X connection and window ids."""

    def __init__(self, runtime_dir, display_name, log_path):
        self.runtime_dir = Path(runtime_dir)
        self.display_name = display_name
        self.log_path = Path(log_path)
        self.child = None
        self.x = None
        self.wins = [0, 0, 0, 0]


def _runtime_env(runtime, display, extra=None):
    env = dict(os.environ)
    env.pop("XDG_CURRENT_DESKTOP", None)
    env.pop("XMMS_USER_DIR", None)
    env.pop("XMMS_SOCKET_ABSTRACT", None)
    env.pop("WAYLAND_DISPLAY", None)
    env.update({
        "GTK_USE_PORTAL": "0",
        "GDK_DEBUG": "no-portals",
        "GSK_RENDERER": "cairo",
        "GDK_BACKEND": "x11",
        "DISPLAY": display,
        "HOME": str(runtime),
        "TMPDIR": str(runtime),
    })
    if extra:
        env.update(extra)
    return env


def spawn_player(display, runtime, log_path, extra_env=None, cwd=None):
    env = _runtime_env(runtime, display, extra_env)
    return spawn([classic_binary()], runtime, log_path, env, cwd=cwd)


def require_display():
    display = os.environ.get("DISPLAY")
    if not display:
        pytest.fail("DISPLAY is not set; the registration must run under Xvfb")
    return display


def _measure_window(x, window):
    if not window:
        return Box()
    attributes = x.attrs(window)
    if attributes is None:
        return Box()
    x0, y0 = x.root_origin(window)
    return Box(
        x0, y0, attributes.width, attributes.height,
        attributes.map_state == 2,
    )


def measure_window(fixture, window):
    return _measure_window(fixture.x, window)


def measure_root_box(x, window):
    if not window:
        return None
    attributes = x.attrs(window)
    if attributes is None or attributes.map_state != 2:
        return None
    if attributes.width <= 0 or attributes.height <= 0:
        return None
    x0, y0 = x.root_origin(window)
    return Box(x0, y0, attributes.width, attributes.height, True)


def find_mapped_window(x, title):
    return x.find_mapped_window(title)


def launch_mini_wm(display, runtime_directory):
    env = dict(os.environ)
    env.pop("XDG_CURRENT_DESKTOP", None)
    env.update({
        "GTK_USE_PORTAL": "0",
        "GDK_DEBUG": "no-portals",
        "GSK_RENDERER": "cairo",
        "DISPLAY": display,
    })
    log_path = Path(runtime_directory) / "mini-wm.log"
    proc = spawn([mini_wm_binary()], runtime_directory, log_path, env)
    time.sleep(0.2)
    return proc


def _wait_windows(fixture, cover, attempts=WINDOW_WAIT_ATTEMPTS):
    x = fixture.x
    fixture.wins[MAIN_BOX] = x.wait_for_window(
        SCALE_TITLES[MAIN_BOX], attempts=attempts,
        delay=WINDOW_WAIT_DELAY,
    )
    fixture.wins[EQ_BOX] = x.wait_for_window(
        SCALE_TITLES[EQ_BOX], attempts=attempts,
        delay=WINDOW_WAIT_DELAY,
    )
    fixture.wins[PL_BOX] = x.wait_for_window(
        SCALE_TITLES[PL_BOX], attempts=attempts,
        delay=WINDOW_WAIT_DELAY,
    )
    if cover:
        fixture.wins[CVR_BOX] = x.wait_for_window(
            SCALE_TITLES[CVR_BOX], attempts=attempts,
            delay=WINDOW_WAIT_DELAY,
        )


def _spawn_fixture(fixture, cover):
    display = fixture.display_name
    fixture.x = X11(display)
    reset_x_errors()
    fixture.child = spawn_player(display, fixture.runtime_dir, fixture.log_path)
    _wait_windows(fixture, cover)
    assert fixture.wins[MAIN_BOX], "main window did not appear"
    assert fixture.wins[EQ_BOX], "equalizer window did not appear"
    assert fixture.wins[PL_BOX], "playlist window did not appear"


def start_fixture(runtime_dir, config, cover):
    runtime = Path(runtime_dir)
    runtime.mkdir(parents=True, exist_ok=True)
    write_config(runtime, config)
    fixture = Fixture(runtime, require_display(), runtime / "xmms.log")
    _spawn_fixture(fixture, cover)
    return fixture


def start_fresh_fixture(runtime_dir, cover):
    runtime = Path(runtime_dir)
    runtime.mkdir(parents=True, exist_ok=True)
    fixture = Fixture(runtime, require_display(), runtime / "xmms.log")
    _spawn_fixture(fixture, cover)
    return fixture


def restart_fixture(fixture, cover):
    fixture.child = None
    fixture.wins = [0, 0, 0, 0]
    fixture.log_path = fixture.runtime_dir / "xmms.log"
    if fixture.x is not None:
        fixture.x.close()
        fixture.x = None
    _spawn_fixture(fixture, cover)


def stop_fixture(fixture):
    if fixture is None:
        return
    if fixture.child is not None:
        terminate_process(fixture.child)
        fixture.child = None
    if fixture.x is not None:
        fixture.x.close()
        fixture.x = None


def child_alive(proc):
    return proc is not None and proc.poll() is None


def wait_child_exits(proc, attempts=WINDOW_WAIT_ATTEMPTS,
                     delay=WINDOW_WAIT_DELAY):
    for _ in range(attempts):
        if proc.poll() is not None:
            return True
        time.sleep(delay)
    return proc.poll() is not None


def click_main_button(fixture, main_box, logical_x, logical_y):
    scale = main_box.width // 275
    x = fixture.x
    x.fake_pointer(main_box.x + logical_x * scale,
                   main_box.y + logical_y * scale)
    x.fake_button(1, True)
    x.fake_button(1, False)
    x.flush()


def quit_fixture(fixture):
    main_box = measure_window(fixture, fixture.wins[MAIN_BOX])
    click_main_button(fixture, main_box, 268, 7)
    assert wait_child_exits(fixture.child), "player did not exit on quit"
    fixture.child = None
    if fixture.x is not None:
        fixture.x.sync()
        fixture.x.close()
        fixture.x = None


def send_scale_toggle_key(fixture):
    fixture.x.send_key(fixture.wins[MAIN_BOX], "d", ("Control_L",))


def measure_boxes(fixture):
    out = []
    for index in range(4):
        out.append(measure_window(fixture, fixture.wins[index]))
    return out


def wait_boxes(fixture, want):
    stable = 0
    for _ in range(WINDOW_WAIT_ATTEMPTS):
        if (want[CVR_BOX].viewable and fixture.wins[CVR_BOX] == 0):
            fixture.wins[CVR_BOX] = fixture.x.find_mapped_window(
                SCALE_TITLES[CVR_BOX])
        got = measure_boxes(fixture)
        if got == list(want):
            stable += 1
        else:
            stable = 0
        if stable >= 3:
            return
        time.sleep(WINDOW_WAIT_DELAY)
    assert_boxes(fixture, want)


def assert_boxes(fixture, want):
    got = measure_boxes(fixture)
    for index in range(4):
        if (index == CVR_BOX and want[index].viewable and
                fixture.wins[index] == 0):
            fixture.wins[index] = fixture.x.wait_for_window(
                SCALE_TITLES[index], attempts=250, delay=WINDOW_WAIT_DELAY)
            got = measure_boxes(fixture)
        if got[index] != want[index]:
            raise AssertionError(
                "box %d got %s want %s" % (index, got[index], want[index]))
    assert got == list(want), "boxes got %s want %s" % (got, want)


def toggle_scale(fixture, want):
    send_scale_toggle_key(fixture)
    wait_boxes(fixture, want)


def expected_layout(layout, scale):
    stack_x = layout.ox
    cover_x = 0
    playlist_w = (layout.playlist_skin_w if layout.playlist_skin_w > 0
                  else (275 + layout.cover_w if layout.cover_enabled else 275))
    top_h = 116 * scale
    if layout.cover_enabled:
        if layout.cover_right:
            cover_x = layout.ox + 275 * scale + layout.cover_gap
        else:
            cover_x = layout.ox
            stack_x = layout.ox + layout.cover_w * scale
    out = [Box() for _ in range(4)]
    out[MAIN_BOX] = Box(
        stack_x, layout.oy if layout.main_top else layout.oy + top_h,
        275 * scale, 116 * scale, True)
    out[EQ_BOX] = Box(
        stack_x, layout.oy + top_h if layout.main_top else layout.oy,
        275 * scale, 116 * scale, True)
    out[PL_BOX] = Box(
        layout.ox, layout.oy + 232 * scale,
        playlist_w * scale, 232 * scale, True)
    if layout.cover_enabled:
        out[CVR_BOX] = Box(
            cover_x, layout.oy,
            layout.cover_w * scale, layout.cover_h * scale, True)
    return out


def expected_enlarged_default(scale, eq_linked, pl_shaded=False):
    s = scale if scale > 0 else 1
    eq_s = s if eq_linked else 1
    x0 = (2560 - 550 * s) // 2
    y0 = (1440 - 464 * s) // 2
    return [
        Box(x0, y0, 275 * s, 116 * s, True),
        Box(x0, y0 + 116 * s, 275 * eq_s, 116 * eq_s, True),
        Box(x0 + 275 * s, y0, 275 * s, 232 * s, True),
        Box(x0, y0 + 232 * s, 550 * s,
            (14 if pl_shaded else 232) * s, True),
    ]


def default_boxes(scale, eq_linked, cover):
    out = expected_enlarged_default(scale, eq_linked, False)
    if not cover:
        out[CVR_BOX] = Box()
    return out


def layout_config(layout):
    r = expected_layout(layout, layout.scale)
    text = (
        "[xmms]\n"
        "save_window_positions=TRUE\n"
        "snap_windows=%s\n"
        "snap_distance=10\n"
        "eq_doublesize_linked=%s\n"
        "player_x=%d\nplayer_y=%d\n"
        "equalizer_x=%d\nequalizer_y=%d\n"
        "playlist_x=%d\nplaylist_y=%d\n"
        "playlist_width=%d\nplaylist_height=232\n"
        "player_visible=TRUE\nplaylist_visible=TRUE\n"
        "equalizer_visible=TRUE\n"
        "player_shaded=%s\n"
        "skin_scale=%d.0\nskin_autoscale=FALSE\n"
        "skin_enlarge=FALSE\nwindow_scale=%d\n"
    ) % (
        "TRUE" if layout.snap else "FALSE",
        "TRUE" if layout.eq_linked else "FALSE",
        r[MAIN_BOX].x, r[MAIN_BOX].y, r[EQ_BOX].x, r[EQ_BOX].y,
        r[PL_BOX].x, r[PL_BOX].y, r[PL_BOX].width // layout.scale,
        "TRUE" if layout.player_shaded else "FALSE",
        layout.scale, layout.scale,
    )
    if layout.cover_enabled:
        text += (
            "enabled_gplugins=libcoverviewerxp.so\n"
            "[coverviewerxp]\n"
            "coverviewerxp_default_applied=TRUE\n"
            "auto_hide=%s\n"
            "window_x=%d\nwindow_y=%d\n"
            "window_width=%d\nwindow_height=%d\n"
        ) % (
            "TRUE" if layout.auto_hide else "FALSE",
            r[CVR_BOX].x, r[CVR_BOX].y,
            layout.cover_w, layout.cover_h,
        )
    return text


def shaded_config():
    return (
        "[xmms]\n"
        "save_window_positions=TRUE\nsnap_windows=TRUE\nsnap_distance=10\n"
        "player_x=40\nplayer_y=40\n"
        "equalizer_x=40\nequalizer_y=54\n"
        "playlist_x=40\nplaylist_y=170\n"
        "playlist_width=300\nplaylist_height=232\n"
        "player_visible=TRUE\nplaylist_visible=TRUE\nequalizer_visible=TRUE\n"
        "player_shaded=TRUE\n"
        "skin_scale=1.0\nskin_autoscale=FALSE\nskin_enlarge=FALSE\n"
        "window_scale=1\n"
    )


def unlinked_config():
    return (
        "[xmms]\n"
        "save_window_positions=TRUE\nsnap_windows=TRUE\nsnap_distance=10\n"
        "eq_doublesize_linked=FALSE\n"
        "player_x=40\nplayer_y=40\n"
        "equalizer_x=40\nequalizer_y=156\n"
        "playlist_x=40\nplaylist_y=272\n"
        "playlist_width=300\nplaylist_height=232\n"
        "player_visible=TRUE\nplaylist_visible=TRUE\nequalizer_visible=TRUE\n"
        "skin_scale=1.0\nskin_autoscale=FALSE\nskin_enlarge=FALSE\n"
        "window_scale=1\n"
    )


def _tiny_png():
    width = height = 16
    raw = b"".join(b"\x00" + b"\xff\x00\x00" * width for _ in range(height))

    def chunk(kind, data):
        return (struct.pack(">I", len(data)) + kind + data +
                struct.pack(">I", zlib.crc32(kind + data) & 0xffffffff))

    header = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) +
            chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def write_track_with_cover(fixture):
    data_bytes = 8000 * 8
    wav = (
        b"RIFF" + struct.pack("<I", 36 + data_bytes) +
        b"WAVEfmt " + struct.pack("<I", 16) +
        struct.pack("<HHIIHH", 1, 1, 8000, 8000, 1, 8) +
        b"data" + struct.pack("<I", data_bytes) +
        b"\0" * data_bytes
    )
    directory = fixture.runtime_dir / "track"
    directory.mkdir(parents=True, exist_ok=True)
    (directory / "cover.png").write_bytes(_tiny_png())
    wav_path = directory / "track.wav"
    wav_path.write_bytes(wav)
    return str(wav_path)


def run_control_helper(fixture, wav_path):
    env = dict(os.environ)
    env.pop("WAYLAND_DISPLAY", None)
    env.pop("XMMS_SOCKET_ABSTRACT", None)
    env.pop("XMMS_USER_DIR", None)
    env.update({
        "DISPLAY": fixture.display_name,
        "HOME": str(fixture.runtime_dir),
        "TMPDIR": str(fixture.runtime_dir),
        "GDK_BACKEND": "x11",
        "GSK_RENDERER": "cairo",
    })
    import subprocess
    result = subprocess.run(
        [classic_binary(), "-e", wav_path], env=env,
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
        timeout=30, check=False,
    )
    assert result.returncode == 0, "control helper exited %d" % result.returncode


# ---- Resource manager (XA_RESOURCE_MANAGER) helpers -----------------------

_X11 = ctypes.CDLL(ctypes.util.find_library("X11") or "libX11.so.6")
_X11.XInternAtom.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_int]
_X11.XInternAtom.restype = ctypes.c_ulong
_X11.XGetWindowProperty.argtypes = [
    ctypes.c_void_p, ctypes.c_ulong, ctypes.c_ulong, ctypes.c_long,
    ctypes.c_long, ctypes.c_int, ctypes.c_ulong,
    ctypes.POINTER(ctypes.c_ulong), ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_ulong), ctypes.POINTER(ctypes.c_ulong),
    ctypes.POINTER(ctypes.c_void_p),
]
_X11.XGetWindowProperty.restype = ctypes.c_int
_X11.XChangeProperty.argtypes = [
    ctypes.c_void_p, ctypes.c_ulong, ctypes.c_ulong, ctypes.c_ulong,
    ctypes.c_int, ctypes.c_int, ctypes.c_void_p, ctypes.c_int,
]
_X11.XChangeProperty.restype = ctypes.c_int
_X11.XDeleteProperty.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.c_ulong]
_X11.XDeleteProperty.restype = ctypes.c_int
_X11.XFree.argtypes = [ctypes.c_void_p]
_X11.XFree.restype = ctypes.c_int
_X11.XSync.argtypes = [ctypes.c_void_p, ctypes.c_int]
_X11.XSync.restype = ctypes.c_int

_XA_STRING = 31


def read_resource_manager(x):
    atom = _X11.XInternAtom(x.display, b"RESOURCE_MANAGER", 0)
    actual_type = ctypes.c_ulong()
    actual_format = ctypes.c_int()
    nitems = ctypes.c_ulong()
    remaining = ctypes.c_ulong()
    data = ctypes.c_void_p()
    status = _X11.XGetWindowProperty(
        x.display, x.root, atom, 0, 8192, 0, _XA_STRING,
        ctypes.byref(actual_type), ctypes.byref(actual_format),
        ctypes.byref(nitems), ctypes.byref(remaining), ctypes.byref(data),
    )
    if status == 0 and actual_type.value == _XA_STRING and data.value:
        try:
            return ctypes.string_at(data.value, nitems.value).decode("utf-8")
        finally:
            _X11.XFree(data)
    return None


def write_resource_manager(x, value):
    atom = _X11.XInternAtom(x.display, b"RESOURCE_MANAGER", 0)
    if value is None:
        _X11.XDeleteProperty(x.display, x.root, atom)
    else:
        encoded = value.encode("utf-8")
        _X11.XChangeProperty(
            x.display, x.root, atom, _XA_STRING, 8, 0, encoded, len(encoded),
        )
    _X11.XSync(x.display, 0)


# ---- Sync gate FIFO injection --------------------------------------------

def sync_gate_payload(enlarged):
    text = "[xmms]\nskin_enlarge=%s\n" % ("TRUE" if enlarged else "FALSE")
    text += "#" + "x" * (SNAP_GATE_BYTES - 2 - len(text)) + "\n"
    assert len(text) == SNAP_GATE_BYTES
    return text.encode()


def sync_gate_target(fifo_path):
    fifo = str(fifo_path)
    base = len(fifo)
    assert base <= SNAP_GATE_BYTES
    slash = fifo.rfind("/")
    assert slash >= 0
    extra = SNAP_GATE_BYTES - base
    target = fifo[:slash + 1] + "/" * extra + fifo[slash + 1:]
    assert len(target) == SNAP_GATE_BYTES
    return target


def install_sync_gate(fixture, name):
    directory = fixture.runtime_dir / ".xmms"
    fifo = directory / name
    link_path = directory / "sync-gate-link"
    sync_path = directory / "config.sync"
    target = sync_gate_target(fifo)
    if fifo.exists():
        fifo.unlink()
    os.mkfifo(fifo, 0o600)
    if link_path.exists() or link_path.is_symlink():
        link_path.unlink()
    os.symlink(target, link_path)
    os.rename(link_path, sync_path)
    return fifo


def open_sync_gate_writer(fifo):
    for _ in range(SNAP_GATE_ATTEMPTS):
        try:
            return os.open(fifo, os.O_WRONLY | os.O_NONBLOCK | os.O_CLOEXEC)
        except OSError:
            time.sleep(0.001)
    return -1


def write_sync_gate(fd, payload):
    view = memoryview(payload)
    while view:
        written = os.write(fd, view)
        assert written > 0
        view = view[written:]


# ---- Resize snapping fixture ---------------------------------------------

class SnapFixture:
    def __init__(self, runtime_dir):
        self.runtime_dir = Path(runtime_dir)
        self.x = None
        self.child = None
        self.wins = {}


def snap_start(runtime_dir, config, with_cvr):
    runtime = Path(runtime_dir)
    runtime.mkdir(parents=True, exist_ok=True)
    write_config(runtime, config)
    fixture = SnapFixture(runtime)
    display = require_display()
    fixture.child = spawn_player(
        display, runtime, None,
        extra_env={"XMMS_USER_DIR": str(runtime / ".xmms")},
    )
    fixture.x = X11(display)
    reset_x_errors()
    fixture.wins[MAIN_BOX] = fixture.x.wait_for_window(
        "XMMS", attempts=250, delay=0.02)
    fixture.wins[EQ_BOX] = fixture.x.wait_for_window(
        "XMMS Equalizer", attempts=250, delay=0.02)
    assert fixture.wins[MAIN_BOX], "main window did not appear"
    assert fixture.wins[EQ_BOX], "equalizer window did not appear"
    if "playlist_visible=TRUE" in config:
        fixture.wins[PL_BOX] = fixture.x.wait_for_window(
            "XMMS Playlist", attempts=250, delay=0.02)
        assert fixture.wins[PL_BOX], "playlist window did not appear"
    if with_cvr:
        fixture.wins[CVR_BOX] = fixture.x.wait_for_window(
            "CoverViewerXP", attempts=250, delay=0.02)
        assert fixture.wins[CVR_BOX], "cover window did not appear"
    snap_button(fixture.x, False)
    time.sleep(0.1)
    return fixture


def snap_stop(fixture):
    if fixture is None:
        return
    if fixture.child is not None:
        terminate_process(fixture.child)
        fixture.child = None
    if fixture.x is not None:
        fixture.x.close()
        fixture.x = None


def snap_button(x, press):
    x.fake_button(1, press)
    x.sync()


def snap_pointer(x, px, py):
    x.fake_pointer(px, py)
    x.sync()


def snap_press(x, px, py):
    snap_pointer(x, px, py)
    time.sleep(0.06)
    snap_button(x, True)
    time.sleep(0.06)


def snap_drag_to(x, px, py):
    snap_pointer(x, px, py)
    time.sleep(0.12)


def snap_release(x):
    snap_button(x, False)
    time.sleep(0.12)


def snap_measure(fixture, window):
    for _ in range(250):
        box = measure_root_box(fixture.x, window)
        if box is not None:
            return box
        time.sleep(0.02)
    raise AssertionError("window box could not be measured")


def snap_wait_box(fixture, window, expect, timeout_ms=WAIT_BOX_TIMEOUT_MS):
    elapsed = 0
    box = None
    while elapsed <= timeout_ms:
        box = measure_root_box(fixture.x, window)
        if box is not None and box == expect:
            return
        time.sleep(0.02)
        elapsed += 20
    box = measure_root_box(fixture.x, window)
    raise AssertionError(
        "window box: %s; expect %s" % (box, expect))


def snap_drag_cover_grip(fixture, scale, dx_skin, dy_skin):
    box = snap_measure(fixture, fixture.wins[CVR_BOX])
    gx = box.x + box.width - 7 * scale
    gy = box.y + box.height - 7 * scale
    snap_press(fixture.x, gx, gy)
    snap_drag_to(fixture.x, gx + dx_skin * scale, gy + dy_skin * scale)
    snap_release(fixture.x)
