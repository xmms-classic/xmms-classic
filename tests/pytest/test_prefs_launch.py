"""Preferences client lifecycle and batched-load cases (xmms-classic-tzkp.3.7).

Ports tests/test-prefs-launch.c and its batch, conflict, present and shutdown
helpers: preferences box lifecycle through the real player and xmms-prefs
client, slow-peer dismissal, batched snapshot/plugin loading and fallback,
startup failure, interrupted apply reconciliation, conflict merge quietness,
prefs presentation traces, legacy show-all fallback and shutdown save failure
recovery.

TAP paths: /prefs/launch/<case>.
"""
import fcntl
import os
import pwd
import signal
import socket
import struct
import subprocess
import time
from pathlib import Path

import pytest
from prefs_fake_server import CMD_CONFIG_SNAPSHOT, PrefsFakeServer
from x11_support import Display, wait_for

CMD_GET_VERSION = 0
CMD_SHOW_PREFS = 25
CMD_SHOW_ABOUT = 27
CMD_QUIT = 49
CMD_CONFIG_SET = 67
CMD_CLIENT_REGISTER = 69
CMD_SHOW_ALL_WINDOWS = 71
CMD_SHOW_SKINNED_WINDOWS = 72

WAIT_ATTEMPTS = 500
WAIT_DELAY = 0.02
WAIT_SECONDS = 10.0
XK_RETURN = 0xFF0D

DEFAULT_CONFIG = (
    "[xmms]\nplaylist_visible=FALSE\nequalizer_visible=FALSE\n"
    "[coverviewerxp]\ncoverviewerxp_default_applied=TRUE\n"
)

CONFLICT_CONFIG = (
    "[xmms]\nequalizer_gain_format=db-v1\nequalizer_preamp=0\n"
    "playlist_visible=FALSE\nequalizer_visible=FALSE\n"
    "dim_titlebar=FALSE\nsnap_distance=10\n"
    "[coverviewerxp]\ncoverviewerxp_default_applied=TRUE\n"
)
CONFLICT_EXTERNAL = (
    "[xmms]\nequalizer_gain_format=db-v1\n"
    "playlist_visible=FALSE\nequalizer_visible=FALSE\n"
    "dim_titlebar=FALSE\nsnap_distance=25\n"
    "[coverviewerxp]\ncoverviewerxp_default_applied=TRUE\n"
)
CONFLICT_JOURNAL = "[xmms]\nsnap_distance=25\n"


def classic_binary():
    path = os.environ.get("XMMS_CLASSIC_BIN")
    if not path or not Path(path).is_file():
        pytest.fail("XMMS_CLASSIC_BIN is not set; registration must pass "
                    "the built xmms-classic path")
    return path


def prefs_binary():
    path = os.environ.get("XMMS_PREFS_BIN")
    if not path or not Path(path).is_file():
        pytest.fail("XMMS_PREFS_BIN is not set; registration must pass "
                    "the built xmms-prefs path")
    return path


def write_config(home, content):
    directory = Path(home) / ".xmms"
    directory.mkdir(parents=True, exist_ok=True)
    if "coverviewerxp_default_applied=" in content:
        pinned = content
    elif "[coverviewerxp]\n" in content:
        head, tail = content.split("[coverviewerxp]\n", 1)
        pinned = (head + "[coverviewerxp]\n"
                  "coverviewerxp_default_applied=TRUE\n" + tail)
    else:
        pinned = content + ("" if content.endswith("\n") else "\n")
        pinned += ("[coverviewerxp]\n"
                   "coverviewerxp_default_applied=TRUE\n")
    (directory / "config").write_text(pinned)


