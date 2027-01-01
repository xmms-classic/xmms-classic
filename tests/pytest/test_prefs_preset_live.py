"""Live preferences preset settings and persistence (xmms-classic-tzkp.3.7).

Covers the former native preset scenario: a real player starts against an
isolated profile with a pacing output plugin, a legacy equalizer preset
and a preference client registered over the control socket. The case
checks default and updated preset settings, ignored out-of-band file
rewrites, live equalizer auto-load while playing, presence of unrelated
keys in the persisted config, clean exit, and a second launch that keeps
the saved settings and auto-loads the preset again.

TAP path: /prefs/preset/live/settings/persist.
"""
import os
import pwd
import shutil
import socket
import struct
import subprocess
import time
from pathlib import Path

import pytest

WAIT_ATTEMPTS = 750
WAIT_DELAY = 0.02

CMD_PLAY = 2
CMD_IS_PLAYING = 5
CMD_PING = 31
CMD_GET_PLAYLIST_LENGTH = 9
CMD_PLAYLIST_CLEAR = 10
CMD_PLAYLIST_ADD_URL_STRING = 36
CMD_GET_EQ_PREAMP = 44
CMD_QUIT = 49
CMD_CONFIG_GET = 66
CMD_CONFIG_SET = 67
CMD_CLIENT_REGISTER = 69


def classic_binary():
    path = os.environ.get("XMMS_CLASSIC_BIN")
    if not path or not Path(path).is_file():
        pytest.fail(
            "XMMS_CLASSIC_BIN is not set; the Meson registration must pass "
            "the built xmms-classic path"
        )
    return path


def pacing_plugin():
    path = os.environ.get("XMMS_PACING_OUTPUT")
    if not path or not Path(path).is_file():
        pytest.fail(
            "XMMS_PACING_OUTPUT is not set; the Meson registration must pass "
            "the built libfixture-pacing-output.so path"
        )
    return path


def require_display():
    if not os.environ.get("DISPLAY"):
        pytest.fail("DISPLAY is not set; the registration must run under Xvfb")


def read_exact(sock, count):
    data = b""
    while len(data) < count:
        chunk = sock.recv(count - len(data))
        if not chunk:
            raise OSError("short socket read")
        data += chunk
    return data


class Runtime:
    def __init__(self, tmp_path):
        require_display()
        self.root = tmp_path / "runtime"
        self.root.mkdir()
        self.alsa = self.root / "alsa-null.conf"
        self.alsa.write_text(
            "pcm.!default {\n\ttype null\n}\n"
            "ctl.!default {\n\ttype null\n}\n"
        )
        self.user = pwd.getpwuid(os.getuid()).pw_name
        self.socket_path = self.root / ("xmms_%s.0" % self.user)
        self.players = []
        self.logs = []

    def env(self, home):
        env = dict(os.environ)
        env.pop("WAYLAND_DISPLAY", None)
        env.pop("XMMS_USER_DIR", None)
        env.pop("XMMS_SOCKET_ABSTRACT", None)
        env.pop("LD_PRELOAD", None)
        env.update({
            "HOME": str(home),
            "TMPDIR": str(self.root),
            "GDK_BACKEND": "x11",
            "GSK_RENDERER": "cairo",
            "GTK_USE_PORTAL": "0",
            "ALSA_CONFIG_PATH": str(self.alsa),
        })
        return env

    def spawn_player(self, home):
        log_path = self.root / ("player-%d.log" % (len(self.logs) + 1))
        log = open(log_path, "ab")
        try:
            process = subprocess.Popen(
                [classic_binary()], env=self.env(home), stdout=log,
                stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
                start_new_session=True,
            )
        finally:
            log.close()
        self.players.append(process)
        self.logs.append(log_path)
        return process

    def terminate(self, process):
        if process.poll() is not None:
            return
        process.terminate()
        try:
            process.wait(timeout=5)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait(timeout=5)


@pytest.fixture
def runtime(tmp_path):
    rt = Runtime(tmp_path)
    yield rt
    for process in rt.players:
        rt.terminate(process)


