"""Minimal ctypes X11/XTest helpers for the window scenario pytest cases.

The native window tests used libX11 and libXtst directly. This module keeps
the same interaction surface without adding a Python X11 dependency: query
mapped windows, measure root coordinates, send fake pointer and key events,
record unexpected X errors and start a private Xvfb display.
"""
import ctypes
import ctypes.util
import fcntl
import os
import select
import shutil
import signal
import subprocess
import time
from pathlib import Path

import pytest

c_int = ctypes.c_int
c_uint = ctypes.c_uint
c_long = ctypes.c_long
c_ulong = ctypes.c_ulong
c_void_p = ctypes.c_void_p

IS_VIEWABLE = 2
CURRENT_TIME = 0
REVERT_TO_PARENT = 2
ALL_PLANES = ctypes.c_ulong(-1).value
Z_PIXMAP = 2
PROP_MODE_REPLACE = 0
XA_STRING = 31
XA_CARDINAL = 6
XA_WINDOW = 33
XA_ATOM = 4
STRUCTURE_NOTIFY_MASK = 1 << 17
CONFIGURE_NOTIFY = 22
BAD_WINDOW = 3
CW_BACK_PIXEL = 1 << 1
CW_OVERRIDE_REDIRECT = 1 << 9

KEYSYM_CONTROL_L = 0xFFE3
KEYSYM_SHIFT_L = 0xFFE1


def _load(names):
    for name in names:
        path = ctypes.util.find_library(name)
        if path:
            return ctypes.CDLL(path)
    raise OSError("cannot load %s" % names[0])


_X11 = _load(["X11", "libX11.so.6"])
_XTST = _load(["Xtst", "libXtst.so.6"])


class XWindowAttributes(ctypes.Structure):
    _fields_ = [
        ("x", c_int), ("y", c_int),
        ("width", c_int), ("height", c_int),
        ("border_width", c_int), ("depth", c_int),
        ("visual", c_void_p),
        ("root", c_ulong),
        ("c_class", c_int),
        ("bit_gravity", c_int),
        ("win_gravity", c_int),
        ("backing_store", c_int),
        ("backing_planes", c_ulong),
        ("backing_pixel", c_ulong),
        ("save_under", c_int),
        ("colormap", c_ulong),
        ("map_installed", c_int),
        ("map_state", c_int),
        ("all_event_masks", c_long),
        ("your_event_mask", c_long),
        ("do_not_propagate_mask", c_long),
        ("override_redirect", c_int),
        ("screen", c_void_p),
    ]


class XErrorEvent(ctypes.Structure):
    _fields_ = [
        ("type", c_int),
        ("display", c_void_p),
        ("resourceid", c_ulong),
        ("serial", c_ulong),
        ("error_code", ctypes.c_ubyte),
        ("request_code", ctypes.c_ubyte),
        ("minor_code", ctypes.c_ubyte),
    ]


class XSetWindowAttributes(ctypes.Structure):
    _fields_ = [
        ("background_pixmap", c_ulong),
        ("background_pixel", c_ulong),
        ("border_pixmap", c_ulong),
        ("border_pixel", c_ulong),
        ("bit_gravity", c_int),
        ("win_gravity", c_int),
        ("backing_store", c_int),
        ("backing_planes", c_ulong),
        ("backing_pixel", c_ulong),
        ("save_under", c_int),
        ("event_mask", c_long),
        ("do_not_propagate_mask", c_long),
        ("override_redirect", c_int),
        ("colormap", c_ulong),
        ("cursor", c_ulong),
    ]


def _proto(lib, name, restype, args):
    func = getattr(lib, name)
    func.restype = restype
    func.argtypes = args
    return func


