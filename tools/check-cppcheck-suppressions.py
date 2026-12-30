#!/usr/bin/env python3
"""Validate the reviewed Cppcheck suppression baseline.

Every entry must name an existing maintained source file and line. When a
Cppcheck diagnostic log is supplied, every entry must also match an active
diagnostic from the same analyzer profile, rejecting stale baseline rows.
"""

import argparse
import re
import sys
from pathlib import Path

MAINTAINED_DIRS = {
    "Effect",
    "General",
    "Input",
    "Output",
    "Visualization",
    "libxmms",
    "prefs",
    "tests",
    "vis",
    "wmxmms",
    "xmms",
}

DIAGNOSTIC = re.compile(
    r"^(?P<path>.+):(?P<line>\d+):\d+: "
    r"(?:error|warning|style|performance|portability|information): "
    r".*\[(?P<id>[^\]]+)\]$"
)


def fail(message):
    print(f"check-cppcheck-suppressions: {message}", file=sys.stderr)
    return 1


def parse_suppressions(path):
    entries = []
    seen = set()
    errors = []
    if not path.is_file():
        return entries, [f"missing suppression baseline {path}"]
    for number, raw in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        spec = raw.split("#", 1)[0].strip()
        if not spec:
            continue
        parts = spec.split(":")
        if len(parts) != 3 or not all(parts):
            errors.append(f"{path}:{number}: invalid suppression '{spec}'")
            continue
        diag_id, rel_path, line_text = parts
        if not re.fullmatch(r"[A-Za-z0-9_]+", diag_id):
            errors.append(f"{path}:{number}: invalid diagnostic id '{diag_id}'")
            continue
        if not re.fullmatch(r"[0-9]+", line_text) or int(line_text) < 1:
            errors.append(f"{path}:{number}: invalid line '{line_text}'")
            continue
        if rel_path.startswith("/") or ".." in Path(rel_path).parts:
            errors.append(f"{path}:{number}: path must stay inside the tree")
            continue
        if spec in seen:
            errors.append(f"{path}:{number}: duplicate suppression '{spec}'")
            continue
        seen.add(spec)
        entries.append((diag_id, rel_path, int(line_text)))
    return entries, errors


def validate_sources(root, entries):
    errors = []
    for diag_id, rel_path, line in entries:
        parts = Path(rel_path).parts
        if not parts or parts[0] not in MAINTAINED_DIRS:
            errors.append(f"stale suppression '{diag_id}:{rel_path}:{line}': outside maintained sources")
            continue
        if "third_party" in parts:
            errors.append(
                f"stale suppression '{diag_id}:{rel_path}:{line}': "
                "vendored third_party path"
            )
            continue
        if not rel_path.endswith((".c", ".h")):
            errors.append(
                f"stale suppression '{diag_id}:{rel_path}:{line}': "
                "not a C source or header"
            )
            continue
        source = root / rel_path
        if not source.is_file():
            errors.append(f"stale suppression '{diag_id}:{rel_path}:{line}': file does not exist")
            continue
        line_count = len(source.read_text(encoding="utf-8", errors="replace").splitlines())
        if line > line_count:
            errors.append(
                f"stale suppression '{diag_id}:{rel_path}:{line}': "
                f"file has {line_count} lines"
            )
    return errors


def parse_diagnostics(path):
    active = set()
    for raw in path.read_text(encoding="utf-8", errors="replace").splitlines():
        match = DIAGNOSTIC.match(raw.strip())
        if match:
            active.add(
                (
                    match.group("id"),
                    match.group("path"),
                    int(match.group("line")),
                )
            )
    return active


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    default_root = Path(__file__).resolve().parent.parent
    parser.add_argument("--root", type=Path, default=default_root)
    parser.add_argument("--suppressions", type=Path)
    parser.add_argument("--diagnostics", type=Path)
    parser.add_argument(
        "--reject-unsuppressed",
        action="store_true",
        help="fail when the diagnostics log contains an unsuppressed finding",
    )
    args = parser.parse_args()

    root = args.root.resolve()
    suppressions = args.suppressions or root / "tools" / "cppcheck-suppressions.txt"
    entries, errors = parse_suppressions(suppressions)
    errors.extend(validate_sources(root, entries))
    if args.diagnostics is not None:
        if not args.diagnostics.is_file():
            errors.append(f"missing diagnostics log {args.diagnostics}")
        else:
            active = parse_diagnostics(args.diagnostics)
            suppressed = set(entries)
            for diag_id, rel_path, line in entries:
                if (diag_id, rel_path, line) not in active:
                    errors.append(
                        f"stale suppression '{diag_id}:{rel_path}:{line}': "
                        "no active Cppcheck diagnostic"
                    )
            if args.reject_unsuppressed:
                for diag_id, rel_path, line in sorted(active - suppressed):
                    errors.append(
                        f"new Cppcheck diagnostic '{diag_id}:{rel_path}:{line}' "
                        "is not in the suppression baseline"
                    )
    if errors:
        for error in errors:
            print(f"check-cppcheck-suppressions: {error}", file=sys.stderr)
        return 1
    if args.diagnostics is not None:
        print(
            f"check-cppcheck-suppressions: {len(entries)} reviewed suppressions "
            "match active diagnostics",
            file=sys.stderr,
        )
    return 0


if __name__ == "__main__":
    sys.exit(main())
