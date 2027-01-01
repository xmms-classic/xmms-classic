"""wmxmms dock interaction cases (xmms-classic-tzkp.3.7).

Covers the former native scenario: a Python fake control server implements the
legacy command protocol and the v2 subscription handshake against the real
wmxmms binary on a disposable display. A subscriber and a legacy fallback
dock both render at the requested geometry, accept a volume drag and four
transport clicks, preserve command order and volume coalescing, and remain
viewable.

TAP paths: /wmxmms/dock/slow/subscribed and /wmxmms/dock/legacy/fallback.
"""
import os
import pwd
import socket
import struct
import subprocess
import threading
import time
from pathlib import Path

import pytest
from x11_support import Display

CMD_PLAY = 2
CMD_PAUSE = 3
CMD_STOP = 4
CMD_SET_VOLUME = 14
CMD_GET_VOLUME = 13
CMD_GET_BALANCE = 32
CMD_IS_PLAYING = 5
CMD_IS_PAUSED = 6
CMD_GET_PLAYLIST_POS = 7
CMD_GET_PLAYLIST_LENGTH = 9
CMD_GET_PLAYLIST_TIME = 19
CMD_GET_OUTPUT_TIME = 11
CMD_GET_PLAYLIST_TITLE = 18
CMD_GET_PLAYLIST_FILE = 17
CMD_IS_MAIN_WIN = 39
CMD_IS_PL_WIN = 38
CMD_PING = 31
CMD_PLAYLIST_NEXT = 30

CMD_SUBSCRIBE = 80
CMD_PLAYBACK_SNAPSHOT = 82
CMD_PLAYBACK_POSITION = 84
CMD_SYNC = 79
CMD_V2_HELLO = 73

V2_FRAME_MAGIC = b"XM2F"
V2_FRAME_REQUEST = 1
V2_FRAME_REPLY = 2
V2_FRAME_EVENT = 3
V2_CAP_PING = 1
V2_CAP_SUBSCRIPTIONS = 4

MUTATING = {
    CMD_PLAY, CMD_PAUSE, CMD_STOP, 28, CMD_PLAYLIST_NEXT, 29,
    CMD_SET_VOLUME, 12, 23, 24, 10, 36,
}
DOCK_ORDER = [CMD_PLAYLIST_NEXT, CMD_PLAY, CMD_PAUSE, CMD_STOP]
DOCK_ORIGIN = (120, 120)
WAIT_SECONDS = 6.0


def wmxmms_binary():
    path = os.environ.get("XMMS_WMXMMS_BIN")
    if not path or not Path(path).is_file():
        pytest.fail("XMMS_WMXMMS_BIN is not set; registration must pass the "
                    "built wmxmms path")
    return path


def wmxmms_icon():
    path = os.environ.get("XMMS_WMXMMS_ICON")
    if not path or not Path(path).is_file():
        pytest.fail("XMMS_WMXMMS_ICON is not set; registration must pass "
                    "the wmxmms.xpm path")
    return path


def server_reply(payload):
    return struct.pack("<HxxI", 1, len(payload)) + payload


def v2_frame(frame_type, request_id, command, payload=b""):
    header = struct.pack(
        "<4sBBHIII", V2_FRAME_MAGIC, 2, frame_type, 0, request_id,
        command, len(payload),
    )
    return header + payload


def snapshot_payload(state):
    title = state["title"].encode()[:255] + b"\0"
    title = title.ljust(256, b"\0")
    return struct.pack(
        "<QQQIIIIIIII",
        state["revision"], state["position_revision"],
        state["playback_id"], state["playlist_pos"],
        state["playlist_length"],
        1 if state["playing"] else 0,
        state["output_time"], 0, state["volume_left"],
        state["volume_right"], 0,
    ) + title