XOpenDisplay = _proto(_X11, "XOpenDisplay", c_void_p, [ctypes.c_char_p])
XCloseDisplay = _proto(_X11, "XCloseDisplay", c_int, [c_void_p])
XDefaultRootWindow = _proto(_X11, "XDefaultRootWindow", c_ulong, [c_void_p])
XDefaultScreen = _proto(_X11, "XDefaultScreen", c_int, [c_void_p])
XDisplayWidth = _proto(_X11, "XDisplayWidth", c_int, [c_void_p, c_int])
XDisplayHeight = _proto(_X11, "XDisplayHeight", c_int, [c_void_p, c_int])
XQueryTree = _proto(
    _X11, "XQueryTree", c_int,
    [c_void_p, c_ulong, ctypes.POINTER(c_ulong), ctypes.POINTER(c_ulong),
     ctypes.POINTER(ctypes.POINTER(c_ulong)), ctypes.POINTER(c_uint)],
)
XFetchName = _proto(
    _X11, "XFetchName", c_int,
    [c_void_p, c_ulong, ctypes.POINTER(c_void_p)],
)
XFree = _proto(_X11, "XFree", c_int, [c_void_p])
XGetWindowAttributes = _proto(
    _X11, "XGetWindowAttributes", c_int,
    [c_void_p, c_ulong, ctypes.POINTER(XWindowAttributes)],
)
XTranslateCoordinates = _proto(
    _X11, "XTranslateCoordinates", c_int,
    [c_void_p, c_ulong, c_ulong, c_int, c_int,
     ctypes.POINTER(c_int), ctypes.POINTER(c_int), ctypes.POINTER(c_ulong)],
)
XGetGeometry = _proto(
    _X11, "XGetGeometry", c_int,
    [c_void_p, c_ulong, ctypes.POINTER(c_ulong), ctypes.POINTER(c_int),
     ctypes.POINTER(c_int), ctypes.POINTER(c_uint), ctypes.POINTER(c_uint),
     ctypes.POINTER(c_uint), ctypes.POINTER(c_uint)],
)
XSetErrorHandler = _proto(_X11, "XSetErrorHandler", c_void_p, [c_void_p])
XTestFakeMotionEvent = _proto(
    _XTST, "XTestFakeMotionEvent", c_int,
    [c_void_p, c_int, c_int, c_int, c_ulong],
)
XTestFakeButtonEvent = _proto(
    _XTST, "XTestFakeButtonEvent", c_int,
    [c_void_p, c_uint, c_int, c_ulong],
)
XTestFakeKeyEvent = _proto(
    _XTST, "XTestFakeKeyEvent", c_int,
    [c_void_p, c_uint, c_int, c_ulong],
)
XKeysymToKeycode = _proto(_X11, "XKeysymToKeycode", c_uint, [c_void_p, c_ulong])
XSync = _proto(_X11, "XSync", c_int, [c_void_p, c_int])
XFlush = _proto(_X11, "XFlush", c_int, [c_void_p])
XSetInputFocus = _proto(
    _X11, "XSetInputFocus", c_int, [c_void_p, c_ulong, c_int, c_ulong],
)
XInternAtom = _proto(
    _X11, "XInternAtom", c_ulong, [c_void_p, ctypes.c_char_p, c_int],
)
XChangeProperty = _proto(
    _X11, "XChangeProperty", c_int,
    [c_void_p, c_ulong, c_ulong, c_ulong, c_int, c_int, c_void_p, c_int],
)
XDeleteProperty = _proto(_X11, "XDeleteProperty", c_int, [c_void_p, c_ulong, c_ulong])
XGetWindowProperty = _proto(
    _X11, "XGetWindowProperty", c_int,
    [c_void_p, c_ulong, c_ulong, c_long, c_long, c_int, c_ulong,
     ctypes.POINTER(c_ulong), ctypes.POINTER(c_int),
     ctypes.POINTER(c_ulong), ctypes.POINTER(c_ulong),
     ctypes.POINTER(c_void_p)],
)
XCreateSimpleWindow = _proto(
    _X11, "XCreateSimpleWindow", c_ulong,
    [c_void_p, c_ulong, c_int, c_int, c_uint, c_uint, c_uint, c_ulong, c_ulong],
)
XCreateWindow = _proto(
    _X11, "XCreateWindow", c_ulong,
    [c_void_p, c_ulong, c_int, c_int, c_uint, c_uint, c_uint, c_int,
     c_uint, c_void_p, c_ulong, ctypes.POINTER(XSetWindowAttributes)],
)
XStringToKeysym = _proto(_X11, "XStringToKeysym", c_ulong, [ctypes.c_char_p])
XMapRaised = _proto(_X11, "XMapRaised", c_int, [c_void_p, c_ulong])
XDestroyWindow = _proto(_X11, "XDestroyWindow", c_int, [c_void_p, c_ulong])
XSelectInput = _proto(_X11, "XSelectInput", c_int, [c_void_p, c_ulong, c_long])
XCheckTypedWindowEvent = _proto(
    _X11, "XCheckTypedWindowEvent", c_int, [c_void_p, c_ulong, c_int, c_void_p],
)
XGrabServer = _proto(_X11, "XGrabServer", c_int, [c_void_p])
XUngrabServer = _proto(_X11, "XUngrabServer", c_int, [c_void_p])
XGetImage = _proto(
    _X11, "XGetImage", c_void_p,
    [c_void_p, c_ulong, c_int, c_int, c_uint, c_uint, c_ulong, c_int],
)
XGetPixel = _proto(_X11, "XGetPixel", c_ulong, [c_void_p, c_int, c_int])
XDestroyImage = _proto(_X11, "XDestroyImage", c_int, [c_void_p])


