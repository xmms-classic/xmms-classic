"""Shared player, config and geometry helpers for window scenario tests."""
import os
import subprocess
import time
from pathlib import Path

import pytest

from x11_support import (Box, XDisplay, Xvfb, reset_errors, unexpected_error,
                         install_error_handler)

WINDOW_TITLES = ("XMMS", "XMMS Equalizer", "CoverViewerXP", "XMMS Playlist")
MAIN_IDX, EQ_IDX, CVR_IDX, PL_IDX = range(4)


def classic_binary():
    path = os.environ.get("XMMS_CLASSIC_BIN")
    if not path:
        pytest.fail(
            "XMMS_CLASSIC_BIN is not set; the Meson registration must pass "
            "the built xmms-classic path"
        )
    return path


def profile_client():
    path = os.environ.get("XMMS_PROFILE_CLIENT")
    if not path or not Path(path).exists():
        pytest.fail(
            "XMMS_PROFILE_CLIENT is not set; the Meson registration must "
            "pass the built test-profile-client path"
        )
    return path


def require_display():
    if not os.environ.get("DISPLAY"):
        pytest.fail(
            "DISPLAY is not set; run through the test runner with --xvfb"
        )


def require_xvfb():
    if not os.environ.get("XMMS_CLASSIC_BIN"):
        classic_binary()
    from x11_support import xvfb_available
    if not xvfb_available():
        pytest.skip("SKIP: Xvfb is not available")


def ui_case_set_representative():
    return os.environ.get("XMMS_UI_CASE_SET") == "representative"


def ui_case_scale_limit():
    return 1 if ui_case_set_representative() else 3


class Player:
    def __init__(self, proc, env, log):
        self.proc = proc
        self.env = env
        self.log = log

    @property
    def pid(self):
        return self.proc.pid

    def alive(self):
        return self.proc.poll() is None

    def terminate(self):
        if self.proc.poll() is not None:
            return
        self.proc.terminate()
        try:
            self.proc.wait(timeout=5)
        except subprocess.TimeoutExpired:
            self.proc.kill()
            self.proc.wait(timeout=5)
        if self.log:
            self.log.close()

    def wait(self, timeout=10.0):
        try:
            return self.proc.wait(timeout=timeout)
        except subprocess.TimeoutExpired:
            return None

    def log_tail(self, lines=40):
        try:
            path = Path(self.log.name)
            if not path.exists():
                return ""
            text = path.read_text(errors="replace").splitlines()
            return "\n".join(text[-lines:])
        except Exception:
            return ""


def player_env(base, **changes):
    env = dict(base)
    for name, value in changes.items():
        if value is None:
            env.pop(name, None)
        else:
            env[name] = value
    return env


def spawn_player(env, root=None, binary=None, log_name="xmms.log"):
    root = Path(root) if root is not None else Path(os.environ.get(
        "TMPDIR", "/tmp"))
    log_path = root / log_name
    log_path.parent.mkdir(parents=True, exist_ok=True)
    handle = open(log_path, "wb")
    proc = subprocess.Popen(
        [binary or classic_binary()],
        env=env,
        stdout=handle,
        stderr=subprocess.STDOUT,
        stdin=subprocess.DEVNULL,
    )
    return Player(proc, env, handle)


def quit_cleanly(player, timeout=10.0):
    """Quit through the control socket and require a clean exit status."""
    client = profile_client()
    running = subprocess.run(
        [client, "is-running"], env=player.env, capture_output=True,
        timeout=30, check=False,
    )
    if running.returncode != 0:
        pytest.fail(
            "player is not running on the control socket\n%s"
            % player.log_tail()
        )
    quit_result = subprocess.run(
        [client, "quit"], env=player.env, capture_output=True, timeout=30,
        check=False,
    )
    if quit_result.returncode != 0:
        pytest.fail(
            "quit command failed for player\n%s" % player.log_tail()
        )
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if player.proc.poll() is not None:
            break
        time.sleep(0.02)
    if player.proc.poll() is None:
        player.terminate()
        pytest.fail("player did not exit after quit\n%s" % player.log_tail())
    status = player.proc.returncode
    if player.log:
        player.log.close()
    assert status == 0, (
        "clean quit exits with status 0 (status=%s)\n%s"
        % (status, player.log_tail())
    )


