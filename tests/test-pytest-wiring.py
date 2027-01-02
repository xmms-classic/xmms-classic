#!/usr/bin/env python3
"""Wiring contract tests for pytest registrations (xmms-classic-tzkp.1.4).

Covers the pytest-shaped TAP contract end to end through the offline
checkers: tests/pytest/tap_runner.py case paths against
tools/check-test-inventory.py (required cases, exact cases, skip rules,
malformed, empty, collection-error, teardown-error, timeout, duplicate,
interrupted and missing-case logs) and tools/test-report.py node-ID
preservation. Registration discovery is exercised through the
`meson test --list` list-file path, which needs no uv and no pytest.

The live registration (test-pytest-sample-cases through run-test.sh) is
covered by running it via Meson in a provisioned worktree.
"""
from pathlib import Path
import json
import re
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parent.parent
INVENTORY = ROOT / "tools" / "check-test-inventory.py"
REPORT = ROOT / "tools" / "test-report.py"
MESON_BUILD = ROOT / "tests" / "meson.build"

SAMPLE_ENTRY = {
    "suites": ["portability", "unit"],
    "policy": "required",
    "exact_cases": True,
    "required_cases": [
        "/sample/cases/passes",
        "/sample/cases/parametrized/long",
        "/sample/cases/parametrized/short",
        "/sample/cases/writes/wav",
    ],
}


def run_inventory(baseline, results_path=None, list_file=None):
    args = [sys.executable, str(INVENTORY), "--baseline", str(baseline)]
    if results_path is not None:
        args += ["--results", str(results_path)]
    if list_file is not None:
        args += ["--list-file", str(list_file)]
    return subprocess.run(args, capture_output=True, text=True)


def baseline_file(directory, tests):
    path = directory / "baseline.json"
    path.write_text(json.dumps({"smoke": [], "tests": tests}))
    return path


def results_file(directory, name, result="OK", stdout="", stderr=""):
    path = directory / ("%s.json" % name)
    path.write_text(
        json.dumps({"name": "test-pytest-sample-cases", "result": result,
                    "stdout": stdout, "stderr": stderr})
    )
    return path


def good_stdout():
    lines = ["TAP version 14", "1..4"]
    for index, case in enumerate(SAMPLE_ENTRY["required_cases"], 1):
        lines.append("ok %d %s" % (index, case))
        lines.append("    # node: tests/pytest/test-sample-cases.py::case")
    return "\n".join(lines) + "\n"


