"""Minimal ctypes bindings to Xlib and XTest for process-level UI tests.

The pytest environment depends only on pytest, so the X11 interaction used
by the migrated shell-driven UI scenarios is expressed here through the
system libX11 and libXtst shared libraries. The bindings cover only the
window, input, geometry and image operations those cases need.
"""
import ctypes
import ctypes.util
import os
import signal
import subprocess
import time
from pathlib import Path

import pytest

BAD_WINDOW = 3
IS_VIEWABLE = 2
ALL_PLANES = ctypes.c_ulong(-1).value
Z_PIXMAP = 2
CW_BACK_PIXEL = 1 << 1
CW_OVERRIDE_REDIRECT = 1 << 9


class XWindowAttributes(ctypes.Structure):
    _fields_ = [
        ("x", ctypes.c_int),
        ("y", ctypes.c_int),
        ("width", ctypes.c_int),
        ("height", ctypes.c_int),
        ("border_width", ctypes.c_int),
        ("depth", ctypes.c_int),
        ("visual", ctypes.c_void_p),
        ("root", ctypes.c_ulong),
        ("class_", ctypes.c_int),
        ("bit_gravity", ctypes.c_int),
        ("win_gravity", ctypes.c_int),
        ("backing_store", ctypes.c_int),
        ("backing_planes", ctypes.c_ulong),
        ("backing_pixel", ctypes.c_ulong),
        ("save_under", ctypes.c_int),
        ("colormap", ctypes.c_ulong),
        ("map_installed", ctypes.c_int),
        ("map_state", ctypes.c_int),
        ("all_event_masks", ctypes.c_long),
        ("your_event_mask", ctypes.c_long),
        ("do_not_propagate_mask", ctypes.c_long),
        ("override_redirect", ctypes.c_int),
        ("screen", ctypes.c_void_p),
    ]


class XImage(ctypes.Structure):
    _fields_ = [
        ("width", ctypes.c_int),
        ("height", ctypes.c_int),
        ("xoffset", ctypes.c_int),
        ("format", ctypes.c_int),
        ("data", ctypes.c_void_p),
        ("byte_order", ctypes.c_int),
        ("bitmap_unit", ctypes.c_int),
        ("bitmap_bit_order", ctypes.c_int),
        ("bitmap_pad", ctypes.c_int),
        ("depth", ctypes.c_int),
        ("bytes_per_line", ctypes.c_int),
        ("bits_per_pixel", ctypes.c_int),
        ("red_mask", ctypes.c_ulong),
        ("green_mask", ctypes.c_ulong),
        ("blue_mask", ctypes.c_ulong),
        ("obdata", ctypes.c_void_p),
        ("functions", ctypes.c_void_p * 6),
    ]


class XErrorEvent(ctypes.Structure):
    _fields_ = [
        ("type", ctypes.c_int),
        ("display", ctypes.c_void_p),
        ("resourceid", ctypes.c_ulong),
        ("serial", ctypes.c_ulong),
        ("error_code", ctypes.c_ubyte),
        ("request_code", ctypes.c_ubyte),
        ("minor_code", ctypes.c_ubyte),
        ("padding", ctypes.c_ubyte * 5),
    ]


class XSetWindowAttributes(ctypes.Structure):
    _fields_ = [
        ("background_pixmap", ctypes.c_ulong),
        ("background_pixel", ctypes.c_ulong),
        ("border_pixmap", ctypes.c_ulong),
        ("border_pixel", ctypes.c_ulong),
        ("bit_gravity", ctypes.c_int),
        ("win_gravity", ctypes.c_int),
        ("backing_store", ctypes.c_int),
        ("backing_planes", ctypes.c_ulong),
        ("backing_pixel", ctypes.c_ulong),
        ("save_under", ctypes.c_int),
        ("event_mask", ctypes.c_long),
        ("do_not_propagate_mask", ctypes.c_long),
        ("override_redirect", ctypes.c_int),
        ("colormap", ctypes.c_ulong),
        ("cursor", ctypes.c_ulong),
    ]


XErrorHandler = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_void_p, ctypes.c_void_p)

_unexpected_x_errors = []


def _record_x_error(display, event):
    ev = ctypes.cast(event, ctypes.POINTER(XErrorEvent)).contents
    if ev.error_code != BAD_WINDOW:
        _unexpected_x_errors.append((ev.error_code, ev.request_code))
    return 0