class _XImage(ctypes.Structure):
    _fields_ = [
        ("width", c_int), ("height", c_int),
        ("xoffset", c_int), ("format", c_int),
        ("data", c_void_p),
        ("byte_order", c_int), ("bitmap_unit", c_int),
        ("bitmap_bit_order", c_int), ("bitmap_pad", c_int),
        ("depth", c_int), ("bytes_per_line", c_int),
        ("bits_per_pixel", c_int),
    ]


XImage = _XImage

_unexpected_x_error = 0
_unexpected_x_error_events = []


@ctypes.CFUNCTYPE(c_int, c_void_p, ctypes.POINTER(XErrorEvent))
def _x_error_handler(_display, event):
    global _unexpected_x_error
    if event.contents.error_code != BAD_WINDOW:
        _unexpected_x_error = event.contents.error_code
        _unexpected_x_error_events.append(
            (event.contents.error_code, event.contents.request_code))
    return 0


_XSetErrorHandler = _proto(
    _X11, "XSetErrorHandler", c_void_p, [ctypes.CFUNCTYPE(c_int, c_void_p, ctypes.POINTER(XErrorEvent))],
)


def install_error_handler():
    _XSetErrorHandler(_x_error_handler)


def reset_errors():
    global _unexpected_x_error
    _unexpected_x_error = 0
    del _unexpected_x_error_events[:]


def reset_x_errors():
    reset_errors()


def x_error_count():
    return len(_unexpected_x_error_events)


def unexpected_error():
    return _unexpected_x_error


class Box:
    __slots__ = ("x", "y", "width", "height")

    def __init__(self, x, y, width, height):
        self.x = x
        self.y = y
        self.width = width
        self.height = height

    @property
    def w(self):
        return self.width

    @property
    def h(self):
        return self.height

    def __eq__(self, other):
        return (isinstance(other, Box)
                and (self.x, self.y, self.width, self.height)
                == (other.x, other.y, other.width, other.height))

    def __repr__(self):
        return "Box(%d,%d %dx%d)" % (self.x, self.y, self.width, self.height)

    def overlaps(self, other):
        return (self.x < other.x + other.width
                and other.x < self.x + self.width
                and self.y < other.y + other.height
                and other.y < self.y + self.height)


