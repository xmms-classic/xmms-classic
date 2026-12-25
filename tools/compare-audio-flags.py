#!/usr/bin/env python3
"""Compare historical XMMS optimization flags with standard Meson levels.

Builds a deterministic audio fixture from the real FFT, vis frame and
Christmas DJ audio-analysis code, runs the existing audio correctness
tests, and records bit-exactness, bounded numeric differences, binary
size and a short bounded timing for GCC and Clang flag sets.
"""
from __future__ import annotations

import argparse
import datetime
import json
import shlex
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_COMPILERS = ("gcc", "clang")
CONFIG_FLAGS = {
    "standard-debugoptimized": ["-O2", "-g"],
    "standard-release": ["-O3"],
    "fast-math": ["-O2", "-g", "-ffast-math"],
    "inline-unroll": ["-O2", "-g", "-finline-functions", "-funroll-all-loops"],
    "historical-debug": [
        "-O2",
        "-g",
        "-finline-functions",
        "-ffast-math",
        "-funroll-all-loops",
    ],
    "historical-release": [
        "-O3",
        "-DNDEBUG",
        "-finline-functions",
        "-fomit-frame-pointer",
        "-ffast-math",
        "-funroll-all-loops",
    ],
}
REFERENCE_CONFIG = "standard-debugoptimized"


class AudioFlagsError(Exception):
    pass


def compiler_version(path: str) -> str:
    completed = subprocess.run(
        [path, "--version"], capture_output=True, text=True, timeout=30
    )
    lines = (completed.stdout or completed.stderr).strip().splitlines()
    if completed.returncode != 0 or not lines:
        raise AudioFlagsError(f"{path} --version failed")
    return lines[0]


def pkg_config_flags(flag: str) -> list[str]:
    if shutil.which("pkg-config") is None:
        raise AudioFlagsError(
            "pkg-config is required to locate glib-2.0 for the audio fixture"
        )
    completed = subprocess.run(
        ["pkg-config", flag, "glib-2.0"],
        capture_output=True,
        text=True,
        timeout=30,
    )
    if completed.returncode != 0:
        raise AudioFlagsError(
            f"pkg-config {flag} glib-2.0 failed: "
            f"{(completed.stdout + completed.stderr).strip()}"
        )
    return shlex.split(completed.stdout)


def compile_command(
    compiler: str,
    flags: list[str],
    output: Path,
    sources: list[Path],
    include_dirs: list[Path],
    glib_cflags: list[str],
    glib_libs: list[str],
) -> list[str]:
    command = [compiler, "-std=gnu17", "-D_GNU_SOURCE", *flags]
    for include_dir in include_dirs:
        command.append(f"-I{include_dir}")
    command.extend(glib_cflags)
    command.extend(str(source) for source in sources)
    command.extend(glib_libs)
    command.extend(["-lm", "-o", str(output)])
    return command


def run_command(
    command: list[str], *, timeout: int = 120
) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        command,
        cwd=ROOT,
        capture_output=True,
        text=True,
        timeout=timeout,
    )


def parse_fixture_output(text: str) -> dict[str, object]:
    values: dict[str, float] = {}
    hash_value = None
    beat_count = None
    idle = None
    benchmark_min_us = None
    benchmark_frames = None
    benchmark_iterations = None
    for line in text.splitlines():
        fields = line.split()
        if not fields:
            continue
        if fields[0] == "value" and len(fields) == 4:
            values[f"{fields[1]}:{fields[2]}"] = float(fields[3])
        elif fields[0] == "hash" and len(fields) == 2:
            hash_value = fields[1]
        elif fields[0] == "beat_count" and len(fields) == 2:
            beat_count = int(fields[1])
        elif fields[0] == "idle" and len(fields) == 2:
            idle = int(fields[1])
        elif fields[0] == "benchmark_min_us" and len(fields) == 2:
            benchmark_min_us = int(fields[1])
        elif fields[0] == "benchmark_frames" and len(fields) == 2:
            benchmark_frames = int(fields[1])
        elif fields[0] == "benchmark_iterations" and len(fields) == 2:
            benchmark_iterations = int(fields[1])
    if hash_value is None or beat_count is None or idle is None:
        raise AudioFlagsError("fixture output is missing result lines")
    if (
        benchmark_min_us is None
        or benchmark_frames is None
        or benchmark_iterations is None
    ):
        raise AudioFlagsError("fixture output is missing benchmark lines")
    if not values:
        raise AudioFlagsError("fixture output has no sampled values")
    return {
        "values": values,
        "hash": hash_value,
        "beat_count": beat_count,
        "idle": idle,
        "benchmark_min_us": benchmark_min_us,
        "benchmark_frames": benchmark_frames,
        "benchmark_iterations": benchmark_iterations,
    }


