"""Window-manager aware enlarged layout scenarios (xmms-classic-tzkp.3.7).

Covers the former native layout scenario over 6144x3456 with GDK_SCALE=2 and the
mini window manager: entering enlarged layout docks the windows into a scale
3 arrangement, toggles converge, and Ctrl+D works from the cover window.

TAP paths: /enlarge/wm/layout/gdk/scale2/entry/and/restore,
/enlarge/wm/layout/rapid/toggles/converge,
/enlarge/wm/layout/ctrl/d/works/from/cover/window.
"""
import time

from scale_scenario import (
    Box, launch_mini_wm, require_display, write_config,
)
from x11_support import (
    X11, reset_x_errors, spawn, terminate_process, x_error_count,
)

W_MAIN, W_EQ, W_PL, W_CVR = 0, 1, 2, 3
WINDOW_NAMES = ("XMMS", "XMMS Equalizer", "XMMS Playlist", "CoverViewerXP")
WINDOW_WAIT_ATTEMPTS = 250
WINDOW_WAIT_DELAY = 0.02
DEADLINE_SECONDS = 10.0

CASE_CONFIG = (
    "[xmms]\n"
    "save_window_positions=TRUE\nsnap_windows=FALSE\nsnap_distance=10\n"
    "eq_doublesize_linked=TRUE\n"
    "player_x=400\nplayer_y=300\n"
    "equalizer_x=400\nequalizer_y=532\n"
    "playlist_x=1000\nplaylist_y=1000\n"
    "playlist_width=300\nplaylist_height=232\n"
    "player_visible=TRUE\nplaylist_visible=TRUE\nequalizer_visible=TRUE\n"
    "skin_scale=2.0\nskin_autoscale=FALSE\n"
    "skin_enlarge=FALSE\nwindow_scale=2\n"
    "enabled_gplugins=libcoverviewerxp.so\n"
    "[coverviewerxp]\n"
    "coverviewerxp_default_applied=TRUE\nauto_hide=FALSE\n"
    "window_x=1400\nwindow_y=500\n"
    "window_width=300\nwindow_height=232\n"
)


class Case:
    def __init__(self, runtime):
        self.runtime = runtime
        self.x = None
        self.player = None
        self.wm = None
        self.log_path = runtime / "player.log"
        self.win = [0, 0, 0, 0]


def needs_deadline():
    return time.monotonic() + DEADLINE_SECONDS


def measure(x, window):
    if not window:
        return Box()
    attributes = x.attrs(window)
    if attributes is None:
        return Box()
    x0, y0 = x.root_origin(window)
    return Box(x0, y0, attributes.width, attributes.height,
               attributes.map_state == 2)


def spawn_player(case, display):
    import os
    env = dict(os.environ)
    env.pop("XDG_CURRENT_DESKTOP", None)
    env.pop("XMMS_USER_DIR", None)
    env.pop("XMMS_SOCKET_ABSTRACT", None)
    env.pop("WAYLAND_DISPLAY", None)
    env.update({
        "GTK_USE_PORTAL": "0",
        "GDK_DEBUG": "no-portals",
        "GSK_RENDERER": "cairo",
        "DISPLAY": display,
        "GDK_SCALE": "2",
        "HOME": str(case.runtime),
        "TMPDIR": str(case.runtime),
    })
    from x11_support import classic_binary
    return spawn([classic_binary()], case.runtime, case.log_path, env)


def find_windows(case):
    deadline = needs_deadline()
    for index, title in enumerate(WINDOW_NAMES):
        while time.monotonic() < deadline and case.win[index] == 0:
            case.win[index] = case.x.find_mapped_window(title)
            if case.win[index] == 0:
                time.sleep(WINDOW_WAIT_DELAY)
    got = [measure(case.x, window) for window in case.win]
    assert all(case.win), "window timeout: %s" % got


def start_case(runtime):
    display = require_display()
    runtime.mkdir(parents=True, exist_ok=True)
    write_config(runtime, CASE_CONFIG)
    case = Case(runtime)
    case.x = X11(display)
    reset_x_errors()
    case.wm = launch_mini_wm(display, runtime)
    assert case.wm.poll() is None, "mini-wm exited immediately"
    case.player = spawn_player(case, display)
    find_windows(case)
    time.sleep(1.5)
    return case


def stop_case(case):
    if case is None:
        return
    if case.player is not None:
        terminate_process(case.player)
        case.player = None
    if case.wm is not None:
        terminate_process(case.wm)
        case.wm = None
    if case.x is not None:
        case.x.close()
        case.x = None