class XDisplay:
    """A connection to one X display with the C helper semantics."""

    def __init__(self, name=None, open_attempts=1, open_delay=0.02):
        install_error_handler()
        handle = 0
        for _ in range(open_attempts):
            encoded = name.encode() if isinstance(name, str) else name
            handle = XOpenDisplay(encoded)
            if handle:
                break
            time.sleep(open_delay)
        if not handle:
            raise RuntimeError("cannot open X display %r" % (name,))
        self.handle = handle
        self.root = XDefaultRootWindow(handle)
        screen = XDefaultScreen(handle)
        self.width = XDisplayWidth(handle, screen)
        self.height = XDisplayHeight(handle, screen)

    def close(self):
        if self.handle:
            XCloseDisplay(self.handle)
            self.handle = None

    def sync(self, discard=True):
        XSync(self.handle, 1 if discard else 0)

    def flush(self):
        XFlush(self.handle)

    def fetch_name(self, window):
        name = c_void_p()
        if not XFetchName(self.handle, window, ctypes.byref(name)):
            return None
        if not name.value:
            return None
        try:
            return ctypes.string_at(name.value).decode("utf-8", "replace")
        finally:
            XFree(name)

    def children(self, window):
        root = c_ulong()
        parent = c_ulong()
        children = ctypes.POINTER(c_ulong)()
        count = c_uint()
        if not XQueryTree(self.handle, window, ctypes.byref(root),
                          ctypes.byref(parent), ctypes.byref(children),
                          ctypes.byref(count)):
            return []
        try:
            return [children[index] for index in range(count.value)]
        finally:
            if children:
                XFree(children)

    def attributes(self, window):
        attrs = XWindowAttributes()
        if not window or not XGetWindowAttributes(self.handle, window,
                                                  ctypes.byref(attrs)):
            return None
        return attrs

    def find_mapped_window(self, title):
        stack = [self.root]
        while stack:
            current = stack.pop()
            if self.fetch_name(current) == title:
                attrs = self.attributes(current)
                if attrs is not None and attrs.map_state == IS_VIEWABLE:
                    return current
            stack.extend(self.children(current))
        return 0

    def wait_for_window(self, title, attempts=250, delay=0.02):
        for _ in range(attempts):
            window = self.find_mapped_window(title)
            if window:
                return window
            time.sleep(delay)
        return 0

    def measure(self, window):
        attrs = self.attributes(window)
        if attrs is None or attrs.map_state != IS_VIEWABLE:
            return None
        x = c_int()
        y = c_int()
        child = c_ulong()
        if not XTranslateCoordinates(self.handle, window, self.root, 0, 0,
                                     ctypes.byref(x), ctypes.byref(y),
                                     ctypes.byref(child)):
            return None
        box = Box(x.value, y.value, attrs.width, attrs.height)
        if box.width <= 0 or box.height <= 0:
            return None
        return box

    def geometry(self, window):
        root = c_ulong()
        x = c_int()
        y = c_int()
        width = c_uint()
        height = c_uint()
        border = c_uint()
        depth = c_uint()
        if not XGetGeometry(self.handle, window, ctypes.byref(root),
                            ctypes.byref(x), ctypes.byref(y),
                            ctypes.byref(width), ctypes.byref(height),
                            ctypes.byref(border), ctypes.byref(depth)):
            return None
        tx = c_int()
        ty = c_int()
        child = c_ulong()
        XTranslateCoordinates(self.handle, window, self.root, 0, 0,
                              ctypes.byref(tx), ctypes.byref(ty),
                              ctypes.byref(child))
        return Box(tx.value, ty.value, width.value, height.value)

    def intern_atom(self, name):
        return XInternAtom(self.handle, name.encode(), 0)

    def get_property_bytes(self, window, atom, req_type=XA_STRING,
                           length=8192):
        actual_type = c_ulong()
        actual_format = c_int()
        nitems = c_ulong()
        bytes_after = c_ulong()
        data = c_void_p()
        result = XGetWindowProperty(
            self.handle, window, atom, 0, length, 0, req_type,
            ctypes.byref(actual_type), ctypes.byref(actual_format),
            ctypes.byref(nitems), ctypes.byref(bytes_after),
            ctypes.byref(data),
        )
        if result != 0 or not data.value:
            return None
        try:
            if actual_format.value == 8:
                return ctypes.string_at(data.value, nitems.value)
            return ctypes.string_at(data.value, nitems.value * 4)
        finally:
            XFree(data)

    def change_property(self, window, atom, prop_type, fmt, data, count):
        keepalive = None
        if data is None:
            buffer = None
        elif isinstance(data, (bytes, bytearray)):
            keepalive = ctypes.create_string_buffer(bytes(data), len(data))
            buffer = ctypes.cast(keepalive, c_void_p)
        elif isinstance(data, ctypes.Array):
            buffer = c_void_p(ctypes.addressof(data))
        else:
            buffer = ctypes.cast(data, c_void_p)
        XChangeProperty(self.handle, window, atom, prop_type, fmt,
                        PROP_MODE_REPLACE, buffer, count)
        del keepalive

    def grab_server(self):
        XGrabServer(self.handle)

    def ungrab_server(self):
        XUngrabServer(self.handle)

    def delete_property(self, window, atom):
        XDeleteProperty(self.handle, window, atom)

    def create_simple_window(self, x, y, width, height, border=0,
                             background=0):
        return XCreateSimpleWindow(self.handle, self.root, x, y, width,
                                   height, border, 0, background)

    def map_raised(self, window):
        XMapRaised(self.handle, window)
        self.sync()

    def destroy_window(self, window):
        XDestroyWindow(self.handle, window)

    def select_input(self, window, mask):
        XSelectInput(self.handle, window, mask)

    def check_configure_notify(self, window):
        event = ctypes.create_string_buffer(24 * 8)
        values = []
        while XCheckTypedWindowEvent(self.handle, window, CONFIGURE_NOTIFY,
                                     event):
            values.append(ctypes.c_int.from_buffer(event, 48).value)
        return values

    def set_input_focus(self, window):
        XSetInputFocus(self.handle, window, REVERT_TO_PARENT, CURRENT_TIME)

    def pointer(self, x, y, sync=True):
        XTestFakeMotionEvent(self.handle, -1, int(x), int(y), CURRENT_TIME)
        if sync:
            self.sync(False)

    def button(self, press, sync=True):
        XTestFakeButtonEvent(self.handle, 1, 1 if press else 0, CURRENT_TIME)
        if sync:
            self.sync(False)

    def keycode(self, keysym):
        return XKeysymToKeycode(self.handle, keysym)

    def key(self, keysym, press, sync=True):
        XTestFakeKeyEvent(self.handle, self.keycode(keysym),
                          1 if press else 0, CURRENT_TIME)
        if sync:
            self.sync(False)

    def grab_image(self, window):
        attrs = self.attributes(window)
        if attrs is None:
            raise RuntimeError("cannot read window attributes")
        pointer = XGetImage(self.handle, window, 0, 0, attrs.width,
                            attrs.height, ALL_PLANES, Z_PIXMAP)
        if not pointer:
            raise RuntimeError("cannot grab window image")
        return pointer

    def image_size(self, image):
        header = ctypes.cast(image, ctypes.POINTER(_XImage)).contents
        return header.width, header.height

    def image_bytes(self, image):
        header = ctypes.cast(image, ctypes.POINTER(_XImage)).contents
        length = header.bytes_per_line * header.height
        return ctypes.string_at(header.data, length)

    def image_pixel(self, image, x, y):
        return XGetPixel(image, x, y)

    def destroy_image(self, image):
        XDestroyImage(image)

    def wait_for_stable_frame(self, window, attempts=40, delay=0.02,
                              stable_reads=2):
        previous = self.grab_image(window)
        try:
            stable = 0
            previous_size = self.image_size(previous)
            previous_bytes = self.image_bytes(previous)
            for _ in range(attempts):
                time.sleep(delay)
                current = self.grab_image(window)
                size = self.image_size(current)
                data = self.image_bytes(current)
                if size == previous_size and data == previous_bytes:
                    stable += 1
                    self.destroy_image(previous)
                    previous = current
                    previous_bytes = data
                    if stable >= stable_reads:
                        break
                else:
                    stable = 0
                    self.destroy_image(previous)
                    previous = current
                    previous_size = size
                    previous_bytes = data
            return previous
        except Exception:
            self.destroy_image(previous)
            raise