class WmxFakeServer:
    def __init__(self, tmp_dir, session, mode):
        self.lock = threading.Lock()
        self.cond = threading.Condition(self.lock)
        self.mode = mode
        self.stop_event = threading.Event()
        self.subscribe_count = 0
        self.ping_count = 0
        self.commands = []
        self.positions = []
        self.delay_command = -1
        self.delay_ms = 0
        self.state = {
            "playing": True, "volume_left": 50, "volume_right": 50,
            "playlist_pos": 0, "playlist_length": 1, "track_ms": 10000,
            "output_time": 0, "revision": 1, "position_revision": 1,
            "playback_id": 100, "title": "Track",
        }
        self.instance_id = b"\x2a" * 16
        self.connections = []
        user = pwd.getpwuid(os.getuid()).pw_name
        self.path = Path(tmp_dir) / ("xmms_%s.%d" % (user, session))
        if self.path.exists():
            self.path.unlink()
        self.listener = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.listener.bind(str(self.path))
        self.listener.listen(32)
        self.listener.settimeout(0.05)
        self.thread = threading.Thread(target=self._accept_loop, daemon=True)
        self.thread.start()

    def configure(self, playlist_pos, playlist_length, track_ms, volume,
                  output_time, title):
        with self.lock:
            self.state.update({
                "playlist_pos": playlist_pos,
                "playlist_length": playlist_length,
                "track_ms": track_ms,
                "volume_left": volume, "volume_right": volume,
                "output_time": output_time, "title": title,
            })

    def set_delay(self, command, delay_ms):
        with self.lock:
            self.delay_command = command
            self.delay_ms = delay_ms

    def push_position(self, time_ms):
        with self.cond:
            self.state["position_revision"] += 1
            self.positions.append((
                self.state["position_revision"],
                self.state["playback_id"], time_ms,
            ))
            self.cond.notify_all()

    def _accept_loop(self):
        while not self.stop_event.is_set():
            try:
                conn, _ = self.listener.accept()
            except socket.timeout:
                continue
            except OSError:
                break
            with self.lock:
                self.connections.append(conn)
            threading.Thread(
                target=self._handle_connection, args=(conn,), daemon=True
            ).start()

    @staticmethod
    def _read_exact(conn, count):
        data = b""
        while len(data) < count:
            try:
                chunk = conn.recv(count - len(data))
            except OSError:
                return None
            if not chunk:
                return None
            data += chunk
        return data

    def _handle_connection(self, conn):
        try:
            header = self._read_exact(conn, 8)
            if header is None:
                return
            _version, command, length = struct.unpack("<HHI", header)
            payload = self._read_exact(conn, length) if length else b""
            if payload is None:
                return
            if (self.mode == "subscribed" and command == CMD_PING
                    and payload[:4] == b"XM2H"):
                self._subscription_loop(conn, payload)
            else:
                self._handle_v1(conn, command, payload)
        except OSError:
            pass
        finally:
            try:
                conn.close()
            except OSError:
                pass

    def _handle_v1(self, conn, command, payload):
        delay_ms = 0
        text = None
        with self.lock:
            if command == CMD_PING:
                self.ping_count += 1
            if command in MUTATING:
                value = 0
                if command == CMD_PLAY:
                    self.state["playing"] = True
                elif command in (CMD_PAUSE, CMD_STOP, 28):
                    self.state["playing"] = False
                elif command == CMD_SET_VOLUME and len(payload) == 8:
                    left, right = struct.unpack("<II", payload)
                    self.state["volume_left"] = left
                    self.state["volume_right"] = right
                    value = left
                elif command == 12 and len(payload) == 4:  # JUMP_TO_TIME
                    value = struct.unpack("<I", payload)[0]
                elif command == 23 and len(payload) == 4:
                    value = struct.unpack("<I", payload)[0]
                    self.state["main_win"] = value != 0
                elif command == 24 and len(payload) == 4:
                    value = struct.unpack("<I", payload)[0]
                    self.state["pl_win"] = value != 0
                elif command == 36:
                    text = payload.split(b"\0", 1)[0].decode(
                        errors="replace")
                self.commands.append((command, value, text))
                if self.delay_ms > 0 and (
                        self.delay_command < 0
                        or self.delay_command == command):
                    delay_ms = self.delay_ms
        if delay_ms:
            time.sleep(delay_ms / 1000.0)
        if command == CMD_PING:
            conn.sendall(server_reply(b""))
        elif command == CMD_GET_BALANCE:
            conn.sendall(server_reply(struct.pack("<i", 0)))
        elif command == CMD_GET_VOLUME:
            with self.lock:
                volume = (self.state["volume_left"],
                          self.state["volume_right"])
            conn.sendall(server_reply(struct.pack("<II", *volume)))
        elif command == CMD_IS_PLAYING:
            with self.lock:
                playing = self.state["playing"]
            conn.sendall(server_reply(struct.pack("<ii", 1 if playing else 0, 0)))
        elif command in (CMD_IS_PAUSED, CMD_IS_MAIN_WIN, CMD_IS_PL_WIN):
            conn.sendall(server_reply(struct.pack("<ii", 0, 0)))
        elif command in (CMD_GET_PLAYLIST_POS, CMD_GET_PLAYLIST_LENGTH,
                         CMD_GET_PLAYLIST_TIME, CMD_GET_OUTPUT_TIME):
            key = {
                CMD_GET_PLAYLIST_POS: "playlist_pos",
                CMD_GET_PLAYLIST_LENGTH: "playlist_length",
                CMD_GET_PLAYLIST_TIME: "track_ms",
                CMD_GET_OUTPUT_TIME: "output_time",
            }[command]
            with self.lock:
                value = self.state[key]
            conn.sendall(server_reply(struct.pack("<ii", value, 0)))
        elif command == CMD_GET_PLAYLIST_TITLE:
            with self.lock:
                title = self.state["title"]
            conn.sendall(server_reply(title.encode() + b"\0"))
        elif command == CMD_GET_PLAYLIST_FILE:
            conn.sendall(server_reply(b"track.mp3\0"))
        else:
            conn.sendall(server_reply(b""))

    def _subscription_loop(self, conn, probe):
        if len(probe) < 16:
            return
        _min_v, _max_v, capabilities, _reserved = struct.unpack(
            "<HHII", probe[4:16]
        )
        hello = struct.pack(
            "<HHIII16s", 2, 0, capabilities & (V2_CAP_PING |
                                                V2_CAP_SUBSCRIPTIONS),
            1024 * 1024, 0, self.instance_id,
        )
        conn.sendall(v2_frame(V2_FRAME_REPLY, 0, CMD_V2_HELLO, hello))
        conn.settimeout(0.1)
        try:
            while not self.stop_event.is_set():
                header = self._read_exact(conn, 20)
                if header is None:
                    return
                magic, _ver, _type, _flags, request_id, command, length = \
                    struct.unpack("<4sBBHIII", header)
                if magic != V2_FRAME_MAGIC:
                    return
                payload = self._read_exact(conn, length) if length else b""
                if payload is None:
                    return
                if command == CMD_SUBSCRIBE:
                    with self.lock:
                        self.subscribe_count += 1
                        payload_snapshot = snapshot_payload(self.state)
                    conn.sendall(v2_frame(
                        V2_FRAME_REPLY, request_id, command,
                        payload_snapshot,
                    ))
                    break
                if command == CMD_PLAYBACK_SNAPSHOT:
                    with self.lock:
                        payload_snapshot = snapshot_payload(self.state)
                    conn.sendall(v2_frame(
                        V2_FRAME_REPLY, request_id, command,
                        payload_snapshot,
                    ))
                elif command == CMD_SYNC:
                    conn.sendall(v2_frame(
                        V2_FRAME_REPLY, request_id, CMD_SYNC
                    ))
        except socket.timeout:
            return
        except OSError:
            return
        while not self.stop_event.is_set():
            with self.cond:
                while not self.positions and not self.stop_event.is_set():
                    self.cond.wait(0.1)
                if self.stop_event.is_set():
                    return
                revision, playback_id, time_ms = self.positions.pop(0)
            payload = struct.pack("<QQII", revision, playback_id, time_ms, 0)
            try:
                conn.sendall(v2_frame(
                    V2_FRAME_EVENT, 0, CMD_PLAYBACK_POSITION, payload
                ))
            except OSError:
                return

    def wait(self, predicate, timeout):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            if predicate(self):
                return True
            time.sleep(0.005)
        return predicate(self)

    def subscribe_count_value(self):
        with self.lock:
            return self.subscribe_count

    def ping_count_value(self):
        with self.lock:
            return self.ping_count

    def last_volume(self):
        with self.lock:
            volume = -1
            for command, value, _text in self.commands:
                if command == CMD_SET_VOLUME:
                    volume = value
            return volume

    def count(self, command):
        with self.lock:
            return sum(1 for item in self.commands if item[0] == command)

    def seen_order(self):
        with self.lock:
            return [cmd for cmd, _value, _text in self.commands
                    if cmd in DOCK_ORDER]

    def stop(self):
        self.stop_event.set()
        with self.cond:
            self.cond.notify_all()
        try:
            self.listener.close()
        except OSError:
            pass
        self.thread.join(timeout=2)
        with self.lock:
            for conn in self.connections:
                try:
                    conn.close()
                except OSError:
                    pass
        try:
            self.path.unlink()
        except OSError:
            pass


