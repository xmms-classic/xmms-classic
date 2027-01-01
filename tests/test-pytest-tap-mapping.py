#!/usr/bin/env python3
"""TAP mapping contract tests for tests/pytest/tap_runner.py (tkzp.1.3).

Two layers:

- Pure mapping tests: node IDs map to stable slash-prefixed TAP paths with
  the node ID preserved in diagnostics. These need no environment.
- End-to-end tests: run-test.sh drives the venv interpreter and tap-runner
  over the sample cases; the TAP plan, result lines and exit status must
  match the sample contract.

Skips with exit 77 when uv or the pytest environment is unavailable; the
provisioning contract itself is covered by test-pytest-env-guard.py.
"""
from pathlib import Path
import os
import re
import subprocess
import sys
import unittest

SCRIPT = Path(__file__).resolve()
ROOT = SCRIPT.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "pytest"))
from tap_runner import tap_path  # noqa: E402

PROVISION = ROOT / "tools" / "provision-pytest-env.sh"
RUNNER = ROOT / "tests" / "meson" / "run-test.sh"
SAMPLE = ROOT / "tests" / "pytest" / "test-sample-cases.py"

EXPECTED_RESULTS = [
    ("ok", "/sample/cases/passes"),
    ("not ok", "/sample/cases/fails"),
    ("ok", "/sample/cases/writes/wav"),
    ("ok", "/sample/cases/parametrized/short"),
    ("ok", "/sample/cases/parametrized/long"),
    ("ok", "/sample/cases/teardown/fails"),
    ("not ok", "/sample/cases/teardown/fails"),
]


def provision(args):
    return subprocess.run(
        [str(PROVISION)] + args, capture_output=True, text=True, cwd=str(ROOT)
    )


class TapMappingTest(unittest.TestCase):
    def test_parametrized_node_ids_map_to_slash_paths(self):
        self.assertEqual(
            tap_path(
                "tests/pytest/test_cli.py::test_help[short]", str(ROOT)
            ),
            "/cli/help/short",
        )

    def test_plain_case_maps_without_parameters(self):
        self.assertEqual(
            tap_path("tests/pytest/test_cli.py::test_help", str(ROOT)),
            "/cli/help",
        )

    def test_nested_file_and_underscores_split(self):
        self.assertEqual(
            tap_path(
                "tests/pytest/test_vis_scope.py::test_render_long[wide]",
                str(ROOT),
            ),
            "/vis/scope/render/long/wide",
        )


class RunThroughRunnerTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        check = provision(["--check"])
        if check.returncode != 0:
            sync = provision(["--offline"])
            if sync.returncode != 0:
                # run-test.sh treats 77 as SKIP; keep the reason actionable.
                sys.stderr.write(
                    "SKIP: pytest environment unavailable: %s\n"
                    % sync.stderr.strip()
                )
                os._exit(77)

    def test_run_test_sh_emits_expected_tap(self):
        venv_dir = os.environ.get("XMMS_PYTEST_VENV_DIR") or str(ROOT / ".venv")
        python = Path(venv_dir) / "bin" / "python"
        result = subprocess.run(
            [
                str(RUNNER),
                "--timeout",
                "120",
                "--",
                str(python),
                str(ROOT / "tests" / "pytest" / "tap_runner.py"),
                str(SAMPLE),
            ],
            capture_output=True,
            text=True,
            cwd=str(ROOT),
        )
        # The sample suite intentionally contains failing cases and a
        # teardown failure: the runner must report FAILURE, not crash.
        self.assertNotEqual(result.returncode, 0)
        lines = result.stdout.splitlines()
        self.assertEqual(lines[0], "TAP version 14")
        self.assertRegex(lines[1], r"^1..7$")
        results = []
        for line in lines:
            match = re.match(r"^(not ok|ok) \d+ (\S+)", line)
            if match:
                results.append((match.group(1), match.group(2)))
        self.assertEqual(results, EXPECTED_RESULTS)
        # Node IDs stay in the diagnostics, one per emitted result.
        node_ids = [line for line in lines if "node: tests/pytest/" in line]
        self.assertEqual(len(node_ids), 7)
        self.assertIn(
            "node: tests/pytest/test-sample-cases.py::test_parametrized[short]",
            "\n".join(node_ids),
        )


if __name__ == "__main__":
    unittest.main(verbosity=2)