class Runtime:
    def __init__(self, tmp_path):
        self.root = tmp_path / "runtime"
        self.root.mkdir()
        self.alsa = self.root / "alsa-null.conf"
        self.alsa.write_text(
            "pcm.!default {\n\ttype null\n}\n"
            "ctl.!default {\n\ttype null\n}\n"
        )
        self.processes = []

    def user(self):
        return pwd.getpwuid(os.getuid()).pw_name

    def socket_path(self, session):
        return self.root / ("xmms_%s.%d" % (self.user(), session))

    def env(self, **changes):
        env = dict(os.environ)
        for name in ("XMMS_USER_DIR", "XMMS_CONFIG", "XMMS_SOCKET_ABSTRACT",
                     "SNAP_INSTANCE_NAME", "XDG_CURRENT_DESKTOP",
                     "XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME",
                     "XDG_STATE_HOME", "WAYLAND_DISPLAY", "LD_PRELOAD",
                     "XMMS_TRACE", "XMMS_TRACE_FILE"):
            env.pop(name, None)
        env.update({
            "HOME": str(self.root),
            "TMPDIR": str(self.root),
            "XMMS_TEST_ISOLATION": "1",
            "ALSA_CONFIG_PATH": str(self.alsa),
            "GDK_BACKEND": "x11",
            "GSK_RENDERER": "cairo",
            "GTK_USE_PORTAL": "0",
            "GDK_DEBUG": "no-portals",
        })
        for name, value in changes.items():
            if value is None:
                env.pop(name, None)
            else:
                env[name] = str(value)
        return env

    def spawn(self, argv, log_name, **env_changes):
        log = open(self.root / log_name, "ab")
        process = subprocess.Popen(
            argv, env=self.env(**env_changes), stdout=log,
            stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
            start_new_session=True,
        )
        log.close()
        self.processes.append(process)
        return process

    def spawn_core(self, log_name, **env_changes):
        return self.spawn([classic_binary()], log_name, **env_changes)

    def spawn_prefs(self, session, log_name, extra=(), **env_changes):
        return self.spawn(
            [prefs_binary(), "-s", str(session)] + list(extra),
            log_name, **env_changes,
        )

    def wait_exit(self, process, timeout=WAIT_SECONDS):
        try:
            return process.wait(timeout=timeout)
        except subprocess.TimeoutExpired:
            pytest.fail("child did not exit within %.1fs" % timeout)

    def terminate(self, process):
        if process is None or process.poll() is not None:
            return
        process.terminate()
        try:
            process.wait(timeout=5)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait(timeout=5)

    def cleanup(self):
        for process in self.processes:
            self.terminate(process)
        self.processes.clear()


class CoreClient:
    def __init__(self, runtime, session=0):
        self.runtime = runtime
        self.session = session

    def _connect(self):
        sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        sock.settimeout(2.0)
        try:
            sock.connect(str(self.runtime.socket_path(self.session)))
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

    def request(self, command, payload=b"", reply=True, session=None):
        target = self.session if session is None else session
        sock = self._connect_session(target)
        if sock is None:
            return None
        try:
            sock.sendall(struct.pack("<HHI", 1, command, len(payload)) +
                         payload)
            if reply:
                header = self._read(sock, 8)
                _version, length = struct.unpack("<HxxI", header)
                data = self._read(sock, length) if length else b""
            else:
                data = b""
            try:
                header = self._read(sock, 8)
                _version, length = struct.unpack("<HxxI", header)
                if length:
                    self._read(sock, length)
            except OSError:
                pass
            return data
        except OSError:
            return None
        finally:
            sock.close()

    def _connect_session(self, session):
        sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        sock.settimeout(2.0)
        try:
            sock.connect(str(self.runtime.socket_path(session)))
        except OSError:
            sock.close()
            return None
        return sock

    def command(self, command, session=0):
        return self.request(command, reply=False, session=session) is not None

    def get_version(self, session=0):
        data = self.request(CMD_GET_VERSION, session=session)
        return struct.unpack("<i", data[:4])[0] if data else 0

    def config_set(self, section, key, value, session=0):
        payload = (section.encode() + b"\0" + key.encode() + b"\0" +
                   value.encode() + b"\0")
        data = self.request(CMD_CONFIG_SET, payload, session=session)
        assert data is not None, "config set connected"
        ok, _reserved = struct.unpack("<HH", data[:4])
        assert ok == 1, "config set %s=%s accepted" % (key, value)

    def client_register(self, identity):
        sock = self._connect()
        assert sock is not None, "registration socket connected"
        payload = identity.encode() + b"\0"
        sock.sendall(struct.pack("<HHI", 1, CMD_CLIENT_REGISTER,
                                 len(payload)) + payload)
        header = self._read(sock, 8)
        _version, length = struct.unpack("<HxxI", header)
        data = self._read(sock, length) if length else b""
        return sock, data


