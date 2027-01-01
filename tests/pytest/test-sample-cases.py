"""Sample cases proving the TAP mapping through run-test.sh (tkzp.1.3).

The TAP mapping test asserts on every line this module produces: passing,
failing, parametrized and teardown-failing cases. Keep names aligned with
tests/test-pytest-tap-mapping.py.
"""
import pytest

from fixture_support import write_wav


def test_passes():
    assert True


def test_fails():
    assert 1 == 2, "sample failure for TAP diagnostics"


def test_writes_wav(tmp_path):
    path = tmp_path / "tone.wav"
    frames = write_wav(path, seconds=0.01)
    assert frames > 0


@pytest.mark.parametrize("artifact", ["short", "long"])
def test_parametrized(artifact):
    assert artifact in ("short", "long")


@pytest.fixture
def torn_down():
    yield 1
    assert False, "sample teardown failure"


def test_teardown_fails(torn_down):
    assert torn_down == 1
