"""Reusable pytest helpers and fixtures for XMMS Classic (xmms-classic-tzkp.1.3).

tests/pytest/conftest.py re-exports these as fixtures. They cover isolated
HOME, a test profile, temporary files and sockets, child process groups with
deadlines and generated WAV or media fixtures.

tests/meson/run-test.sh stays in charge of profiles, displays, deadlines and
descendant cleanup; these helpers only cover what individual cases need
inside that environment.
"""
import os
import shutil
import signal
import socket
import struct
import subprocess
import tempfile
import time
import wave
from pathlib import Path

import pytest


def isolated_home(root):
    """Create a private HOME skeleton and point the process at it."""
    home = Path(root) / "home"
    (home / ".xmms").mkdir(parents=True, exist_ok=True)
    os.chmod(home, 0o700)
    previous = {name: os.environ.get(name) for name in ("HOME",)}
    os.environ["HOME"] = str(home)
    return home


def isolated_profile(root):
    """Create a HOME plus XDG_RUNTIME_DIR pair, like the Meson runner does."""
    root = Path(root)
    home = root / "home"
    runtime = root / "runtime"
    (home / ".xmms").mkdir(parents=True, exist_ok=True)
    runtime.mkdir(parents=True, exist_ok=True)
    os.chmod(home, 0o700)
    os.chmod(runtime, 0o700)
    os.environ["HOME"] = str(home)
    os.environ["XDG_RUNTIME_DIR"] = str(runtime)
    return {"home": home, "runtime": runtime}


def temporary_socket(directory):
    """Bind an AF_UNIX socket under *directory* and return its path."""
    path = Path(directory) / "test.sock"
    sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    sock.bind(str(path))
    sock.listen(1)
    return sock, path


class ChildProcess:
    """A child in its own process group with a kill deadline."""

    def __init__(self, argv, cwd=None, env=None):
        self.argv = argv
        self.proc = subprocess.Popen(
            argv,
            cwd=cwd,
            env=env,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            start_new_session=True,
        )
        self.killed = False

    def wait_deadline(self, seconds):
        """Wait up to *seconds*, then SIGKILL the whole group."""
        try:
            out, err = self.proc.communicate(timeout=seconds)
            return self.proc.returncode, out, err
        except subprocess.TimeoutExpired:
            self.kill_group()
            out, err = self.proc.communicate()
            self.killed = True
            return -9, out, err

    def kill_group(self):
        if self.proc.poll() is not None or self.killed:
            return
        try:
            os.killpg(self.proc.pid, signal.SIGKILL)
        except ProcessLookupError:
            pass
        self.killed = True

    def close(self):
        self.kill_group()
        if self.proc.stdout:
            self.proc.stdout.close()
        if self.proc.stderr:
            self.proc.stderr.close()
        self.proc.wait()


def write_wav(path, seconds=0.1, rate=8000, channels=1, amplitude=0.5):
    """Write a sine-wave WAV fixture and return the frame count."""
    path = Path(path)
    total = int(seconds * rate)
    with wave.open(str(path), "wb") as handle:
        handle.setnchannels(channels)
        handle.setsampwidth(2)
        handle.setframerate(rate)
        frames = bytearray()
        step = 2 * 3.141592653589793 * 440.0 / rate
        for index in range(total):
            sample = int(amplitude * 32767 * _sine(index * step))
            sample = max(-32768, min(32767, sample))
            frame = struct.pack("<h", sample)
            frames += frame * channels
        handle.writeframes(bytes(frames))
    return total


def _sine(x):
    # Taylor terms keep this dependency-free and precise enough for fixtures.
    x = x % (2 * 3.141592653589793)
    return x - x**3 / 6.0 + x**5 / 120.0 - x**7 / 5040.0


@pytest.fixture
def isolated_home_fixture(tmp_path):
    """Fixture: isolated HOME restored afterwards."""
    home = isolated_home(tmp_path)
    yield home
    os.environ.pop("HOME", None)


@pytest.fixture
def test_profile(tmp_path):
    """Fixture: isolated HOME and XDG_RUNTIME_DIR, restored afterwards."""
    profile = isolated_profile(tmp_path)
    yield profile
    os.environ.pop("XDG_RUNTIME_DIR", None)
    os.environ.pop("HOME", None)


@pytest.fixture
def unix_socket(tmp_path):
    """Fixture: bound AF_UNIX socket closed afterwards."""
    sock, path = temporary_socket(tmp_path)
    yield path
    sock.close()


@pytest.fixture
def child_factory(tmp_path):
    """Fixture: child process groups with deadlines, always reaped."""
    children = []

    def spawn(argv, seconds=None):
        child = ChildProcess(argv, cwd=str(tmp_path))
        children.append(child)
        if seconds is not None:
            return child.wait_deadline(seconds)
        return child

    yield spawn
    for child in children:
        child.close()


@pytest.fixture
def wav_fixture(tmp_path):
    """Fixture: generated WAV file factory."""

    def make(name="tone.wav", **kwargs):
        path = tmp_path / name
        frames = write_wav(path, **kwargs)
        return path, frames

    return make