def write_config_text(directory, content):
    directory = Path(directory)
    directory.mkdir(parents=True, exist_ok=True)
    (directory / "config").write_text(content)


def write_home_config(home, content):
    write_config_text(Path(home) / ".xmms", content)


def config_path(home):
    return Path(home) / ".xmms" / "config"


def parse_config(path):
    sections = {}
    section = None
    text = Path(path).read_text(errors="replace")
    for raw in text.splitlines():
        line = raw.strip()
        if not line or line.startswith("#") or line.startswith(";"):
            continue
        if line.startswith("[") and line.endswith("]"):
            section = line[1:-1].strip()
            sections.setdefault(section, {})
            continue
        if "=" in line and section is not None:
            key, value = line.split("=", 1)
            sections.setdefault(section, {})[key.strip()] = value.strip()
    return sections


def config_get(path, section, key):
    return parse_config(path).get(section, {}).get(key)


def assert_config_int(path, section, key, expected):
    value = config_get(path, section, key)
    assert value is not None, "missing %s.%s in %s" % (section, key, path)
    try:
        got = int(value)
    except ValueError:
        pytest.fail("%s.%s is not an integer: %r" % (section, key, value))
    assert got == expected, "%s.%s is %d, expected %d" % (
        section, key, got, expected)


def assert_no_config_int(path, section, key):
    value = config_get(path, section, key)
    if value is not None:
        try:
            int(value)
        except ValueError:
            return
        pytest.fail("%s.%s should be absent, found %s" % (section, key, value))


def assert_config_bool(path, section, key, expected):
    value = config_get(path, section, key)
    assert value is not None, "missing %s.%s in %s" % (section, key, path)
    truth = str(value).strip().upper() in ("TRUE", "1", "YES")
    assert truth == expected, "%s.%s is %r, expected %s" % (
        section, key, value, expected)


def assert_config_string(path, section, key, expected):
    value = config_get(path, section, key)
    assert value == expected, "%s.%s is %r, expected %r" % (
        section, key, value, expected
    )


def find_windows(display, attempts=2500, delay=0.001):
    wins = [0, 0, 0, 0]
    for _ in range(attempts):
        all_found = True
        for index, title in enumerate(WINDOW_TITLES):
            if not wins[index]:
                wins[index] = display.find_mapped_window(title)
            if not wins[index]:
                all_found = False
        if all_found:
            return wins
        time.sleep(delay)
    pytest.fail("window set not found: %r" % (wins,))


def reg_find_windows(display, attempts=250, delay=0.02):
    wins = []
    for title in WINDOW_TITLES:
        window = display.wait_for_window(title, attempts=attempts,
                                         delay=delay)
        if not window:
            pytest.fail("missing window %r" % title)
        wins.append(window)
    return wins


def wait_stable(display, wins, stable_needed=8, attempts=500, delay=0.02):
    prev = None
    stable = 0
    for _ in range(attempts):
        boxes = [display.measure(window) for window in wins]
        if all(box is not None for box in boxes):
            if prev is not None and boxes == prev:
                stable += 1
            else:
                stable = 1
            prev = boxes
            if stable >= stable_needed:
                return prev
        else:
            stable = 0
            prev = None
        time.sleep(delay)
    pytest.fail("windows did not settle; last=%r" % (prev,))


def wait_stable_box(display, window, stable_needed=4, attempts=500,
                    delay=0.005):
    prev = None
    stable = 0
    for _ in range(attempts):
        box = display.measure(window)
        if box is not None and prev is not None and box == prev:
            stable += 1
            if stable >= stable_needed:
                return box
        elif box is not None:
            stable = 1
            prev = box
        else:
            stable = 0
            prev = None
        time.sleep(delay)
    pytest.fail("window did not settle; last=%r" % (prev,))


def wait_boxes(display, wins, want, stable_needed=4, attempts=500,
               delay=0.02):
    stable = 0
    last = None
    for _ in range(attempts):
        boxes = [display.measure(window) for window in wins]
        if all(box is not None for box in boxes) and boxes == list(want):
            stable += 1
            if stable >= stable_needed:
                return
        else:
            stable = 0
            if all(box is not None for box in boxes):
                last = boxes
        time.sleep(delay)
    detail = ""
    if last:
        detail = "; last=" + ", ".join(
            "%s want %s" % (got, expected)
            for got, expected in zip(last, want)
        )
    pytest.fail("window boxes did not match %r%s" % (list(want), detail))


