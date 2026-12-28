#!/usr/bin/env python3
"""Changed-code formatting and analysis gates for XMMS Classic.

Cppcheck remains the mandatory whole-tree gate through tools/run-c-lint.sh
when changed paths include C sources; `just lint` reports a skip when no C
source changed, while `just ci` and CI call run-c-lint.sh directly. clang-format,
clang-tidy, ShellCheck, shfmt and Meson formatting check only lines changed from
a base ref (origin/main by default); actionlint checks all workflows and
`just --fmt --check` checks the Justfile. Optional tools that are absent are
skipped with a compact summary (or per-tool install hints with --verbose);
present tools must meet the pinned minimum version and pass.
"""
from __future__ import annotations

import argparse
import difflib
import json
import os
import re
import shutil
import subprocess
import sys
from dataclasses import dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_BASE = "origin/main"
PROFILES = ("debug", "release", "debugoptimized", "asan", "ubsan", "tsan", "coverage", "ci")
EXCLUDED_PREFIXES = ("intl/", "build/", ".worktrees/", "graft/")


@dataclass(frozen=True)
class ToolPin:
    minimum: tuple[int, int, int]
    tested: str
    install: str


TOOL_PINS = {
    "clang-format": ToolPin((18, 0, 0), "22.1.8", "sudo apt install clang-format"),
    "clang-tidy": ToolPin((18, 0, 0), "22.1.8", "sudo apt install clang-tidy"),
    "shellcheck": ToolPin((0, 9, 0), "0.11.0", "sudo apt install shellcheck"),
    "shfmt": ToolPin((3, 7, 0), "3.14.1", "sudo apt install shfmt"),
    "actionlint": ToolPin(
        (1, 7, 0),
        "1.7.7",
        "install actionlint >= 1.7.0 from https://github.com/rhysd/actionlint/releases",
    ),
    "meson": ToolPin((1, 5, 0), "1.10.1", "sudo apt install meson"),
    "just": ToolPin((1, 22, 0), "1.45.0", "install just >= 1.22.0"),
}

HUNK_RE = re.compile(r"^@@ -\d+(?:,\d+)? \+(\d+)(?:,(\d+))? @@")
SHELLCHECK_RE = re.compile(r"^(.*?):(\d+):(\d+): (.*)$")
VERSION_RE = re.compile(r"(\d+)\.(\d+)(?:\.(\d+))?")


class UsageError(Exception):
    pass


def format_version(version: tuple[int, int, int]) -> str:
    return ".".join(str(part) for part in version)


class Quality:
    def __init__(self, *, verbose: bool = False) -> None:
        self.failed = False
        self.verbose = verbose
        self._skipped: list[str] = []
        self._versions: dict[str, tuple[Path, tuple[int, int, int] | None] | None] = {}

    def info(self, message: str) -> None:
        print(f"quality: {message}")

    def fail(self, message: str) -> None:
        print(f"quality: FAIL {message}", file=sys.stderr)
        self.failed = True

    def skip_optional(self, name: str, purpose: str, hint: str) -> None:
        if self.verbose:
            self.info(f"skip {name} ({purpose}): not installed; {hint}")
        elif name not in self._skipped:
            self._skipped.append(name)

    def report_skips(self) -> None:
        if self.verbose or not self._skipped:
            return
        self.info(
            "skipped optional tools (not installed): "
            + ", ".join(self._skipped)
            + "; run 'just doctor' for install hints or rerun with --verbose"
        )

    def _detect(self, name: str) -> tuple[Path, tuple[int, int, int] | None] | None:
        if name in self._versions:
            return self._versions[name]
        path_text = shutil.which(name)
        if path_text is None:
            self._versions[name] = None
            return None
        path = Path(path_text)
        try:
            completed = subprocess.run(
                [str(path), "--version"],
                cwd=ROOT,
                capture_output=True,
                text=True,
                timeout=15,
            )
        except (OSError, subprocess.TimeoutExpired):
            self._versions[name] = (path, None)
            return self._versions[name]
        output = f"{completed.stdout}\n{completed.stderr}"
        match = VERSION_RE.search(output)
        version = None
        if match:
            version = tuple(int(part or 0) for part in match.groups())
        self._versions[name] = (path, version)
        return self._versions[name]

    def resolve(
        self, name: str, *, required: bool, purpose: str, minimum: tuple[int, int, int] | None = None
    ) -> Path | None:
        pin = TOOL_PINS[name]
        detected = self._detect(name)
        if detected is None:
            if required:
                self.fail(
                    f"{name} is required for {purpose} but was not found; {pin.install}"
                )
            else:
                self.skip_optional(name, purpose, pin.install)
            return None
        path, version = detected
        if version is None:
            self.fail(f"{name} --version did not report a parseable version; {pin.install}")
            return None
        wanted = minimum or pin.minimum
        if version < wanted:
            self.fail(
                f"{name} {format_version(version)} is older than required "
                f"{format_version(wanted)} (tested with {pin.tested}); {pin.install}"
            )
            return None
        self.info(f"{name} {format_version(version)}: {purpose}")
        return path


