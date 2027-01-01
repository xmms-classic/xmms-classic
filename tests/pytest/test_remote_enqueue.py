"""Remote enqueue scenarios against a running player (xmms-classic-tzkp.3.4).

Replaces the session-targeted and startup-enqueue phases of
tests/test-cmdline-launch.c. A second player invocation with -n 0
--enqueue must stay a pure client: it exits cleanly, the playlist order is
observable through the test-profile-client helper, and shutdown leaves no
descendants. An incorrect expected order fails the case.

The deny-self-socket preload and the playqueue assertions stay in the
reduced native test-cmdline-launch.c: Python cannot observe them without
a new native binding.

TAP paths: /remote/enqueue/startup/file/at/tail,
/remote/enqueue/session/targeted/client/exits/clean,
/remote/enqueue/interrupted/client/leaves/player/healthy and
/remote/enqueue/timeout/kills/client/group.
"""
import os
import pwd
import shutil
import socket
import subprocess
import time
from pathlib import Path

import pytest
from fixture_support import write_wav

READY_DEADLINE = 20.0
CLIENT_DEADLINE = 30.0
SHUTDOWN_DEADLINE = 20.0
POLL_INTERVAL = 0.1

LAUNCH_CONFIG = """\
[xmms]
player_x=20
player_y=20
playlist_x=20
playlist_y=252
playlist_visible=FALSE
equalizer_visible=FALSE
skin_autoscale=FALSE
get_info_on_demand=FALSE
no_playlist_advance=TRUE
"""


def classic_binary():
    path = os.environ.get("XMMS_CLASSIC_BIN")
    if not path:
        pytest.fail("XMMS_CLASSIC_BIN is not set; registration must pass it")
    return path


def profile_client():
    path = os.environ.get("XMMS_PROFILE_CLIENT")
    if not path or not Path(path).exists():
        pytest.fail(
            "XMMS_PROFILE_CLIENT is not set; the Meson registration must "
            "pass the built test-profile-client path"
        )
    return path


def pacing_plugin():
    path = os.environ.get("XMMS_PACING_OUTPUT")
    if not path or not Path(path).exists():
        pytest.fail(
            "XMMS_PACING_OUTPUT is not set; the Meson registration must "
            "pass the built libfixture-pacing-output.so path"
        )
    return path


def player_env(home, tmp_dir, alsa_conf):
    env = dict(os.environ)
    env["HOME"] = str(home)
    env["TMPDIR"] = str(tmp_dir)
    env["ALSA_CONFIG_PATH"] = str(alsa_conf)
    env["DISPLAY"] = os.environ.get("DISPLAY") or pytest.fail("no DISPLAY")
    env["GDK_BACKEND"] = "x11"
    env["GSK_RENDERER"] = "cairo"
    env["GTK_USE_PORTAL"] = "0"
    env.pop("WAYLAND_DISPLAY", None)
    env.pop("XMMS_USER_DIR", None)
    env.pop("XMMS_SOCKET_ABSTRACT", None)
    env.pop("LD_PRELOAD", None)
    env.pop("XMMS_TEST_DENY_SOCKET", None)
    return env


def make_wav(directory, name):
    path = Path(directory) / name
    write_wav(path, seconds=0.2)
    return str(path)


def scenario_home(root, playlist_first):
    """Isolated home with the pacing output plugin as configured output."""
    home = Path(root) / "home"
    plugin_dir = home / ".xmms" / "Plugins" / "Output"
    plugin_dir.mkdir(parents=True)
    plugin = plugin_dir / "libfixture-pacing-output.so"
    shutil.copy(pacing_plugin(), plugin)
    os.chmod(plugin, 0o700)
    (home / ".xmms" / "config").write_text(
        LAUNCH_CONFIG + "output_plugin=%s\n" % plugin
    )
    (home / ".xmms" / "xmms.m3u").write_text("%s\n" % playlist_first)
    return home


def start_player(home, tmp_dir, arguments, alsa_conf):
    argv = [classic_binary()] + list(arguments)
    return subprocess.Popen(
        argv, cwd=str(tmp_dir),
        env=player_env(home, tmp_dir, alsa_conf),
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
        start_new_session=True,
    )


def client(session_args, home, tmp_dir, alsa_conf, timeout=CLIENT_DEADLINE):
    return subprocess.run(
        [classic_binary()] + list(session_args),
        cwd=str(tmp_dir), env=player_env(home, tmp_dir, alsa_conf),
        capture_output=True, text=True, timeout=timeout, check=False,
    )


def helper(args, tmp_dir, timeout=CLIENT_DEADLINE):
    env = dict(os.environ)
    env["TMPDIR"] = str(tmp_dir)
    env.pop("XMMS_SOCKET_ABSTRACT", None)
    return subprocess.run(
        [profile_client()] + args, capture_output=True, text=True,
        timeout=timeout, env=env, check=False,
    )


