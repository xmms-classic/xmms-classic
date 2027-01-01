"""Minimal X11/XTest helpers for black-box UI pytest cases.

The Python test environment only depends on pytest and the standard library,
so this module binds libX11 and libXtst through ctypes. It mirrors the
helpers in tests/test-spawn-common.c and tests/test-x11-capture.c that the
process-level C drivers used: window enumeration by title, geometry and
root-relative placement, stability waits, XTest pointer/key events, WM close
messages and the root resource-manager property.
"""
import ctypes
import ctypes.util
import os
import time

WINDOW_WAIT_ATTEMPTS = 250
WINDOW_WAIT_DELAY = 0.02
POLL_INTERVAL = 0.02

Window = ctypes.c_ulong
Atom = ctypes.c_ulong
Bool = ctypes.c_int

IsViewable = 2
ClientMessage = 33
NoEventMask = 0
CurrentTime = 0
PropModeReplace = 0


class XWindowAttributes(ctypes.Structure):
    _fields_ = [
        ("x", ctypes.c_int),
        ("y", ctypes.c_int),
        ("width", ctypes.c_int),
        ("height", ctypes.c_int),
        ("border_width", ctypes.c_int),
        ("depth", ctypes.c_int),
        ("visual", ctypes.c_void_p),
        ("root", Window),
        ("class_", ctypes.c_int),
        ("bit_gravity", ctypes.c_int),
        ("win_gravity", ctypes.c_int),
        ("backing_store", ctypes.c_int),
        ("backing_planes", ctypes.c_ulong),
        ("backing_pixel", ctypes.c_ulong),
        ("save_under", Bool),
        ("colormap", ctypes.c_ulong),
        ("map_installed", Bool),
        ("map_state", ctypes.c_int),
        ("all_event_masks", ctypes.c_long),
        ("your_event_mask", ctypes.c_long),
        ("do_not_propagate_mask", ctypes.c_long),
        ("override_redirect", Bool),
        ("screen", ctypes.c_void_p),
    ]


class XClientMessageEvent(ctypes.Structure):
    _fields_ = [
        ("type", ctypes.c_int),
        ("serial", ctypes.c_ulong),
        ("send_event", Bool),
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


class XErrorEvent(ctypes.Structure):
    _fields_ = [
        ("type", ctypes.c_int),
        ("display", ctypes.c_void_p),
        ("resourceid", ctypes.c_ulong),
        ("serial", ctypes.c_ulong),
        ("error_code", ctypes.c_ubyte),
        ("request_code", ctypes.c_ubyte),
        ("minor_code", ctypes.c_ubyte),
    ]


ERROR_HANDLER = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_void_p,
                                 ctypes.POINTER(XErrorEvent))


def _library(name):
    path = ctypes.util.find_library(name) or name
    return ctypes.CDLL(path)


X11 = _library("X11")
XTST = _library("Xtst")
ERROR_HANDLER_TYPE = ctypes.CFUNCTYPE(ctypes.c_void_p, ERROR_HANDLER)