def wait_file_contains(path, needle, timeout=WAIT_SECONDS):
    path = Path(path)
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        try:
            if needle in path.read_text(errors="replace"):
                return True
        except OSError:
            pass
        time.sleep(0.02)
    return False


def assert_file_contains(path, needle, timeout=WAIT_SECONDS):
    assert wait_file_contains(path, needle, timeout), (
        "%s does not contain %r" % (path, needle)
    )


def count_file_text(path, needle):
    try:
        return Path(path).read_text(errors="replace").count(needle)
    except OSError:
        return 0


def send_key(display, window, keysym):
    from x11_support import X11
    X11.XSetInputFocus(display.handle, window, 2, 0)
    display.sync()
    deadline = time.monotonic() + 5.0
    while time.monotonic() < deadline:
        if ctypes_focus(display) == window:
            break
        time.sleep(0.02)
    display.key(keysym)


def ctypes_focus(display):
    from x11_support import Window, X11
    import ctypes
    focus = Window()
    revert = ctypes.c_int()
    X11.XGetInputFocus(display.handle, ctypes.byref(focus),
                       ctypes.byref(revert))
    return focus.value


def click_window(display, window, x, y):
    position = display.root_position(window)
    assert position is not None, "window mapped for click"
    root_x, root_y = position[0] + x, position[1] + y
    display.motion(root_x, root_y)
    display.button(1, True)
    display.button(1, False)
    display.sync()


@pytest.fixture
def runtime(tmp_path):
    rt = Runtime(tmp_path)
    yield rt
    rt.cleanup()


def test_lifecycle(runtime, tmp_path):
    write_config(runtime.root, DEFAULT_CONFIG)
    display = Display()
    try:
        core = runtime.spawn_core("xmms.log")
        window = display.wait_window("XMMS")
        assert window is not None, "player main window appears"
        assert display.find_window("XMMS Playlist") is None
        assert display.find_window("XMMS Equalizer") is None
        client = CoreClient(runtime)
        client.command(CMD_SHOW_PREFS)
        prefs_window = display.wait_window("Preferences")
        assert prefs_window is not None, "preferences window appears"
        second = runtime.spawn_prefs(0, "xmms.log")
        assert runtime.wait_exit(second) is not None, "prefs client exits"
        client.command(CMD_SHOW_ABOUT)
        assert display.wait_window("Preferences") is not None
        about = runtime.spawn_prefs(0, "xmms.log", extra=("--about",))
        assert runtime.wait_exit(about) is not None
        skinned = runtime.spawn(
            [classic_binary(), "--show-skinned-windows"], "xmms.log"
        )
        assert runtime.wait_exit(skinned) is not None
        assert display.wait_window("XMMS Playlist") is not None
        assert display.wait_window("XMMS Equalizer") is not None
        display.unmap(prefs_window)
        assert display.find_window("Preferences") is None, (
            "unmapped preferences window is hidden"
        )
        client.command(CMD_SHOW_ALL_WINDOWS)
        assert display.wait_window("Preferences") is not None
        runtime.terminate(core)
        assert display.wait_gone("Preferences") is None
        assert display.errors == 0, "unexpected X error %d" % display.errors
    finally:
        display.close()


def test_slow_peer(runtime):
    fake = PrefsFakeServer(runtime.root, 1)
    fake.seed()
    fake.set_delay(CMD_CONFIG_SNAPSHOT, 1800)
    display = Display()
    try:
        prefs = runtime.spawn_prefs(1, "prefs-slow.log")
        assert wait_for(
            lambda: fake.counter("config_snapshot_started") > 0, 2.0
        ), "slow peer starts the config snapshot"
        window = display.wait_window("Preferences")
        assert window is not None, "preferences window opens during delay"
        assert fake.counter("config_get_calls") == 0, (
            "slow peer does not fall back to individual config gets"
        )
        assert prefs.poll() is None, "preferences process stays alive"
        display.send_wm_close(window)
        runtime.wait_exit(prefs, timeout=5.0)
        assert display.wait_gone("Preferences") is None
        assert fake.counter("config_get_calls") == 0
        assert display.errors == 0, "unexpected X error %d" % display.errors
    finally:
        display.close()
        fake.stop()


