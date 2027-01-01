#!/usr/bin/env python3
"""Resolve a Meson test selection into the build targets it needs.

Prints build-relative target paths (one per line) for the build products
that the selected tests consume directly through their Meson `depends`
declarations. Ninja builds transitive dependencies, so compiling these
paths proves freshness for a later `meson test --no-rebuild`.

Selection modes:

  test-selection-targets.py <build-dir> name [name ...]
  test-selection-targets.py <build-dir> --suite <suite> [--suite <suite> ...]
  test-selection-targets.py <build-dir> --all

Names and suites are matched against the Meson introspection of the
configured build directory. Unknown selections are rejected with a clear
message and exit status 2 so callers fail loudly instead of running tests
against stale or missing artifacts.
"""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path


class SelectionError(Exception):
    pass


def normalize_meson_name(name: str) -> str:
    if " - " in name:
        name = name.split(" - ", 1)[1]
    if ":" in name:
        name = name.split(":", 1)[1]
    if " / " in name:
        name = name.rsplit(" / ", 1)[1]
    return name.strip()


def strip_suite_prefix(name: str) -> str:
    return name.split(":", 1)[1] if ":" in name else name


def load_json(path: Path):
    if not path.is_file():
        raise SelectionError(
            f"missing Meson introspection {path}; run meson setup"
        )
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        raise SelectionError(f"cannot read {path}: {exc}") from exc


def target_output(build_dir: Path, entry) -> str | None:
    filenames = entry.get("filename")
    if not isinstance(filenames, list):
        return None
    for filename in filenames:
        if not isinstance(filename, str) or not filename:
            continue
        try:
            relative = Path(filename).resolve().relative_to(
                build_dir.resolve()
            )
        except ValueError:
            continue
        return relative.as_posix()
    return None


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("build_dir", help="configured Meson build directory")
    parser.add_argument(
        "names", nargs="*", help="Meson test names to resolve",
    )
    parser.add_argument(
        "--suite", action="append", default=[],
        help="suite name to resolve (repeatable)",
    )
    parser.add_argument(
        "--all", action="store_true",
        help="resolve every registered test",
    )
    args = parser.parse_args()

    build_dir = Path(args.build_dir)
    tests = load_json(build_dir / "meson-info" / "intro-tests.json")
    targets = load_json(build_dir / "meson-info" / "intro-targets.json")

    outputs = {}
    filenames = {}
    for entry in targets:
        output = target_output(build_dir, entry)
        if output:
            outputs[entry["id"]] = output
            filenames[output] = entry["id"]

    by_name = {}
    by_suite = {}
    for entry in tests:
        name = normalize_meson_name(entry["name"])
        by_name[name] = entry
        for suite in entry.get("suite", []):
            by_suite.setdefault(strip_suite_prefix(suite), set()).add(name)

    if not args.names and not args.suite and not args.all:
        parser.error("give test names, --suite or --all")

    selected = {}
    for name in args.names:
        entry = by_name.get(name)
        if entry is None:
            raise SelectionError(
                f"unknown test {name!r} in {build_dir}; "
                "run meson test --list or reconfigure the profile"
            )
        selected[name] = entry
    if args.all:
        selected.update(by_name)
    for suite in args.suite:
        members = by_suite.get(suite)
        if not members:
            known = ", ".join(sorted(by_suite)) or "<none>"
            raise SelectionError(
                f"unknown suite {suite!r} in {build_dir}; "
                f"known suites: {known}"
            )
        for name in members:
            selected[name] = by_name[name]

    resolved = []
    for name in sorted(selected):
        entry = selected[name]
        depends = list(entry.get("depends", []))
        # intro-tests "depends" lists explicit dependencies only; executables
        # referenced through the test command are auto-built by `meson test`
        # and must be included here as well.
        for argument in entry.get("cmd", []):
            if not isinstance(argument, str):
                continue
            try:
                relative = Path(argument).resolve().relative_to(
                    build_dir.resolve()
                )
            except ValueError:
                continue
            target_id = filenames.get(relative.as_posix())
            # Target id 0 is valid; only a missing entry (None) is skipped.
            if target_id is not None:
                depends.append(target_id)
        for target_id in depends:
            output = outputs.get(target_id)
            if output and output not in resolved:
                resolved.append(output)

    for output in sorted(resolved):
        print(output)
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except SelectionError as error:
        print(f"test-selection-targets: {error}", file=sys.stderr)
        sys.exit(2)