def wait_box_equal(display, window, want, attempts=250, delay=0.02):
    got = None
    for _ in range(attempts):
        got = display.measure(window)
        if got == want:
            return got
        time.sleep(delay)
    pytest.fail("window box %r, want %r" % (got, want))


def open_display(name=None, attempts=50, delay=0.02):
    display = XDisplay(name, open_attempts=attempts, open_delay=delay)
    install_error_handler()
    reset_errors()
    return display


def check_no_x_errors():
    assert unexpected_error() == 0, (
        "unexpected X error code %d" % unexpected_error()
    )


def send_ctrl_d(display, window):
    display.set_input_focus(window)
    control = display.keycode(0xFFE3)
    key = display.keycode(0x64)
    from x11_support import XTestFakeKeyEvent, CURRENT_TIME
    handle = display.handle
    XTestFakeKeyEvent(handle, control, 1, CURRENT_TIME)
    XTestFakeKeyEvent(handle, key, 1, CURRENT_TIME)
    XTestFakeKeyEvent(handle, key, 0, CURRENT_TIME)
    XTestFakeKeyEvent(handle, control, 0, CURRENT_TIME)
    display.sync(False)


def trigger_bring_into_view(display, main_window):
    display.set_input_focus(main_window)
    from x11_support import XTestFakeKeyEvent, CURRENT_TIME
    handle = display.handle
    control = display.keycode(0xFFE3)
    shift = display.keycode(0xFFE1)
    key = display.keycode(0x62)
    XTestFakeKeyEvent(handle, control, 1, CURRENT_TIME)
    XTestFakeKeyEvent(handle, shift, 1, CURRENT_TIME)
    XTestFakeKeyEvent(handle, key, 1, CURRENT_TIME)
    XTestFakeKeyEvent(handle, key, 0, CURRENT_TIME)
    XTestFakeKeyEvent(handle, shift, 0, CURRENT_TIME)
    XTestFakeKeyEvent(handle, control, 0, CURRENT_TIME)
    display.sync(False)
    time.sleep(0.3)


def pinned_config(content):
    section = "[coverviewerxp]\n"
    mark = "coverviewerxp_default_applied=TRUE\n"
    if "coverviewerxp_default_applied=" in content:
        return content
    if section in content:
        head, _, tail = content.partition(section)
        return head + section + mark + tail
    suffix = "" if content.endswith("\n") else "\n"
    return content + suffix + section + mark


def write_pinned_home_config(home, content):
    write_home_config(home, pinned_config(content))


def drag_config(scale, cover_only=False, gdk_scale=None):
    content = (
        "[xmms]\n"
        "window_scale=%d\n"
        "skin_autoscale=FALSE\n"
        "skin_enlarge=FALSE\n"
        "skin_scale=%d.0\n"
        "snap_windows=FALSE\n"
        "player_visible=TRUE\n"
        "player_x=900\n"
        "player_y=900\n"
        "equalizer_visible=FALSE\n"
        "playlist_visible=%s\n"
        "playlist_x=300\n"
        "playlist_y=400\n"
        "playlist_width=300\n"
        "playlist_height=120\n"
        % (scale, scale, "FALSE" if cover_only else "TRUE")
    )
    if cover_only:
        content += (
            "enabled_gplugins=libcoverviewerxp.so\n"
            "[coverviewerxp]\n"
            "coverviewerxp_default_applied=TRUE\n"
            "auto_hide=FALSE\n"
            "window_x=20\nwindow_y=20\n"
            "window_width=250\nwindow_height=230\n"
        )
    return content


def spawn_drag_player(root, config, display_name, gdk_scale=None):
    write_pinned_home_config(root, config)
    changes = {
        "HOME": str(root), "TMPDIR": str(root), "GDK_BACKEND": "x11",
        "WAYLAND_DISPLAY": None, "DISPLAY": display_name,
    }
    if gdk_scale is not None:
        changes["GDK_SCALE"] = gdk_scale
    return spawn_player(player_env(os.environ, **changes), root=root)


def wait_drag_settled(display, window, attempts=200, delay=0.02):
    return wait_stable_box(display, window, stable_needed=4,
                           attempts=attempts, delay=delay)