_x_error_handler = XErrorHandler(_record_x_error)


def reset_x_errors():
    del _unexpected_x_errors[:]


def x_error_count():
    return len(_unexpected_x_errors)


def _load_libraries():
    x11_name = ctypes.util.find_library("X11") or "libX11.so.6"
    xtst_name = ctypes.util.find_library("Xtst") or "libXtst.so.6"
    x11 = ctypes.CDLL(x11_name)
    xtst = ctypes.CDLL(xtst_name)
    return x11, xtst


def _configure(x11, xtst):
    x11.XOpenDisplay.argtypes = [ctypes.c_char_p]
    x11.XOpenDisplay.restype = ctypes.c_void_p
    x11.XCloseDisplay.argtypes = [ctypes.c_void_p]
    x11.XCloseDisplay.restype = ctypes.c_int
    x11.XDefaultRootWindow.argtypes = [ctypes.c_void_p]
    x11.XDefaultRootWindow.restype = ctypes.c_ulong
    x11.XQueryTree.argtypes = [
        ctypes.c_void_p, ctypes.c_ulong,
        ctypes.POINTER(ctypes.c_ulong), ctypes.POINTER(ctypes.c_ulong),
        ctypes.POINTER(ctypes.POINTER(ctypes.c_ulong)),
        ctypes.POINTER(ctypes.c_uint),
    ]
    x11.XQueryTree.restype = ctypes.c_int
    x11.XFetchName.argtypes = [
        ctypes.c_void_p, ctypes.c_ulong, ctypes.POINTER(ctypes.c_char_p),
    ]
    x11.XFetchName.restype = ctypes.c_int
    x11.XGetWindowAttributes.argtypes = [
        ctypes.c_void_p, ctypes.c_ulong,
        ctypes.POINTER(XWindowAttributes),
    ]
    x11.XGetWindowAttributes.restype = ctypes.c_int
    x11.XTranslateCoordinates.argtypes = [
        ctypes.c_void_p, ctypes.c_ulong, ctypes.c_ulong, ctypes.c_int,
        ctypes.c_int, ctypes.POINTER(ctypes.c_int),
        ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_ulong),
    ]
    x11.XTranslateCoordinates.restype = ctypes.c_int
    x11.XCreateWindow.argtypes = [
        ctypes.c_void_p, ctypes.c_ulong, ctypes.c_int, ctypes.c_int,
        ctypes.c_uint, ctypes.c_uint, ctypes.c_uint, ctypes.c_int,
        ctypes.c_uint, ctypes.c_void_p, ctypes.c_ulong,
        ctypes.POINTER(XSetWindowAttributes),
    ]
    x11.XCreateWindow.restype = ctypes.c_ulong
    x11.XMapRaised.argtypes = [ctypes.c_void_p, ctypes.c_ulong]
    x11.XMapRaised.restype = ctypes.c_int
    x11.XDestroyWindow.argtypes = [ctypes.c_void_p, ctypes.c_ulong]
    x11.XDestroyWindow.restype = ctypes.c_int
    x11.XStringToKeysym.argtypes = [ctypes.c_char_p]
    x11.XStringToKeysym.restype = ctypes.c_ulong
    x11.XKeysymToKeycode.argtypes = [ctypes.c_void_p, ctypes.c_ulong]
    x11.XKeysymToKeycode.restype = ctypes.c_ubyte
    x11.XSetInputFocus.argtypes = [
        ctypes.c_void_p, ctypes.c_ulong, ctypes.c_int, ctypes.c_ulong,
    ]
    x11.XSetInputFocus.restype = ctypes.c_int
    x11.XSync.argtypes = [ctypes.c_void_p, ctypes.c_int]
    x11.XSync.restype = ctypes.c_int
    x11.XFlush.argtypes = [ctypes.c_void_p]
    x11.XFlush.restype = ctypes.c_int
    x11.XFree.argtypes = [ctypes.c_void_p]
    x11.XFree.restype = ctypes.c_int
    x11.XGetImage.argtypes = [
        ctypes.c_void_p, ctypes.c_ulong, ctypes.c_int, ctypes.c_int,
        ctypes.c_uint, ctypes.c_uint, ctypes.c_ulong, ctypes.c_int,
    ]
    x11.XGetImage.restype = ctypes.c_void_p
    x11.XDestroyImage.argtypes = [ctypes.c_void_p]
    x11.XDestroyImage.restype = ctypes.c_int
    x11.XSetErrorHandler.argtypes = [XErrorHandler]
    x11.XSetErrorHandler.restype = ctypes.c_void_p
    xtst.XTestFakeMotionEvent.argtypes = [
        ctypes.c_void_p, ctypes.c_int, ctypes.c_int, ctypes.c_int,
        ctypes.c_ulong,
    ]
    xtst.XTestFakeMotionEvent.restype = ctypes.c_int
    xtst.XTestFakeButtonEvent.argtypes = [
        ctypes.c_void_p, ctypes.c_uint, ctypes.c_int, ctypes.c_ulong,
    ]
    xtst.XTestFakeButtonEvent.restype = ctypes.c_int
    xtst.XTestFakeKeyEvent.argtypes = [
        ctypes.c_void_p, ctypes.c_uint, ctypes.c_int, ctypes.c_ulong,
    ]
    xtst.XTestFakeKeyEvent.restype = ctypes.c_int


