"""Black-box CLI help and version cases (xmms-classic-tzkp.3.1).

Runs the built xmms-classic without a display under LC_ALL=C for
-h/--help and -v/--version and asserts exit status, recognizable option
text, the configured version and clean stream separation. Translated
prose is never snapshotted; only stable option tokens and the version
from the VERSION file are asserted.

TAP paths: /cli/help/short, /cli/help/long, /cli/version/short and
/cli/version/long.
"""
import os
import subprocess
from pathlib import Path

import pytest

REPO_ROOT = Path(__file__).resolve().parents[2]
RUN_TIMEOUT = 30.0


def classic_binary():
    """Return the built player path provided by the Meson registration."""
    path = os.environ.get("XMMS_CLASSIC_BIN")
    if not path:
        pytest.fail(
            "XMMS_CLASSIC_BIN is not set; the Meson registration must pass "
            "the built xmms-classic path"
        )
    return path


def launch(binary, flag, env):
    return subprocess.run(
        [binary, flag],
        capture_output=True,
        text=True,
        timeout=RUN_TIMEOUT,
        env=env,
        check=False,
    )


@pytest.fixture
def headless_env():
    """LC_ALL=C and no display, so the CLI exits during option parsing."""
    env = dict(os.environ)
    env["LC_ALL"] = "C"
    env.pop("DISPLAY", None)
    env.pop("WAYLAND_DISPLAY", None)
    return env


@pytest.mark.parametrize("flag", ["-h", "--help"], ids=["short", "long"])
def test_help(flag, headless_env):
    binary = classic_binary()
    result = launch(binary, flag, headless_env)
    assert result.returncode == 0, "help exits successfully"
    assert "Usage:" in result.stderr, "usage banner on stderr"
    for token in ("-h", "--help", "-v", "--version"):
        assert token in result.stderr, "documents its options"
    assert result.stdout == "", "help writes nothing to stdout"


@pytest.mark.parametrize("flag", ["-v", "--version"], ids=["short", "long"])
def test_version(flag, headless_env):
    binary = classic_binary()
    expected = (
        "xmms-classic %s\n" % (REPO_ROOT / "VERSION").read_text(encoding="utf-8").strip()
    )
    result = launch(binary, flag, headless_env)
    assert result.returncode == 0, "version exits successfully"
    assert result.stdout == expected, "configured version on stdout"
    assert result.stderr == "", "version writes nothing to stderr"