def xvfb_available():
    return shutil.which("Xvfb") is not None


class Xvfb:
    """Private Xvfb server with the lock the native tests used."""

    def __init__(self, geometry):
        self.geometry = geometry
        self.display = None
        self.proc = None

    def start(self):
        lock_path = "/tmp/xmms-classic-xvfb-%d.lock" % os.getuid()
        for _ in range(3):
            lock_fd = os.open(lock_path, os.O_RDWR | os.O_CREAT, 0o600)
            try:
                fcntl.flock(lock_fd, fcntl.LOCK_EX)
                read_fd, write_fd = os.pipe()
                proc = subprocess.Popen(
                    ["Xvfb", "-noreset", "-displayfd", str(write_fd),
                     "-screen", "0", self.geometry, "-nolisten", "tcp"],
                    pass_fds=(write_fd,), stdout=subprocess.DEVNULL,
                    stderr=subprocess.DEVNULL,
                )
                os.close(write_fd)
                try:
                    number = b""
                    deadline = time.monotonic() + 10.0
                    while b"\n" not in number and time.monotonic() < deadline:
                        ready, _, _ = select.select([read_fd], [], [], 0.2)
                        if not ready:
                            if proc.poll() is not None:
                                break
                            continue
                        chunk = os.read(read_fd, 64)
                        if not chunk:
                            break
                        number += chunk
                finally:
                    os.close(read_fd)
            finally:
                fcntl.flock(lock_fd, fcntl.LOCK_UN)
                os.close(lock_fd)
            text = number.decode("ascii", "replace").strip()
            if text.isdigit():
                name = ":" + text
                if self._wait_ready(name):
                    self.display = name
                    self.proc = proc
                    return self
            proc.terminate()
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()
        raise RuntimeError("cannot start Xvfb at %s" % self.geometry)

    def _wait_ready(self, name):
        for _ in range(300):
            try:
                display = XDisplay(name)
            except RuntimeError:
                time.sleep(0.01)
                continue
            display.close()
            return True
        return False

    def stop(self):
        if self.proc is not None:
            if self.proc.poll() is None:
                self.proc.terminate()
                try:
                    self.proc.wait(timeout=3)
                except subprocess.TimeoutExpired:
                    self.proc.kill()
                    self.proc.wait()
            self.proc = None
        self.display = None

    def __enter__(self):
        return self.start()

    def __exit__(self, *_exc):
        self.stop()
        return False