def dock_env(tmp_dir):
    env = dict(os.environ)
    for name in ("XMMS_USER_DIR", "XMMS_CONFIG", "XMMS_SOCKET_ABSTRACT",
                 "SNAP_INSTANCE_NAME", "XDG_CURRENT_DESKTOP",
                 "XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME",
                 "XDG_STATE_HOME", "LD_PRELOAD"):
        env.pop(name, None)
    env.update({
        "HOME": str(tmp_dir),
        "TMPDIR": str(tmp_dir),
        "GDK_BACKEND": "x11",
        "GSK_RENDERER": "cairo",
        "GTK_USE_PORTAL": "0",
        "GDK_DEBUG": "no-portals",
        "XMMS_TEST_ISOLATION": "1",
    })
    return env


def find_dock_window(display, title, x, y):
    for window in display.walk():
        if window == display.root:
            continue
        if display._name(window) != title or not display.is_viewable(window):
            continue
        position = display.root_position(window)
        if position == (x, y):
            return window
    return None


def wait_dock_window(display, title, x, y, seconds=10.0):
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        window = find_dock_window(display, title, x, y)
        if window:
            return window
        time.sleep(0.02)
    return None


def translate(display, window, x, y):
    position = display.root_position(window)
    assert position is not None
    return position[0] + x, position[1] + y


