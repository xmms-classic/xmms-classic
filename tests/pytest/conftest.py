"""pytest fixtures for the XMMS Classic Python test environment.

The reusable helpers live in fixture-support.py; this file only exposes them
as fixtures so sample and future cases can request them by name. The
``tests/pytest`` directory itself is on ``pythonpath`` (pyproject.toml).
"""
from fixture_support import (  # noqa: F401
    child_factory,
    isolated_home_fixture,
    test_profile,
    unix_socket,
    wav_fixture,
)