def test_batched_load(runtime):
    fake = PrefsFakeServer(runtime.root, 21)
    fake.seed()
    display = Display()
    try:
        prefs = runtime.spawn_prefs(21, "prefs-batch.log")
        window = display.wait_window("Preferences")
        assert window is not None
        assert wait_for(
            lambda: fake.counter("config_snapshot_calls") > 0
            and fake.counter("plugin_batch_calls") > 0
            and fake.counter("finished_requests") >= 2, 3.0
        ), "batched load completes"
        assert fake.counter("config_snapshot_calls") == 1
        assert fake.counter("plugin_batch_calls") == 1
        assert fake.counter("config_get_calls") == 0
        assert fake.counter("duplicate_snapshot_keys") == 0
        assert fake.counter("mouse_snapshot_reads") == 1
        assert fake.counter("mouse_get_calls") == 0
        assert fake.counter("snapshot_key_count") >= 28
        display.send_wm_close(window)
        runtime.wait_exit(prefs)
        assert display.wait_gone("Preferences") is None
        assert display.errors == 0, "unexpected X error %d" % display.errors
    finally:
        display.close()
        fake.stop()


def test_batched_legacy_fallback(runtime):
    fake = PrefsFakeServer(runtime.root, 22)
    fake.seed()
    fake.legacy_batch = True
    display = Display()
    try:
        prefs = runtime.spawn_prefs(22, "prefs-legacy.log")
        window = display.wait_window("Preferences")
        assert window is not None
        assert wait_for(
            lambda: fake.counter("config_get_calls") >= 28
            and fake.counter("list_calls") >= 6, 5.0
        ), "legacy reads complete"
        assert fake.counter("config_snapshot_calls") == 0
        assert fake.counter("plugin_batch_calls") == 0
        assert fake.counter("mouse_get_calls") == 1
        display.send_wm_close(window)
        runtime.wait_exit(prefs)
        assert display.wait_gone("Preferences") is None
        assert display.errors == 0, "unexpected X error %d" % display.errors
    finally:
        display.close()
        fake.stop()


def test_batched_startup_failure(runtime):
    fake = PrefsFakeServer(runtime.root, 23)
    fake.seed()
    fake.mark_missing("playlist_font")
    display = Display()
    try:
        prefs = runtime.spawn_prefs(23, "prefs-failure.log")
        window = display.wait_window("Preferences")
        assert window is not None
        assert wait_for(
            lambda: fake.counter("config_snapshot_calls") > 0
            and fake.counter("plugin_batch_calls") > 0
            and fake.counter("finished_requests") >= 2, 3.0
        ), "rejected snapshot completes"
        assert fake.counter("config_get_calls") == 0, (
            "rejected batch does not fall back to config gets"
        )
        assert wait_for(
            lambda: display.count_mapped("Preferences") >= 2, 5.0
        ), "startup failure shows a second preferences window"
        display.send_wm_close(window)
        runtime.wait_exit(prefs)
        assert display.wait_gone("Preferences") is None
        assert display.errors == 0, "unexpected X error %d" % display.errors
    finally:
        display.close()
        fake.stop()


def test_interrupted_apply_reconcile(runtime):
    fake = PrefsFakeServer(runtime.root, 24)
    fake.seed()
    display = Display()
    try:
        prefs = runtime.spawn_prefs(24, "prefs-interrupted.log")
        window = display.wait_window("Preferences")
        assert window is not None
        assert wait_for(
            lambda: fake.counter("config_snapshot_calls") > 0
            and fake.counter("plugin_batch_calls") > 0
            and fake.counter("finished_requests") >= 2, 3.0
        )
        time.sleep(0.1)
        click_window(display, window, 65, 262)
        time.sleep(0.1)
        click_window(display, window, 231, 224)
        time.sleep(0.05)
        attrs = display.attributes(window)
        assert attrs is not None
        width, height = attrs.width, attrs.height
        fake.hold_apply()
        with fake.lock:
            snapshot_target = fake.counters["config_snapshot_started"] + 1
        fake.hold_next(CMD_CONFIG_SNAPSHOT)
        click_window(display, window, width - 110, height - 32)
        assert wait_for(
            lambda: fake.apply_reply_reached_value(), 3.0
        ), "apply reply is held"
        assert prefs.poll() is None, "prefs stays alive while reply is held"
        click_window(display, window, 51, height - 32)
        assert display.wait_gone("Preferences", attempts=500) is None, (
            "preferences window closes on cancel"
        )
        assert wait_for(
            lambda: fake.counter("config_snapshot_started")
            >= snapshot_target, 3.0
        ), "reconcile snapshot is requested after cancel"
        assert prefs.poll() is None, "prefs stays alive while reconcile waits"
        fake.release_hold()
        runtime.wait_exit(prefs)
        assert fake.counter("config_apply_calls") == 1
        assert fake.counter("config_changed_sets") == 1
        assert fake.counter("config_snapshot_calls") == 2
        assert fake.get_value("smooth_title_scroll") == "TRUE"
        assert display.errors == 0, "unexpected X error %d" % display.errors
    finally:
        display.close()
        fake.stop()