def control_request(runtime, command, payload=b"", keep_open=False):
    """One legacy request on a fresh connection, mirroring ctrl client.

    Returns the reply payload and the connected socket when *keep_open*,
    otherwise closes the connection and returns the payload.
    """
    sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    sock.settimeout(2.0)
    try:
        sock.connect(str(runtime.socket_path))
        sock.sendall(struct.pack("<HHI", 1, command, len(payload)) +
                     payload)
        header = read_exact(sock, 8)
        _version, length = struct.unpack("<HxxI", header)
        data = read_exact(sock, length) if length else b""
    except OSError:
        sock.close()
        raise
    if keep_open:
        return data, sock
    sock.close()
    return data


class PrefsClient:
    """Minimal prefs client over the control socket, holding registration."""

    def __init__(self, runtime):
        self.runtime = runtime
        self.hold = None

    def register(self, identity):
        payload = identity.encode() + b"\0"
        try:
            data, sock = control_request(
                self.runtime, CMD_CLIENT_REGISTER, payload, keep_open=True)
        except OSError:
            return False
        ok, _reserved = struct.unpack("<HH", data[:4]) if len(data) >= 4 \
            else (0, 0)
        if not ok:
            sock.close()
            return False
        self.hold = sock
        return True

    def close(self):
        if self.hold is not None:
            self.hold.close()
            self.hold = None

    def config_get_string(self, section, key):
        payload = (section.encode() + b"\0" + key.encode() + b"\0")
        data = control_request(self.runtime, CMD_CONFIG_GET, payload)
        if len(data) <= 4:
            return False, None
        found, _reserved = struct.unpack("<HH", data[:4])
        body = data[4:]
        if not found or b"\0" not in body:
            return False, None
        return True, body.split(b"\0", 1)[0].decode(errors="replace")

    def config_set_string(self, section, key, value):
        payload = (section.encode() + b"\0" + key.encode() + b"\0" +
                   value.encode() + b"\0")
        data = control_request(self.runtime, CMD_CONFIG_SET, payload)
        if len(data) < 4:
            return False
        ok, _reserved = struct.unpack("<HH", data[:4])
        return bool(ok)


def assert_config_string(client, section, key, expected):
    found, value = client.config_get_string(section, key)
    assert found, "config %s/%s is present" % (section, key)
    assert value == expected


def write_wav(path):
    data_bytes = 8000 * 8
    total_bytes = 36 + data_bytes
    wav = (
        b"RIFF" + struct.pack("<I", total_bytes) +
        b"WAVEfmt " + struct.pack("<I", 16) +
        struct.pack("<HHIIHH", 1, 1, 8000, 8000, 1, 8) +
        b"data" + struct.pack("<I", data_bytes) +
        b"\0" * data_bytes
    )
    Path(path).write_bytes(wav)


def write_preset(path):
    lines = ["[Equalizer preset]", "Preamp=-8"]
    for index in range(10):
        value = 4 if index == 0 else (-4 if index == 1 else 0)
        lines.append("Band%d=%d" % (index, value))
    Path(path).write_text("\n".join(lines) + "\n")


def install_pacing_output(home):
    directory = home / ".xmms" / "Plugins" / "Output"
    directory.mkdir(parents=True, exist_ok=True)
    destination = directory / "libfixture-pacing-output.so"
    shutil.copyfile(pacing_plugin(), destination)
    os.chmod(destination, 0o700)
    return destination


def write_config(home, content):
    directory = home / ".xmms"
    directory.mkdir(parents=True, exist_ok=True)
    mark = "coverviewerxp_default_applied=TRUE\n"
    section = "[coverviewerxp]\n"
    if "coverviewerxp_default_applied=" in content:
        pinned = content
    elif section in content:
        head, tail = content.split(section, 1)
        pinned = head + section + mark + tail
    else:
        newline = "" if content.endswith("\n") else "\n"
        pinned = content + newline + section + mark
    (directory / "config").write_text(pinned)


def parse_config(path):
    sections = {}
    current = None
    try:
        text = Path(path).read_text(encoding="utf-8", errors="replace")
    except OSError:
        return sections
    for raw in text.splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        if line.startswith("[") and line.endswith("]"):
            current = line[1:-1]
            sections.setdefault(current, {})
        elif "=" in line and current is not None:
            key, value = line.split("=", 1)
            sections[current][key.strip()] = value.strip()
    return sections