def compare_runs(reference: dict[str, object], other: dict[str, object]) -> dict[str, object]:
    ref_values = reference["values"]
    other_values = other["values"]
    if ref_values.keys() != other_values.keys():
        raise AudioFlagsError("audio fixture sampled values differ in shape")
    max_abs_diff = max(
        abs(ref_values[key] - other_values[key]) for key in ref_values
    )
    return {
        "hash_match_reference": reference["hash"] == other["hash"],
        "bit_exact": reference["hash"] == other["hash"]
        and reference["beat_count"] == other["beat_count"]
        and reference["idle"] == other["idle"]
        and max_abs_diff == 0.0,
        "max_abs_diff": max_abs_diff,
        "beat_count_match": reference["beat_count"] == other["beat_count"],
        "idle_match": reference["idle"] == other["idle"],
    }


def build_and_run_audio_tests(
    compiler: str,
    flags: list[str],
    temp_root: Path,
    include_dirs: list[Path],
    glib_cflags: list[str],
    glib_libs: list[str],
) -> dict[str, object]:
    tests = {
        "christmas-tree-audio": [
            ROOT / "tests" / "test-christmas-tree-audio.c",
            ROOT / "vis" / "plugins" / "christmas_santa_dj" / "audio_analysis.c",
        ],
        "vis-frame": [
            ROOT / "tests" / "test-vis-frame.c",
            ROOT / "xmms" / "vis_frame.c",
            ROOT / "libxmms" / "trace.c",
            ROOT / "xmms" / "fft.c",
        ],
    }
    results: dict[str, object] = {}
    for name, sources in tests.items():
        binary = temp_root / f"test-{name}"
        command = compile_command(
            compiler,
            flags,
            binary,
            sources,
            include_dirs,
            glib_cflags,
            glib_libs,
        )
        compiled = run_command(command)
        if compiled.returncode != 0:
            results[name] = {
                "passed": False,
                "error": (compiled.stdout + compiled.stderr).strip()[-2000:],
            }
            continue
        try:
            completed = run_command([str(binary)], timeout=120)
        except (OSError, subprocess.TimeoutExpired) as exc:
            results[name] = {"passed": False, "error": str(exc)}
            continue
        results[name] = {
            "passed": completed.returncode == 0,
            "exit": completed.returncode,
        }
        if completed.returncode != 0:
            results[name]["error"] = (
                completed.stdout + completed.stderr
            ).strip()[-2000:]
    return results


