#!/usr/bin/env python3
"""TAP launcher for the uv-managed pytest environment (xmms-classic-tzkp.1.3).

The Meson runner (tests/meson/run-test.sh) invokes this script with the
environment interpreter:

    <venv>/bin/python tests/pytest/tap_runner.py [pytest args...]

It keeps the runner in charge of profiles, displays, deadlines and descendant
cleanup; it never enforces its own timeouts and never falls back to a global
pytest. stdout carries TAP only; diagnostics go to stderr and to TAP comment
blocks that keep the original pytest node IDs.

TAP mapping: one stable slash-prefixed case path per pytest parameter, for
example tests/pytest/test_cli.py::test_help[short] becomes:

    ok 1 /cli/help/short

Each node-path component drops a leading ``test_`` and splits on ``_`` and
``-``; parameters are appended as extra components. The full node ID is
always repeated in the diagnostic block of the case.
"""
import hashlib
import os
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
RUNNER = ROOT / "tests" / "pytest" / "tap_runner.py"
STAMP_ENV = "XMMS_PYTEST_VENV_DIR"


def fail(message):
    """Print an actionable refusal and leave without emitting any TAP."""
    sys.stderr.write("tap_runner.py: %s\n" % message)
    raise SystemExit(1)


def _digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def _fingerprint():
    lock = ROOT / "uv.lock"
    pyproject = ROOT / "pyproject.toml"
    requires = ""
    with pyproject.open(encoding="utf-8") as handle:
        for line in handle:
            match = re.match(r'requires-python = "(.*)"$', line)
            if match:
                requires = match.group(1)
    source = "lock:%s\npy:%s\nrunner:%s\n" % (
        _digest(lock),
        requires,
        _digest(RUNNER),
    )
    return hashlib.sha256(source.encode()).hexdigest()


def validate_environment():
    """Mirror tools/provision-pytest-env.sh --check from inside the venv."""
    lock = ROOT / "uv.lock"
    pyproject = ROOT / "pyproject.toml"
    for path in (lock, pyproject, RUNNER):
        if not path.is_file():
            fail("%s is missing; restore it from git" % path)
    venv_dir = Path(os.environ.get(STAMP_ENV) or (ROOT / ".venv"))
    stamp = venv_dir / "xmms-pytest.stamp"
    expected = _fingerprint()
    if not (venv_dir / "bin" / "pytest").exists():
        fail(
            "no pytest environment at %s; run tools/provision-pytest-env.sh "
            "first" % venv_dir
        )
    if not stamp.is_file() or stamp.read_text().strip() != expected:
        fail(
            "pytest environment at %s is stale against uv.lock; run "
            "tools/provision-pytest-env.sh to re-provision it" % venv_dir
        )
    try:
        import pytest  # noqa: F401
    except ImportError:
        fail(
            "pytest is not importable in %s; re-provision with "
            "tools/provision-pytest-env.sh" % venv_dir
        )


def _split_component(raw):
    raw = re.sub(r"^test[-_]", "", raw)
    return "/".join(part for part in re.split(r"[-_]", raw) if part)


def tap_path(node_id, rootdir):
    """Map a pytest node ID to its stable slash-prefixed TAP path."""
    path_part, _, node_tail = node_id.partition("::")
    if not os.path.isabs(path_part):
        path_part = os.path.join(rootdir, path_part)
    rel = os.path.relpath(path_part, str(rootdir))
    prefix = "pytest"
    parts = Path(rel).with_suffix("").parts
    if parts[:2] == ("tests", "pytest"):
        parts = parts[2:]
        prefix = ""
    components = [_split_component(part) for part in parts]
    tail = node_tail.split("[", 1)
    if tail[0]:
        components.append(_split_component(tail[0]))
    if len(tail) > 1:
        for param in re.split(r"[-_]", tail[1].rstrip("]")):
            if param:
                components.append(param)
    components = [part or "case" for part in components]
    return "/" + "/".join(components)