def run_git(args: list[str], *, check: bool = True) -> subprocess.CompletedProcess[str]:
    if shutil.which("git") is None:
        raise UsageError("git is required to compute changed code from a base ref")
    completed = subprocess.run(
        ["git", *args],
        cwd=ROOT,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
    )
    if check and completed.returncode != 0:
        message = completed.stderr.strip() or completed.stdout.strip()
        raise UsageError(message or f"git {' '.join(args)} failed")
    return completed


def merge_base_for(args: argparse.Namespace) -> str:
    explicit_base = args.base or os.environ.get("XMMS_QUALITY_BASE")
    base = explicit_base or DEFAULT_BASE
    candidates = [base] if explicit_base else [base, "main"]
    for candidate in candidates:
        completed = run_git(["merge-base", candidate, "HEAD"], check=False)
        if completed.returncode == 0 and completed.stdout.strip():
            return completed.stdout.strip()
    raise UsageError(
        f"cannot find a merge base against '{base}'; pass --base REF or set XMMS_QUALITY_BASE"
    )


def is_excluded(path: str) -> bool:
    if path.startswith(EXCLUDED_PREFIXES):
        return True
    return "/third_party/" in f"/{path}"


def line_count(path: Path) -> int:
    data = path.read_bytes()
    if not data:
        return 0
    if b"\0" in data:
        return 0
    count = data.count(b"\n")
    if not data.endswith(b"\n"):
        count += 1
    return count


def merge_ranges(ranges: list[tuple[int, int]]) -> list[tuple[int, int]]:
    if not ranges:
        return []
    result: list[tuple[int, int]] = []
    for start, end in sorted(ranges):
        if result and start <= result[-1][1] + 1:
            result[-1] = (result[-1][0], max(result[-1][1], end))
        else:
            result.append((start, end))
    return result


def diff_changed_ranges(merge_base: str) -> dict[str, list[tuple[int, int]]]:
    completed = run_git(
        [
            "-c",
            "core.quotepath=false",
            "diff",
            "--no-color",
            "--no-ext-diff",
            "--unified=0",
            "-M",
            merge_base,
        ]
    )
    ranges: dict[str, list[tuple[int, int]]] = {}
    current: str | None = None
    for line in completed.stdout.splitlines():
        if line.startswith("+++ "):
            target = line[4:]
            if target == "/dev/null":
                current = None
            else:
                current = target[2:] if target.startswith("b/") else target
                ranges.setdefault(current, [])
            continue
        if current is None or not line.startswith("@@ "):
            continue
        match = HUNK_RE.match(line)
        if not match:
            continue
        start = int(match.group(1))
        count = int(match.group(2)) if match.group(2) is not None else 1
        if count > 0:
            ranges[current].append((start, start + count - 1))
    filtered: dict[str, list[tuple[int, int]]] = {}
    for path, path_ranges in ranges.items():
        if path_ranges:
            filtered[path] = merge_ranges(path_ranges)
    return filtered


def untracked_files() -> list[str]:
    completed = run_git(
        ["-c", "core.quotepath=false", "ls-files", "--others", "--exclude-standard", "-z"]
    )
    return [path for path in completed.stdout.split("\0") if path]


