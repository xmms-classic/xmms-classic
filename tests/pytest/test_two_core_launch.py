"""Two-player shared profile cases (xmms-classic-tzkp.3.7).

Covers the former native two-player scenario and its order/enlarge helpers: two real
players share one XMMS_USER_DIR while the test drives session-targeted
playlists, configuration edits, optimistic apply conflicts, stale journal
ignoring, first-run equalizer migration and peer enlarge reconciliation over
the control socket and the X display.

TAP paths: /two/core/launch/<case>.
"""
import os
import pwd
import signal
import struct
import subprocess
import time
from pathlib import Path

import pytest
from x11_support import Display

CMD_PLAYLIST_ADD = 1
CMD_PLAY = 2
CMD_IS_PLAYING = 5
CMD_GET_PLAYLIST_LENGTH = 9
CMD_PLAYLIST_CLEAR = 10
CMD_GET_PLAYLIST_FILE = 17
CMD_PING = 31
CMD_GET_EQ_PREAMP = 44
CMD_SET_EQ_PREAMP = 47
CMD_QUIT = 49
CMD_CONFIG_GET = 66
CMD_CONFIG_SET = 67
CMD_CONFIG_APPLY = 88

CONFIG_APPLY_MAGIC = 0x584D4341
CONFIG_APPLY_OK = 0
CONFIG_APPLY_CONFLICT = 1

WAIT_ATTEMPTS = 500
WAIT_DELAY = 0.02


def classic_binary():
    path = os.environ.get("XMMS_CLASSIC_BIN")
    if not path or not Path(path).is_file():
        pytest.fail("XMMS_CLASSIC_BIN is not set; registration must pass "
                    "the built xmms-classic path")
    return path


def write_wav(path, data_bytes):
    header = (
        b"RIFF" + (36 + data_bytes).to_bytes(4, "little") + b"WAVEfmt " +
        (16).to_bytes(4, "little") + (1).to_bytes(2, "little") +
        (1).to_bytes(2, "little") + (8000).to_bytes(4, "little") +
        (8000).to_bytes(4, "little") + (1).to_bytes(2, "little") +
        (8).to_bytes(2, "little") + b"data" +
        data_bytes.to_bytes(4, "little")
    )
    path.write_bytes(header + b"\0" * data_bytes)
    return str(path)


def parse_config(path):
    sections = {}
    current = None
    try:
        lines = Path(path).read_text(errors="replace").splitlines()
    except OSError:
        return sections
    for line in lines:
        line = line.strip()
        if not line or line.startswith("#") or line.startswith(";"):
            continue
        if line.startswith("[") and line.endswith("]"):
            current = line[1:-1]
            sections.setdefault(current, {})
        elif "=" in line and current is not None:
            key, _, value = line.partition("=")
            sections[current][key.strip()] = value.strip()
    return sections


def read_config_value(path, section, key):
    return parse_config(path).get(section, {}).get(key)