def wait_for_box(display, window, want, attempts=200, delay=0.02):
    current = None
    for _ in range(attempts):
        current = display.measure(window)
        if current == want:
            return current
        time.sleep(delay)
    pytest.fail("window box %r, want %r" % (current, want))


def slow_drag(display, window, start, dx, dy):
    want = Box(start.x + dx, start.y + dy, start.width, start.height)
    display.pointer(start.x + 100, start.y + 5)
    time.sleep(0.06)
    display.button(True)
    time.sleep(0.15)
    display.pointer(start.x + 100 + dx, start.y + 5 + dy)
    moved = wait_for_box(display, window, want)
    display.button(False)
    result = wait_drag_settled(display, window)
    assert moved == result
    return result


def fast_drag(display, window, start, dx, dy):
    want = Box(start.x + dx, start.y + dy, start.width, start.height)
    display.pointer(start.x + 100, start.y + 5)
    time.sleep(0.06)
    from x11_support import XTestFakeButtonEvent, XTestFakeMotionEvent
    from x11_support import CURRENT_TIME
    XTestFakeButtonEvent(display.handle, 1, 1, CURRENT_TIME)
    XTestFakeMotionEvent(display.handle, -1, int(start.x + 100 + dx),
                         int(start.y + 5 + dy), CURRENT_TIME)
    display.sync(False)
    moved = wait_for_box(display, window, want)
    XTestFakeButtonEvent(display.handle, 1, 0, CURRENT_TIME)
    display.sync(False)
    result = wait_drag_settled(display, window)
    assert moved == result
    return result


def check_continuous_drag(display, window, start):
    from x11_support import STRUCTURE_NOTIFY_MASK
    display.select_input(window, STRUCTURE_NOTIFY_MASK)
    display.pointer(start.x + 100, start.y + 5)
    display.button(True)
    time.sleep(0.06)
    last = start.x
    for pass_index in (0, 1):
        step = -120 if pass_index else 120
        end = last + step * 2
        display.grab_server()
        display.pointer(last + 100 + step, start.y + 5)
        time.sleep(0.04)
        display.pointer(end + 100, start.y + 5)
        display.ungrab_server()
        display.sync(False)
        wait_drag_settled(display, window)
        for x in display.check_configure_notify(window):
            assert min(last, end) <= x <= max(last, end)
            last = x
        assert last == end
    display.button(False)


def covered_drag(display, window, start, dx, dy):
    want = Box(start.x + dx, start.y + dy, start.width, start.height)
    display.pointer(start.x + 100, start.y + 5)
    display.button(True)
    time.sleep(0.06)
    obstacle = display.create_simple_window(
        start.x + start.width // 2, start.y,
        start.width // 2, start.height, background=0x808080)
    display.map_raised(obstacle)
    display.pointer(start.x + 100 + dx, start.y + 5 + dy)
    wait_for_box(display, window, want)
    display.destroy_window(obstacle)
    display.sync(False)
    display.button(False)
    moved = wait_drag_settled(display, window)
    assert moved == want


def spawn_isolated_player(root, user_dir=None, extra_env=None,
                          binary=None):
    """Spawn an isolated player process with a private home and profile."""
    root = Path(root)
    home = root / "home"
    home.mkdir(parents=True, exist_ok=True)
    os.chmod(home, 0o700)
    env = dict(os.environ)
    env["HOME"] = str(home)
    if user_dir is None:
        env.pop("XMMS_USER_DIR", None)
    else:
        env["XMMS_USER_DIR"] = str(user_dir)
    env["GDK_BACKEND"] = "x11"
    env["GSK_RENDERER"] = "cairo"
    env.pop("WAYLAND_DISPLAY", None)
    env.pop("XMMS_SOCKET_ABSTRACT", None)
    env.update(extra_env or {})
    return spawn_player(env, root=root, binary=binary)


def xvfb_or_skip(geometry):
    return Xvfb(geometry)


def player_manager(tmp_path):
    proc_list = []

    def spawn(env, root=None):
        player = spawn_player(env, root=root, log_name=(
            "xmms-%d.log" % len(proc_list)))
        proc_list.append(player)
        return player

    def cleanup():
        for player in proc_list:
            if player.alive():
                player.terminate()
            elif player.log:
                try:
                    player.log.close()
                except Exception:
                    pass

    return spawn, cleanup
