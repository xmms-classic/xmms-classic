"""Window-manager aware enlarged layout scenarios (xmms-classic-tzkp.3.7).

Exercise the mini window manager at GDK_SCALE=2, including a display with
reserved desktop space and a saved layout that obscures the controls.
"""
from ctypes import c_ulong
import time

from scale_scenario import (
    Box, launch_mini_wm, require_display, write_config,
)
from window_support import assert_config_int
from x11_support import (
    Display, X11, XA_ATOM, XA_CARDINAL, XA_WINDOW, XDisplay, Xvfb,
    reset_x_errors, spawn, terminate_process, x_error_count,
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
        self.desktop = None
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


def set_workarea(x, area):
    def prop(window, name, kind, *values):
        data = (c_ulong * len(values))(*values)
        x.change_property(window, x.intern_atom(name), kind, 32, data, len(data))

    wm = x.create_simple_window(0, 0, 1, 1)
    for window in (x.root, wm):
        prop(window, "_NET_SUPPORTING_WM_CHECK", XA_WINDOW, wm)
    prop(x.root, "_NET_SUPPORTED", XA_ATOM, x.intern_atom("_NET_WORKAREA"),
         x.intern_atom("_NET_CURRENT_DESKTOP"))
    prop(x.root, "_NET_CURRENT_DESKTOP", XA_CARDINAL, 0)
    prop(x.root, "_NET_WORKAREA", XA_CARDINAL, *area)
    x.sync()


def start_case(runtime, config=CASE_CONFIG, display=None, area=None):
    display = display or require_display()
    runtime.mkdir(parents=True, exist_ok=True)
    write_config(runtime, config)
    case = Case(runtime)
    case.x = X11(display)
    reset_x_errors()
    case.wm = launch_mini_wm(display, runtime)
    assert case.wm.poll() is None, "mini-wm exited immediately"
    if area:
        case.desktop = XDisplay(display)
        set_workarea(case.desktop, area)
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
    if case.desktop:
        case.desktop.close()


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
        assert (want[W_MAIN].x, want[W_MAIN].y) == (
            (6144 - 1650) // 2, (3456 - 1392) // 2)
        send_ctrl_d_to(case, case.win[W_MAIN])
        wait_for_boxes(case, base)
        case.x.sync()
        assert x_error_count() == 0
    finally:
        stop_case(case)


def test_scaled_workarea(tmp_path):
    area = (134, 64, 3706, 2336)
    config = CASE_CONFIG.replace("playlist_x=1000", "playlist_x=3000")
    with Xvfb("3840x2400x24") as server:
        case = start_case(tmp_path, config, server.display, area)
        try:
            base = measure_all(case)
            assert base[W_PL].x == 3000
            send_ctrl_d_to(case, case.win[W_MAIN])
            main = wait_for_entry(case)[W_MAIN]
            assert (main.x, main.y) == (1162, 536)
            send_ctrl_d_to(case, case.win[W_MAIN])
            wait_for_boxes(case, base)
        finally:
            stop_case(case)


def test_restart_obscured_stack(tmp_path):
    config = (
        "[xmms]\nsave_window_positions=TRUE\neq_doublesize_linked=TRUE\n"
        "skin_scale=2.0\nskin_autoscale=FALSE\nskin_enlarge=TRUE\nwindow_scale=3\n"
        "player_visible=TRUE\nequalizer_visible=TRUE\nplaylist_visible=TRUE\n"
        "player_x=446\nplayer_y=420\nequalizer_x=446\nequalizer_y=768\n"
        "playlist_x=752\nplaylist_y=504\nplaylist_width=550\nplaylist_height=348\n"
        "enabled_gplugins=libcoverviewerxp.so\n"
        "[coverviewerxp]\ncoverviewerxp_default_applied=TRUE\nauto_hide=FALSE\n"
        "window_x=1370\nwindow_y=64\nwindow_width=275\nwindow_height=230\n"
    )
    case = start_case(tmp_path, config)
    try:
        repaired = measure_all(case)
        main, eq, pl, cover = repaired
        assert (main.x, main.y) == (446, 420)
        assert eq.y == main.y + main.height and eq.x == main.x
        assert pl.y == eq.y + eq.height and pl.x == main.x
        assert cover.x == main.x + main.width and cover.y == main.y
        assert (pl.width, pl.height, cover.height) == (1650, 1044, 690)
        send_ctrl_d_to(case, case.win[W_MAIN])
        base = [
            Box(main.x, main.y, 550, 232, True),
            Box(main.x, main.y + 232, 550, 232, True),
            Box(main.x, main.y + 464, 1100, 696, True),
            Box(main.x + 550, main.y, 550, 460, True),
        ]
        wait_for_boxes(case, base)
        send_ctrl_d_to(case, case.win[W_MAIN])
        wait_for_entry(case)
        with Display() as display:
            display.send_wm_close(case.win[W_MAIN])
        assert case.player.wait(timeout=DEADLINE_SECONDS) == 0
        path = tmp_path / ".xmms" / "config"
        assert_config_int(path, "coverviewerxp", "window_x", base[W_CVR].x)
        assert_config_int(path, "coverviewerxp", "window_hint_x", base[W_CVR].x)
        case.win = [0, 0, 0, 0]
        case.player = spawn_player(case, require_display())
        find_windows(case)
        wait_for_boxes(case, repaired)
        send_ctrl_d_to(case, case.win[W_MAIN])
        wait_for_boxes(case, base)
    finally:
        stop_case(case)


def test_restart_after_workarea_change(tmp_path):
    # Saved baseline preceded by a 134-pixel dock. The cover still has
    # a monitor hint from the previous enlarged window.
    config = (
        "[xmms]\nsave_window_positions=TRUE\neq_doublesize_linked=TRUE\n"
        "skin_scale=2.0\nskin_autoscale=FALSE\nskin_enlarge=TRUE\nwindow_scale=2\n"
        "player_visible=TRUE\nequalizer_visible=TRUE\nplaylist_visible=TRUE\n"
        "player_x=446\nplayer_y=420\nequalizer_x=446\nequalizer_y=652\n"
        "playlist_x=446\nplaylist_y=884\nplaylist_width=550\nplaylist_height=232\n"
        "enabled_gplugins=libcoverviewerxp.so\n"
        "[coverviewerxp]\ncoverviewerxp_default_applied=TRUE\nauto_hide=FALSE\n"
        "window_x=996\nwindow_y=420\nwindow_width=275\nwindow_height=232\n"
        "window_monitor=screen\nwindow_relative=TRUE\n"
        "window_rel_x=1136\nwindow_rel_y=420\nwindow_hint_x=1270\nwindow_hint_y=420\n"
    )
    case = start_case(tmp_path, config)
    try:
        main, eq, pl, cover = measure_all(case)
        assert main.x == eq.x == pl.x == 446
        assert eq.y == main.y + main.height
        assert pl.y == eq.y + eq.height
        assert cover.x == main.x + main.width and cover.y == main.y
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