class World:
    def __init__(self, tmp_path):
        self.root = tmp_path / "runtime"
        self.root.mkdir()
        self.alsa = self.root / "alsa-null.conf"
        self.alsa.write_text(
            "pcm.!default {\n\ttype null\n}\n"
            "ctl.!default {\n\ttype null\n}\n"
        )
        self.players = {}
        self.scenarios = 0

    def user(self):
        return pwd.getpwuid(os.getuid()).pw_name

    def socket_path(self, session):
        return self.root / ("xmms_%s.%d" % (self.user(), session))

    def new_settings(self):
        self.scenarios += 1
        path = self.root / ("scenario-%d" % self.scenarios)
        path.mkdir(mode=0o700)
        return path

    def write_config(self, settings, content):
        (settings / "config").write_text(content)

    def write_playlist(self, settings, name, entry):
        (settings / name).write_text(entry + "\n")

    def spawn(self, settings):
        env = dict(os.environ)
        for name in ("XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME",
                     "XDG_STATE_HOME", "XMMS_SOCKET_ABSTRACT",
                     "WAYLAND_DISPLAY", "LD_PRELOAD"):
            env.pop(name, None)
        env.update({
            "HOME": str(self.root),
            "TMPDIR": str(self.root),
            "XMMS_USER_DIR": str(settings),
            "XMMS_TEST_ISOLATION": "1",
            "ALSA_CONFIG_PATH": str(self.alsa),
            "GDK_BACKEND": "x11",
            "GSK_RENDERER": "cairo",
            "GTK_USE_PORTAL": "0",
            "GDK_DEBUG": "no-portals",
        })
        log = open(self.root / "player.log", "ab")
        process = subprocess.Popen(
            [classic_binary()], env=env, stdout=log,
            stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
            start_new_session=True,
        )
        log.close()
        return process

    def connect(self, session):
        import socket
        sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        sock.settimeout(2.0)
        try:
            sock.connect(str(self.socket_path(session)))
        except OSError:
            sock.close()
            return None
        return sock

    @staticmethod
    def _read(sock, count):
        data = b""
        while len(data) < count:
            chunk = sock.recv(count - len(data))
            if not chunk:
                raise OSError("short socket read")
            data += chunk
        return data

    def request(self, session, command, payload=b"", reply=True):
        sock = self.connect(session)
        if sock is None:
            return None
        try:
            header = struct.pack("<HHI", 1, command, len(payload))
            sock.sendall(header + payload)
            if reply:
                response_header = self._read(sock, 8)
                _version, length = struct.unpack("<HxxI", response_header)
                data = self._read(sock, length) if length else b""
            else:
                data = b""
            try:
                ack_header = self._read(sock, 8)
                _av, ack_length = struct.unpack("<HxxI", ack_header)
                if ack_length:
                    self._read(sock, ack_length)
            except OSError:
                pass
            return data
        except OSError:
            return None
        finally:
            sock.close()

    def is_running(self, session):
        return self.request(session, CMD_PING, reply=False) is not None

    def wait_session(self, session, expected):
        actual = not expected
        for _ in range(WAIT_ATTEMPTS):
            actual = self.is_running(session)
            if actual == expected:
                return
            time.sleep(WAIT_DELAY)
        assert actual == expected, "session %d running=%s" % (session, actual)

    def playlist_length(self, session):
        if not self.is_running(session):
            return -1
        data = self.request(session, CMD_GET_PLAYLIST_LENGTH)
        return struct.unpack("<i", data[:4])[0] if data else 0

    def playlist_file(self, session, position):
        if not self.is_running(session):
            return None
        data = self.request(
            session, CMD_GET_PLAYLIST_FILE, struct.pack("<I", position)
        )
        return data.split(b"\0", 1)[0].decode() if data else None

    def wait_playlist(self, session, entries):
        length = -1
        for _ in range(WAIT_ATTEMPTS):
            length = self.playlist_length(session)
            if length == len(entries):
                break
            time.sleep(WAIT_DELAY)
        assert length == len(entries), "playlist length %s != %d" % (
            length, len(entries)
        )
        for index, entry in enumerate(entries):
            actual = self.playlist_file(session, index)
            assert actual == entry, "playlist[%d] = %r != %r" % (
                index, actual, entry
            )

    def set_playlist(self, session, entries):
        assert self.is_running(session), "session running before playlist set"
        self.request(session, CMD_PLAYLIST_CLEAR, reply=False)
        payload = b""
        for entry in entries:
            encoded = entry.encode() + b"\0"
            payload += struct.pack("<I", len(encoded))
            padded = encoded + b"\0" * ((-len(encoded)) % 4)
            payload += padded
        payload += struct.pack("<I", 0)
        self.request(session, CMD_PLAYLIST_ADD, payload, reply=False)
        self.request(session, CMD_PLAY, reply=False)

    def wait_file_contains(self, settings, name, needle):
        path = settings / name
        found = False
        for _ in range(WAIT_ATTEMPTS):
            try:
                if needle in path.read_text(errors="replace"):
                    found = True
                    break
            except OSError:
                pass
            time.sleep(WAIT_DELAY)
        assert found, "%s does not contain %r" % (path, needle)

    def wait_config(self, session, key, expected):
        value = None
        for _ in range(WAIT_ATTEMPTS):
            value = self.config_get(session, "xmms", key)
            if value == expected:
                return
            time.sleep(WAIT_DELAY)
        assert value == expected, "%s = %r != %r" % (key, value, expected)

    def wait_config_float(self, settings, key, expected):
        value = None
        for _ in range(WAIT_ATTEMPTS):
            raw = read_config_value(settings / "config", "xmms", key)
            if raw is not None:
                try:
                    value = float(raw)
                except ValueError:
                    value = None
                if value is not None and \
                        expected - 0.001 < value < expected + 0.001:
                    return
            time.sleep(WAIT_DELAY)
        assert value is not None and \
            expected - 0.001 < value < expected + 0.001, (
                "%s = %r not near %s" % (key, value, expected)
            )

    def config_get(self, session, section, key):
        payload = section.encode() + b"\0" + key.encode() + b"\0"
        data = self.request(session, CMD_CONFIG_GET, payload)
        if not data or len(data) < 5:
            return None
        found, _reserved = struct.unpack("<HH", data[:4])
        if not found:
            return None
        return data[4:].split(b"\0", 1)[0].decode()

    def config_set(self, session, section, key, value):
        payload = (section.encode() + b"\0" + key.encode() + b"\0" +
                   value.encode() + b"\0")
        data = self.request(session, CMD_CONFIG_SET, payload)
        assert data is not None, "config_set(%s) connected" % key
        ok, _reserved = struct.unpack("<HH", data[:4])
        assert ok == 1, "config_set(%s=%s) accepted" % (key, value)

    def config_apply(self, session, section, key, baseline, value):
        section_b = section.encode() + b"\0"
        key_b = key.encode() + b"\0"
        baseline_b = baseline.encode() + b"\0"
        value_b = value.encode() + b"\0"
        payload = struct.pack("<II", CONFIG_APPLY_MAGIC, 1)
        payload += struct.pack(
            "<IIII", len(section_b), len(key_b),
            len(baseline_b), len(value_b),
        )
        payload += section_b + key_b + baseline_b + value_b
        data = self.request(session, CMD_CONFIG_APPLY, payload)
        assert data is not None and len(data) >= 24, "config apply reply"
        magic, count = struct.unpack("<II", data[:8])
        assert magic == CONFIG_APPLY_MAGIC and count == 1
        status, _reserved, key_length, value_length = struct.unpack(
            "<IIII", data[8:24]
        )
        assert len(data) >= 24 + key_length + value_length
        current = data[24 + key_length:24 + key_length + value_length]
        return status, current.split(b"\0", 1)[0].decode()

    def wait_playing(self, session, expected=True):
        playing = not expected
        for _ in range(WAIT_ATTEMPTS):
            data = self.request(session, CMD_IS_PLAYING)
            if data:
                playing = struct.unpack("<i", data[:4])[0] != 0
            if playing == expected:
                return
            time.sleep(WAIT_DELAY)
        assert playing == expected, "session %d playing=%s" % (
            session, playing
        )

    def quit_player(self, session, process):
        assert self.is_running(session), "session running before quit"
        self.request(session, CMD_QUIT, reply=False)
        exited = False
        for _ in range(WAIT_ATTEMPTS):
            if process.poll() is not None:
                exited = True
                break
            time.sleep(WAIT_DELAY)
        if not exited:
            process.terminate()
            try:
                process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait(timeout=5)
            pytest.fail("player did not exit after quit")
        assert process.returncode == 0, "player clean exit %d" % (
            process.returncode
        )

    def eq_preamp(self, session):
        data = self.request(session, CMD_GET_EQ_PREAMP)
        return struct.unpack("<f", data[:4])[0] if data else 0.0

    def set_eq_preamp(self, session, value):
        self.request(session, CMD_SET_EQ_PREAMP, struct.pack("<f", value),
                     reply=False)

    def wait_eq_legacy(self, session, expected):
        value = None
        for _ in range(WAIT_ATTEMPTS):
            value = self.eq_preamp(session)
            if expected - 0.01 < value < expected + 0.01:
                return
            time.sleep(WAIT_DELAY)
        assert expected - 0.01 < value < expected + 0.01, (
            "eq preamp %r != %s" % (value, expected)
        )

    def find_named_window(self, display, title):
        for window in display.walk():
            if window == display.root:
                continue
            if display._name(window) == title and display.is_viewable(window):
                return window
        return None

    def wait_window_box(self, display, title, x, y, width, height,
                        seconds=10.0):
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            for window in display.walk():
                if window == display.root:
                    continue
                if display._name(window) != title:
                    continue
                box = display.measure_box(window)
                if box is None:
                    continue
                if (x is None or box["x"] == x) and \
                        (y is None or box["y"] == y) and \
                        (width is None or box["width"] == width) and \
                        (height is None or box["height"] == height):
                    return True
            time.sleep(0.02)
        return False

    def assert_windows_keep(self, display, windows):
        for title, x, y, width, height in windows:
            assert self.wait_window_box(display, title, x, y, width, height), (
                "%s at %s,%s size %sx%s" % (title, x, y, width, height)
            )

    def cleanup(self):
        for process in list(self.players.values()):
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait(timeout=5)
        self.players.clear()