X11.XOpenDisplay.argtypes = [ctypes.c_char_p]
X11.XOpenDisplay.restype = ctypes.c_void_p
X11.XCloseDisplay.argtypes = [ctypes.c_void_p]
X11.XCloseDisplay.restype = ctypes.c_int
X11.XDefaultScreen.argtypes = [ctypes.c_void_p]
X11.XDefaultScreen.restype = ctypes.c_int
X11.XRootWindow.argtypes = [ctypes.c_void_p, ctypes.c_int]
X11.XRootWindow.restype = Window
X11.XDisplayWidth.argtypes = [ctypes.c_void_p, ctypes.c_int]
X11.XDisplayWidth.restype = ctypes.c_int
X11.XDisplayHeight.argtypes = [ctypes.c_void_p, ctypes.c_int]
X11.XDisplayHeight.restype = ctypes.c_int
X11.XQueryTree.argtypes = [
    ctypes.c_void_p, Window, ctypes.POINTER(Window),
    ctypes.POINTER(Window), ctypes.POINTER(ctypes.POINTER(Window)),
    ctypes.POINTER(ctypes.c_uint),
]
X11.XQueryTree.restype = ctypes.c_int
X11.XFetchName.argtypes = [
    ctypes.c_void_p, Window, ctypes.POINTER(ctypes.c_char_p),
]
X11.XFetchName.restype = ctypes.c_int
X11.XGetWindowAttributes.argtypes = [
    ctypes.c_void_p, Window, ctypes.POINTER(XWindowAttributes),
]
X11.XGetWindowAttributes.restype = ctypes.c_int
X11.XTranslateCoordinates.argtypes = [
    ctypes.c_void_p, Window, Window, ctypes.c_int, ctypes.c_int,
    ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(Window),
]
X11.XTranslateCoordinates.restype = ctypes.c_int
X11.XFree.argtypes = [ctypes.c_void_p]
X11.XFree.restype = ctypes.c_int
X11.XSync.argtypes = [ctypes.c_void_p, Bool]
X11.XSync.restype = ctypes.c_int
X11.XFlush.argtypes = [ctypes.c_void_p]
X11.XFlush.restype = ctypes.c_int
X11.XInternAtom.argtypes = [ctypes.c_void_p, ctypes.c_char_p, Bool]
X11.XInternAtom.restype = Atom
X11.XSendEvent.argtypes = [
    ctypes.c_void_p, Window, Bool, ctypes.c_long, ctypes.POINTER(XEvent),
]
X11.XSendEvent.restype = ctypes.c_int
X11.XUnmapWindow.argtypes = [ctypes.c_void_p, Window]
X11.XUnmapWindow.restype = ctypes.c_int
X11.XSetInputFocus.argtypes = [
    ctypes.c_void_p, Window, ctypes.c_int, ctypes.c_ulong,
]
X11.XSetInputFocus.restype = ctypes.c_int
X11.XKeysymToKeycode.argtypes = [ctypes.c_void_p, ctypes.c_ulong]
X11.XKeysymToKeycode.restype = ctypes.c_uint
X11.XGetInputFocus.argtypes = [
    ctypes.c_void_p, ctypes.POINTER(Window), ctypes.POINTER(ctypes.c_int),
]
X11.XGetInputFocus.restype = ctypes.c_int
X11.XChangeProperty.argtypes = [
    ctypes.c_void_p, Window, Atom, Atom, ctypes.c_int, ctypes.c_int,
    ctypes.c_void_p, ctypes.c_int,
]
X11.XChangeProperty.restype = ctypes.c_int
X11.XDeleteProperty.argtypes = [ctypes.c_void_p, Window, Atom]
X11.XDeleteProperty.restype = ctypes.c_int
X11.XGetWindowProperty.argtypes = [
    ctypes.c_void_p, Window, Atom, ctypes.c_long, ctypes.c_long, Bool,
    Atom, ctypes.POINTER(Atom), ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_ulong), ctypes.POINTER(ctypes.c_ulong),
    ctypes.POINTER(ctypes.POINTER(ctypes.c_ubyte)),
]
X11.XGetWindowProperty.restype = ctypes.c_int
X11.XSetErrorHandler.argtypes = [ERROR_HANDLER_TYPE]
X11.XSetErrorHandler.restype = ctypes.c_void_p

XTST.XTestFakeMotionEvent.argtypes = [
    ctypes.c_void_p, ctypes.c_int, ctypes.c_int, ctypes.c_int,
    ctypes.c_ulong,
]
XTST.XTestFakeMotionEvent.restype = ctypes.c_int
XTST.XTestFakeButtonEvent.argtypes = [
    ctypes.c_void_p, ctypes.c_uint, Bool, ctypes.c_ulong,
]
XTST.XTestFakeButtonEvent.restype = ctypes.c_int
XTST.XTestFakeKeyEvent.argtypes = [
    ctypes.c_void_p, ctypes.c_uint, Bool, ctypes.c_ulong,
]
XTST.XTestFakeKeyEvent.restype = ctypes.c_int

_RETAINED_HANDLERS = []


