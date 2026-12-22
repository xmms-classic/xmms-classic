#!/usr/bin/env python3
"""Verify the Meson controlled warning policy with available C compilers.

Each compiler gets a clean temporary build configured with -Dwerror=true.
The build must succeed with no warnings; legacy suppressions live in
meson.build and show up in the recorded warning flags. Missing optional
compilers are reported as honest skips, never installed.
"""
from __future__ import annotations

import argparse
import datetime
import json
import os
import shlex
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_COMPILERS = ("gcc", "clang")


class PolicyError(Exception):
    pass


def compiler_version(path: str) -> str:
    completed = subprocess.run(
        [path, "--version"], capture_output=True, text=True, timeout=30
    )
    output = (completed.stdout or completed.stderr).strip().splitlines()
    if completed.returncode != 0 or not output:
        raise PolicyError(f"{path} --version failed")
    return output[0]


def warning_flags(build_dir: Path) -> list[str]:
    database = build_dir / "compile_commands.json"
    try:
        entries = json.loads(database.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError):
        return []
    if not entries:
        return []
    command = entries[0].get("command") or " ".join(entries[0].get("arguments", []))
    flags = {
        token
        for token in shlex.split(command)
        if token.startswith("-W") or token == "-DGLIB_DISABLE_DEPRECATION_WARNINGS"
    }
    return sorted(flags)


def run_build(
    name: str, path: str, temp_root: Path, jobs: int
) -> dict[str, object]:
    build_dir = temp_root / name
    env = os.environ.copy()
    env["CC"] = path
    env["CCACHE_DISABLE"] = "1"
    env["LC_ALL"] = "C"
    started = time.monotonic()
    setup = subprocess.run(
        [
            "meson",
            "setup",
            str(build_dir),
            str(ROOT),
            "-Dgtk-mcp=disabled",
            "--buildtype=debug",
            "-Dwerror=true",
        ],
        cwd=ROOT,
        env=env,
        capture_output=True,
        text=True,
    )
    if setup.returncode != 0:
        output = (setup.stdout + setup.stderr).strip()
        raise PolicyError(f"{name} meson setup failed:\n{output}")
    compile_result = subprocess.run(
        ["meson", "compile", "-C", str(build_dir), "-j", str(jobs)],
        cwd=ROOT,
        env=env,
        capture_output=True,
        text=True,
    )
    duration = round(time.monotonic() - started, 3)
    output = (compile_result.stdout + compile_result.stderr).strip()
    warnings = [
        line for line in output.splitlines() if "warning:" in line
    ]
    entry: dict[str, object] = {
        "command": name,
        "version": compiler_version(path),
        "buildtype": "debug",
        "werror": True,
        "warning_level": "1",
        "flags": warning_flags(build_dir),
        "passed": compile_result.returncode == 0 and not warnings,
        "warning_count": len(warnings),
        "duration_seconds": duration,
    }
    if not entry["passed"]:
        tail = "\n".join(output.splitlines()[-20:])
        entry["error"] = tail or f"meson compile exited {compile_result.returncode}"
    return entry


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument(
        "--compilers",
        default=",".join(DEFAULT_COMPILERS),
        help="comma-separated compiler commands to verify (default: gcc,clang)",
    )
    parser.add_argument("--jobs", type=int, default=6, help="compile jobs (default: 6)")
    parser.add_argument("--out", type=Path, help="write machine-readable JSON results")
    args = parser.parse_args()
    if args.jobs < 1:
        print("warning-policy: --jobs must be positive", file=sys.stderr)
        return 2

    names = [name.strip() for name in args.compilers.split(",") if name.strip()]
    if not names:
        print("warning-policy: no compilers requested", file=sys.stderr)
        return 2

    results: dict[str, dict[str, object]] = {}
    skipped: list[dict[str, str]] = []
    failed = False
    with tempfile.TemporaryDirectory(prefix="xmms-warning-policy.") as temp:
        temp_root = Path(temp)
        for name in names:
            path = shutil.which(name)
            if path is None:
                message = f"skip {name}: not found in PATH"
                print(f"warning-policy: {message}", file=sys.stderr)
                skipped.append({"compiler": name, "reason": "not found in PATH"})
                continue
            try:
                entry = run_build(name, path, temp_root, args.jobs)
            except (OSError, subprocess.TimeoutExpired, PolicyError) as exc:
                failed = True
                entry = {
                    "command": name,
                    "passed": False,
                    "error": str(exc),
                }
            results[name] = entry
            status = "ok" if entry["passed"] else "FAIL"
            print(
                f"warning-policy: {name} {entry.get('version', '')}: {status} "
                f"(-Dwerror=true, warning_level=1, {entry.get('duration_seconds', 0)}s)"
            )
            if not entry["passed"] and entry.get("error"):
                print(entry["error"], file=sys.stderr)
                failed = True

    if not results and not skipped:
        print("warning-policy: no compilers available", file=sys.stderr)
        return 1
    if not results:
        print(
            "warning-policy: no requested compiler was available to verify",
            file=sys.stderr,
        )
        return 1

    payload = {
        "schema": 1,
        "generated_at": datetime.datetime.now(datetime.timezone.utc)
        .replace(microsecond=0)
        .isoformat()
        .replace("+00:00", "Z"),
        "command": "tools/check-warning-policy.py",
        "compilers": results,
        "skipped": skipped,
        "passed": not failed,
    }
    if args.out is not None:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(json.dumps(payload, indent=2) + "\n", encoding="utf-8")
        print(f"warning-policy: results written to {args.out}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