@pytest.fixture
def world(tmp_path):
    world = World(tmp_path)
    yield world
    world.cleanup()


def spawn_tracked(world, settings, session):
    process = world.spawn(settings)
    world.players[session] = process
    return process


def test_save_restart_both_orders(world, tmp_path):
    settings = world.new_settings()
    p0 = write_wav(world.root / "primary-0.wav", 8000)
    p1 = write_wav(world.root / "primary-1.wav", 8000)
    p2 = write_wav(world.root / "primary-2.wav", 8000)
    s0 = write_wav(world.root / "secondary-0.wav", 8000)
    s1 = write_wav(world.root / "secondary-1.wav", 8000)
    s2 = write_wav(world.root / "secondary-2.wav", 8000)
    primary_initial, secondary_initial = [p0], [s0]
    primary_list, secondary_list = [p1, p2], [s1]
    primary_later, secondary_later = [p2], [s2]
    world.write_config(
        settings,
        "[xmms]\nallow_multiple_instances=TRUE\n"
        "save_window_positions=FALSE\nplayer_visible=TRUE\n"
        "playlist_visible=FALSE\nequalizer_visible=FALSE\n"
        "skin_autoscale=FALSE\nget_info_on_demand=FALSE\n"
        "no_playlist_advance=TRUE\n"
        "[coverviewerxp]\ncoverviewerxp_default_applied=TRUE\n",
    )
    world.write_playlist(settings, "xmms.m3u", p0)
    world.write_playlist(settings, "xmms.1.m3u", s0)
    primary = spawn_tracked(world, settings, 0)
    world.wait_session(0, True)
    secondary = spawn_tracked(world, settings, 1)
    world.wait_session(1, True)
    world.wait_playlist(0, primary_initial)
    world.wait_playlist(1, secondary_initial)
    world.set_playlist(0, primary_list)
    world.set_playlist(1, secondary_list)
    world.wait_playlist(0, primary_list)
    world.wait_playlist(1, secondary_list)
    world.quit_player(0, primary)
    world.wait_session(1, True)
    world.wait_playlist(1, secondary_list)
    world.wait_file_contains(settings, "xmms.m3u", p1)
    world.wait_file_contains(settings, "xmms.1.m3u", s1)
    primary = spawn_tracked(world, settings, 0)
    world.wait_session(0, True)
    world.wait_playlist(0, primary_list)
    world.wait_playlist(1, secondary_list)
    assert p1 in (settings / "xmms.m3u").read_text()
    assert p2 in (settings / "xmms.m3u").read_text()
    assert s1 in (settings / "xmms.1.m3u").read_text()
    assert s1 not in (settings / "xmms.m3u").read_text()
    assert p2 not in (settings / "xmms.1.m3u").read_text()
    world.quit_player(1, secondary)
    world.wait_session(0, True)
    world.wait_playlist(0, primary_list)
    world.wait_file_contains(settings, "xmms.1.m3u", s1)
    secondary = spawn_tracked(world, settings, 1)
    world.wait_session(1, True)
    world.wait_playlist(1, secondary_list)
    world.wait_playlist(0, primary_list)
    world.set_playlist(0, primary_later)
    world.set_playlist(1, secondary_later)
    world.wait_playlist(0, primary_later)
    world.wait_playlist(1, secondary_later)
    world.quit_player(1, secondary)
    world.wait_session(0, True)
    world.quit_player(0, primary)
    world.wait_session(0, False)
    world.wait_session(1, False)
    assert p2 in (settings / "xmms.m3u").read_text()
    assert s2 in (settings / "xmms.1.m3u").read_text()
    assert s2 not in (settings / "xmms.m3u").read_text()
    assert p2 not in (settings / "xmms.1.m3u").read_text()
    primary = spawn_tracked(world, settings, 0)
    world.wait_session(0, True)
    secondary = spawn_tracked(world, settings, 1)
    world.wait_session(1, True)
    world.wait_playlist(0, primary_later)
    world.wait_playlist(1, secondary_later)
    world.quit_player(0, primary)
    world.wait_session(1, True)
    world.quit_player(1, secondary)
    world.wait_session(0, False)
    world.wait_session(1, False)
    first = spawn_tracked(world, settings, 0)
    world.wait_session(0, True)
    second = spawn_tracked(world, settings, 1)
    world.wait_session(1, True)
    world.wait_playlist(0, primary_later)
    world.wait_playlist(1, secondary_later)
    world.quit_player(1, second)
    world.wait_session(0, True)
    world.quit_player(0, first)
    world.wait_session(0, False)
    world.wait_session(1, False)


