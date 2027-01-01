"""Visualizer host launch and lifecycle cases (xmms-classic-tzkp.3.7).

Spawns the real xmms-vis host against a generated legacy control server on an
isolated session socket and display: the fixture window appears, requests the
documented PCM and frequency channels, unmaps and remaps on SIGUSR1, survives
an invalid-frame server and exits when the server disappears. The byte-exact
colour parity of valid and invalid frames stays in the narrowed native
tests/test-vis-launch.c driver.

TAP path: /vis/launch/lifecycle.
"""
import os
import pwd
import signal
import socket
import struct
import subprocess
import threading
import time
from pathlib import Path

import pytest
from x11_support import Display, wait_for_seconds

CMD_PING = 31
CMD_VIS_FRAME = 68

VIS_FRAME_VALID = 1
VIS_WANT_PCM = 1 << 0
VIS_WANT_FREQ = 1 << 1
PCM_SAMPLES = 512
FREQ_BINS = 256
FRAME_SIZE = 8 + 2 * PCM_SAMPLES * 2 + 2 * FREQ_BINS * 2

WAIT_SECONDS = 5.0
REQUEST_TIMEOUT = 5.0


def vis_binary():
    path = os.environ.get("XMMS_VIS_BIN")
    if not path or not Path(path).is_file():
        pytest.fail("XMMS_VIS_BIN is not set; registration must pass "
                    "the built xmms-vis path")
    return path


def vis_fixture():
    path = os.environ.get("XMMS_VIS_FIXTURE")
    if not path or not Path(path).is_file():
        pytest.fail("XMMS_VIS_FIXTURE is not set; registration must pass "
                    "the built fixture-vis-client.so path")
    return path


def pack_reply(payload):
    header = struct.pack("<HxxI", 1, len(payload))
    return header + payload


def pack_frame(request, valid, freq):
    wants, pcm_channels, freq_channels, _revision = request
    flags = VIS_FRAME_VALID if valid else 0
    payload = struct.pack("<HHHH", wants, pcm_channels, freq_channels,
                          flags)
    if valid:
        pcm = [((index) & 0xffff) for index in range(PCM_SAMPLES)]
        pcm += [((-index) & 0xffff) for index in range(PCM_SAMPLES)]
        freq_values = []
        for row in freq:
            freq_values.extend((value & 0xffff) for value in row)
        payload += struct.pack("<%dH" % len(pcm), *pcm)
        payload += struct.pack("<%dH" % len(freq_values), *freq_values)
    else:
        payload += b"\0" * (FRAME_SIZE - 8)
    assert len(payload) == FRAME_SIZE
    return payload


class VisServer:
    """Legacy VIS_FRAME server on TMPDIR/xmms_<user>.<session>."""

    def __init__(self, tmp_dir, session):
        self.lock = threading.Lock()
        self.valid = True
        self.requests = []
        self.stop_event = threading.Event()
        self.active = []
        self.freq = [[(index * 3) & 0xffff for index in range(FREQ_BINS)]
                     for _ in range(2)]
        user = pwd.getpwuid(os.getuid()).pw_name
        self.path = Path(tmp_dir) / ("xmms_%s.%d" % (user, session))
        if self.path.exists():
            self.path.unlink()
        self.listener = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.listener.bind(str(self.path))
        self.listener.listen(8)
        self.listener.settimeout(0.05)
        self.thread = threading.Thread(target=self._serve, daemon=True)
        self.thread.start()

    def set_valid(self, valid):
        with self.lock:
            self.valid = valid

    def _serve(self):
        while not self.stop_event.is_set():
            try:
                conn, _ = self.listener.accept()
            except socket.timeout:
                continue
            except OSError:
                break
            try:
                self._handle(conn)
            finally:
                try:
                    conn.close()
                except OSError:
                    pass

    def _handle(self, conn):
        header = self._read_exact(conn, 8)
        if header is None:
            return
        _version, command, length = struct.unpack("<HHI", header)
        data = self._read_exact(conn, length) if length else b""
        if data is None:
            return
        if command == CMD_PING:
            conn.sendall(pack_reply(b""))
            return
        if command == CMD_VIS_FRAME and len(data) >= 8:
            request = struct.unpack("<HHHH", data[:8])
            with self.lock:
                self.requests.append(request)
                valid = self.valid
                freq = [list(row) for row in self.freq]
            payload = pack_frame(request, valid, freq)
            conn.sendall(pack_reply(payload))

    @staticmethod
    def _read_exact(conn, count):
        chunks = []
        remaining = count
        while remaining > 0:
            chunk = conn.recv(remaining)
            if not chunk:
                return None
            chunks.append(chunk)
            remaining -= len(chunk)
        return b"".join(chunks)

    def wait_request(self, predicate, timeout=REQUEST_TIMEOUT):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            with self.lock:
                if any(predicate(request) for request in self.requests):
                    return True
            time.sleep(0.02)
        return False

    def last_request(self):
        with self.lock:
            return self.requests[-1] if self.requests else None

    def stop(self):
        self.stop_event.set()
        try:
            self.listener.close()
        except OSError:
            pass
        self.thread.join(timeout=2)
        try:
            self.path.unlink()
        except OSError:
            pass


