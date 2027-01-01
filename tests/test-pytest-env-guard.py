#!/usr/bin/env python3
"""Provisioning refusal contract tests for tools/provision-pytest-env.sh.

Every refusal case must fail visibly with an actionable message even when a
global pytest exists on PATH: the runner never falls back to it. Pure-mapping
tests need no uv at all; they fail with an actionable message when uv is
missing and never fall back to a global pytest.
"""
from pathlib import Path
import os
import subprocess
import tempfile
import unittest

SCRIPT = Path(__file__).resolve()
ROOT = SCRIPT.parent.parent
PROVISION = ROOT / "tools" / "provision-pytest-env.sh"


def run_provision(args, env=None, path=None):
    environment = dict(os.environ)
    if path is not None:
        environment["PATH"] = path
    if env:
        environment.update(env)
    return subprocess.run(
        [str(PROVISION)] + args,
        capture_output=True,
        text=True,
        cwd=str(ROOT),
        env=environment,
    )


class RefusalTest(unittest.TestCase):
    def test_unknown_option_refused(self):
        result = run_provision(["--bogus"])
        self.assertEqual(result.returncode, 2)
        self.assertIn("unknown option", result.stderr)

    def test_missing_env_dir_refused_without_uv_check(self):
        # Uses a temp venv dir; with uv present --check refuses the
        # missing environment instead of provisioning or falling back.
        with tempfile.TemporaryDirectory() as tmp:
            result = run_provision(
                ["--check"], env={"XMMS_PYTEST_VENV_DIR": tmp + "/none"}
            )
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("no pytest environment", result.stderr)

    def test_stale_stamp_refused(self):
        with tempfile.TemporaryDirectory() as tmp:
            venv = Path(tmp) / "venv"
            (venv / "bin").mkdir(parents=True)
            (venv / "bin" / "pytest").write_text("#!/bin/sh\n")
            (venv / "xmms-pytest.stamp").write_text("stale-fingerprint\n")
            result = run_provision(
                ["--check"], env={"XMMS_PYTEST_VENV_DIR": str(venv)}
            )
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("stale", result.stderr)

    def test_missing_uv_refused_despite_global_pytest(self):
        with tempfile.TemporaryDirectory() as tmp:
            fake = Path(tmp) / "bin"
            fake.mkdir()
            pytest_shim = fake / "pytest"
            pytest_shim.write_text("#!/bin/sh\necho global-pytest\n")
            pytest_shim.chmod(0o755)
            result = subprocess.run(
                [str(PROVISION), "--check"],
                capture_output=True,
                text=True,
                cwd=str(ROOT),
                env={
                    "PATH": "%s:/usr/bin:/bin" % fake,
                    "HOME": os.environ.get("HOME", ""),
                },
            )
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("uv is not installed", result.stderr)
            self.assertNotIn("global-pytest", result.stdout)


if __name__ == "__main__":
    unittest.main(verbosity=2)