_x11, _xtst = _load_libraries()
_configure(_x11, _xtst)


class X11:
    """An X display connection with the operations the UI tests use."""

    def __init__(self, display=None):
        name = display or os.environ.get("DISPLAY")
        if not name:
            pytest.fail("DISPLAY is not set; the registration must run under Xvfb")
        self.display = _x11.XOpenDisplay(name.encode())
        if not self.display:
            pytest.fail("cannot open X display %s" % name)
        self.root = _x11.XDefaultRootWindow(self.display)
        _x11.XSetErrorHandler(_x_error_handler)

    def close(self):
        if self.display:
            _x11.XSync(self.display, 0)
            _x11.XCloseDisplay(self.display)
            self.display = None

    def sync(self):
        _x11.XSync(self.display, 0)

    def flush(self):
        _x11.XFlush(self.display)

    def root_children(self):
        root = ctypes.c_ulong()
        parent = ctypes.c_ulong()
        children = ctypes.POINTER(ctypes.c_ulong)()
        count = ctypes.c_uint()
        if not _x11.XQueryTree(
            self.display, self.root, ctypes.byref(root),
            ctypes.byref(parent), ctypes.byref(children), ctypes.byref(count),
        ):
            return []
        try:
            return [children[i] for i in range(count.value)]
        finally:
            if children:
                _x11.XFree(children)

    def attrs(self, window):
        attributes = XWindowAttributes()
        if not _x11.XGetWindowAttributes(
            self.display, window, ctypes.byref(attributes)
        ):
            return None
        return attributes

    def window_name(self, window):
        name = ctypes.c_char_p()
        if not _x11.XFetchName(
            self.display, window, ctypes.byref(name)
        ) or not name.value:
            return None
        try:
            return name.value.decode("utf-8", "replace")
        finally:
            if name:
                _x11.XFree(name)

    def find_mapped_window(self, title, window=None):
        target = self.root if window is None else window
        if self.window_name(target) == title:
            attributes = self.attrs(target)
            if attributes and attributes.map_state == IS_VIEWABLE:
                return target
        for child in self.root_children_of(target):
            match = self.find_mapped_window(title, child)
            if match:
                return match
        return 0

    def root_children_of(self, window):
        root = ctypes.c_ulong()
        parent = ctypes.c_ulong()
        children = ctypes.POINTER(ctypes.c_ulong)()
        count = ctypes.c_uint()
        if not _x11.XQueryTree(
            self.display, window, ctypes.byref(root),
            ctypes.byref(parent), ctypes.byref(children), ctypes.byref(count),
        ):
            return []
        try:
            return [children[i] for i in range(count.value)]
        finally:
            if children:
                _x11.XFree(children)

    def wait_for_window(self, title, attempts=250, delay=0.02):
        for _ in range(attempts):
            window = self.find_mapped_window(title)
            if window:
                return window
            time.sleep(delay)
        return 0

    def wait_for_window_gone(self, title, attempts=100, delay=0.02):
        for _ in range(attempts):
            if not self.find_mapped_window(title):
                return True
            time.sleep(delay)
        return False

    def window_viewable(self, window):
        attributes = self.attrs(window)
        return bool(attributes and attributes.map_state == IS_VIEWABLE)

    def root_origin(self, window):
        x = ctypes.c_int()
        y = ctypes.c_int()
        child = ctypes.c_ulong()
        if not _x11.XTranslateCoordinates(
            self.display, window, self.root, 0, 0,
            ctypes.byref(x), ctypes.byref(y), ctypes.byref(child),
        ):
            return -1, -1
        return x.value, y.value

    def fake_pointer(self, x, y):
        _xtst.XTestFakeMotionEvent(self.display, -1, x, y, 0)
        _x11.XFlush(self.display)

    def fake_button(self, button, press):
        _xtst.XTestFakeButtonEvent(self.display, button, 1 if press else 0, 0)
        _x11.XFlush(self.display)

    def _keycode(self, keysym):
        symbol = _x11.XStringToKeysym(keysym.encode())
        if not symbol:
            pytest.fail("unknown keysym %s" % keysym)
        code = _x11.XKeysymToKeycode(self.display, symbol)
        if not code:
            pytest.fail("no keycode for keysym %s" % keysym)
        return code

    def send_key(self, window, keysym, modifiers=()):
        key = self._keycode(keysym)
        mod_codes = [self._keycode(name) for name in modifiers]
        _x11.XSetInputFocus(self.display, window, 2, 0)
        for code in mod_codes:
            _xtst.XTestFakeKeyEvent(self.display, code, 1, 0)
        _xtst.XTestFakeKeyEvent(self.display, key, 1, 0)
        _xtst.XTestFakeKeyEvent(self.display, key, 0, 0)
        for code in reversed(mod_codes):
            _xtst.XTestFakeKeyEvent(self.display, code, 0, 0)
        _x11.XSync(self.display, 0)

    def send_key_quick(self, window, keysym):
        key = self._keycode(keysym)
        _x11.XSetInputFocus(self.display, window, 2, 0)
        _x11.XSync(self.display, 0)
        time.sleep(0.005)
        _xtst.XTestFakeKeyEvent(self.display, key, 1, 0)
        _xtst.XTestFakeKeyEvent(self.display, key, 0, 0)
        _x11.XSync(self.display, 0)

    def fake_escape(self, window):
        key = self._keycode("Escape")
        _x11.XSetInputFocus(self.display, window, 2, 0)
        _xtst.XTestFakeKeyEvent(self.display, key, 1, 0)
        _xtst.XTestFakeKeyEvent(self.display, key, 0, 0)
        _x11.XFlush(self.display)

    def map_obstacle(self, x, y, width, height):
        attributes = XSetWindowAttributes()
        attributes.override_redirect = 1
        attributes.background_pixel = 0x808080
        window = _x11.XCreateWindow(
            self.display, self.root, x, y, width, height, 0,
            ctypes.c_uint(0).value, 1, None,
            CW_OVERRIDE_REDIRECT | CW_BACK_PIXEL,
            ctypes.byref(attributes),
        )
        _x11.XMapRaised(self.display, window)
        _x11.XSync(self.display, 0)
        return window

    def destroy_window(self, window):
        if window:
            _x11.XDestroyWindow(self.display, window)
            _x11.XSync(self.display, 0)

    def grab_window(self, window):
        attributes = self.attrs(window)
        if not attributes:
            pytest.fail("cannot read window attributes")
        image_ptr = _x11.XGetImage(
            self.display, window, 0, 0,
            attributes.width, attributes.height, ALL_PLANES, Z_PIXMAP,
        )
        if not image_ptr:
            pytest.fail("cannot capture window image")
        try:
            image = ctypes.cast(image_ptr, ctypes.POINTER(XImage)).contents
            width, height = image.width, image.height
            pixel_bytes = max((image.bits_per_pixel + 7) // 8, 1)
            stride = image.bytes_per_line
            raw = ctypes.string_at(image.data, stride * height)
            rows = tuple(
                raw[y * stride:y * stride + width * pixel_bytes]
                for y in range(height)
            )
            return width, height, pixel_bytes, rows
        finally:
            _x11.XDestroyImage(image_ptr)

    def wait_for_stable_frame(self, window, attempts=40, delay=0.02):
        previous = self.grab_window(window)
        stable = 0
        for _ in range(attempts):
            time.sleep(delay)
            current = self.grab_window(window)
            if pixel_diffs(previous, current) == 0:
                stable += 1
                previous = current
                if stable >= 2:
                    break
            else:
                stable = 0
                previous = current
        return previous


def pixel_diffs(first, second):
    first_width, first_height, first_step, first_rows = first
    second_width, second_height, second_step, second_rows = second
    width = min(first_width, second_width)
    height = min(first_height, second_height)
    step = max(first_step, second_step)
    differing = 0
    for y in range(height):
        row_a = first_rows[y]
        row_b = second_rows[y]
        if first_step == second_step and row_a[:width * step] == row_b[:width * step]:
            continue
        for x in range(width):
            offset = x * step
            if row_a[offset:offset + step] != row_b[offset:offset + step]:
                differing += 1
    return differing


def wait_for(predicate, attempts, delay=0.02):
    for _ in range(attempts):
        if predicate():
            return True
        time.sleep(delay)
    return False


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
    if not path:
        pytest.fail(
            "XMMS_PROFILE_CLIENT is not set; the Meson registration must pass "
            "the built profile client path"
        )
    return path


def mini_wm_binary():
    path = os.environ.get("XMMS_MINI_WM")
    if not path:
        pytest.fail(
            "XMMS_MINI_WM is not set; the Meson registration must pass "
            "the built mini-wm path"
        )
    return path


def write_config(home, content):
    """Write the config and pin the coverviewer default like the C helper."""
    directory = Path(home) / ".xmms"
    directory.mkdir(parents=True, exist_ok=True)
    if "coverviewerxp_default_applied=" in content:
        pinned = content
    elif "[coverviewerxp]\n" in content:
        head, _, tail = content.partition("[coverviewerxp]\n")
        pinned = (
            head + "[coverviewerxp]\n"
            "coverviewerxp_default_applied=TRUE\n" + tail
        )
    else:
        if not content.endswith("\n"):
            content += "\n"
        pinned = content + (
            "[coverviewerxp]\ncoverviewerxp_default_applied=TRUE\n"
        )
    (directory / "config").write_text(pinned)


def write_playlist(home, count):
    directory = Path(home) / ".xmms"
    directory.mkdir(parents=True, exist_ok=True)
    lines = [
        "/tmp/xmms-wheel-entry-%02d.mp3\n" % index
        for index in range(count)
    ]
    (directory / "xmms.m3u").write_text("".join(lines))


def spawn(argv, home, log_path=None, env=None, cwd=None):
    log = None
    if log_path is not None:
        log = open(log_path, "wb")
        stdout = log
        stderr = log
    else:
        stdout = subprocess.DEVNULL
        stderr = subprocess.DEVNULL
    proc = subprocess.Popen(
        argv, cwd=cwd, env=env, stdout=stdout, stderr=stderr,
        stdin=subprocess.DEVNULL, start_new_session=True,
    )
    proc._log_handle = log
    return proc


def launch_mini_wm(display, runtime_directory, log_name="mini-wm.log"):
    env = dict(os.environ)
    env.pop("XDG_CURRENT_DESKTOP", None)
    env.update({
        "GTK_USE_PORTAL": "0",
        "GDK_DEBUG": "no-portals",
        "GSK_RENDERER": "cairo",
        "DISPLAY": display,
    })
    log_path = Path(runtime_directory) / log_name
    proc = spawn([mini_wm_binary()], runtime_directory, log_path, env)
    time.sleep(0.2)
    return proc


def terminate_process(proc, timeout=5.0):
    if proc is None:
        return
    if proc.poll() is None:
        try:
            os.killpg(proc.pid, signal.SIGTERM)
        except (ProcessLookupError, PermissionError):
            try:
                proc.terminate()
            except OSError:
                pass
        try:
            proc.wait(timeout=timeout)
        except subprocess.TimeoutExpired:
            try:
                os.killpg(proc.pid, signal.SIGKILL)
            except (ProcessLookupError, PermissionError):
                try:
                    proc.kill()
                except OSError:
                    pass
            proc.wait(timeout=timeout)
    if getattr(proc, "_log_handle", None):
        proc._log_handle.close()
        proc._log_handle = None


# Additional bindings and a higher-level display wrapper used by the launch
# and preferences pytest migrations (xmms-classic-tzkp.3.7).
Window = ctypes.c_ulong
Atom = ctypes.c_ulong
NO_EVENT_MASK = 0
PROP_MODE_REPLACE = 0


class XClientMessageEvent(ctypes.Structure):
    _fields_ = [
        ("type", ctypes.c_int),
        ("serial", ctypes.c_ulong),
        ("send_event", ctypes.c_int),
        ("display", ctypes.c_void_p),
        ("window", Window),
        ("message_type", Atom),
        ("format", ctypes.c_int),
        ("data", ctypes.c_long * 5),
    ]


class XEvent(ctypes.Union):
    _fields_ = [
        ("xclient", XClientMessageEvent),
        ("pad", ctypes.c_long * 24),
    ]


def _configure_display_extra(x11, xtst):
    x11.XDefaultScreen.argtypes = [ctypes.c_void_p]
    x11.XDefaultScreen.restype = ctypes.c_int
    x11.XRootWindow.argtypes = [ctypes.c_void_p, ctypes.c_int]
    x11.XRootWindow.restype = Window
    x11.XDisplayWidth.argtypes = [ctypes.c_void_p, ctypes.c_int]
    x11.XDisplayWidth.restype = ctypes.c_int
    x11.XDisplayHeight.argtypes = [ctypes.c_void_p, ctypes.c_int]
    x11.XDisplayHeight.restype = ctypes.c_int
    x11.XUnmapWindow.argtypes = [ctypes.c_void_p, Window]
    x11.XUnmapWindow.restype = ctypes.c_int
    x11.XSendEvent.argtypes = [
        ctypes.c_void_p, Window, ctypes.c_int, ctypes.c_long,
        ctypes.POINTER(XEvent),
    ]
    x11.XSendEvent.restype = ctypes.c_int
    x11.XGetInputFocus.argtypes = [
        ctypes.c_void_p, ctypes.POINTER(Window), ctypes.POINTER(ctypes.c_int),
    ]
    x11.XGetInputFocus.restype = ctypes.c_int
    x11.XInternAtom.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_int]
    x11.XInternAtom.restype = Atom
    x11.XChangeProperty.argtypes = [
        ctypes.c_void_p, Window, Atom, Atom, ctypes.c_int, ctypes.c_int,
        ctypes.c_void_p, ctypes.c_int,
    ]
    x11.XChangeProperty.restype = ctypes.c_int
    x11.XDeleteProperty.argtypes = [ctypes.c_void_p, Window, Atom]
    x11.XDeleteProperty.restype = ctypes.c_int
    x11.XGetWindowProperty.argtypes = [
        ctypes.c_void_p, Window, Atom, ctypes.c_long, ctypes.c_long,
        ctypes.c_int, Atom, ctypes.POINTER(Atom),
        ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_ulong),
        ctypes.POINTER(ctypes.c_ulong),
        ctypes.POINTER(ctypes.POINTER(ctypes.c_ubyte)),
    ]
    x11.XGetWindowProperty.restype = ctypes.c_int
    xtst.XTestFakeKeyEvent.argtypes = [
        ctypes.c_void_p, ctypes.c_uint, ctypes.c_int, ctypes.c_ulong,
    ]
    xtst.XTestFakeKeyEvent.restype = ctypes.c_int


