#!/usr/bin/env python3
"""Compare staged installs and build timings with the phase 0 baseline."""

import argparse
import fnmatch
import json
import os
import statistics
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MANIFEST_DIR = ROOT / "docs" / "inventory" / "manifests"
DEFAULT_EXCEPTIONS = MANIFEST_DIR / "parity-exceptions.json"
DEFAULT_BASELINE = ROOT / "docs" / "measurements" / "build-baseline.json"

# Provisional phase 9 targets from docs/BUILD-MIGRATION.md: maximum ratio of
# the Meson time to the phase 0 time (30% reduction means 0.70).
TARGETS = {
    "configure": 0.70,
    "no_change_build": 0.30,
    "single_source_rebuild": 0.70,
    "single_plugin_rebuild": 0.70,
}
# Phase 0 variance is small for clean builds (stdev 1.3 s of 36 s); allow a
# 15% elapsed-time margin before treating the remaining metrics as material
# regressions. Peak RSS budgets cover cold and incremental builds.
REGRESSION_RATIO = 1.15
MEMORY_BUDGET_KIB = {
    "configure": 131072,
    "clean_build": 262144,
    "no_change_build": 196608,
    "single_source_rebuild": 196608,
    "single_plugin_rebuild": 196608,
    "shared_header_rebuild": 196608,
    "focused_test_build": 131072,
    "focused_test_run": 131072,
}
BASELINE_SECTION = "native"
CURRENT_SECTION = "meson"


class ParityError(Exception):
    pass