def wait_running(tmp_dir, deadline_seconds=READY_DEADLINE):
    """Readiness with a deadline: the control socket must answer."""
    deadline = time.monotonic() + deadline_seconds
    while time.monotonic() < deadline:
        if helper(["is-running"], tmp_dir).returncode == 0:
            return
        time.sleep(POLL_INTERVAL)
    pytest.fail("player did not start listening on its control socket")


def wait_helper(args, tmp_dir, deadline_seconds=READY_DEADLINE, what="state"):
    deadline = time.monotonic() + deadline_seconds
    result = helper(args, tmp_dir)
    while result.returncode != 0 and time.monotonic() < deadline:
        time.sleep(POLL_INTERVAL)
        result = helper(args, tmp_dir)
    assert result.returncode == 0, "player never reached %s" % what
    return result


def assert_playlist_order(tmp_dir, expected):
    """Exact order assertion: a wrong expectation fails the case."""
    length = wait_helper(["playlist-length"], tmp_dir,
                         what="playlist length").stdout.strip()
    assert int(length) == len(expected), (
        "playlist length %s != %d" % (length, len(expected))
    )
    for position, path in enumerate(expected):
        result = helper(["playlist-file", str(position)], tmp_dir)
        assert result.returncode == 0, result.stderr
        assert result.stdout.strip() == path, (
            "playlist order wrong at %d: %s != %s"
            % (position, result.stdout.strip(), path)
        )


def assert_no_leftover_players(deadline_seconds=SHUTDOWN_DEADLINE):
    """No descendant keeps running after shutdown."""
    needle = os.environ["XMMS_CLASSIC_BIN"].encode()
    deadline = time.monotonic() + deadline_seconds
    leftovers = []
    while time.monotonic() < deadline:
        leftovers = []
        for entry in Path("/proc").iterdir():
            if not entry.name.isdigit():
                continue
            try:
                if needle in (entry / "cmdline").read_bytes():
                    leftovers.append(entry.name)
            except OSError:
                continue
        if not leftovers:
            return
        time.sleep(POLL_INTERVAL)
    pytest.fail("players still running after shutdown: %s" % leftovers)


def shutdown_player(player, tmp_dir):
    result = helper(["quit"], tmp_dir)
    assert result.returncode == 0, "quit accepted"
    try:
        status = player.wait(timeout=SHUTDOWN_DEADLINE)
    except subprocess.TimeoutExpired:
        player.kill()
        pytest.fail("player did not shut down after quit")
    assert status == 0, "player exits cleanly after quit"
    assert_no_leftover_players()


@pytest.fixture
def player_world(tmp_path):
    tmp_dir = tmp_path / "runtime"
    tmp_dir.mkdir()
    conf = tmp_dir / "alsa-null.conf"
    conf.write_text(
        "pcm.!default {\n\ttype null\n}\nctl.!default {\n\ttype null\n}\n"
    )
    yield {"tmp_dir": tmp_dir, "alsa": conf}


def test_startup_file_at_tail(tmp_path, player_world):
    tmp_dir = player_world["tmp_dir"]
    alsa = player_world["alsa"]
    first = make_wav(tmp_dir, "enqueue-first.wav")
    second = make_wav(tmp_dir, "enqueue-second.wav")
    home = scenario_home(tmp_path, first)
    player = start_player(home, tmp_dir, [], alsa)
    try:
        wait_running(tmp_dir)
        assert_playlist_order(tmp_dir, [first])
        result = client(["--enqueue", "--play", second], home, tmp_dir, alsa)
        assert result.returncode == 0, result.stderr
        assert_playlist_order(tmp_dir, [first, second])
        wait_helper(["is-playing"], tmp_dir, what="playback")
        shutdown_player(player, tmp_dir)
    finally:
        if player.poll() is None:
            player.kill()


def test_session_targeted_client_exits_clean(tmp_path, player_world):
    tmp_dir = player_world["tmp_dir"]
    alsa = player_world["alsa"]
    first = make_wav(tmp_dir, "remote-first.wav")
    second = make_wav(tmp_dir, "remote-second.wav")
    home = scenario_home(tmp_path, first)
    player = start_player(home, tmp_dir, [first], alsa)
    try:
        wait_running(tmp_dir)
        assert_playlist_order(tmp_dir, [first])
        wait_helper(["is-playing"], tmp_dir, what="playback")
        enqueue = client(["-n", "0", "--enqueue", second], home, tmp_dir, alsa)
        assert enqueue.returncode == 0, "enqueue client exits cleanly"
        assert_playlist_order(tmp_dir, [first, second])
        wait_helper(["is-playing"], tmp_dir, what="playback")
        stop = client(["-n", "0", "--stop"], home, tmp_dir, alsa)
        assert stop.returncode == 0, "stop client exits cleanly"
        deadline = time.monotonic() + READY_DEADLINE
        while helper(["is-playing"], tmp_dir).returncode == 0:
            assert time.monotonic() < deadline, "playback never stopped"
            time.sleep(POLL_INTERVAL)
        shutdown_player(player, tmp_dir)
    finally:
        if player.poll() is None:
            player.kill()