def read_config_key(home, section, key):
    return parse_config(home / ".xmms" / "config").get(section, {}).get(key)


def write_config_key(home, section, key, value):
    path = home / ".xmms" / "config"
    try:
        lines = path.read_text(encoding="utf-8", errors="replace").splitlines()
    except OSError:
        lines = []
    start = None
    for index, raw in enumerate(lines):
        if raw.strip() == "[%s]" % section:
            start = index
            break
    if start is None:
        if lines and lines[-1].strip():
            lines.append("")
        lines.extend(["[%s]" % section, "%s=%s" % (key, value)])
    else:
        end = len(lines)
        for index in range(start + 1, len(lines)):
            stripped = lines[index].strip()
            if stripped.startswith("[") and stripped.endswith("]"):
                end = index
                break
        replaced = False
        for index in range(start + 1, end):
            stripped = lines[index].strip()
            if stripped and not stripped.startswith("#") and "=" in stripped:
                if stripped.split("=", 1)[0].strip() == key:
                    lines[index] = "%s=%s" % (key, value)
                    replaced = True
                    break
        if not replaced:
            insert_at = end
            while insert_at > start + 1 and not lines[insert_at - 1].strip():
                insert_at -= 1
            lines.insert(insert_at, "%s=%s" % (key, value))
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("\n".join(lines) + "\n")


def wait_for_running(runtime):
    def probe():
        try:
            control_request(runtime, CMD_PING)
            return True
        except OSError:
            return False

    for _ in range(WAIT_ATTEMPTS):
        if probe():
            return
        time.sleep(WAIT_DELAY)
    pytest.fail("player did not start listening on its socket")


def wait_clean_exit(process):
    try:
        status = process.wait(timeout=WAIT_ATTEMPTS * WAIT_DELAY)
    except subprocess.TimeoutExpired:
        process.terminate()
        try:
            process.wait(timeout=5)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait(timeout=5)
        pytest.fail("player did not exit cleanly after quit")
    assert status == 0, "player exited normally with status 0"


def wait_playlist_length(runtime, expected):
    def probe():
        try:
            data = control_request(runtime, CMD_GET_PLAYLIST_LENGTH)
        except OSError:
            return None
        if len(data) < 4:
            return None
        return struct.unpack("<i", data[:4])[0]

    value = None
    for _ in range(WAIT_ATTEMPTS):
        value = probe()
        if value == expected:
            return
        time.sleep(WAIT_DELAY)
    assert value == expected


def wait_playing(runtime, expected):
    def probe():
        try:
            data = control_request(runtime, CMD_IS_PLAYING)
        except OSError:
            return None
        if len(data) < 4:
            return None
        return bool(struct.unpack("<i", data[:4])[0])

    value = not expected
    for _ in range(WAIT_ATTEMPTS):
        value = probe()
        if value == expected:
            return
        time.sleep(WAIT_DELAY)
    assert value == expected


def wait_eq_auto_loaded(runtime, expected):
    def probe():
        try:
            data = control_request(runtime, CMD_GET_EQ_PREAMP)
        except OSError:
            return None
        if len(data) < 4:
            return None
        return struct.unpack("<f", data[:4])[0]

    value = 0.0
    for _ in range(WAIT_ATTEMPTS):
        current = probe()
        if current is not None:
            value = current
        if abs(value - expected) < 0.05:
            return
        time.sleep(WAIT_DELAY)
    assert expected - 0.05 < value < expected + 0.05


def wait_config_value(home, section, key, expected):
    value = None
    for _ in range(WAIT_ATTEMPTS):
        value = read_config_key(home, section, key)
        if value == expected:
            return
        time.sleep(WAIT_DELAY)
    assert value == expected


def quit_player(runtime, process):
    try:
        control_request(runtime, CMD_QUIT)
    except OSError:
        pass
    wait_clean_exit(process)