def test_separate_window_placement(world):
    settings = world.new_settings()
    world.write_config(
        settings,
        "[xmms]\nallow_multiple_instances=TRUE\n"
        "save_window_positions=TRUE\nsnap_windows=FALSE\n"
        "skin_autoscale=FALSE\nplayer_visible=TRUE\n"
        "playlist_visible=FALSE\nequalizer_visible=FALSE\n"
        "player_x=40\nplayer_y=50\nplaylist_x=40\nplaylist_y=180\n"
        "equalizer_x=330\nequalizer_y=50\n"
        "[xmms.session.1]\nplayer_x=650\nplayer_y=420\n"
        "playlist_x=650\nplaylist_y=550\n"
        "equalizer_x=950\nequalizer_y=420\n"
        "[coverviewerxp]\ncoverviewerxp_default_applied=TRUE\n",
    )
    primary = spawn_tracked(world, settings, 0)
    world.wait_session(0, True)
    secondary = spawn_tracked(world, settings, 1)
    world.wait_session(1, True)
    display = Display()
    try:
        assert world.wait_window_box(display, "XMMS", 40, 50, None, None)
        assert world.wait_window_box(display, "XMMS", 650, 420, None, None)
    finally:
        display.close()
    world.quit_player(0, primary)
    world.quit_player(1, secondary)
    world.wait_session(0, False)
    world.wait_session(1, False)
    assert read_config_value(settings / "config", "xmms", "player_x") == "40"
    assert read_config_value(
        settings / "config", "xmms.session.1", "player_x"
    ) == "650"