def test_interrupted_client_leaves_player_healthy(tmp_path, player_world):
    tmp_dir = player_world["tmp_dir"]
    alsa = player_world["alsa"]
    first = make_wav(tmp_dir, "interrupt-first.wav")
    second = make_wav(tmp_dir, "interrupt-second.wav")
    home = scenario_home(tmp_path, first)
    player = start_player(home, tmp_dir, [first], alsa)
    try:
        wait_running(tmp_dir)
        assert_playlist_order(tmp_dir, [first])
        interrupt = subprocess.Popen(
            [classic_binary(), "-n", "0", "--enqueue", second],
            cwd=str(tmp_dir), env=player_env(home, tmp_dir, alsa),
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
            start_new_session=True,
        )
        time.sleep(0.3)
        os.killpg(interrupt.pid, 9)
        interrupt.wait(timeout=10)
        deadline = time.monotonic() + SHUTDOWN_DEADLINE
        while interrupt.poll() is None:
            assert time.monotonic() < deadline, "killed client still reaps"
            time.sleep(POLL_INTERVAL)
        wait_running(tmp_dir)
        deadline = time.monotonic() + READY_DEADLINE
        last = -1
        while time.monotonic() < deadline:
            last = int(helper(["playlist-length"], tmp_dir).stdout.strip() or -1)
            if last in (1, 2):
                break
            time.sleep(POLL_INTERVAL)
        assert last in (1, 2), "player kept a healthy playlist after the kill"
        landed = last == 2
        assert_playlist_order(
            tmp_dir, [first, second] if landed else [first]
        )
        third = make_wav(tmp_dir, "interrupt-third.wav")
        repeat = client(["-n", "0", "--enqueue", third], home, tmp_dir, alsa)
        assert repeat.returncode == 0, "fresh enqueue after interruption"
        assert_playlist_order(
            tmp_dir,
            [first, second, third] if landed else [first, third],
        )
        shutdown_player(player, tmp_dir)
    finally:
        if player.poll() is None:
            player.kill()


def test_timeout_kills_client_group(tmp_path):
    """A client stuck on a silent socket dies at its deadline, group-wide."""
    tmp_dir = tmp_path / "runtime"
    tmp_dir.mkdir()
    fake = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    fake.bind(str(Path(tmp_dir) / ("xmms_%s.0" % user_name())))
    fake.listen(1)
    accepted = []
    try:
        stuck = subprocess.Popen(
            [classic_binary(), "-n", "0", "--enqueue",
             make_wav(tmp_dir, "timeout.wav")],
            cwd=str(tmp_dir), env=stuck_env(tmp_dir),
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
            start_new_session=True,
        )
        deadline = time.monotonic() + 10.0
        while not accepted and time.monotonic() < deadline:
            fake.settimeout(0.2)
            try:
                accepted.append(fake.accept()[0])
            except socket.timeout:
                pass
        assert accepted, "client connected to the fake session socket"
        killed = kill_group_at_deadline(stuck, tmp_dir, deadline_seconds=3.0)
        assert killed, "client ran until the deadline, then was killed"
        deadline = time.monotonic() + SHUTDOWN_DEADLINE
        while group_alive(stuck.pid):
            assert time.monotonic() < deadline, "killed group left members"
            time.sleep(POLL_INTERVAL)
    finally:
        for conn in accepted:
            conn.close()
        fake.close()


def user_name():
    return pwd.getpwuid(os.getuid()).pw_name


def stuck_env(tmp_dir):
    env = dict(os.environ)
    env["TMPDIR"] = str(tmp_dir)
    env.pop("XMMS_SOCKET_ABSTRACT", None)
    return env


def group_alive(pid):
    for entry in Path("/proc").iterdir():
        if entry.name.isdigit() and int(entry.name) != pid:
            try:
                stat = (entry / "stat").read_text()
                if int(stat.rsplit(")", 1)[1].split()[2]) == pid:
                    return True
            except (OSError, IndexError, ValueError):
                continue
    return False


def kill_group_at_deadline(proc, tmp_dir, deadline_seconds):
    """wait_deadline semantics: kill the group when the deadline passes."""
    try:
        proc.wait(timeout=deadline_seconds)
        return False
    except subprocess.TimeoutExpired:
        os.killpg(proc.pid, 9)
        try:
            proc.wait(timeout=10)
        except subprocess.TimeoutExpired:
            pytest.fail("SIGKILLed client group did not die")
        return True