class X11:
    """An X display connection with the operations the UI tests use."""

    def __init__(self, display=None):
        name = display or os.environ.get("DISPLAY")
        if not name:
            pytest.fail("DISPLAY is not set; the registration must run under Xvfb")
        self.display = _X11.XOpenDisplay(name.encode())
        if not self.display:
            pytest.fail("cannot open X display %s" % name)
        self.root = _X11.XDefaultRootWindow(self.display)
        install_error_handler()

    def close(self):
        if self.display:
            _X11.XSync(self.display, 0)
            _X11.XCloseDisplay(self.display)
            self.display = None

    def sync(self):
        _X11.XSync(self.display, 0)

    def flush(self):
        _X11.XFlush(self.display)

    def root_children(self):
        root = ctypes.c_ulong()
        parent = ctypes.c_ulong()
        children = ctypes.POINTER(ctypes.c_ulong)()
        count = ctypes.c_uint()
        if not _X11.XQueryTree(
            self.display, self.root, ctypes.byref(root),
            ctypes.byref(parent), ctypes.byref(children), ctypes.byref(count),
        ):
            return []
        try:
            return [children[i] for i in range(count.value)]
        finally:
            if children:
                _X11.XFree(children)

    def attrs(self, window):
        attributes = XWindowAttributes()
        if not _X11.XGetWindowAttributes(
            self.display, window, ctypes.byref(attributes)
        ):
            return None
        return attributes

    def window_name(self, window):
        name = c_void_p()
        if not _X11.XFetchName(
            self.display, window, ctypes.byref(name)
        ) or not name.value:
            return None
        try:
            return ctypes.string_at(name.value).decode("utf-8", "replace")
        finally:
            if name:
                _X11.XFree(name)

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
        if not _X11.XQueryTree(
            self.display, window, ctypes.byref(root),
            ctypes.byref(parent), ctypes.byref(children), ctypes.byref(count),
        ):
            return []
        try:
            return [children[i] for i in range(count.value)]
        finally:
            if children:
                _X11.XFree(children)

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
        if not _X11.XTranslateCoordinates(
            self.display, window, self.root, 0, 0,
            ctypes.byref(x), ctypes.byref(y), ctypes.byref(child),
        ):
            return -1, -1
        return x.value, y.value

    def fake_pointer(self, x, y):
        _XTST.XTestFakeMotionEvent(self.display, -1, x, y, 0)
        _X11.XFlush(self.display)

    def fake_button(self, button, press):
        _XTST.XTestFakeButtonEvent(self.display, button, 1 if press else 0, 0)
        _X11.XFlush(self.display)

    def _keycode(self, keysym):
        symbol = _X11.XStringToKeysym(keysym.encode())
        if not symbol:
            pytest.fail("unknown keysym %s" % keysym)
        code = _X11.XKeysymToKeycode(self.display, symbol)
        if not code:
            pytest.fail("no keycode for keysym %s" % keysym)
        return code

    def send_key(self, window, keysym, modifiers=()):
        key = self._keycode(keysym)
        mod_codes = [self._keycode(name) for name in modifiers]
        _X11.XSetInputFocus(self.display, window, 2, 0)
        for code in mod_codes:
            _XTST.XTestFakeKeyEvent(self.display, code, 1, 0)
        _XTST.XTestFakeKeyEvent(self.display, key, 1, 0)
        _XTST.XTestFakeKeyEvent(self.display, key, 0, 0)
        for code in reversed(mod_codes):
            _XTST.XTestFakeKeyEvent(self.display, code, 0, 0)
        _X11.XSync(self.display, 0)

    def send_key_quick(self, window, keysym):
        key = self._keycode(keysym)
        _X11.XSetInputFocus(self.display, window, 2, 0)
        _X11.XSync(self.display, 0)
        time.sleep(0.005)
        _XTST.XTestFakeKeyEvent(self.display, key, 1, 0)
        _XTST.XTestFakeKeyEvent(self.display, key, 0, 0)
        _X11.XSync(self.display, 0)

    def fake_escape(self, window):
        key = self._keycode("Escape")
        _X11.XSetInputFocus(self.display, window, 2, 0)
        _XTST.XTestFakeKeyEvent(self.display, key, 1, 0)
        _XTST.XTestFakeKeyEvent(self.display, key, 0, 0)
        _X11.XFlush(self.display)

    def map_obstacle(self, x, y, width, height):
        attributes = XSetWindowAttributes()
        attributes.override_redirect = 1
        attributes.background_pixel = 0x808080
        window = _X11.XCreateWindow(
            self.display, self.root, x, y, width, height, 0,
            ctypes.c_uint(0).value, 1, None,
            CW_OVERRIDE_REDIRECT | CW_BACK_PIXEL,
            ctypes.byref(attributes),
        )
        _X11.XMapRaised(self.display, window)
        _X11.XSync(self.display, 0)
        return window

    def destroy_window(self, window):
        if window:
            _X11.XDestroyWindow(self.display, window)
            _X11.XSync(self.display, 0)

    def grab_window(self, window):
        attributes = self.attrs(window)
        if not attributes:
            pytest.fail("cannot read window attributes")
        image_ptr = _X11.XGetImage(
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
            _X11.XDestroyImage(image_ptr)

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