def test_conflict_merge_quiet(runtime, tmp_path):
    profile = runtime.root / "conflict-merge"
    profile.mkdir(mode=0o700)
    config_path = profile / "config"
    journal_path = profile / "config.sync"
    config_path.write_text(CONFLICT_CONFIG)
    display = Display()
    try:
        core = runtime.spawn_core(
            "xmms-conflict.log", XMMS_USER_DIR=profile
        )
        window = display.wait_window("XMMS")
        assert window is not None
        client = CoreClient(runtime)
        assert wait_for(lambda: client.get_version() > 0, 10.0), (
            "player answers control ping"
        )
        time.sleep(0.3)
        lock_fd = os.open(str(profile), os.O_RDONLY)
        try:
            fcntl.flock(lock_fd, fcntl.LOCK_EX)
            client.config_set("xmms", "snap_distance", "40")
            time.sleep(0.3)
            config_path.write_text(CONFLICT_EXTERNAL)
            journal_path.write_text(CONFLICT_JOURNAL)
        finally:
            os.close(lock_fd)
        assert_file_contains(journal_path, "dim_titlebar=FALSE")
        time.sleep(0.3)
        assert display.find_window("Configuration conflict") is None
        assert display.find_window("Unable to save configuration") is None
        log_text = (runtime.root / "xmms-conflict.log").read_text(
            errors="replace"
        )
        assert "Shared setting conflict" not in log_text
        assert "Configuration conflict" not in log_text
        runtime.terminate(core)
        assert display.errors == 0, "unexpected X error %d" % display.errors
    finally:
        display.close()


def test_present_pages_single_spawn(runtime):
    write_config(runtime.root, DEFAULT_CONFIG)
    trace_path = runtime.root / "xmms-pages.trace"
    display = Display()
    try:
        core = runtime.spawn_core(
            "xmms-pages.log", XMMS_TRACE="1",
            XMMS_TRACE_FILE=trace_path,
        )
        assert display.wait_window("XMMS") is not None
        client = CoreClient(runtime)
        client.command(CMD_SHOW_PREFS)
        client.command(CMD_SHOW_PREFS)
        assert display.wait_window("Preferences") is not None
        assert wait_for(
            lambda: count_file_text(trace_path,
                                    '"stage":"core.prefs-present"') >= 1,
            2.0,
        ), "prefs presentation traced"
        assert count_file_text(trace_path, '"stage":"core.spawn"') == 1, (
            "player spawns once"
        )
        assert display.count_mapped("Preferences") == 1
        client.command(CMD_SHOW_ABOUT)
        assert wait_file_contains(
            trace_path,
            '"stage":"prefs.present-request","detail":"page=about"',
        )
        second = runtime.spawn_prefs(0, "xmms-pages.log", extra=("--vis",))
        runtime.wait_exit(second)
        assert wait_file_contains(
            trace_path,
            '"stage":"prefs.present-request","detail":"page=vis"',
        )
        assert display.count_mapped("Preferences") == 1
        client.command(CMD_QUIT)
        assert wait_file_contains(
            trace_path, '"stage":"prefs.shutdown-request"'
        )
        assert display.wait_gone("Preferences") is None
        assert display.wait_gone("XMMS") is None
        runtime.terminate(core)
        assert display.errors == 0, "unexpected X error %d" % display.errors
    finally:
        display.close()