class Display:
    """One X11 connection with an error handler that counts real failures."""

    def __init__(self, name=None):
        value = name if name is not None else os.environ.get("DISPLAY")
        if not value:
            raise RuntimeError("DISPLAY is not set")
        self.name = value
        self.handle = X11.XOpenDisplay(value.encode())
        if not self.handle:
            raise RuntimeError("cannot open display %s" % value)
        self.errors = 0
        self._callback = ERROR_HANDLER(self._on_error)
        _RETAINED_HANDLERS.append(self._callback)
        X11.XSetErrorHandler(ctypes.cast(self._callback,
                                         ERROR_HANDLER_TYPE))
        self.root = X11.XRootWindow(
            self.handle, X11.XDefaultScreen(self.handle)
        )
        self.screen = X11.XDefaultScreen(self.handle)

    def _on_error(self, _display, event_pointer):
        event = event_pointer.contents
        if event.error_code != 3:  # BadWindow is expected during teardown.
            self.errors = event.error_code
        return 0

    def close(self):
        if self.handle:
            X11.XCloseDisplay(self.handle)
            self.handle = None

    def __enter__(self):
        return self

    def __exit__(self, *_exc):
        self.close()

    def sync(self):
        X11.XSync(self.handle, 0)

    def flush(self):
        X11.XFlush(self.handle)

    def width(self):
        return X11.XDisplayWidth(self.handle, self.screen)

    def height(self):
        return X11.XDisplayHeight(self.handle, self.screen)

    def _children(self, window):
        root = Window()
        parent = Window()
        children = ctypes.POINTER(Window)()
        count = ctypes.c_uint()
        if not X11.XQueryTree(
            self.handle, window, ctypes.byref(root), ctypes.byref(parent),
            ctypes.byref(children), ctypes.byref(count),
        ):
            return []
        result = [children[index] for index in range(count.value)]
        if children:
            X11.XFree(children)
        return result

    def _name(self, window):
        name = ctypes.c_char_p()
        if not X11.XFetchName(self.handle, window, ctypes.byref(name)):
            return None
        if not name.value:
            return None
        text = name.value.decode(errors="replace")
        if name:
            X11.XFree(name)
        return text

    def attributes(self, window):
        attrs = XWindowAttributes()
        if not X11.XGetWindowAttributes(
            self.handle, window, ctypes.byref(attrs)
        ):
            return None
        return attrs

    def is_viewable(self, window):
        attrs = self.attributes(window)
        return attrs is not None and attrs.map_state == IsViewable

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

    def wait_window(self, title, attempts=WINDOW_WAIT_ATTEMPTS,
                    delay=WINDOW_WAIT_DELAY):
        for _ in range(attempts):
            window = self.find_window(title)
            if window:
                return window
            time.sleep(delay)
        return None

    def wait_gone(self, title, attempts=WINDOW_WAIT_ATTEMPTS,
                  delay=WINDOW_WAIT_DELAY):
        for _ in range(attempts):
            window = self.find_window(title)
            if not window:
                return None
            time.sleep(delay)
        return self.find_window(title)

    def root_position(self, window):
        x = ctypes.c_int()
        y = ctypes.c_int()
        child = Window()
        if not X11.XTranslateCoordinates(
            self.handle, window, self.root, 0, 0, ctypes.byref(x),
            ctypes.byref(y), ctypes.byref(child),
        ):
            return None
        return x.value, y.value

    def measure_box(self, window):
        attrs = self.attributes(window)
        if attrs is None or attrs.map_state != IsViewable:
            return None
        position = self.root_position(window)
        if position is None:
            return None
        x, y = position
        if attrs.width <= 0 or attrs.height <= 0:
            return None
        return {"x": x, "y": y, "width": attrs.width, "height": attrs.height}

    def stabilize_size(self, window, attempts=25, delay=WINDOW_WAIT_DELAY):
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

    def wait_geometry(self, window, width, height,
                      attempts=WINDOW_WAIT_ATTEMPTS, delay=WINDOW_WAIT_DELAY):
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
        XTST.XTestFakeMotionEvent(self.handle, -1, int(x), int(y), 0)
        self.flush()

    def button(self, button, press):
        XTST.XTestFakeButtonEvent(self.handle, int(button), 1 if press else 0,
                                  0)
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
            X11.XSetInputFocus(self.handle, window, 2, 0)
            self.sync()
            time.sleep(0.05)
        code = X11.XKeysymToKeycode(self.handle, keysym)
        assert code, "keysym %s has a keycode" % keysym
        XTST.XTestFakeKeyEvent(self.handle, code, 1, 0)
        XTST.XTestFakeKeyEvent(self.handle, code, 0, 0)
        self.sync()

    def unmap(self, window):
        X11.XUnmapWindow(self.handle, window)
        self.sync()

    def send_wm_close(self, window):
        protocols = X11.XInternAtom(self.handle, b"WM_PROTOCOLS", 0)
        delete = X11.XInternAtom(self.handle, b"WM_DELETE_WINDOW", 0)
        event = XEvent()
        ctypes.memset(ctypes.byref(event), 0, ctypes.sizeof(event))
        event.xclient.type = ClientMessage
        event.xclient.window = window
        event.xclient.message_type = protocols
        event.xclient.format = 32
        event.xclient.data[0] = delete
        event.xclient.data[1] = CurrentTime
        X11.XSendEvent(self.handle, window, 0, NoEventMask,
                       ctypes.byref(event))
        self.sync()

    def read_resource_manager(self):
        atom = X11.XInternAtom(self.handle, b"RESOURCE_MANAGER", 0)
        string_atom = X11.XInternAtom(self.handle, b"STRING", 0)
        actual_type = Atom()
        actual_format = ctypes.c_int()
        items = ctypes.c_ulong()
        remaining = ctypes.c_ulong()
        data = ctypes.POINTER(ctypes.c_ubyte)()
        result = X11.XGetWindowProperty(
            self.handle, self.root, atom, 0, 8192, 0, string_atom,
            ctypes.byref(actual_type), ctypes.byref(actual_format),
            ctypes.byref(items), ctypes.byref(remaining),
            ctypes.byref(data),
        )
        value = None
        if result == 0 and actual_type.value == string_atom and data:
            value = bytes(data[:items.value]).decode(errors="replace")
        if data:
            X11.XFree(data)
        return value

    def write_resource_manager(self, value):
        atom = X11.XInternAtom(self.handle, b"RESOURCE_MANAGER", 0)
        string_atom = X11.XInternAtom(self.handle, b"STRING", 0)
        if value is None:
            X11.XDeleteProperty(self.handle, self.root, atom)
        else:
            encoded = value.encode()
            X11.XChangeProperty(
                self.handle, self.root, atom, string_atom, 8,
                PropModeReplace, encoded, len(encoded),
            )
        self.sync()


def wait_for(predicate, seconds, interval=POLL_INTERVAL):
    deadline = time.monotonic() + seconds
    value = predicate()
    while not value and time.monotonic() < deadline:
        time.sleep(interval)
        value = predicate()
    return value