def play_track(runtime, track):
    control_request(runtime, CMD_PLAYLIST_ADD_URL_STRING,
                    track.encode() + b"\0")
    wait_playlist_length(runtime, 1)
    control_request(runtime, CMD_PLAY)
    wait_playing(runtime, True)
    wait_eq_auto_loaded(runtime, -8.0)


def play_and_check_preset(runtime, home, track):
    child = runtime.spawn_player(home)
    wait_for_running(runtime)
    client = PrefsClient(runtime)
    try:
        assert client.register("preferences")
        assert_config_string(client, "xmms", "eqpreset_default_file",
                             "custom_dir.eqx")
        assert_config_string(client, "xmms", "eqpreset_extension", "eqx")
        assert_config_string(client, "song_change", "cmd_line",
                             "notify-send kept")
        assert_config_string(client, "unrelated", "keep", "1")
        control_request(runtime, CMD_PLAYLIST_CLEAR)
        wait_playlist_length(runtime, 0)
        play_track(runtime, track)
    finally:
        client.close()
    quit_player(runtime, child)


def test_settings_persist(runtime):
    home = runtime.root / "profile"
    home.mkdir(mode=0o700)
    plugin = install_pacing_output(home)
    config = (
        "[xmms]\nplayer_x=20\nplayer_y=20\n"
        "playlist_x=20\nplaylist_y=252\n"
        "playlist_visible=FALSE\nequalizer_visible=FALSE\n"
        "skin_autoscale=FALSE\nget_info_on_demand=FALSE\n"
        "equalizer_autoload=TRUE\nequalizer_active=TRUE\n"
        "output_plugin=%s\n[unrelated]\nkeep=1\n" % plugin
    )
    write_config(home, config)
    track = runtime.root / "preset-live-track.wav"
    write_wav(track)
    preset = runtime.root / "custom_dir.eqx"
    write_preset(preset)

    child = runtime.spawn_player(home)
    wait_for_running(runtime)
    client = PrefsClient(runtime)
    try:
        assert client.register("preferences")
        assert_config_string(client, "xmms", "eqpreset_default_file",
                             "dir_default.preset")
        assert_config_string(client, "xmms", "eqpreset_extension", "preset")
        found, value = client.config_get_string("xmms", "no_such_key")
        assert not found and value is None
        assert client.config_set_string("song_change", "cmd_line",
                                        "notify-send kept")
        assert_config_string(client, "song_change", "cmd_line",
                             "notify-send kept")
        assert client.config_set_string("xmms", "eqpreset_default_file",
                                        "custom_dir.eqx")
        assert client.config_set_string("xmms", "eqpreset_extension", "eqx")
        wait_config_value(home, "xmms", "eqpreset_default_file",
                          "custom_dir.eqx")
        assert_config_string(client, "xmms", "eqpreset_default_file",
                             "custom_dir.eqx")
        assert_config_string(client, "xmms", "eqpreset_extension", "eqx")
        write_config_key(home, "xmms", "eqpreset_default_file",
                         "stale.preset")
        write_config_key(home, "xmms", "eqpreset_extension", "stale")
        assert_config_string(client, "xmms", "eqpreset_default_file",
                             "custom_dir.eqx")
        assert_config_string(client, "xmms", "eqpreset_extension", "eqx")

        play_track(runtime, str(track))

        assert client.config_set_string("xmms", "snap_distance", "42")
        wait_config_value(home, "xmms", "snap_distance", "42")
        wait_config_value(home, "xmms", "eqpreset_default_file",
                          "custom_dir.eqx")
        wait_config_value(home, "xmms", "eqpreset_extension", "eqx")
        wait_config_value(home, "song_change", "cmd_line",
                          "notify-send kept")
        wait_config_value(home, "unrelated", "keep", "1")
    finally:
        client.close()
    quit_player(runtime, child)

    assert read_config_key(home, "xmms", "eqpreset_default_file") == \
        "custom_dir.eqx"
    assert read_config_key(home, "xmms", "eqpreset_extension") == "eqx"
    assert read_config_key(home, "song_change", "cmd_line") == \
        "notify-send kept"

    play_and_check_preset(runtime, home, str(track))
