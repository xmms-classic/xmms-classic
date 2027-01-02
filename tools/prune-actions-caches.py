#!/usr/bin/env python3
"""Prune stale GitHub Actions caches while staying below the repository cap."""

from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
from datetime import datetime, timezone
from pathlib import Path

CCACHE_FAMILY_RE = re.compile(r"^(.*-(?:gcc|clang)-ccache-)")
DEFAULT_MAX_BYTES = 9 * 1024 * 1024 * 1024
MIN_TIMESTAMP = datetime.min.replace(tzinfo=timezone.utc)


class CleanupError(Exception):
    pass


def cache_id(entry: dict) -> str:
    value = entry.get("id")
    if value is None:
        raise CleanupError("cache entry is missing id")
    return str(value)


def cache_key(entry: dict) -> str:
    return str(entry.get("key", ""))


def cache_size(entry: dict) -> int:
    value = entry.get("sizeInBytes", entry.get("size_in_bytes", 0))
    return int(value or 0)


def parse_timestamp(value: object) -> datetime:
    if not isinstance(value, str) or not value:
        return MIN_TIMESTAMP
    text = value.strip()
    if text.endswith("Z"):
        text = text[:-1] + "+00:00"
    try:
        parsed = datetime.fromisoformat(text)
    except ValueError:
        return MIN_TIMESTAMP
    if parsed.tzinfo is None:
        parsed = parsed.replace(tzinfo=timezone.utc)
    return parsed.astimezone(timezone.utc)


def cache_created(entry: dict) -> datetime:
    return parse_timestamp(
        entry.get("createdAt", entry.get("created_at"))
    )


def cache_accessed(entry: dict) -> datetime:
    return parse_timestamp(
        entry.get("lastAccessedAt", entry.get("last_accessed_at"))
    )


def load_input(path: Path) -> list[dict]:
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError) as exc:
        raise CleanupError(f"cannot read cache list {path}: {exc}") from exc
    if not isinstance(data, list):
        raise CleanupError(f"cache list {path} must be a JSON array")
    return data


def gh_command(*args: str, repo: str | None) -> list[str]:
    command = ["gh", *args]
    if repo:
        command.extend(["--repo", repo])
    return command


def run_gh(command: list[str]) -> subprocess.CompletedProcess[str]:
    try:
        return subprocess.run(
            command,
            text=True,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
        )
    except FileNotFoundError as exc:
        raise CleanupError("gh was not found on PATH") from exc


def fetch_caches(repo: str | None) -> list[dict]:
    command = gh_command(
        "cache",
        "list",
        "--json",
        "id,key,ref,sizeInBytes,createdAt,lastAccessedAt",
        "--limit",
        "10000",
        repo=repo,
    )
    result = run_gh(command)
    if result.returncode != 0:
        detail = (result.stderr or result.stdout).strip()
        raise CleanupError(
            "gh cache list failed" + (f": {detail}" if detail else "")
        )
    try:
        data = json.loads(result.stdout or "[]")
    except ValueError as exc:
        raise CleanupError(f"gh cache list returned invalid JSON: {exc}") from exc
    if not isinstance(data, list):
        raise CleanupError("gh cache list did not return a JSON array")
    return data