def tracked_files() -> list[str]:
    completed = run_git(["-c", "core.quotepath=false", "ls-files", "-z"])
    return [path for path in completed.stdout.split("\0") if path]


def changed_paths(args: argparse.Namespace) -> set[str]:
    merge_base = merge_base_for(args)
    completed = run_git(
        ["diff", "--name-only", "--no-renames", "-z", merge_base, "--"]
    )
    paths = {path for path in completed.stdout.split("\0") if path}
    paths.update(untracked_files())
    return paths


def changed_selection(args: argparse.Namespace) -> dict[str, list[tuple[int, int]]]:
    if args.all:
        paths = set(tracked_files()) | set(untracked_files())
        selection: dict[str, list[tuple[int, int]]] = {}
        for path in sorted(paths):
            full = ROOT / path
            if not full.is_file() or full.is_symlink():
                continue
            count = line_count(full)
            if count > 0:
                selection[path] = [(1, count)]
        return selection

    merge_base = merge_base_for(args)
    selection = diff_changed_ranges(merge_base)
    for path in untracked_files():
        full = ROOT / path
        if not full.is_file() or full.is_symlink():
            continue
        count = line_count(full)
        if count > 0:
            selection[path] = [(1, count)]
    return selection


def filter_entries(
    selection: dict[str, list[tuple[int, int]]], predicate
) -> dict[str, list[tuple[int, int]]]:
    return {
        path: ranges
        for path, ranges in selection.items()
        if ranges and not is_excluded(path) and predicate(path)
    }


def is_c_file(path: str) -> bool:
    return path.endswith((".c", ".h"))


def is_shell_file(path: str) -> bool:
    return path.endswith(".sh") and (path.startswith("tools/") or path.startswith("tests/"))


def is_meson_file(path: str) -> bool:
    name = Path(path).name
    return name in ("meson.build", "meson.options", "meson_options.txt")


def format_ranges(ranges: list[tuple[int, int]]) -> str:
    return ",".join(f"{start}-{end}" if start != end else str(start) for start, end in ranges)


def in_ranges(line: int, ranges: list[tuple[int, int]]) -> bool:
    return any(start <= line <= end for start, end in ranges)


def unified_diff(path: str, original: str, formatted: str) -> str:
    return "".join(
        difflib.unified_diff(
            original.splitlines(keepends=True),
            formatted.splitlines(keepends=True),
            fromfile=path,
            tofile=f"{path} (formatted)",
            n=2,
        )
    )


def formatting_overlap(
    original: str, formatted: str, ranges: list[tuple[int, int]]
) -> list[int]:
    original_lines = original.splitlines(keepends=True)
    formatted_lines = formatted.splitlines(keepends=True)
    matcher = difflib.SequenceMatcher(None, original_lines, formatted_lines, autojunk=False)
    affected: set[int] = set()
    for tag, i1, i2, _j1, _j2 in matcher.get_opcodes():
        if tag == "equal":
            continue
        if i2 > i1:
            affected.update(range(i1 + 1, i2 + 1))
        else:
            if i1 >= 1:
                affected.add(i1)
            if i1 + 1 <= len(original_lines):
                affected.add(i1 + 1)
    hits = {
        line
        for start, end in ranges
        for line in range(start, end + 1)
        if line in affected
    }
    return sorted(hits)


def run_clang_format(
    quality: Quality,
    selection: dict[str, list[tuple[int, int]]],
    *,
    write: bool,
    required: bool,
) -> None:
    tool = quality.resolve(
        "clang-format",
        required=required,
        purpose="changed-code C formatting",
    )
    if tool is None:
        return
    entries = filter_entries(selection, is_c_file)
    if not entries:
        quality.info("clang-format: no changed C sources")
        return
    for path, ranges in sorted(entries.items()):
        command = [str(tool), "--style=file"]
        for start, end in ranges:
            command.append(f"--lines={start}:{end}")
        if write:
            command.append("-i")
        else:
            command.extend(["--dry-run", "--Werror"])
        command.append(path)
        completed = subprocess.run(
            command, cwd=ROOT, capture_output=True, text=True
        )
        output = (completed.stdout + completed.stderr).strip()
        if completed.returncode != 0:
            quality.fail(
                f"clang-format {'failed' if write else 'found differences'} "
                f"in {path} (lines {format_ranges(ranges)}):\n{output}"
            )
        elif write:
            quality.info(f"formatted {path} (lines {format_ranges(ranges)})")
        else:
            quality.info(f"clang-format ok: {path} (lines {format_ranges(ranges)})")