def test_shared_settings_sync_and_collision(world):
    settings = world.new_settings()
    track = write_wav(world.root / "sync-track.wav", 80000)
    world.write_config(
        settings,
        "[xmms]\nallow_multiple_instances=TRUE\n"
        "save_window_positions=TRUE\nsnap_windows=FALSE\n"
        "skin_autoscale=FALSE\nplayer_visible=TRUE\n"
        "playlist_visible=FALSE\nequalizer_visible=FALSE\n"
        "player_x=40\nplayer_y=50\nplaylist_x=40\nplaylist_y=180\n"
        "equalizer_x=330\nequalizer_y=50\n"
        "dim_titlebar=FALSE\nsnap_distance=10\n"
        "playlist_font=test-font\nrepeat=TRUE\n"
        "[xmms.session.1]\nplayer_x=650\nplayer_y=420\n"
        "playlist_x=650\nplaylist_y=550\n"
        "equalizer_x=950\nequalizer_y=420\n"
        "[coverviewerxp]\ncoverviewerxp_default_applied=TRUE\n",
    )
    world.write_playlist(settings, "xmms.m3u", track)
    world.write_playlist(settings, "xmms.1.m3u", track)
    (settings / "config.sync").write_text(
        "[xmms]\nsnap_distance=99\ndim_titlebar=TRUE\n"
    )
    primary = spawn_tracked(world, settings, 0)
    world.wait_session(0, True)
    secondary = spawn_tracked(world, settings, 1)
    world.wait_session(1, True)
    world.wait_playlist(0, [track])
    assert world.config_get(0, "xmms", "snap_distance") == "10"
    assert world.config_get(0, "xmms", "dim_titlebar") == "FALSE"
    world.request(0, CMD_PLAY, reply=False)
    world.wait_playing(0)
    world.config_set(0, "xmms", "snap_distance", "30")
    world.wait_config(1, "snap_distance", "30")
    world.config_set(1, "xmms", "dim_titlebar", "TRUE")
    world.wait_config(0, "dim_titlebar", "TRUE")
    world.wait_playing(0)
    world.config_set(0, "xmms", "snap_distance", "35")
    world.wait_config(1, "snap_distance", "35")
    status, current = world.config_apply(
        1, "xmms", "snap_distance", "30", "40"
    )
    assert status == CONFIG_APPLY_CONFLICT
    assert current == "35"
    assert world.config_get(1, "xmms", "snap_distance") == "35"
    world.wait_playing(0)
    world.quit_player(0, primary)
    world.quit_player(1, secondary)
    world.wait_session(0, False)
    world.wait_session(1, False)
    world.wait_file_contains(settings, "config", "snap_distance=35")
    world.wait_file_contains(settings, "config", "dim_titlebar=TRUE")
    assert read_config_value(settings / "config", "xmms", "player_x") == "40"
    assert read_config_value(
        settings / "config", "xmms.session.1", "player_x"
    ) == "650"