def drag_volume(display, window, from_y, to_y):
    root_x, root_y = translate(display, window, 13, from_y)
    display.motion(root_x, root_y)
    display.sync()
    time.sleep(0.03)
    display.button(1, True)
    display.sync()
    time.sleep(0.03)
    for step in range(1, 7):
        y = from_y + ((to_y - from_y) * step) // 6
        root_x, root_y = translate(display, window, 13, y)
        display.motion(root_x, root_y)
        display.sync()
        time.sleep(0.02)
    display.button(1, False)
    display.sync()
    time.sleep(0.05)


def click_button(display, window, x, y):
    root_x, root_y = translate(display, window, x, y)
    display.motion(root_x, root_y)
    display.sync()
    time.sleep(0.03)
    display.button(1, True)
    display.sync()
    time.sleep(0.03)
    display.button(1, False)
    display.sync()
    time.sleep(0.06)


def run_dock_case(tmp_path, mode, playlist_pos, playlist_length, track_ms,
                  volume, output_time, title, settle, drag_from, drag_to,
                  push_positions=False, check_pings=False):
    session = 100 + (os.getpid() % 1000)
    server = WmxFakeServer(tmp_path, session, mode)
    server.configure(playlist_pos, playlist_length, track_ms, volume,
                     output_time, title)
    server.set_delay(-1, 300)
    log_path = tmp_path / ("wmx-%s.log" % mode)
    log = open(log_path, "wb")
    process = None
    display = Display()
    try:
        env = dock_env(tmp_path)
        process = subprocess.Popen(
            [wmxmms_binary(), "-s", str(session), "-i", wmxmms_icon(),
             "-g", "+%d+%d" % DOCK_ORIGIN],
            env=env, stdout=log, stderr=subprocess.STDOUT,
            stdin=subprocess.DEVNULL, start_new_session=True,
        )
        window = wait_dock_window(display, "wmxmms", *DOCK_ORIGIN)
        assert window is not None, "wmxmms dock window appears at +120+120"
        if mode == "subscribed":
            assert server.wait(lambda s: s.subscribe_count_value() >= 1, 3.0)
        else:
            assert server.wait(lambda s: s.ping_count_value() >= 1, 3.0)
        time.sleep(settle)
        if push_positions:
            server.push_position(300)
            server.push_position(450)
        drag_volume(display, window, drag_from, drag_to)
        if push_positions:
            server.push_position(600)
        click_button(display, window, 37, 47)
        click_button(display, window, 25, 33)
        click_button(display, window, 37, 33)
        click_button(display, window, 49, 47)
        expected_volume = 95 if mode == "subscribed" else 80
        assert server.wait(
            lambda s: s.last_volume() == expected_volume
            and s.count(CMD_STOP) >= 1, 6.0
        ), "dock transport and volume commands arrive (last=%s)" % (
            server.last_volume()
        )
        assert server.seen_order() == DOCK_ORDER, (
            "dock command order: %s" % server.seen_order()
        )
        assert server.count(CMD_SET_VOLUME) <= 5, (
            "volume commands coalesce: %d" % server.count(CMD_SET_VOLUME)
        )
        if check_pings:
            assert server.ping_count_value() > 1, "legacy dock pings repeatedly"
        assert process.poll() is None, "dock process stays alive"
        assert find_dock_window(display, "wmxmms", *DOCK_ORIGIN) is not None, (
            "dock window stays viewable"
        )
        assert display.errors == 0, "unexpected X error %d" % display.errors
    finally:
        if process is not None and process.poll() is None:
            process.terminate()
            try:
                process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait(timeout=5)
        log.close()
        server.stop()
        display.close()


def test_slow_subscribed(tmp_path):
    run_dock_case(
        tmp_path, "subscribed", playlist_pos=2, playlist_length=3,
        track_ms=10000, volume=30, output_time=200, title="Initial",
        settle=0.35, drag_from=48, drag_to=14, push_positions=True,
    )


def test_legacy_fallback(tmp_path):
    run_dock_case(
        tmp_path, "legacy", playlist_pos=1, playlist_length=2,
        track_ms=8000, volume=25, output_time=500, title="Legacy",
        settle=0.5, drag_from=45, drag_to=20, check_pings=True,
    )
