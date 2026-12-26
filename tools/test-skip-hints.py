#!/usr/bin/env python3
"""Print re-enable commands for tests skipped by disabled opt-in features.

Usage: tools/test-skip-hints.py <build-dir> [LOG ...]
"""
import json
import re
import sys
from pathlib import Path

FALLBACK_OPTIONS = ("ffaudio",)
SKIP_WORDING_RE = re.compile(r"\b(?:omitted|disabled|not built)\b", re.I)


def load_disabled_options(build_dir):
    path = Path(build_dir) / "meson-info" / "intro-buildoptions.json"
    try:
        entries = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError):
        return None
    disabled = set()
    if not isinstance(entries, list):
        return disabled
    for entry in entries:
        if not isinstance(entry, dict):
            continue
        name = entry.get("name")
        value = entry.get("value")
        if isinstance(name, str) and str(value).lower() in (
            "disabled",
            "false",
            "off",
            "0",
        ):
            disabled.add(name)
    return disabled


def skip_reasons(logs):
    reasons = []
    for raw_path in logs:
        try:
            lines = Path(raw_path).read_text(encoding="utf-8").splitlines()
        except OSError:
            continue
        for line in lines:
            line = line.strip()
            if not line:
                continue
            try:
                entry = json.loads(line)
            except json.JSONDecodeError:
                continue
            if entry.get("result") != "SKIP":
                continue
            text = (entry.get("stderr") or entry.get("stdout") or "").strip()
            reasons.extend(part.strip() for part in text.splitlines() if part.strip())
    return reasons


def option_in_reason(option, text):
    return (
        re.search(
            r"(?<![A-Za-z0-9_])" + re.escape(option) + r"(?![A-Za-z0-9_])",
            text,
            re.I,
        )
        is not None
    )


def main():
    if len(sys.argv) < 2:
        print("usage: test-skip-hints.py <build-dir> [LOG ...]", file=sys.stderr)
        return 2
    build_dir = sys.argv[1]
    logs = sys.argv[2:]
    if not logs:
        logs = [str(Path(build_dir) / "meson-logs" / "testlog.json")]
    reasons = skip_reasons(logs)
    if not reasons:
        return 0
    options = set()
    disabled = load_disabled_options(build_dir)
    for reason in reasons:
        if not SKIP_WORDING_RE.search(reason):
            continue
        if disabled is None:
            for option in FALLBACK_OPTIONS:
                if option_in_reason(option, reason):
                    options.add(option)
            continue
        for option in disabled:
            if option_in_reason(option, reason):
                options.add(option)
    if not options:
        return 0
    flags = " ".join(f"-D{option}=enabled" for option in sorted(options))
    print(
        f"dev-just: skipped test(s) need opt-in features disabled in {build_dir}; "
        "re-enable with:"
    )
    print(f"  meson configure {build_dir} {flags}")
    print("dev-just: rerun the focused tests after the reconfiguration.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