def evaluate_compiler(
    name: str,
    path: str,
    temp_root: Path,
    include_dirs: list[Path],
    glib_cflags: list[str],
    glib_libs: list[str],
    iterations: int,
) -> dict[str, object]:
    version = compiler_version(path)
    runs: dict[str, dict[str, object]] = {}
    compile_errors: list[str] = []
    for config_name, config_flags in CONFIG_FLAGS.items():
        config_dir = temp_root / config_name
        config_dir.mkdir(parents=True, exist_ok=True)
        fixture = config_dir / "audio-flags-fixture"
        fixture_sources = [
            ROOT / "tests" / "fixture-audio-flags.c",
            ROOT / "xmms" / "fft.c",
            ROOT / "xmms" / "vis_frame.c",
            ROOT / "libxmms" / "trace.c",
            ROOT / "vis" / "plugins" / "christmas_santa_dj" / "audio_analysis.c",
        ]
        fixture_flags = list(config_flags)
        entry: dict[str, object] = {
            "flags": fixture_flags,
            "compile_ok": False,
            "run_ok": False,
            "correctness": {},
        }
        start = time.monotonic()
        compiled = run_command(
            compile_command(
                path,
                fixture_flags,
                fixture,
                fixture_sources,
                include_dirs,
                glib_cflags,
                glib_libs,
            )
        )
        entry["compile_seconds"] = round(time.monotonic() - start, 3)
        if compiled.returncode != 0:
            entry["compile_error"] = (
                compiled.stdout + compiled.stderr
            ).strip()[-2000:]
            compile_errors.append(f"{config_name}: compile failed")
            runs[config_name] = entry
            continue
        entry["compile_ok"] = True
        entry["binary_bytes"] = fixture.stat().st_size
        try:
            completed = run_command(
                [str(fixture), "--benchmark-iterations", str(iterations)],
                timeout=120,
            )
        except (OSError, subprocess.TimeoutExpired) as exc:
            entry["run_error"] = str(exc)
            compile_errors.append(f"{config_name}: run failed")
            runs[config_name] = entry
            continue
        if completed.returncode != 0:
            entry["run_error"] = (
                completed.stdout + completed.stderr
            ).strip()[-2000:]
            compile_errors.append(f"{config_name}: run failed")
            runs[config_name] = entry
            continue
        try:
            parsed = parse_fixture_output(completed.stdout)
        except AudioFlagsError as exc:
            entry["run_error"] = str(exc)
            compile_errors.append(f"{config_name}: {exc}")
            runs[config_name] = entry
            continue
        entry["run_ok"] = True
        entry["hash"] = parsed["hash"]
        entry["beat_count"] = parsed["beat_count"]
        entry["idle"] = parsed["idle"]
        entry["benchmark_min_us"] = parsed["benchmark_min_us"]
        entry["benchmark_frames"] = parsed["benchmark_frames"]
        entry["benchmark_iterations"] = parsed["benchmark_iterations"]
        frames = int(parsed["benchmark_frames"])
        entry["ns_per_update"] = (
            round(int(parsed["benchmark_min_us"]) * 1000.0 / frames, 2)
            if frames > 0
            else None
        )
        entry["values"] = parsed["values"]
        entry["correctness"] = build_and_run_audio_tests(
            path, fixture_flags, config_dir, include_dirs, glib_cflags, glib_libs
        )
        if not all(
            test.get("passed", False)
            for test in entry["correctness"].values()
        ):
            compile_errors.append(f"{config_name}: audio correctness tests failed")
        runs[config_name] = entry

    reference = runs[REFERENCE_CONFIG]
    for config_name, entry in runs.items():
        if entry.get("run_ok") and reference.get("run_ok"):
            entry.update(compare_runs(reference, entry))
        else:
            entry.setdefault("hash_match_reference", False)
            entry.setdefault("bit_exact", False)
            entry.setdefault("max_abs_diff", None)
            entry.setdefault("beat_count_match", False)
            entry.setdefault("idle_match", False)
    return {
        "command": name,
        "version": version,
        "reference_config": REFERENCE_CONFIG,
        "runs": runs,
        "errors": compile_errors,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument(
        "--compilers",
        default=",".join(DEFAULT_COMPILERS),
        help="comma-separated compiler commands to compare (default: gcc,clang)",
    )
    parser.add_argument(
        "--benchmark-iterations",
        type=int,
        default=10,
        help="timed fixture repetitions (default: 10)",
    )
    parser.add_argument(
        "--tolerance",
        type=float,
        default=1e-4,
        help="maximum allowed sampled-value difference (default: 1e-4)",
    )
    parser.add_argument("--out", type=Path, help="write machine-readable JSON results")
    args = parser.parse_args()
    if args.benchmark_iterations < 0:
        print("audio-flags: --benchmark-iterations must be non-negative", file=sys.stderr)
        return 2
    if args.tolerance < 0:
        print("audio-flags: --tolerance must be non-negative", file=sys.stderr)
        return 2
    names = [name.strip() for name in args.compilers.split(",") if name.strip()]
    if not names:
        print("audio-flags: no compilers requested", file=sys.stderr)
        return 2

    glib_cflags = pkg_config_flags("--cflags")
    glib_libs = pkg_config_flags("--libs")
    failed = False
    skipped: list[dict[str, str]] = []
    compilers: dict[str, dict[str, object]] = {}
    with tempfile.TemporaryDirectory(prefix="xmms-audio-flags.") as temp:
        temp_root = Path(temp)
        config_include = temp_root / "config-include"
        config_include.mkdir()
        (config_include / "config.h").write_text("", encoding="utf-8")
        include_dirs = [
            config_include,
            ROOT,
            ROOT / "xmms",
            ROOT / "vis" / "plugins" / "christmas_santa_dj",
        ]
        for name in names:
            path = shutil.which(name)
            if path is None:
                print(
                    f"audio-flags: skip {name}: not found in PATH",
                    file=sys.stderr,
                )
                skipped.append({"compiler": name, "reason": "not found in PATH"})
                continue
            try:
                result = evaluate_compiler(
                    name,
                    path,
                    temp_root / name,
                    include_dirs,
                    glib_cflags,
                    glib_libs,
                    args.benchmark_iterations,
                )
            except (OSError, subprocess.TimeoutExpired, AudioFlagsError) as exc:
                failed = True
                print(f"audio-flags: {name}: FAIL {exc}", file=sys.stderr)
                compilers[name] = {
                    "command": name,
                    "passed": False,
                    "error": str(exc),
                }
                continue
            compiler_failed = bool(result["errors"])
            for config_name, entry in result["runs"].items():
                if (
                    entry.get("max_abs_diff") is not None
                    and entry["max_abs_diff"] > args.tolerance
                ):
                    compiler_failed = True
                    result["errors"].append(
                        f"{config_name}: max_abs_diff "
                        f"{entry['max_abs_diff']:.9g} exceeds tolerance "
                        f"{args.tolerance:g}"
                    )
            result["passed"] = not compiler_failed
            compilers[name] = result
            status = "ok" if result["passed"] else "FAIL"
            print(f"audio-flags: {name} {result['version']}: {status}")
            for config_name, entry in result["runs"].items():
                if entry.get("run_ok"):
                    print(
                        f"  {config_name}: hash={entry['hash']} "
                        f"bit_exact={entry['bit_exact']} "
                        f"max_abs_diff={entry['max_abs_diff']:.9g} "
                        f"ns/update={entry['ns_per_update']} "
                        f"bytes={entry['binary_bytes']}"
                    )
                else:
                    print(f"  {config_name}: FAILED")
            for error in result["errors"]:
                print(f"  error: {error}", file=sys.stderr)
            if compiler_failed:
                failed = True

    if not compilers:
        print(
            "audio-flags: no requested compiler was available to compare",
            file=sys.stderr,
        )
        return 1

    cross_compiler: dict[str, object] = {}
    if "gcc" in compilers and "clang" in compilers:
        gcc_ref = compilers["gcc"].get("runs", {}).get(REFERENCE_CONFIG, {})
        clang_ref = compilers["clang"].get("runs", {}).get(REFERENCE_CONFIG, {})
        if gcc_ref.get("run_ok") and clang_ref.get("run_ok"):
            cross = compare_runs(gcc_ref, clang_ref)
            cross["within_tolerance"] = cross["max_abs_diff"] <= args.tolerance
            cross_compiler = {
                "reference_compiler": "gcc",
                "other_compiler": "clang",
                "config": REFERENCE_CONFIG,
                **cross,
            }
            if not cross["within_tolerance"]:
                failed = True
    for compiler in compilers.values():
        for entry in compiler.get("runs", {}).values():
            entry.pop("values", None)
    payload = {
        "schema": 1,
        "generated_at": datetime.datetime.now(datetime.timezone.utc)
        .replace(microsecond=0)
        .isoformat()
        .replace("+00:00", "Z"),
        "command": "tools/compare-audio-flags.py",
        "tolerance": args.tolerance,
        "benchmark_iterations": args.benchmark_iterations,
        "configs": CONFIG_FLAGS,
        "compilers": compilers,
        "cross_compiler": cross_compiler,
        "skipped": skipped,
        "passed": not failed,
    }
    if args.out is not None:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(json.dumps(payload, indent=2) + "\n", encoding="utf-8")
        print(f"audio-flags: results written to {args.out}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