_configure_display_extra(_x11, _xtst)


class Display:
    """Higher-level display helpers used by the launch/UI scenario tests."""

    def __init__(self, name=None):
        value = name if name is not None else os.environ.get("DISPLAY")
        if not value:
            raise RuntimeError("DISPLAY is not set")
        self.name = value
        self.handle = _x11.XOpenDisplay(value.encode())
        if not self.handle:
            raise RuntimeError("cannot open display %s" % value)
        _x11.XSetErrorHandler(_x_error_handler)
        self._error_base = x_error_count()
        self.screen = _x11.XDefaultScreen(self.handle)
        self.root = _x11.XRootWindow(self.handle, self.screen)

    @property
    def errors(self):
        return max(0, x_error_count() - self._error_base)

    def close(self):
        if self.handle:
            _x11.XSync(self.handle, 0)
            _x11.XCloseDisplay(self.handle)
            self.handle = None

    def __enter__(self):
        return self

    def __exit__(self, *_exc):
        self.close()

    def sync(self):
        _x11.XSync(self.handle, 0)

    def flush(self):
        _x11.XFlush(self.handle)

    def width(self):
        return _x11.XDisplayWidth(self.handle, self.screen)

    def height(self):
        return _x11.XDisplayHeight(self.handle, self.screen)

    def _children(self, window):
        root = ctypes.c_ulong()
        parent = ctypes.c_ulong()
        children = ctypes.POINTER(ctypes.c_ulong)()
        count = ctypes.c_uint()
        if not _x11.XQueryTree(
            self.handle, window, ctypes.byref(root), ctypes.byref(parent),
            ctypes.byref(children), ctypes.byref(count),
        ):
            return []
        result = [children[index] for index in range(count.value)]
        if children:
            _x11.XFree(children)
        return result

    def _name(self, window):
        name = ctypes.c_char_p()
        if not _x11.XFetchName(self.handle, window, ctypes.byref(name)):
            return None
        if not name.value:
            return None
        text = name.value.decode(errors="replace")
        if name:
            _x11.XFree(name)
        return text

    def attributes(self, window):
        attrs = XWindowAttributes()
        if not _x11.XGetWindowAttributes(
            self.handle, window, ctypes.byref(attrs)
        ):
            return None
        return attrs

    def is_viewable(self, window):
        attrs = self.attributes(window)
        return attrs is not None and attrs.map_state == IS_VIEWABLE

    def walk(self, window=None):
        window = self.root if window is None else window
        yield window
        for child in self._children(window):
            yield from self.walk(child)

    def find_window(self, title, mapped=True):
        for window in self.walk():
            if window == self.root:
                continue
            if self._name(window) != title:
                continue
            if not mapped or self.is_viewable(window):
                return window
        return None

    def count_mapped(self, title):
        count = 0
        for window in self.walk():
            if window == self.root:
                continue
            if self._name(window) == title and self.is_viewable(window):
                count += 1
        return count

    def wait_window(self, title, attempts=250, delay=0.02):
        for _ in range(attempts):
            window = self.find_window(title)
            if window:
                return window
            time.sleep(delay)
        return None

    def wait_gone(self, title, attempts=250, delay=0.02):
        for _ in range(attempts):
            window = self.find_window(title)
            if not window:
                return None
            time.sleep(delay)
        return self.find_window(title)

    def root_position(self, window):
        x = ctypes.c_int()
        y = ctypes.c_int()
        child = ctypes.c_ulong()
        if not _x11.XTranslateCoordinates(
            self.handle, window, self.root, 0, 0, ctypes.byref(x),
            ctypes.byref(y), ctypes.byref(child),
        ):
            return None
        return x.value, y.value

    def measure_box(self, window):
        attrs = self.attributes(window)
        if attrs is None or attrs.map_state != IS_VIEWABLE:
            return None
        position = self.root_position(window)
        if position is None:
            return None
        x, y = position
        if attrs.width <= 0 or attrs.height <= 0:
            return None
        return {"x": x, "y": y, "width": attrs.width, "height": attrs.height}

    def stabilize_size(self, window, attempts=25, delay=0.02):
        previous = (0, 0)
        stable = 0
        for _ in range(attempts):
            attrs = self.attributes(window)
            if attrs is not None:
                size = (attrs.width, attrs.height)
                if size == previous and size[0] > 0:
                    stable += 1
                    if stable >= 2:
                        return size
                else:
                    stable = 0
                    previous = size
            time.sleep(delay)
        return previous

    def wait_geometry(self, window, width, height, attempts=250, delay=0.02):
        stable = 0
        previous = (0, 0)
        for _ in range(attempts):
            attrs = self.attributes(window)
            if attrs is not None:
                size = (attrs.width, attrs.height)
                if size == (width, height):
                    stable += 1
                    if stable >= 2:
                        return True
                else:
                    stable = 0
                previous = size
            time.sleep(delay)
        return previous == (width, height)

    def wait_stable_boxes(self, windows, stable_needed=10, attempts=200,
                          delay=0.02):
        previous = None
        stable = 0
        boxes = [None] * len(windows)
        for _ in range(attempts):
            current = [self.measure_box(window) for window in windows]
            if any(box is None for box in current):
                previous = None
                stable = 0
                time.sleep(delay)
                continue
            snapshot = tuple(
                (box["x"], box["y"], box["width"], box["height"])
                for box in current
            )
            if snapshot == previous:
                stable += 1
                if stable >= stable_needed:
                    return True, current
            else:
                stable = 0
                previous = snapshot
                boxes = current
            time.sleep(delay)
        return False, boxes

    def motion(self, x, y):
        _xtst.XTestFakeMotionEvent(self.handle, -1, int(x), int(y), 0)
        self.flush()

    def button(self, button, press):
        _xtst.XTestFakeButtonEvent(self.handle, int(button),
                                   1 if press else 0, 0)
        self.flush()

    def click(self, window, x, y, settle=0.03):
        position = self.root_position(window)
        assert position is not None, "window still mapped for click"
        self.motion(position[0] + x, position[1] + y)
        self.sync()
        time.sleep(settle)
        self.button(1, True)
        self.sync()
        time.sleep(settle)
        self.button(1, False)
        self.sync()
        time.sleep(0.06)

    def wheel(self, window, button):
        attrs = self.attributes(window)
        assert attrs is not None, "window exists for wheel"
        position = self.root_position(window)
        assert position is not None
        self.motion(position[0] + attrs.width // 2,
                    position[1] + attrs.height // 2)
        self.button(button, True)
        self.button(button, False)
        self.flush()

    def key(self, keysym, window=None):
        if window is not None:
            self.set_focus(window)
            time.sleep(0.05)
        code = _x11.XKeysymToKeycode(self.handle, keysym)
        assert code, "keysym %s has a keycode" % keysym
        _xtst.XTestFakeKeyEvent(self.handle, code, 1, 0)
        _xtst.XTestFakeKeyEvent(self.handle, code, 0, 0)
        self.sync()

    def chord(self, window, keysym, modifiers=()):
        self.set_focus(window)
        time.sleep(0.05)
        mod_codes = [_x11.XKeysymToKeycode(self.handle, sym)
                     for sym in modifiers]
        code = _x11.XKeysymToKeycode(self.handle, keysym)
        assert code and all(mod_codes), "chord keysyms have keycodes"
        for mod in mod_codes:
            _xtst.XTestFakeKeyEvent(self.handle, mod, 1, 0)
        _xtst.XTestFakeKeyEvent(self.handle, code, 1, 0)
        _xtst.XTestFakeKeyEvent(self.handle, code, 0, 0)
        for mod in reversed(mod_codes):
            _xtst.XTestFakeKeyEvent(self.handle, mod, 0, 0)
        self.sync()

    def set_focus(self, window):
        _x11.XSetInputFocus(self.handle, window, 2, 0)
        self.sync()

    def focused_window(self):
        focus = ctypes.c_ulong()
        revert = ctypes.c_int()
        _x11.XGetInputFocus(self.handle, ctypes.byref(focus),
                            ctypes.byref(revert))
        return focus.value

    def unmap(self, window):
        _x11.XUnmapWindow(self.handle, window)
        self.sync()

    def send_wm_close(self, window):
        protocols = _x11.XInternAtom(self.handle, b"WM_PROTOCOLS", 0)
        delete = _x11.XInternAtom(self.handle, b"WM_DELETE_WINDOW", 0)
        event = XEvent()
        ctypes.memset(ctypes.byref(event), 0, ctypes.sizeof(event))
        event.xclient.type = 33
        event.xclient.window = window
        event.xclient.message_type = protocols
        event.xclient.format = 32
        event.xclient.data[0] = delete
        event.xclient.data[1] = 0
        _x11.XSendEvent(self.handle, window, 0, NO_EVENT_MASK,
                        ctypes.byref(event))
        self.sync()

    def read_resource_manager(self):
        atom = _x11.XInternAtom(self.handle, b"RESOURCE_MANAGER", 0)
        string_atom = _x11.XInternAtom(self.handle, b"STRING", 0)
        actual_type = Atom()
        actual_format = ctypes.c_int()
        items = ctypes.c_ulong()
        remaining = ctypes.c_ulong()
        data = ctypes.POINTER(ctypes.c_ubyte)()
        result = _x11.XGetWindowProperty(
            self.handle, self.root, atom, 0, 8192, 0, string_atom,
            ctypes.byref(actual_type), ctypes.byref(actual_format),
            ctypes.byref(items), ctypes.byref(remaining),
            ctypes.byref(data),
        )
        value = None
        if result == 0 and actual_type.value == string_atom and data:
            value = bytes(data[:items.value]).decode(errors="replace")
        if data:
            _x11.XFree(data)
        return value

    def write_resource_manager(self, value):
        atom = _x11.XInternAtom(self.handle, b"RESOURCE_MANAGER", 0)
        string_atom = _x11.XInternAtom(self.handle, b"STRING", 0)
        if value is None:
            _x11.XDeleteProperty(self.handle, self.root, atom)
        else:
            encoded = value.encode()
            _x11.XChangeProperty(
                self.handle, self.root, atom, string_atom, 8,
                PROP_MODE_REPLACE, encoded, len(encoded),
            )
        self.sync()


def wait_for_seconds(predicate, seconds, interval=0.02):
    deadline = time.monotonic() + seconds
    value = predicate()
    while not value and time.monotonic() < deadline:
        time.sleep(interval)
        value = predicate()
    return value
