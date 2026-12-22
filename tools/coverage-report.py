#!/usr/bin/env python3
"""Generate per-component and aggregate gcovr coverage reports.

Each report directory contains HTML details, Cobertura XML, gcovr JSON and
a text summary. The summary table also goes to summary.json/summary.txt at
the report root so CI and reviewers can compare line and branch coverage.
"""
from __future__ import annotations

import argparse
import json
import shutil
import subprocess
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

COMPONENTS = (
    "libxmms",
    "xmms",
    "prefs",
    "Output",
    "Input",
    "Effect",
    "General",
    "Visualization",
    "vis",
    "wmxmms",
    "tests",
)
AGGREGATE_COMPONENTS = tuple(name for name in COMPONENTS if name != "tests")


class ReportError(Exception):
    pass


def find_gcovr(requested: str) -> str:
    found = shutil.which(requested)
    if found is None and Path(requested).is_file():
        return str(Path(requested).resolve())
    if found is None:
        raise ReportError(
            f"gcovr was not found ('{requested}'); install gcovr "
            "(Ubuntu: sudo apt install gcovr) or add it to PATH"
        )
    return found


def parse_cobertura(path: Path) -> dict[str, float | int]:
    try:
        root = ET.parse(path).getroot()
    except (OSError, ET.ParseError) as exc:
        raise ReportError(f"cannot parse Cobertura report {path}: {exc}") from exc
    attributes = root.attrib

    def number(name: str, default: float = 0.0) -> float:
        try:
            return float(attributes.get(name, default))
        except ValueError as exc:
            raise ReportError(f"invalid {name} in {path}: {exc}") from exc

    return {
        "line_rate": number("line-rate"),
        "branch_rate": number("branch-rate"),
        "lines_valid": int(number("lines-valid")),
        "lines_covered": int(number("lines-covered")),
        "branches_valid": int(number("branches-valid")),
        "branches_covered": int(number("branches-covered")),
    }


def write_report(
    gcovr: str,
    source_root: Path,
    build_dir: Path,
    output_root: Path,
    report_dir: Path,
    filters: list[str],
    command_log: list[list[str]],
) -> dict[str, float | int]:
    report_dir.mkdir(parents=True, exist_ok=True)
    html_path = report_dir / "index.html"
    xml_path = report_dir / "coverage.xml"
    json_path = report_dir / "coverage.json"
    command = [
        gcovr,
        "--root",
        str(source_root),
        "--object-directory",
        str(build_dir),
    ]
    for path_filter in filters:
        command.extend(["--filter", path_filter])
    command.extend(
        [
            "--html-details",
            str(html_path),
            "--cobertura",
            str(xml_path),
            "--json",
            str(json_path),
        ]
    )
    command_log.append(command)
    completed = subprocess.run(command, cwd=source_root)
    if completed.returncode != 0:
        raise ReportError(
            f"gcovr failed for {', '.join(filters)} (exit {completed.returncode})"
        )
    for output in (html_path, xml_path, json_path):
        if not output.is_file():
            raise ReportError(f"gcovr did not write {output}")
    metrics = parse_cobertura(xml_path)
    metrics.update(
        {
            "html": str(html_path.relative_to(output_root)),
            "cobertura": str(xml_path.relative_to(output_root)),
            "json": str(json_path.relative_to(output_root)),
        }
    )
    return metrics


def summary_table(aggregate: dict, components: dict) -> str:
    lines = [
        f"{'component':<16} {'lines':>7} {'branches':>9}",
        f"{'-' * 16} {'-' * 7} {'-' * 9}",
        (
            f"{'aggregate':<16} {aggregate['line_rate'] * 100:6.1f}% "
            f"{aggregate['branch_rate'] * 100:8.1f}%"
        ),
    ]
    for name in COMPONENTS:
        entry = components[name]
        lines.append(
            f"{name:<16} {entry['line_rate'] * 100:6.1f}% "
            f"{entry['branch_rate'] * 100:8.1f}%"
        )
    return "\n".join(lines) + "\n"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", type=Path, default=Path("."), help="source root")
    parser.add_argument(
        "--build-dir", type=Path, required=True, help="Meson coverage build directory"
    )
    parser.add_argument(
        "--output-dir", type=Path, required=True, help="report output directory"
    )
    parser.add_argument(
        "--gcovr", default="gcovr", help="gcovr executable or path (default: gcovr)"
    )
    args = parser.parse_args()
    source_root = args.root.resolve()
    build_dir = args.build_dir.resolve()
    output_dir = args.output_dir.resolve()
    try:
        gcovr = find_gcovr(args.gcovr)
        if not (source_root / "meson.build").is_file():
            raise ReportError(f"{source_root} does not look like the source root")
        if not build_dir.is_dir():
            raise ReportError(f"coverage build directory {build_dir} does not exist")
        if output_dir.exists():
            shutil.rmtree(output_dir)
        output_dir.mkdir(parents=True)
        commands: list[list[str]] = []
        components: dict[str, dict] = {}
        for name in COMPONENTS:
            components[name] = write_report(
                gcovr,
                source_root,
                build_dir,
                output_dir,
                output_dir / "components" / name,
                [f"{name}/"],
                commands,
            )
        aggregate = write_report(
            gcovr,
            source_root,
            build_dir,
            output_dir,
            output_dir / "aggregate",
            [f"{name}/" for name in AGGREGATE_COMPONENTS],
            commands,
        )
        summary = {
            "schema": 1,
            "aggregate_components": list(AGGREGATE_COMPONENTS),
            "components": components,
            "aggregate": aggregate,
        }
        (output_dir / "summary.json").write_text(
            json.dumps(summary, indent=2) + "\n", encoding="utf-8"
        )
        table = summary_table(aggregate, components)
        (output_dir / "summary.txt").write_text(table, encoding="utf-8")
        sys.stdout.write(table)
        print(f"coverage-report: reports written under {output_dir}")
        return 0
    except ReportError as exc:
        print(f"coverage-report: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