def run_clang_tidy(
    quality: Quality,
    selection: dict[str, list[tuple[int, int]]],
    *,
    required: bool,
) -> None:
    tool = quality.resolve(
        "clang-tidy",
        required=required,
        purpose="changed-code C analysis",
    )
    if tool is None:
        return
    c_files = filter_entries(selection, lambda path: path.endswith(".c"))
    if not c_files:
        quality.info("clang-tidy: no changed C translation units")
        return
    headers = filter_entries(selection, lambda path: path.endswith(".h"))
    profile = os.environ.get("XMMS_PROFILE", "debug")
    if profile not in PROFILES:
        quality.fail(
            f"unknown XMMS_PROFILE '{profile}'; expected one of: {', '.join(PROFILES)}"
        )
        return
    build_dir = ROOT / "build" / profile
    database = build_dir / "compile_commands.json"
    if not database.is_file():
        quality.fail(
            f"clang-tidy needs build/{profile}/compile_commands.json; run "
            f"'just setup {profile}' (or select another XMMS_PROFILE) and retry"
        )
        return
    filters: list[dict] = []
    for path, ranges in sorted({**c_files, **headers}.items()):
        lines = [[start, end] for start, end in ranges]
        filters.append({"name": path, "lines": lines})
        filters.append({"name": str((ROOT / path).resolve()), "lines": lines})
    line_filter = json.dumps(filters, separators=(",", ":"))
    for path in sorted(c_files):
        command = [
            str(tool),
            "-p",
            f"build/{profile}",
            "--quiet",
            "--warnings-as-errors=*",
            f"--line-filter={line_filter}",
            path,
        ]
        completed = subprocess.run(
            command, cwd=ROOT, capture_output=True, text=True
        )
        output = (completed.stdout + completed.stderr).strip()
        if completed.returncode != 0:
            quality.fail(
                f"clang-tidy reported diagnostics in changed code of {path}:\n{output}"
            )
        else:
            quality.info(
                f"clang-tidy ok: {path} (lines {format_ranges(c_files[path])})"
            )