class WiringContractTest(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory(prefix="xmms pytest wiring")
        self.addCleanup(self._tmp.cleanup)
        self.dir = Path(self._tmp.name)

    def check_reject(self, name, result, stdout, needle):
        baseline = baseline_file(self.dir, {"test-pytest-sample-cases":
                                            SAMPLE_ENTRY})
        path = results_file(self.dir, name, result, stdout)
        proc = run_inventory(baseline, results_path=path)
        self.assertNotEqual(proc.returncode, 0, proc.stdout)
        self.assertIn(needle, proc.stderr)

    def check_accept(self, name, result, stdout):
        baseline = baseline_file(self.dir, {"test-pytest-sample-cases":
                                            SAMPLE_ENTRY})
        path = results_file(self.dir, name, result, stdout)
        proc = run_inventory(baseline, results_path=path)
        self.assertEqual(proc.returncode, 0, proc.stderr)

    def test_good_log_passes(self):
        self.check_accept("good", "OK", good_stdout())

    def test_malformed_log_drops_case_paths(self):
        self.check_reject(
            "malformed", "OK",
            "TAP version 14\n1..1\nok 1 sample-cases-passes\n",
            "missing required case /sample/cases/passes",
        )

    def test_empty_log_rejected(self):
        self.check_reject("empty", "OK", "", "missing required case")

    def test_collection_error_rejected(self):
        stdout = (
            "TAP version 14\n1..1\n"
            "not ok 1 /collection/tests/pytest/test-sample-cases\n"
            "    # node: tests/pytest/test-sample-cases.py\n"
            "    # failure: ImportError: no module named fixture_support\n"
        )
        self.check_reject(
            "collection", "OK", stdout,
            "failed case /collection/tests/pytest/test-sample-cases",
        )

    def test_teardown_error_rejected(self):
        stdout = (
            "TAP version 14\n1..4\n"
            "ok 1 /sample/cases/passes\n"
            "ok 2 /sample/cases/parametrized/long\n"
            "ok 3 /sample/cases/parametrized/short\n"
            "ok 4 /sample/cases/writes/wav\n"
            "not ok 5 /sample/cases/writes/wav\n"
            "    # node: tests/pytest/test-sample-cases.py::test_writes_wav\n"
            "    # teardown failed\n"
        )
        self.check_reject(
            "teardown", "OK", stdout,
            "failed case /sample/cases/writes/wav",
        )

    def test_duplicate_case_rejected(self):
        stdout = (
            "TAP version 14\n1..2\n"
            "ok 1 /sample/cases/passes\n"
            "ok 2 /sample/cases/passes\n"
        )
        self.check_reject(
            "duplicate", "OK", stdout,
            "duplicate TAP case /sample/cases/passes",
        )

    def test_timeout_rejected(self):
        self.check_reject(
            "timeout", "TIMEOUT", good_stdout(),
            "test result is TIMEOUT",
        )

    def test_interrupt_rejected(self):
        self.check_reject("interrupt", "INTERRUPT", "",
                          "unknown test result 'INTERRUPT'")

    def test_missing_case_rejected(self):
        stdout = (
            "TAP version 14\n1..3\n"
            "ok 1 /sample/cases/passes\n"
            "ok 2 /sample/cases/parametrized/long\n"
            "ok 3 /sample/cases/parametrized/short\n"
        )
        self.check_reject(
            "missing", "OK", stdout,
            "missing required case /sample/cases/writes/wav",
        )

    def test_unlisted_case_rejected_under_exact_policy(self):
        stdout = good_stdout() + (
            "ok 5 /sample/cases/parametrized/metric\n"
        )
        self.check_reject(
            "unlisted", "OK", stdout,
            "unlisted executed case /sample/cases/parametrized/metric",
        )

    def test_forbidden_required_case_skip_rejected(self):
        stdout = (
            "TAP version 14\n1..4\n"
            "ok 1 /sample/cases/passes # SKIP lazy developer\n"
            "ok 2 /sample/cases/parametrized/long\n"
            "ok 3 /sample/cases/parametrized/short\n"
            "ok 4 /sample/cases/writes/wav\n"
        )
        self.check_reject(
            "required-skip", "OK", stdout,
            "required case skipped /sample/cases/passes",
        )

    def test_documented_case_skip_is_accepted(self):
        entry = dict(SAMPLE_ENTRY)
        entry["allowed_case_skips"] = [
            {"case": "/sample/cases/plugin/absent",
             "reason": "Noalsa output plugin built"},
        ]
        baseline = baseline_file(self.dir,
                                 {"test-pytest-sample-cases": entry})
        stdout = (
            "TAP version 14\n1..5\n"
            "ok 1 /sample/cases/passes\n"
            "ok 2 /sample/cases/parametrized/long\n"
            "ok 3 /sample/cases/parametrized/short\n"
            "ok 4 /sample/cases/writes/wav\n"
            "ok 5 /sample/cases/plugin/absent # SKIP Noalsa output plugin built\n"
        )
        path = results_file(self.dir, "allowed-skip", "OK", stdout)
        proc = run_inventory(baseline, results_path=path)
        self.assertEqual(proc.returncode, 0, proc.stderr)

    def test_documented_allowed_case_executing_is_accepted(self):
        entry = dict(SAMPLE_ENTRY)
        entry["allowed_case_skips"] = [
            {"case": "/sample/cases/plugin/absent",
             "reason": "Noalsa output plugin built"},
        ]
        baseline = baseline_file(self.dir,
                                 {"test-pytest-sample-cases": entry})
        stdout = good_stdout() + "ok 5 /sample/cases/plugin/absent\n"
        path = results_file(self.dir, "allowed-execute", "OK", stdout)
        proc = run_inventory(baseline, results_path=path)
        self.assertEqual(proc.returncode, 0, proc.stderr)

    def test_undocumented_case_skip_rejected(self):
        baseline = baseline_file(self.dir, {"test-pytest-sample-cases":
                                            SAMPLE_ENTRY})
        stdout = good_stdout().replace(
            "ok 1 /sample/cases/passes",
            "ok 1 /sample/cases/passes # SKIP fixture missing",
        )
        path = results_file(self.dir, "undoc-skip", "OK", stdout)
        proc = run_inventory(baseline, results_path=path)
        self.assertNotEqual(proc.returncode, 0)
        self.assertIn("undocumented skipped case /sample/cases/passes",
                      proc.stderr)

    def test_registration_discovery_works_without_uv_or_pytest(self):
        text = MESON_BUILD.read_text(encoding="utf-8")
        self.assertIn("'test-pytest-sample-cases'", text)
        self.assertIn("run-cases.sh", text)
        list_file = self.dir / "list.txt"
        list_file.write_text(
            "portability+unit - swift-pixel:test-pytest-sample-cases\n"
            "portability+unit - swift-pixel:test-pytest-wiring\n"
        )
        baseline = baseline_file(self.dir, {
            "test-pytest-sample-cases": SAMPLE_ENTRY,
            "test-pytest-wiring": {"suites": ["portability", "unit"],
                                   "policy": "required"},
        })
        proc = run_inventory(baseline, list_file=list_file)
        self.assertEqual(proc.returncode, 0, proc.stderr)
        bad = self.dir / "list-bad.txt"
        bad.write_text(
            "unit - swift-pixel:test-pytest-sample-cases\n"
            "portability+unit - swift-pixel:test-pytest-wiring\n"
        )
        proc = run_inventory(baseline, list_file=bad)
        self.assertNotEqual(proc.returncode, 0)
        self.assertIn("suite mismatch for test-pytest-sample-cases",
                      proc.stderr)

    def test_report_preserves_pytest_node_ids(self):
        log = self.dir / "testlog.json"
        log.write_text(json.dumps([{
            "name": "test-pytest-sample-cases",
            "result": "FAIL",
            "stdout": (
                "TAP version 14\n1..1\n"
                "not ok 1 /sample/cases/passes\n"
                "    # node: tests/pytest/test-sample-cases.py::test_passes\n"
                "    # failure: assert 1 == 2\n"
            ),
            "stderr": "",
        }]))
        proc = subprocess.run(
            [sys.executable, str(REPORT), "--results",
             "meson=%s" % log],
            capture_output=True, text=True,
        )
        combined = proc.stdout + proc.stderr
        self.assertIn("tests/pytest/test-sample-cases.py::test_passes",
                      combined)
        self.assertIn("/sample/cases/passes", combined)


if __name__ == "__main__":
    # The Meson registration passes the source root as an argument; keep
    # unittest from interpreting it as a test selector.
    unittest.main(argv=[sys.argv[0]])