def test_legacy_show_all(runtime):
    write_config(runtime.root, DEFAULT_CONFIG)
    display = Display()
    try:
        core = runtime.spawn_core("xmms-legacy.log")
        assert display.wait_window("XMMS") is not None
        client = CoreClient(runtime)
        sock = None
        for _ in range(WAIT_ATTEMPTS):
            sock, data = client.client_register("preferences")
            if sock is not None:
                break
            time.sleep(WAIT_DELAY)
        assert sock is not None, "legacy client registration connects"
        assert len(data) == 4, "registration reply has status size"
        ok, _reserved = struct.unpack("<HH", data[:4])
        assert ok == 1, "legacy registration accepted"
        received = []
        previous = signal.getsignal(signal.SIGUSR1)
        signal.signal(signal.SIGUSR1, lambda *_args: received.append(True))
        try:
            client.command(CMD_SHOW_ALL_WINDOWS)
            assert wait_for(lambda: received, 10.0), (
                "legacy client receives SIGUSR1 on show-all"
            )
            assert display.find_window("Preferences") is None, (
                "legacy show-all does not map a preferences window"
            )
        finally:
            signal.signal(signal.SIGUSR1, previous)
            sock.close()
        runtime.terminate(core)
        assert display.errors == 0, "unexpected X error %d" % display.errors
    finally:
        display.close()


def test_shutdown_clean_restart(runtime):
    profile = runtime.root / "shutdown-clean"
    profile.mkdir(mode=0o700)
    config_path = profile / "config"
    write_config(profile, DEFAULT_CONFIG)
    display = Display()
    try:
        client = CoreClient(runtime)
        for _round in range(2):
            core = runtime.spawn_core(
                "xmms-shutdown-clean.log", XMMS_USER_DIR=profile
            )
            assert display.wait_window("XMMS") is not None
            client.command(CMD_QUIT)
            assert runtime.wait_exit(core) == 0, "clean exit status"
        assert display.wait_gone("XMMS") is None
        assert_file_contains(config_path, "[xmms]")
        assert display.errors == 0, "unexpected X error %d" % display.errors
    finally:
        display.close()


def test_shutdown_failed_save_report(runtime):
    profile = runtime.root / "shutdown-failed"
    profile.mkdir(mode=0o700)
    config_path = profile / "config"
    backup_path = Path(str(config_path) + ".pre-db-v1.bak")
    trace_path = runtime.root / "xmms-shutdown-failed.trace"
    initial = (
        "[xmms]\nequalizer_gain_format=db-v1\n"
        "equalizer_preamp=0\nplaylist_visible=FALSE\n"
        "equalizer_visible=FALSE\n"
        "[coverviewerxp]\ncoverviewerxp_default_applied=TRUE\n"
    )
    legacy = (
        "[xmms]\nequalizer_preamp=8\nplaylist_visible=FALSE\n"
        "equalizer_visible=FALSE\n"
        "[coverviewerxp]\ncoverviewerxp_default_applied=TRUE\n"
    )
    config_path.write_text(initial)
    display = Display()
    try:
        core = runtime.spawn_core(
            "xmms-shutdown-failed.log", XMMS_USER_DIR=profile,
            XMMS_TRACE="1", XMMS_TRACE_FILE=trace_path,
        )
        assert display.wait_window("XMMS") is not None
        assert wait_file_contains(trace_path, '"stage":"player.tick.end"')
        config_path.write_text(legacy)
        backup_path.mkdir(mode=0o700)
        client = CoreClient(runtime)
        client.command(CMD_QUIT)
        error_window = display.wait_window("Unable to save configuration")
        assert error_window is not None, "save failure dialog is shown"
        assert core.poll() is None, "player stays alive on failed save"
        assert config_path.read_text() == legacy, (
            "failed save leaves config unchanged"
        )
        send_key(display, error_window, XK_RETURN)
        assert runtime.wait_exit(core) == 0, "clean exit after acknowledging"
        assert display.wait_gone("XMMS") is None
        backup_path.rmdir()
        core = runtime.spawn_core(
            "xmms-shutdown-failed.log", XMMS_USER_DIR=profile
        )
        assert display.wait_window("XMMS") is not None
        client.command(CMD_QUIT)
        assert runtime.wait_exit(core) == 0
        assert_file_contains(config_path, "equalizer_gain_format=db-v1")
        assert backup_path.read_text() == legacy
        assert display.errors == 0, "unexpected X error %d" % display.errors
    finally:
        display.close()