def send_ctrl_d_to(case, target):
    case.x.send_key(target, "d", ("Control_L",))


def measure_all(case):
    out = []
    for index in range(4):
        if index == W_CVR and case.win[index] == 0:
            case.win[index] = case.x.wait_for_window(
                "CoverViewerXP", attempts=50, delay=WINDOW_WAIT_DELAY)
        out.append(measure(case.x, case.win[index]))
    return out


def overlap_px2(a, b):
    ix = min(a.x + a.width, b.x + b.width) - max(a.x, b.x)
    iy = min(a.y + a.height, b.y + b.height) - max(a.y, b.y)
    return ix * iy if ix > 0 and iy > 0 else 0


def entry_matches(rects):
    s = 3 if rects[W_MAIN].width >= 700 else (
        2 if rects[W_MAIN].width >= 400 else 1)
    if s != 3:
        return False
    pairs = (
        (W_MAIN, W_EQ), (W_MAIN, W_PL), (W_MAIN, W_CVR), (W_EQ, W_PL),
    )
    for left, right in pairs:
        if overlap_px2(rects[left], rects[right]):
            return False
    main = rects[W_MAIN]
    eq = rects[W_EQ]
    pl = rects[W_PL]
    cvr = rects[W_CVR]
    if eq.x != main.x or eq.y != main.y + 116 * s:
        return False
    if (pl.x != main.x or pl.y != main.y + 232 * s or
            pl.width != 550 * s or pl.height != 232 * s):
        return False
    return cvr.x == main.x + main.width and cvr.y == main.y


def same_rects(a, b):
    return list(a) == list(b)


def wait_for_boxes(case, want):
    deadline = needs_deadline()
    stable = 0
    got = [Box() for _ in range(4)]
    while time.monotonic() < deadline and stable < 3:
        got = measure_all(case)
        stable = stable + 1 if same_rects(got, want) else 0
        time.sleep(WINDOW_WAIT_DELAY)
    if stable < 3:
        got = measure_all(case)
        raise AssertionError("got %s want %s" % (got, list(want)))


def wait_for_cover_window(case):
    deadline = needs_deadline()
    window = 0
    while time.monotonic() < deadline:
        window = case.x.find_mapped_window("CoverViewerXP")
        if window:
            case.win[W_CVR] = window
            return window
        time.sleep(WINDOW_WAIT_DELAY)
    case.win[W_CVR] = 0
    got = [measure(case.x, item) for item in case.win]
    raise AssertionError("cover timeout: %s" % got)


def wait_for_entry(case):
    deadline = needs_deadline()
    stable = 0
    out = [Box() for _ in range(4)]
    while time.monotonic() < deadline:
        nxt = measure_all(case)
        if entry_matches(nxt) and (stable == 0 or same_rects(nxt, out)):
            stable += 1
        else:
            stable = 0
        out = nxt
        if stable >= 3:
            return out
        time.sleep(WINDOW_WAIT_DELAY)
    out = measure_all(case)
    raise AssertionError("entry timeout: %s" % out)


def test_gdk_scale2_entry_and_restore(tmp_path):
    require_display()
    case = start_case(tmp_path)
    try:
        base = measure_all(case)
        send_ctrl_d_to(case, case.win[W_MAIN])
        want = wait_for_entry(case)
        assert entry_matches(want)
        send_ctrl_d_to(case, case.win[W_MAIN])
        wait_for_boxes(case, base)
        case.x.sync()
        assert x_error_count() == 0
    finally:
        stop_case(case)


def test_rapid_toggles_converge(tmp_path):
    require_display()
    case = start_case(tmp_path)
    try:
        for _ in range(11):
            send_ctrl_d_to(case, case.win[W_MAIN])
            time.sleep(0.035)
        got = wait_for_entry(case)
        assert entry_matches(got)
        case.x.sync()
        assert x_error_count() == 0
    finally:
        stop_case(case)


def test_ctrl_d_works_from_cover_window(tmp_path):
    require_display()
    case = start_case(tmp_path)
    try:
        base = measure_all(case)
        send_ctrl_d_to(case, wait_for_cover_window(case))
        entry = wait_for_entry(case)
        assert entry_matches(entry)
        send_ctrl_d_to(case, wait_for_cover_window(case))
        wait_for_boxes(case, base)
        case.x.sync()
        assert x_error_count() == 0
    finally:
        stop_case(case)