def run_shellcheck(
    quality: Quality,
    selection: dict[str, list[tuple[int, int]]],
    *,
    required: bool = False,
) -> None:
    tool = quality.resolve(
        "shellcheck",
        required=required,
        purpose="changed-code shell lint",
    )
    if tool is None:
        return
    entries = filter_entries(selection, is_shell_file)
    if not entries:
        quality.info("shellcheck: no changed shell scripts under tools/ or tests/")
        return
    for path, ranges in sorted(entries.items()):
        completed = subprocess.run(
            [str(tool), "--norc", "--format=gcc", path],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        combined = (completed.stdout + completed.stderr).splitlines()
        matched: list[str] = []
        ignored = 0
        unparsed: list[str] = []
        for line in combined:
            match = SHELLCHECK_RE.match(line)
            if match is None:
                if line.strip():
                    unparsed.append(line)
                continue
            lineno = int(match.group(2))
            if in_ranges(lineno, ranges):
                matched.append(line)
            else:
                ignored += 1
        if matched:
            quality.fail(
                f"shellcheck reported diagnostics in changed lines of {path}:\n"
                + "\n".join(matched + unparsed)
            )
        elif completed.returncode not in (0, 1) or (completed.returncode == 1 and not ignored):
            quality.fail(
                f"shellcheck failed on {path} (exit {completed.returncode}):\n"
                + "\n".join(combined)
            )
        else:
            note = (
                f" ({ignored} pre-existing finding(s) outside changed lines ignored)"
                if ignored
                else ""
            )
            quality.info(
                f"shellcheck ok: {path} (lines {format_ranges(ranges)}){note}"
            )


def run_shfmt(
    quality: Quality,
    selection: dict[str, list[tuple[int, int]]],
    *,
    required: bool = False,
) -> None:
    tool = quality.resolve(
        "shfmt",
        required=required,
        purpose="changed-code shell formatting",
    )
    if tool is None:
        return
    entries = filter_entries(selection, is_shell_file)
    if not entries:
        quality.info("shfmt: no changed shell scripts under tools/ or tests/")
        return
    for path, ranges in sorted(entries.items()):
        full = ROOT / path
        try:
            original = full.read_text(encoding="utf-8")
        except (OSError, UnicodeDecodeError) as exc:
            quality.fail(f"cannot read {path} for shfmt: {exc}")
            continue
        completed = subprocess.run(
            [str(tool), "-i", "0", "-fn", "-ci", path],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        if completed.returncode != 0:
            quality.fail(
                f"shfmt failed on {path} (exit {completed.returncode}):\n"
                + (completed.stdout + completed.stderr).strip()
            )
            continue
        formatted = completed.stdout
        hits = formatting_overlap(original, formatted, ranges)
        if hits:
            quality.fail(
                f"shfmt found formatting differences in changed lines of {path} "
                f"(lines {format_ranges(ranges)}):\n"
                + unified_diff(path, original, formatted)
            )
        else:
            quality.info(
                f"shfmt ok: {path} (lines {format_ranges(ranges)})"
            )


def run_actionlint(quality: Quality, *, required: bool = False) -> None:
    tool = quality.resolve(
        "actionlint",
        required=required,
        purpose="GitHub Actions workflow lint",
    )
    if tool is None:
        return
    workflow_dir = ROOT / ".github" / "workflows"
    workflows = (
        sorted(
            str(path.relative_to(ROOT))
            for path in workflow_dir.glob("*")
            if path.suffix in (".yml", ".yaml") and path.is_file()
        )
        if workflow_dir.is_dir()
        else []
    )
    if not workflows:
        quality.info("actionlint: no workflow files")
        return
    completed = subprocess.run(
        [str(tool), "-no-color", *workflows],
        cwd=ROOT,
        capture_output=True,
        text=True,
    )
    if completed.returncode != 0:
        quality.fail(
            "actionlint reported workflow diagnostics:\n"
            + (completed.stdout + completed.stderr).strip()
        )
    else:
        quality.info(f"actionlint ok: {len(workflows)} workflow file(s)")


def run_meson_format(
    quality: Quality, selection: dict[str, list[tuple[int, int]]]
) -> None:
    if shutil.which("meson") is None:
        quality.skip_optional(
            "meson format",
            "changed-code Meson formatting",
            TOOL_PINS["meson"].install,
        )
        return
    detected = quality._detect("meson")
    assert detected is not None
    tool, version = detected
    pin = TOOL_PINS["meson"]
    if version is None:
        quality.fail(f"meson --version did not report a parseable version; {pin.install}")
        return
    if version < pin.minimum:
        quality.info(
            f"skip meson format: meson {format_version(version)} lacks 'meson format' "
            f"(needs >= {format_version(pin.minimum)}, tested with {pin.tested}); "
            "the project still builds with Meson >= 1.3.2"
        )
        return
    quality.info(f"meson {format_version(version)}: changed-code Meson formatting")
    entries = filter_entries(selection, is_meson_file)
    if not entries:
        quality.info("meson format: no changed Meson files")
        return
    config = "meson.format"
    if not (ROOT / config).is_file():
        quality.fail(f"missing {config} for meson format")
        return
    for path, ranges in sorted(entries.items()):
        full = ROOT / path
        try:
            original = full.read_text(encoding="utf-8")
        except (OSError, UnicodeDecodeError) as exc:
            quality.fail(f"cannot read {path} for meson format: {exc}")
            continue
        completed = subprocess.run(
            [str(tool), "format", "-c", config, path],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        if completed.returncode != 0:
            quality.fail(
                f"meson format failed on {path} (exit {completed.returncode}):\n"
                + (completed.stdout + completed.stderr).strip()
            )
            continue
        hits = formatting_overlap(original, completed.stdout, ranges)
        if hits:
            quality.fail(
                f"meson format found formatting differences in changed lines of {path} "
                f"(lines {format_ranges(ranges)}):\n"
                + unified_diff(path, original, completed.stdout)
            )
        elif quality.verbose:
            quality.info(f"meson format ok: {path} (lines {format_ranges(ranges)})")
        else:
            quality.info(f"meson format ok: {path}")


def run_just_format(quality: Quality) -> None:
    tool = quality.resolve(
        "just",
        required=False,
        purpose="Justfile formatting",
    )
    if tool is None:
        return
    completed = subprocess.run(
        [str(tool), "--unstable", "--fmt", "--check"],
        cwd=ROOT,
        capture_output=True,
        text=True,
    )
    if completed.returncode != 0:
        quality.fail(
            "just --fmt --check reported Justfile formatting differences:\n"
            + (completed.stdout + completed.stderr).strip()
        )
    else:
        quality.info("just --fmt --check ok")


def run_cppcheck(quality: Quality) -> None:
    runner = ROOT / "tools" / "run-c-lint.sh"
    if not runner.is_file():
        quality.fail(f"missing {runner.relative_to(ROOT)}")
        return
    completed = subprocess.run(["sh", str(runner)], cwd=ROOT)
    if completed.returncode != 0:
        quality.fail(
            f"tools/run-c-lint.sh failed (exit {completed.returncode}); "
            "Cppcheck is the mandatory baseline gate"
        )
    else:
        quality.info("cppcheck baseline passed via tools/run-c-lint.sh")


def report_and_exit(quality: Quality) -> int:
    if quality.failed:
        print("quality: failed", file=sys.stderr)
        return 1
    return 0


def cmd_format(args: argparse.Namespace, *, write: bool) -> int:
    quality = Quality()
    selection = changed_selection(args)
    run_clang_format(quality, selection, write=write, required=True)
    return report_and_exit(quality)


def cmd_clang_tidy(args: argparse.Namespace) -> int:
    quality = Quality()
    selection = changed_selection(args)
    run_clang_tidy(quality, selection, required=True)
    return report_and_exit(quality)


def cmd_lint(args: argparse.Namespace) -> int:
    quality = Quality(verbose=args.verbose)
    selection = changed_selection(args)
    if args.all or any(is_c_file(path) for path in changed_paths(args)):
        run_cppcheck(quality)
    else:
        quality.info("cppcheck skipped: no changed C sources")
    run_clang_format(quality, selection, write=False, required=False)
    run_clang_tidy(quality, selection, required=False)
    run_shellcheck(quality, selection)
    run_shfmt(quality, selection)
    run_actionlint(quality)
    run_meson_format(quality, selection)
    run_just_format(quality)
    quality.report_skips()
    return report_and_exit(quality)


def add_selection_args(parser: argparse.ArgumentParser) -> None:
    parser.add_argument(
        "--base",
        metavar="REF",
        help=f"base ref for changed-code checks (default: {DEFAULT_BASE}; env XMMS_QUALITY_BASE)",
    )
    parser.add_argument(
        "--all",
        action="store_true",
        help="check all tracked and untracked files instead of changed lines",
    )


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    subparsers = parser.add_subparsers(dest="command", required=True)
    format_parser = subparsers.add_parser(
        "format", help="clang-format changed lines in place"
    )
    add_selection_args(format_parser)
    format_parser.set_defaults(handler=lambda args: cmd_format(args, write=True))
    format_check_parser = subparsers.add_parser(
        "format-check", help="check clang-format on changed lines"
    )
    add_selection_args(format_check_parser)
    format_check_parser.set_defaults(
        handler=lambda args: cmd_format(args, write=False)
    )
    tidy_parser = subparsers.add_parser(
        "clang-tidy", help="run clang-tidy on changed C translation units"
    )
    add_selection_args(tidy_parser)
    tidy_parser.set_defaults(handler=cmd_clang_tidy)
    lint_parser = subparsers.add_parser(
        "lint",
        help="run the Cppcheck baseline when C changed and optional quality checks",
    )
    add_selection_args(lint_parser)
    lint_parser.add_argument(
        "--verbose",
        action="store_true",
        help="show per-tool skip hints and Meson format line ranges on passing checks",
    )
    lint_parser.set_defaults(handler=cmd_lint)
    args = parser.parse_args()
    try:
        return args.handler(args)
    except UsageError as exc:
        print(f"quality: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
