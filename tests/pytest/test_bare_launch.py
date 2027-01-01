"""Bare dev-launch contract cases (xmms-classic-tzkp.3.4).

Replaces the process-level phases of tests/test-bare-launch.sh: the build
tree player must start with no LD_LIBRARY_PATH and no GDK_BACKEND prefix,
map its windows on the X server and resolve the in-tree libxmms rather
than a stale system copy. WAYLAND_DISPLAY stays ambient on purpose: the
X11 backend default in main.c is what a Wayland session discriminates.

TAP paths: /bare/launch/version, /bare/launch/windows/on/x and
/bare/launch/gsk/renderer/{unset,gl}.
"""
import os
import shutil
import subprocess
import time
from pathlib import Path

import pytest

WINDOW_WAIT_SECONDS = 30.0
RENDERER_WAIT_SECONDS = 10.0
POLL_INTERVAL = 0.25


def classic_binary():
    path = os.environ.get("XMMS_CLASSIC_BIN")
    if not path:
        pytest.fail(
            "XMMS_CLASSIC_BIN is not set; the Meson registration must pass "
            "the built xmms-classic path"
        )
    return path


def build_root():
    path = os.environ.get("XMMS_BUILD_ROOT")
    if not path:
        pytest.fail(
            "XMMS_BUILD_ROOT is not set; the Meson registration must pass "
            "the build root so the in-tree libxmms can be located"
        )
    return Path(path)


def bare_env(home, **changes):
    """Ambient session minus the launch prefixes, pointed at *home*."""
    env = dict(os.environ)
    env.pop("LD_LIBRARY_PATH", None)
    env.pop("GDK_BACKEND", None)
    env["HOME"] = str(home)
    env["TMPDIR"] = str(home)
    for name, value in changes.items():
        if value is None:
            env.pop(name, None)
        else:
            env[name] = value
    return env


def spawn_player(argv, home, log_name="player.log", **env_changes):
    home = Path(home)
    home.mkdir(parents=True, exist_ok=True)
    log = open(home / log_name, "wb")
    return subprocess.Popen(
        argv,
        stdout=log,
        stderr=subprocess.STDOUT,
        env=bare_env(home, **env_changes),
        start_new_session=True,
    )


def wait_for_windows(deadline_seconds):
    """Count player windows on the X root, 0 until any shows up."""
    deadline = time.monotonic() + deadline_seconds
    windows = 0
    while time.monotonic() < deadline:
        listing = subprocess.run(
            ["xwininfo", "-root", "-children"],
            capture_output=True, text=True, check=False,
        ).stdout
        windows = sum(
            1 for name in listing.splitlines()
            if any(word in name.lower() for word in ("xmms", "playlist", "equalizer"))
        )
        if windows:
            break
        time.sleep(POLL_INTERVAL)
    return windows


def wait_for_file_text(path, needle, deadline_seconds):
    deadline = time.monotonic() + deadline_seconds
    text = ""
    while time.monotonic() < deadline:
        text = Path(path).read_text(errors="replace") if Path(path).exists() else ""
        if needle in text:
            break
        time.sleep(POLL_INTERVAL)
    return text


def require_display():
    if not os.environ.get("DISPLAY"):
        pytest.fail("DISPLAY is not set; the registration must run under Xvfb")


def test_version(tmp_path):
    result = subprocess.run(
        [classic_binary(), "--version"],
        capture_output=True, text=True, timeout=60,
        env=bare_env(tmp_path), check=False,
    )
    assert result.returncode == 0, "bare --version exits successfully"
    assert result.stdout.startswith("xmms-classic "), "version banner on stdout"


def test_windows_on_x(tmp_path):
    require_display()
    assert shutil.which("xwininfo"), "xwininfo is installed (package x11-utils)"
    libxmms = build_root() / "libxmms" / "libxmms.so"
    player = spawn_player([classic_binary()], tmp_path)
    try:
        windows = wait_for_windows(WINDOW_WAIT_SECONDS)
        assert windows > 0, "bare launch maps its windows on the X server"
        assert player.poll() is None, "bare launch process stays alive"
        maps = Path("/proc/%d/maps" % player.pid).read_text(errors="replace")
        assert str(libxmms) in maps, "running process resolved the in-tree libxmms"
    finally:
        player.terminate()
        player.wait(timeout=15)


@pytest.mark.parametrize(
    "mode,expected", [("unset", "GskCairoRenderer"), ("gl", "GskGLRenderer")],
    ids=["unset", "gl"],
)
def test_gsk_renderer(tmp_path, mode, expected):
    require_display()
    changes = {
        "GSK_DEBUG": "renderer",
        "LIBGL_ALWAYS_SOFTWARE": "1",
    }
    if mode == "gl":
        changes["GSK_RENDERER"] = "gl"
    else:
        changes["GSK_RENDERER"] = None
    probe_home = tmp_path / ("renderer-%s" % mode)
    player = spawn_player([classic_binary()], probe_home, **changes)
    try:
        text = wait_for_file_text(
            probe_home / "player.log",
            "Using renderer", RENDERER_WAIT_SECONDS,
        )
        assert "'%s'" % expected in text, "GSK renderer with %s is %s" % (
            mode, expected,
        )
    finally:
        player.terminate()
        player.wait(timeout=15)