def plan_cleanup(
    caches: list[dict], *, keep_per_family: int, max_bytes: int
) -> dict:
    by_id: dict[str, dict] = {}
    for entry in caches:
        entry_id = cache_id(entry)
        if entry_id in by_id:
            raise CleanupError(f"duplicate cache id {entry_id}")
        by_id[entry_id] = entry

    delete_reasons: dict[str, str] = {}
    families: dict[str, list[dict]] = {}
    for entry in caches:
        match = CCACHE_FAMILY_RE.match(cache_key(entry))
        if match:
            families.setdefault(match.group(1), []).append(entry)

    for prefix, entries in sorted(families.items()):
        newest_first = sorted(
            entries,
            key=lambda entry: (
                cache_created(entry),
                cache_accessed(entry),
                cache_id(entry),
            ),
            reverse=True,
        )
        for entry in newest_first[keep_per_family:]:
            delete_reasons[cache_id(entry)] = f"stale family {prefix}"

    remaining = [
        entry for entry in caches if cache_id(entry) not in delete_reasons
    ]
    retained_bytes = sum(cache_size(entry) for entry in remaining)
    total_bytes = sum(cache_size(entry) for entry in caches)
    if retained_bytes > max_bytes:
        oldest_first = sorted(
            remaining,
            key=lambda entry: (
                cache_accessed(entry),
                cache_created(entry),
                cache_id(entry),
            ),
        )
        for entry in oldest_first:
            if retained_bytes <= max_bytes:
                break
            entry_id = cache_id(entry)
            delete_reasons[entry_id] = "over repository budget"
            retained_bytes -= cache_size(entry)

    deleted = []
    for entry in caches:
        entry_id = cache_id(entry)
        reason = delete_reasons.get(entry_id)
        if reason is None:
            continue
        deleted.append(
            {
                "id": int(entry_id) if entry_id.isdigit() else entry_id,
                "key": cache_key(entry),
                "sizeBytes": cache_size(entry),
                "reason": reason,
            }
        )
    return {
        "totalBytes": total_bytes,
        "retainedBytes": retained_bytes,
        "reclaimBytes": total_bytes - retained_bytes,
        "deleted": deleted,
        "retained": len(caches) - len(deleted),
        "total": len(caches),
    }


def delete_caches(
    deleted: list[dict], *, repo: str | None
) -> list[str]:
    failures: list[str] = []
    for item in deleted:
        command = gh_command("cache", "delete", str(item["id"]), repo=repo)
        result = run_gh(command)
        if result.returncode != 0:
            detail = (result.stderr or result.stdout).strip()
            failures.append(
                f"{item['id']}: {detail or 'gh cache delete failed'}"
            )
    return failures


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description=(
            "Prune old compiler-cache entries and enforce a bound on total "
            "GitHub Actions cache size."
        )
    )
    parser.add_argument(
        "--input",
        type=Path,
        help="read a JSON cache list instead of calling gh cache list",
    )
    parser.add_argument(
        "--repo",
        help="repository for gh commands (defaults to GH_REPO or the checkout)",
    )
    parser.add_argument(
        "--max-bytes",
        type=int,
        default=DEFAULT_MAX_BYTES,
        help=(
            "maximum retained cache bytes "
            f"(default: {DEFAULT_MAX_BYTES}, 9 GiB)"
        ),
    )
    parser.add_argument(
        "--keep-per-family",
        type=int,
        default=2,
        help="newest compiler-cache entries to keep per prefix (default: 2)",
    )
    parser.add_argument(
        "--dry-run",
        action="store_true",
        help="print the plan without deleting caches",
    )
    parser.add_argument(
        "--json",
        action="store_true",
        help="print the plan as JSON",
    )
    return parser


def main(argv: list[str] | None = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    if args.max_bytes < 0:
        parser.error("--max-bytes must be non-negative")
    if args.keep_per_family < 0:
        parser.error("--keep-per-family must be non-negative")
    repo = args.repo or os.environ.get("GH_REPO") or None
    try:
        if args.input is None:
            caches = fetch_caches(repo)
        else:
            caches = load_input(args.input)
        plan = plan_cleanup(
            caches,
            keep_per_family=args.keep_per_family,
            max_bytes=args.max_bytes,
        )
    except CleanupError as exc:
        print(f"cache-cleanup: {exc}", file=sys.stderr)
        return 2

    failures: list[str] = []
    if not args.dry_run:
        try:
            failures = delete_caches(plan["deleted"], repo=repo)
        except CleanupError as exc:
            print(f"cache-cleanup: {exc}", file=sys.stderr)
            return 2

    if args.json:
        output = dict(plan)
        output["dryRun"] = args.dry_run
        output["failures"] = failures
        print(json.dumps(output, indent=2, sort_keys=True))
    else:
        print(
            "cache-cleanup: "
            f"total={plan['totalBytes']} retained={plan['retainedBytes']} "
            f"reclaim={plan['reclaimBytes']} delete={len(plan['deleted'])}"
        )
        for item in plan["deleted"]:
            print(
                f"cache-cleanup: {'would delete' if args.dry_run else 'delete'} "
                f"id={item['id']} bytes={item['sizeBytes']} "
                f"reason={item['reason']} key={item['key']}"
            )
        for failure in failures:
            print(f"cache-cleanup: delete failed: {failure}", file=sys.stderr)
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