def test_first_run_eq_migration(world):
    settings = world.new_settings()
    initial = (
        "[xmms]\nallow_multiple_instances=TRUE\n"
        "save_window_positions=FALSE\nplayer_visible=TRUE\n"
        "playlist_visible=FALSE\nequalizer_visible=FALSE\n"
        "skin_autoscale=FALSE\nget_info_on_demand=FALSE\n"
        "no_playlist_advance=TRUE\nequalizer_preamp=10\n"
        "equalizer_band0=-10\nsnap_distance=10\ndim_titlebar=FALSE\n"
        "[coverviewerxp]\ncoverviewerxp_default_applied=TRUE\n"
    )
    world.write_config(settings, initial)
    primary = spawn_tracked(world, settings, 0)
    world.wait_session(0, True)
    secondary = spawn_tracked(world, settings, 1)
    world.wait_session(1, True)
    world.config_set(0, "xmms", "snap_distance", "25")
    world.wait_config(1, "snap_distance", "25")
    world.config_set(1, "xmms", "dim_titlebar", "TRUE")
    world.wait_config(0, "dim_titlebar", "TRUE")
    world.wait_file_contains(settings, "config", "equalizer_gain_format=db-v1")
    assert (settings / "config.pre-db-v1.bak").read_text() == initial
    world.wait_config_float(
        settings, "equalizer_preamp", 10.0 * 0.6020599913279624
    )
    expected = 3.010299956639812
    world.set_eq_preamp(0, 5.0)
    world.wait_eq_legacy(0, 5.0)
    world.config_set(0, "xmms", "snap_distance", "26")
    world.wait_config_float(settings, "equalizer_preamp", expected)
    world.set_eq_preamp(1, 8.0)
    world.wait_eq_legacy(1, 8.0)
    latest = 8.0 * 0.6020599913279624
    world.config_set(1, "xmms", "pause_between_songs_time", "3")
    world.wait_file_contains(settings, "config", "pause_between_songs_time=3")
    world.wait_config_float(settings, "equalizer_preamp", latest)
    world.request(1, CMD_QUIT, reply=False)
    world.wait_session(1, False)
    saved = read_config_value(settings / "config", "xmms", "equalizer_preamp")
    assert saved is not None and abs(float(saved) - latest) < 1e-4, (
        "saved preamp %s near %s" % (saved, latest)
    )
    world.request(0, CMD_QUIT, reply=False)
    world.wait_session(0, False)
    assert (settings / "config.pre-db-v1.bak").read_text() == initial
    world.wait_config_float(settings, "equalizer_preamp", latest)
    world.wait_file_contains(settings, "config", "snap_distance=26")
    world.wait_file_contains(settings, "config", "dim_titlebar=TRUE")
    assert read_config_value(
        settings / "config", "xmms", "snap_distance"
    ) == "26"
    # Reap the processes after the session-level quits.
    for process in (primary, secondary):
        process.wait(timeout=10)


ORDER_CONFIG = (
    "[xmms]\nallow_multiple_instances=TRUE\n"
    "save_window_positions=TRUE\nsnap_windows=FALSE\n"
    "skin_autoscale=FALSE\nplayer_visible=TRUE\n"
    "playlist_visible=FALSE\nequalizer_visible=FALSE\n"
    "player_x=40\nplayer_y=50\nplaylist_x=40\nplaylist_y=180\n"
    "equalizer_x=330\nequalizer_y=50\n"
    "dim_titlebar=FALSE\nsnap_distance=10\n"
    "playlist_font=test-font\nrepeat=TRUE\n"
    "[xmms.session.1]\nplayer_x=650\nplayer_y=420\n"
    "playlist_x=650\nplaylist_y=550\n"
    "equalizer_x=950\nequalizer_y=420\n"
    "[coverviewerxp]\ncoverviewerxp_default_applied=TRUE\n"
)


def assert_shared_state(settings, snap_value):
    assert read_config_value(
        settings / "config", "xmms", "snap_distance"
    ) == str(snap_value)
    assert read_config_value(settings / "config", "xmms", "player_x") == "40"
    assert read_config_value(
        settings / "config", "xmms.session.1", "player_x"
    ) == "650"
    assert "dim_titlebar=TRUE" in (settings / "config").read_text()