def load_json(path):
    try:
        return json.loads(Path(path).read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        raise ParityError(f"cannot read JSON {path}: {exc}") from exc


def normalize(path):
    text = str(path).replace("\\", "/")
    while text.startswith("./"):
        text = text[2:]
    return text.rstrip("/")


def load_manifest(path):
    try:
        lines = Path(path).read_text(encoding="utf-8").splitlines()
    except OSError as exc:
        raise ParityError(f"cannot read manifest {path}: {exc}") from exc
    return {normalize(line.strip()) for line in lines if line.strip()}


def load_stage(root):
    root = Path(root)
    if not root.is_dir():
        raise ParityError(f"stage root is not a directory: {root}")
    paths = set()
    for current, dirs, files in os.walk(root, followlinks=False):
        dirs[:] = [d for d in dirs if not (Path(current) / d).is_symlink()]
        for name in files:
            entry = Path(current) / name
            paths.add(normalize(entry.relative_to(root)))
        for name in dirs:
            entry = Path(current) / name
            if entry.is_symlink():
                paths.add(normalize(entry.relative_to(root)))
    return paths


def validate_exceptions(data):
    exceptions = data.get("exceptions")
    if not isinstance(exceptions, list):
        raise ParityError("exception file has no exceptions list")
    for index, item in enumerate(exceptions):
        if not isinstance(item, dict):
            raise ParityError(f"exception {index} is not an object")
        if item.get("approved") is not True:
            raise ParityError(f"exception {item.get('id', index)} is not explicitly approved")
        if not isinstance(item.get("id"), str) or not item["id"]:
            raise ParityError(f"exception {index} has no id")
        if item.get("operation") not in ("added", "removed"):
            raise ParityError(f"exception {item['id']} has invalid operation")
        if not isinstance(item.get("reason"), str) or not item["reason"].strip():
            raise ParityError(f"exception {item['id']} has no reason")
        patterns = item.get("patterns")
        if not isinstance(patterns, list) or not patterns or not all(
            isinstance(p, str) and p for p in patterns
        ):
            raise ParityError(f"exception {item['id']} has no patterns")
    return exceptions


def find_exception(path, operation, config, exceptions):
    for item in exceptions:
        configs = item.get("configs")
        if configs and config not in configs:
            continue
        if item["operation"] != operation:
            continue
        for pattern in item["patterns"]:
            if fnmatch.fnmatchcase(path, pattern):
                return item
    return None


def validate_benchmark_exceptions(data):
    items = data.get("benchmark_exceptions", [])
    if not isinstance(items, list):
        raise ParityError("benchmark_exceptions must be a list")
    for index, item in enumerate(items):
        if not isinstance(item, dict):
            raise ParityError(f"benchmark exception {index} is not an object")
        if item.get("approved") is not True:
            raise ParityError(
                f"benchmark exception {item.get('id', index)} is not explicitly approved"
            )
        if not isinstance(item.get("id"), str) or not item["id"]:
            raise ParityError(f"benchmark exception {index} has no id")
        if not isinstance(item.get("metric"), str) or not item["metric"]:
            raise ParityError(f"benchmark exception {item['id']} has no metric")
        if not isinstance(item.get("reason"), str) or not item["reason"].strip():
            raise ParityError(f"benchmark exception {item['id']} has no reason")
        max_ratio = item.get("max_ratio")
        if not isinstance(max_ratio, (int, float)) or max_ratio <= 1.0:
            raise ParityError(
                f"benchmark exception {item['id']} has invalid max_ratio"
            )
        configs = item.get("configs")
        if configs is not None and (
            not isinstance(configs, list)
            or not all(isinstance(c, str) and c for c in configs)
        ):
            raise ParityError(f"benchmark exception {item['id']} has invalid configs")
    return items


def find_benchmark_exception(config, metric, ratio, exceptions):
    for item in exceptions:
        if item["metric"] != metric:
            continue
        configs = item.get("configs")
        if configs and config not in configs:
            continue
        if ratio <= float(item["max_ratio"]) + 1e-9:
            return item
    return None


def compare_manifest(config, expected_path, stage_root, exceptions):
    expected = load_manifest(expected_path)
    actual = load_stage(stage_root)
    added = sorted(actual - expected)
    removed = sorted(expected - actual)
    unapproved = []
    approved = []
    for operation, paths in (("added", added), ("removed", removed)):
        for path in paths:
            item = find_exception(path, operation, config, exceptions)
            if item is None:
                unapproved.append((operation, path))
            else:
                approved.append(
                    {"operation": operation, "path": path, "exception": item["id"]}
                )
    return {
        "config": config,
        "expected_manifest": str(expected_path),
        "expected_count": len(expected),
        "staged_count": len(actual),
        "added": added,
        "removed": removed,
        "approved": approved,
        "unapproved": unapproved,
    }


def summarize_runs(runs):
    if isinstance(runs, dict) and "elapsed_seconds" in runs and isinstance(
        runs["elapsed_seconds"], dict
    ):
        elapsed = runs["elapsed_seconds"]
        return {
            "elapsed": elapsed.get("median", elapsed.get("min")),
            "cpu": runs.get("median_cpu_seconds"),
            "rss": runs.get("median_max_rss_kb"),
        }
    if isinstance(runs, dict) and "elapsed_seconds" in runs:
        return {
            "elapsed": runs.get("elapsed_seconds"),
            "cpu": runs.get("cpu_seconds"),
            "rss": runs.get("max_rss_kb"),
        }
    if isinstance(runs, list) and runs:
        elapsed = [r["elapsed_seconds"] for r in runs if "elapsed_seconds" in r]
        cpu = [r["cpu_seconds"] for r in runs if "cpu_seconds" in r]
        rss = [r["max_rss_kb"] for r in runs if "max_rss_kb" in r]
        if not elapsed:
            return {"elapsed": None, "cpu": None, "rss": None}
        return {
            "elapsed": statistics.median(elapsed),
            "cpu": statistics.median(cpu) if cpu else None,
            "rss": statistics.median(rss) if rss else None,
        }
    return {"elapsed": None, "cpu": None, "rss": None}


def collect_metrics(data, section, config):
    block = data.get(section, {}).get(config)
    if not isinstance(block, dict):
        raise ParityError(f"{section}.{config} is missing")
    metrics = {"configure": summarize_runs(block.get("configure"))}
    scenarios = block.get("scenarios", block)
    for name in (
        "clean_build",
        "no_change_build",
        "single_source_rebuild",
        "single_plugin_rebuild",
        "shared_header_rebuild",
        "focused_test_build",
        "focused_test_run",
    ):
        if name == "configure":
            continue
        runs = scenarios.get(name)
        if runs is None and isinstance(block.get("summary"), dict):
            runs = block["summary"].get(name)
        metrics[name] = summarize_runs(runs)
    return metrics


def compare_benchmarks(baseline_path, current_path, configs, benchmark_exceptions):
    baseline = load_json(baseline_path)
    current = load_json(current_path)
    errors = []
    rows = []
    for config in configs:
        base = collect_metrics(baseline, BASELINE_SECTION, config)
        cur = collect_metrics(current, CURRENT_SECTION, config)
        for name in (
            "configure",
            "clean_build",
            "no_change_build",
            "single_source_rebuild",
            "single_plugin_rebuild",
            "shared_header_rebuild",
            "focused_test_build",
            "focused_test_run",
        ):
            base_elapsed = base[name]["elapsed"]
            cur_elapsed = cur[name]["elapsed"]
            if base_elapsed is None or cur_elapsed is None:
                errors.append(
                    f"{config}.{name}: missing elapsed time in baseline or current"
                )
                continue
            ratio = cur_elapsed / base_elapsed
            target = TARGETS.get(name)
            status = "ok"
            exception_id = None
            if target is not None and ratio > target:
                status = "target missed"
                errors.append(
                    f"{config}.{name}: {cur_elapsed:.3f}s is {ratio:.2f}x baseline "
                    f"{base_elapsed:.3f}s (target <= {target:.2f}x)"
                )
            if name not in TARGETS and ratio > REGRESSION_RATIO:
                exception = find_benchmark_exception(
                    config, name, ratio, benchmark_exceptions
                )
                if exception is not None:
                    status = f"approved exception ({exception['id']})"
                    exception_id = exception["id"]
                else:
                    status = "regression"
                    errors.append(
                        f"{config}.{name}: material elapsed regression "
                        f"{ratio:.2f}x baseline ({base_elapsed:.3f}s -> {cur_elapsed:.3f}s)"
                    )
            for metric in ("elapsed", "cpu", "rss"):
                value = cur[name][metric]
                if value is None:
                    continue
                budget = MEMORY_BUDGET_KIB.get(name) if metric == "rss" else None
                if budget is not None and value > budget:
                    status = "memory budget exceeded"
                    errors.append(
                        f"{config}.{name}: peak RSS {value} KiB exceeds budget "
                        f"{budget} KiB"
                    )
            rows.append(
                {
                    "config": config,
                    "metric": name,
                    "baseline_seconds": round(base_elapsed, 3),
                    "current_seconds": round(cur_elapsed, 3),
                    "ratio": round(ratio, 3),
                    "target_ratio": target,
                    "baseline_rss_kib": base[name]["rss"],
                    "current_rss_kib": cur[name]["rss"],
                    "status": status,
                    "exception": exception_id,
                }
            )
    return {"rows": rows, "errors": errors}


def cmd_manifest(args):
    data = load_json(args.exceptions)
    exceptions = validate_exceptions(data)
    configs = [args.config] if args.config != "all" else ["default", "minimal", "release"]
    results = []
    errors = []
    for config in configs:
        stage = getattr(args, "stage_" + config)
        if stage is None:
            if args.config == "all":
                continue
            raise ParityError(f"--stage-{config} is required for config {config}")
        expected = args.manifest or MANIFEST_DIR / f"install-{config}.txt"
        result = compare_manifest(config, expected, stage, exceptions)
        results.append(result)
        for operation, path in result["unapproved"]:
            errors.append(
                f"{config}: unapproved {operation} path {path} "
                f"(no matching exception in {args.exceptions})"
            )
        print(
            f"parity manifest {config}: expected {result['expected_count']}, "
            f"staged {result['staged_count']}, approved differences "
            f"{len(result['approved'])}, unapproved {len(result['unapproved'])}"
        )
        for item in result["approved"]:
            print(
                f"  {item['operation']} {item['path']} "
                f"[{item['exception']}]"
            )
    if args.json_out:
        Path(args.json_out).write_text(
            json.dumps({"manifests": results}, indent=2, sort_keys=False) + "\n",
            encoding="utf-8",
        )
    if errors:
        for message in errors:
            print(f"parity: error: {message}", file=sys.stderr)
        return 1
    print("parity manifest: OK (all differences explicitly approved)")
    return 0


def cmd_benchmarks(args):
    configs = [c.strip() for c in args.configs.split(",") if c.strip()]
    data = load_json(args.exceptions)
    benchmark_exceptions = validate_benchmark_exceptions(data)
    result = compare_benchmarks(
        args.baseline, args.current, configs, benchmark_exceptions
    )
    for row in result["rows"]:
        target = (
            f" target<={row['target_ratio']:.2f}x"
            if row["target_ratio"] is not None
            else ""
        )
        print(
            f"{row['config']:7} {row['metric']:24} "
            f"{row['baseline_seconds']:7.3f}s -> {row['current_seconds']:7.3f}s "
            f"({row['ratio']:.2f}x{target}) {row['status']}"
        )
    if args.json_out:
        Path(args.json_out).write_text(
            json.dumps(result, indent=2, sort_keys=False) + "\n",
            encoding="utf-8",
        )
    if result["errors"]:
        for message in result["errors"]:
            print(f"parity: error: {message}", file=sys.stderr)
        return 1
    print("parity benchmarks: OK (targets met, no material regressions)")
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)

    manifest = sub.add_parser("manifest", help="compare staged Meson installs")
    manifest.add_argument("--config", choices=["default", "minimal", "release", "all"], default="all")
    manifest.add_argument("--stage-default", type=Path)
    manifest.add_argument("--stage-minimal", type=Path)
    manifest.add_argument("--stage-release", type=Path)
    manifest.add_argument("--manifest", type=Path, help="override stored manifest for one config")
    manifest.add_argument("--exceptions", type=Path, default=DEFAULT_EXCEPTIONS)
    manifest.add_argument("--json-out", type=Path)
    manifest.set_defaults(func=cmd_manifest)

    bench = sub.add_parser("benchmarks", help="compare timings with the phase 0 baseline")
    bench.add_argument("--baseline", type=Path, default=DEFAULT_BASELINE)
    bench.add_argument("--current", type=Path, required=True)
    bench.add_argument("--configs", default="default,minimal,release")
    bench.add_argument("--exceptions", type=Path, default=DEFAULT_EXCEPTIONS)
    bench.add_argument("--json-out", type=Path)
    bench.set_defaults(func=cmd_benchmarks)

    args = parser.parse_args()
    try:
        return args.func(args)
    except ParityError as exc:
        print(f"parity: error: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