def host_env(tmp_dir):
    env = dict(os.environ)
    for name in ("XDG_CURRENT_DESKTOP", "XDG_CONFIG_HOME", "XDG_DATA_HOME",
                 "XDG_CACHE_HOME", "XDG_STATE_HOME", "XMMS_USER_DIR",
                 "XMMS_CONFIG", "XMMS_SOCKET_ABSTRACT", "LD_PRELOAD"):
        env.pop(name, None)
    env.update({
        "HOME": str(tmp_dir),
        "TMPDIR": str(tmp_dir),
        "GDK_BACKEND": "x11",
        "GSK_RENDERER": "cairo",
        "GTK_USE_PORTAL": "0",
        "GDK_DEBUG": "no-portals",
        "XMMS_TEST_ISOLATION": "1",
        "XMMS_VIS_GSK_RENDERER": "gl",
    })
    return env


def spawn_host(tmp_dir, session, log_path):
    env = host_env(tmp_dir)
    log = open(log_path, "wb")
    proc = subprocess.Popen(
        [vis_binary(), "-s", str(session), "-p", vis_fixture()],
        stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
        env=env, start_new_session=True,
    )
    return proc, log


def test_lifecycle(tmp_path):
    if not os.environ.get("DISPLAY"):
        pytest.fail("DISPLAY is not set; ensure the registration uses --xvfb")
    session = 5000 + (os.getpid() % 1000)
    server = VisServer(tmp_path, session)
    log_path = tmp_path / "xmms-vis.log"
    host = None
    log = None
    display = Display()
    try:
        host, log = spawn_host(tmp_path, session, log_path)
        window = display.wait_window("Vis Fixture", attempts=250)
        assert window is not None, "vis fixture window appears"
        assert server.wait_request(
            lambda request: request[0] == (VIS_WANT_PCM | VIS_WANT_FREQ)
            and request[1] == 2 and request[2] == 1
        ), "host requests PCM and frequency channels"
        wants, pcm_channels, freq_channels = server.last_request()[:3]
        assert wants == (VIS_WANT_PCM | VIS_WANT_FREQ), (
            "wants = %d" % wants
        )
        assert pcm_channels == 2, "pcm channels = %d" % pcm_channels
        assert freq_channels == 1, "frequency channels = %d" % freq_channels

        display.unmap(window)
        time.sleep(0.1)
        assert display.find_window("Vis Fixture") is None, (
            "unmapped window is no longer mapped"
        )
        os.kill(host.pid, signal.SIGUSR1)
        window = display.wait_window("Vis Fixture", attempts=250)
        assert window is not None, "SIGUSR1 remaps the fixture window"

        server.set_valid(False)
        before = len(server.requests)
        assert wait_for_seconds(lambda: len(server.requests) > before,
                        REQUEST_TIMEOUT), (
            "host keeps requesting frames after the server turns invalid"
        )
        assert host.poll() is None, "host stays alive for invalid frames"

        server.stop()
        deadline = time.monotonic() + WAIT_SECONDS
        while host.poll() is None and time.monotonic() < deadline:
            time.sleep(0.02)
        assert host.poll() is not None, "host exits when the server stops"
        assert display.find_window("Vis Fixture") is None, (
            "fixture window is gone after host exit"
        )
        assert display.errors == 0, "unexpected X error %d" % display.errors
        contents = log_path.read_text(errors="replace")
        assert "fixture renderer: gl\n" in contents, (
            "log records the GL fixture renderer:\n%s" % contents
        )
    finally:
        if host is not None and host.poll() is None:
            host.terminate()
            try:
                host.wait(timeout=5)
            except subprocess.TimeoutExpired:
                host.kill()
                host.wait(timeout=5)
        if log is not None:
            log.close()
        server.stop()
        display.close()