def test_ordered_shared_edits(world):
    settings = world.new_settings()
    world.write_config(settings, ORDER_CONFIG)
    primary = spawn_tracked(world, settings, 0)
    world.wait_session(0, True)
    secondary = spawn_tracked(world, settings, 1)
    world.wait_session(1, True)
    world.config_set(0, "xmms", "snap_distance", "20")
    world.wait_config(1, "snap_distance", "20")
    world.config_set(1, "xmms", "dim_titlebar", "TRUE")
    world.wait_config(0, "dim_titlebar", "TRUE")
    world.config_set(0, "xmms", "snap_distance", "25")
    os.kill(primary.pid, signal.SIGSTOP)
    world.config_set(1, "xmms", "snap_distance", "30")
    world.wait_file_contains(settings, "config", "snap_distance=30")
    os.kill(primary.pid, signal.SIGCONT)
    world.wait_config(0, "snap_distance", "30")
    world.wait_file_contains(settings, "config", "snap_distance=30")
    world.quit_player(0, primary)
    world.quit_player(1, secondary)
    world.wait_session(0, False)
    world.wait_session(1, False)
    assert_shared_state(settings, 30)
    primary = spawn_tracked(world, settings, 0)
    world.wait_session(0, True)
    secondary = spawn_tracked(world, settings, 1)
    world.wait_session(1, True)
    assert world.config_get(0, "xmms", "snap_distance") == "30"
    world.config_set(0, "xmms", "snap_distance", "40")
    world.wait_config(1, "snap_distance", "40")
    world.config_set(1, "xmms", "snap_distance", "50")
    world.wait_config(0, "snap_distance", "50")
    world.wait_file_contains(settings, "config", "snap_distance=50")
    world.quit_player(1, secondary)
    world.quit_player(0, primary)
    world.wait_session(0, False)
    world.wait_session(1, False)
    assert_shared_state(settings, 50)
    primary = spawn_tracked(world, settings, 0)
    world.wait_session(0, True)
    assert world.config_get(0, "xmms", "snap_distance") == "50"
    world.quit_player(0, primary)
    world.wait_session(0, False)


def test_prefs_apply_reconcile(world):
    settings = world.new_settings()
    world.write_config(settings, ORDER_CONFIG)
    primary = spawn_tracked(world, settings, 0)
    world.wait_session(0, True)
    secondary = spawn_tracked(world, settings, 1)
    world.wait_session(1, True)
    status, current = world.config_apply(
        1, "xmms", "snap_distance", "10", "30"
    )
    assert status == CONFIG_APPLY_OK and current == "30"
    world.wait_config(0, "snap_distance", "30")
    status, current = world.config_apply(
        0, "xmms", "snap_distance", "10", "10"
    )
    assert status == CONFIG_APPLY_CONFLICT and current == "30"
    status, current = world.config_apply(
        0, "xmms", "dim_titlebar", "FALSE", "TRUE"
    )
    assert status == CONFIG_APPLY_OK and current == "TRUE"
    world.wait_config(1, "dim_titlebar", "TRUE")
    status, current = world.config_apply(
        0, "xmms", "snap_distance", "30", "40"
    )
    assert status == CONFIG_APPLY_OK and current == "40"
    os.kill(primary.pid, signal.SIGSTOP)
    status, current = world.config_apply(
        1, "xmms", "snap_distance", "30", "50"
    )
    assert status == CONFIG_APPLY_OK and current == "50"
    world.wait_file_contains(settings, "config", "snap_distance=50")
    os.kill(primary.pid, signal.SIGCONT)
    world.wait_config(0, "snap_distance", "50")
    world.wait_file_contains(settings, "config", "snap_distance=50")
    world.quit_player(0, primary)
    world.quit_player(1, secondary)
    world.wait_session(0, False)
    world.wait_session(1, False)
    assert_shared_state(settings, 50)
    world.wait_file_contains(settings, "config", "playlist_font=test-font")
    primary = spawn_tracked(world, settings, 0)
    world.wait_session(0, True)
    secondary = spawn_tracked(world, settings, 1)
    world.wait_session(1, True)
    assert world.config_get(0, "xmms", "snap_distance") == "50"
    assert world.config_get(1, "xmms", "dim_titlebar") == "TRUE"
    assert world.config_get(1, "xmms", "playlist_font") == "test-font"
    world.quit_player(0, primary)
    world.quit_player(1, secondary)
    world.wait_session(0, False)
    world.wait_session(1, False)


