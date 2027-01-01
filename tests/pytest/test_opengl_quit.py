"""OpenGL plugin quit contract cases (xmms-classic-tzkp.3.7).

Replaces the retired shell quit scenario: with the in-process OpenGL spectrum
plugin enabled, a graceful quit must exit cleanly. The plugin used to
putenv() a string literal from its own module; dlclose() left that
pointer in environ and the next getenv() during exit crashed.

The runner registration carries --require on the built plugin, so the
required-skip stays in tests/meson/run-test.sh and this file only runs
against a build that actually has libogl_spectrum.so.

TAP paths: /opengl/quit/window and /opengl/quit/exit/clean.
"""
import os
import shutil
import subprocess
import time
from pathlib import Path

import pytest

WINDOW_WAIT_SECONDS = 30.0
QUIT_WAIT_SECONDS = 30.0
POLL_INTERVAL = 1.0

CONFIG = """\\
[xmms]
allow_multiple_instances=FALSE
enabled_vplugins=libogl_spectrum.so
[coverviewerxp]
coverviewerxp_default_applied=TRUE
"""


def classic_binary():
    path = os.environ.get("XMMS_CLASSIC_BIN")
    if not path:
        pytest.fail(
            "XMMS_CLASSIC_BIN is not set; the Meson registration must pass "
            "the built xmms-classic path"
        )
    return path


def require_display():
    if not os.environ.get("DISPLAY"):
        pytest.fail("DISPLAY is not set; the registration must run under Xvfb")


def plugin_env(home, **changes):
    """Ambient session minus the launch prefixes, pointed at *home*."""
    env = dict(os.environ)
    env.pop("LD_LIBRARY_PATH", None)
    env.pop("GDK_BACKEND", None)
    env["HOME"] = str(home)
    env["TMPDIR"] = str(home)
    env["GSK_RENDERER"] = "cairo"
    for name, value in changes.items():
        if value is None:
            env.pop(name, None)
        else:
            env[name] = value
    return env


def write_home(home, config=CONFIG):
    (Path(home) / ".xmms").mkdir(parents=True, exist_ok=True)
    (Path(home) / ".xmms" / "config").write_text(config)


def opengl_windows():
    listing = subprocess.run(
        ["xwininfo", "-root", "-children"],
        capture_output=True, text=True, check=False,
    ).stdout
    return sum(
        1 for line in listing.splitlines()
        if "OpenGL Spectrum analyzer" in line
    )


def wait_for(deadline_seconds, probe):
    """Poll *probe* until it returns a truthy value or the deadline passes."""
    deadline = time.monotonic() + deadline_seconds
    value = probe()
    while not value and time.monotonic() < deadline:
        time.sleep(POLL_INTERVAL)
        value = probe()
    return value


@pytest.fixture
def plugin_home(tmp_path):
    write_home(tmp_path)
    log = open(tmp_path / "xmms.log", "wb")
    player = subprocess.Popen(
        [classic_binary()],
        stdout=log,
        stderr=subprocess.STDOUT,
        env=plugin_env(tmp_path),
        start_new_session=True,
    )
    yield player, tmp_path, log
    if player.poll() is None:
        player.terminate()
        try:
            player.wait(timeout=15)
        except subprocess.TimeoutExpired:
            player.kill()
            player.wait(timeout=15)
    log.close()


def require_xwininfo():
    assert shutil.which("xwininfo"), "xwininfo is installed (package x11-utils)"


def test_plugin_window_appears(plugin_home):
    require_xwininfo()
    require_display()
    player, home, log = plugin_home
    windows = wait_for(WINDOW_WAIT_SECONDS, opengl_windows)
    log_text = (home / "xmms.log").read_text(errors="replace")
    assert windows > 0, (
        "opengl plugin window appears (windows=%d)\n%s" % (windows, log_text)
    )
    assert player.poll() is None, "player stays alive with the plugin enabled"


def test_exits_cleanly(plugin_home):
    require_xwininfo()
    require_display()
    player, home, log = plugin_home
    windows = wait_for(WINDOW_WAIT_SECONDS, opengl_windows)
    log_text = (home / "xmms.log").read_text(errors="replace")
    assert windows > 0, (
        "opengl plugin window appears before the quit (windows=%d)\n%s"
        % (windows, log_text)
    )
    subprocess.run(
        [classic_binary(), "-q"],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
        env=plugin_env(home, GDK_BACKEND=None), check=False, timeout=30,
    )

    def dead():
        return player.poll() is not None

    wait_for(QUIT_WAIT_SECONDS, dead)
    status = player.poll()
    assert status is not None, "xmms-classic exits after a remote quit"
    assert status == 0, (
        "xmms-classic exits cleanly with the opengl plugin enabled "
        "(status=%d)\n%s" % (status, (home / "xmms.log").read_text(errors="replace"))
    )