class TapReporter:
    """Emit TAP for each phase, keeping node IDs in diagnostics.

    Lines are buffered: the plan (`1..N`) is written first when the session
    ends, so teardown failures and collection errors stay inside the plan.
    """

    def __init__(self, fileobj, rootdir):
        self.fileobj = fileobj
        self.rootdir = rootdir
        self.lines = []
        self.case_lines = {}
        self.failed = 0

    def _write(self, text):
        self.lines.append(text)

    def _record(self, report, text):
        self.case_lines[report.nodeid] = len(self.lines)
        self._write(text)

    @staticmethod
    def _skip_reason(report):
        longrepr = getattr(report, "longrepr", None)
        text = ""
        if isinstance(longrepr, tuple) and len(longrepr) >= 3:
            text = str(longrepr[2])
            prefix = "Skipped: "
            if text.startswith(prefix):
                text = text[len(prefix):]
        elif getattr(report, "longreprtext", ""):
            text = report.longreprtext.strip().splitlines()[-1]
        return text.strip()

    def flush(self):
        self.fileobj.write("TAP version 14\n1..%d\n" % len(self.lines))
        for line in self.lines:
            self.fileobj.write(line)
        self.fileobj.flush()

    def _diagnostics(self, report, extra=()):
        lines = ["node: %s" % report.nodeid]
        lines.extend(extra)
        sections = list(getattr(report, "sections", []) or [])
        for title, content in sections:
            lines.append("%s:" % title)
            lines.extend(content.rstrip("\n").split("\n"))
        if report.longreprtext:
            lines.append("failure:")
            lines.extend(report.longreprtext.rstrip("\n").split("\n"))
        return "\n".join("    # %s" % line for line in lines)

    def _block(self, header, directive, report):
        lines = [header]
        lines.append(self._diagnostics(report, extra=directive))
        return "\n".join(lines) + "\n"

    def _emit(self, ok, report, extra_directive=()):
        outcome = "ok" if ok else "not ok"
        path = tap_path(report.nodeid, self.rootdir)
        if not ok:
            self.failed += 1
        header = "%s %d %s" % (outcome, len(self.lines) + 1, path)
        self._record(report, self._block(header, extra_directive, report))

    def _emit_skip(self, report):
        path = tap_path(report.nodeid, self.rootdir)
        reason = self._skip_reason(report)
        header = "ok %d %s # SKIP" % (len(self.lines) + 1, path)
        if reason:
            header = "%s %s" % (header, reason)
        self._record(
            report,
            self._block(header, ("node: %s" % report.nodeid,), report),
        )

    def _merge_teardown_failure(self, report):
        path = tap_path(report.nodeid, self.rootdir)
        existing = self.case_lines.get(report.nodeid)
        if existing is None:
            self._emit(False, report, ("teardown failed",))
            return
        current = self.lines[existing]
        if current.startswith("not ok"):
            self.lines[existing] = current + self._diagnostics(
                report, ("teardown failed",)
            ) + "\n"
            return
        header = "not ok %d %s" % (existing + 1, path)
        self.failed += 1
        self.lines[existing] = self._block(
            header, ("teardown failed",), report
        )

    # pytest hookimpls (plugin registered via pytest.main plugins=...)
    def pytest_runtest_logreport(self, report):
        if report.when == "setup":
            if report.outcome == "skipped":
                self._emit_skip(report)
            elif report.outcome == "failed":
                self._emit(False, report, ("setup failed",))
        elif report.when == "call":
            if report.outcome == "skipped":
                self._emit_skip(report)
            else:
                self._emit(report.outcome == "passed", report)
        else:  # teardown
            if report.outcome == "failed":
                self._merge_teardown_failure(report)

    def pytest_collectreport(self, report):
        if report.outcome != "passed":
            node_id = getattr(report, "nodeid", str(report.fspath))
            self.failed += 1
            header = "not ok %d /collection%s" % (
                len(self.lines) + 1,
                tap_path(node_id, self.rootdir),
            )
            self._write(self._block(header, (), report))

    def pytest_sessionfinish(self, session, exitstatus):
        self.flush()


def main(argv):
    validate_environment()
    import pytest

    if not argv:
        fail("no pytest arguments; pass at least a test path relative to %s" % ROOT)
    # pytest's own terminal output goes to stderr; stdout carries TAP only.
    tap_out = sys.stdout
    sys.stdout = sys.stderr
    try:
        reporter = TapReporter(tap_out, ROOT)
        code = pytest.main(
            ["-q", "--rootdir=%s" % ROOT, "-p", "no:cacheprovider"] + argv,
            plugins=[reporter],
        )
    finally:
        sys.stdout = tap_out
        tap_out.flush()
    # Timeout-style exits come from run-test.sh, never from here; any pytest
    # failure (collection error, failed call or teardown) maps to exit 1 so
    # the runner's result contract sees FAILURE with our TAP on stdout.
    if code == 5:
        # An empty selection is a silent skip; fail the registration instead.
        sys.stderr.write(
            "tap_runner.py: pytest collected no tests for this registration\n"
        )
        return 1
    if code == 0:
        return 0 if reporter.failed == 0 else 1
    return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