ENLARGE_CONFIG = (
    "[xmms]\nallow_multiple_instances=TRUE\n"
    "save_window_positions=TRUE\nsnap_windows=FALSE\n"
    "skin_autoscale=FALSE\nskin_scale=1.0\nskin_enlarge=FALSE\n"
    "doublesize=FALSE\nwindow_scale=1\n"
    "player_visible=TRUE\nplaylist_visible=TRUE\n"
    "equalizer_visible=TRUE\n"
    "player_x=60\nplayer_y=70\nequalizer_x=60\nequalizer_y=186\n"
    "playlist_x=60\nplaylist_y=302\n"
    "playlist_width=300\nplaylist_height=232\n"
    "snap_distance=10\n"
    "[xmms.session.1]\nplayer_x=720\nplayer_y=380\n"
    "equalizer_x=720\nequalizer_y=496\n"
    "playlist_x=720\nplaylist_y=612\n"
    "[coverviewerxp]\ncoverviewerxp_default_applied=TRUE\n"
)
SECONDARY_WINDOWS = [
    ("XMMS", 720, 380, 275, 116),
    ("XMMS Equalizer", 720, 496, 275, 116),
    ("XMMS Playlist", 720, 612, 300, 232),
]


def spawn_pair(world, settings):
    world.write_config(settings, ENLARGE_CONFIG)
    primary = spawn_tracked(world, settings, 0)
    world.wait_session(0, True)
    secondary = spawn_tracked(world, settings, 1)
    world.wait_session(1, True)
    display = Display()
    try:
        world.assert_windows_keep(display, SECONDARY_WINDOWS)
    finally:
        display.close()
    return primary, secondary


def apply_enlarge(world, session, baseline, value):
    status, _current = world.config_apply(
        session, "xmms", "skin_enlarge", baseline, value
    )
    assert status == CONFIG_APPLY_OK


def wait_title_size(world, display, title, width, height):
    assert world.wait_window_box(display, title, None, None, width, height), (
        "%s settles at %sx%s" % (title, width, height)
    )


def test_enlarge_shared_edits(world):
    display = Display()
    try:
        settings = world.new_settings()
        primary, secondary = spawn_pair(world, settings)
        apply_enlarge(world, 0, "FALSE", "TRUE")
        world.wait_file_contains(settings, "config", "skin_enlarge=TRUE")
        world.wait_config(1, "skin_enlarge", "TRUE")
        wait_title_size(world, display, "XMMS", 550, 232)
        world.assert_windows_keep(display, SECONDARY_WINDOWS)
        world.config_set(1, "xmms", "snap_distance", "25")
        world.wait_file_contains(settings, "config", "snap_distance=25")
        world.wait_file_contains(settings, "config", "skin_enlarge=TRUE")
        world.assert_windows_keep(display, SECONDARY_WINDOWS)
        world.quit_player(1, secondary)
        world.wait_session(1, False)
        time.sleep(0.2)
        world.wait_file_contains(settings, "config", "skin_enlarge=TRUE")
        secondary = spawn_tracked(world, settings, 1)
        world.wait_session(1, True)
        world.wait_config(1, "skin_enlarge", "TRUE")
        world.quit_player(0, primary)
        world.wait_session(0, False)
        world.quit_player(1, secondary)
        world.wait_session(1, False)
        world.wait_file_contains(settings, "config", "skin_enlarge=TRUE")
        primary = spawn_tracked(world, settings, 0)
        world.wait_session(0, True)
        wait_title_size(world, display, "XMMS", 550, 232)
        world.quit_player(0, primary)
        world.wait_session(0, False)
        for quit_a_first in (True, False):
            settings = world.new_settings()
            primary, secondary = spawn_pair(world, settings)
            apply_enlarge(world, 0, "FALSE", "TRUE")
            world.wait_file_contains(settings, "config", "skin_enlarge=TRUE")
            world.wait_config(1, "skin_enlarge", "TRUE")
            wait_title_size(world, display, "XMMS", 550, 232)
            world.assert_windows_keep(display, SECONDARY_WINDOWS)
            apply_enlarge(world, 1, "TRUE", "FALSE")
            world.wait_file_contains(settings, "config", "skin_enlarge=FALSE")
            world.wait_config(0, "skin_enlarge", "FALSE")
            world.wait_config(1, "skin_enlarge", "FALSE")
            world.assert_windows_keep(display, SECONDARY_WINDOWS)
            if quit_a_first:
                world.quit_player(0, primary)
                world.wait_session(0, False)
                world.quit_player(1, secondary)
                world.wait_session(1, False)
            else:
                world.quit_player(1, secondary)
                world.wait_session(1, False)
                world.quit_player(0, primary)
                world.wait_session(0, False)
            time.sleep(0.2)
            world.wait_file_contains(settings, "config", "skin_enlarge=FALSE")
            primary = spawn_tracked(world, settings, 0)
            world.wait_session(0, True)
            wait_title_size(world, display, "XMMS", 275, 116)
            world.wait_config(0, "skin_enlarge", "FALSE")
            world.quit_player(0, primary)
            world.wait_session(0, False)
    finally:
        display.close()
