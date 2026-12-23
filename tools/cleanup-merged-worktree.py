#!/usr/bin/env python3
"""Remove a merged branch's worktree, local/remote branch and linked beads."""

from __future__ import annotations

import argparse
import shutil
import subprocess
import sys
from dataclasses import dataclass
from pathlib import Path


class CleanupError(Exception):
    pass


def git(*args: str, check: bool = True) -> subprocess.CompletedProcess[str]:
    try:
        result = subprocess.run(
            ["git", *args],
            text=True,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
        )
    except FileNotFoundError as error:
        raise CleanupError("git was not found on PATH") from error
    if check and result.returncode != 0:
        detail = (result.stderr or result.stdout).strip()
        message = f"git {' '.join(args)} failed"
        raise CleanupError(f"{message}: {detail}" if detail else message)
    return result


def ref_exists(ref: str) -> bool:
    return git("rev-parse", "--verify", "--quiet", ref, check=False).returncode == 0


def resolve_target(target: str) -> str:
    result = git(
        "rev-parse", "--verify", "--quiet", f"{target}^{{commit}}", check=False
    )
    if result.returncode != 0:
        raise CleanupError(f"target ref {target!r} does not resolve to a commit")
    return result.stdout.strip()


def is_ancestor(rev: str, target_sha: str) -> bool:
    result = git(
        "merge-base", "--is-ancestor", rev, target_sha, check=False
    )
    if result.returncode == 0:
        return True
    if result.returncode == 1:
        return False
    detail = (result.stderr or result.stdout).strip()
    raise CleanupError(
        f"cannot check whether {rev} is merged into {target_sha[:12]}"
        + (f": {detail}" if detail else "")
    )


@dataclass
class Worktree:
    path: Path
    branch: str | None
    is_main: bool


def list_worktrees() -> list[Worktree]:
    output = git("worktree", "list", "--porcelain").stdout
    entries: list[Worktree] = []
    for block in output.strip().split("\n\n"):
        if not block.strip():
            continue
        fields: dict[str, str] = {}
        for line in block.splitlines():
            key, _, value = line.partition(" ")
            fields[key] = value
        if "worktree" not in fields:
            continue
        entries.append(
            Worktree(
                path=Path(fields["worktree"]).resolve(),
                branch=fields.get("branch"),
                is_main=not entries,
            )
        )
    return entries


def local_branch_exists(branch: str) -> bool:
    return ref_exists(f"refs/heads/{branch}")


def remote_origin_exists() -> bool:
    return git("remote", "get-url", "origin", check=False).returncode == 0


def remote_branch_sha(branch: str) -> str | None:
    result = git(
        "ls-remote", "--heads", "origin", f"refs/heads/{branch}", check=False
    )
    if result.returncode != 0:
        detail = (result.stderr or result.stdout).strip()
        raise CleanupError(
            f"cannot query origin for branch {branch!r}"
            + (f": {detail}" if detail else "")
        )
    expected = f"refs/heads/{branch}"
    for line in result.stdout.splitlines():
        sha, _, ref = line.partition("\t")
        if ref == expected:
            return sha
    return None


def bead_reason(
    branch: str, target: str, target_sha: str, pr: str | None
) -> str:
    reason = (
        f"Post-merge cleanup for branch {branch} merged into {target} "
        f"({target_sha[:12]}): worktree removed and local branch deleted"
    )
    if pr:
        reason += f"; {pr}"
    return reason


def main() -> int:
    parser = argparse.ArgumentParser(
        description=(
            "Remove a merged branch's linked worktree, delete its local and "
            "origin branch, and close linked Beads after a successful cleanup."
        )
    )
    parser.add_argument(
        "--dry-run",
        action="store_true",
        help="print the cleanup plan without changing anything",
    )
    parser.add_argument(
        "--target",
        default="origin/main",
        help="branch or ref the task branch must be merged into (default: origin/main)",
    )
    parser.add_argument(
        "--force",
        action="store_true",
        help="allow unmerged branches and force worktree removal",
    )
    parser.add_argument(
        "--no-remote",
        action="store_true",
        help="leave the branch on origin untouched",
    )
    parser.add_argument(
        "--bead",
        action="append",
        default=[],
        metavar="ID",
        help="Beads issue to close after cleanup (repeatable)",
    )
    parser.add_argument(
        "--pr",
        default=None,
        metavar="REF",
        help="PR reference to include in the bead close reason",
    )
    parser.add_argument("branch", help="branch name to clean up")
    args = parser.parse_args()

    branch = args.branch
    try:
        if not branch or branch.startswith("-"):
            raise CleanupError(f"invalid branch name {branch!r}")
        if git("check-ref-format", "--branch", branch, check=False).returncode != 0:
            raise CleanupError(f"invalid branch name {branch!r}")

        target_sha = resolve_target(args.target)

        worktrees = list_worktrees()
        matching = [
            wt for wt in worktrees if wt.branch == f"refs/heads/{branch}"
        ]
        main_matches = [wt for wt in matching if wt.is_main]
        if main_matches:
            raise CleanupError(
                f"branch {branch!r} is checked out in the main worktree "
                f"{main_matches[0].path}; refusing to remove it"
            )
        linked = [wt for wt in matching if not wt.is_main]
        present_worktrees = [wt for wt in linked if wt.path.exists()]
        stale_worktrees = [wt for wt in linked if not wt.path.exists()]

        has_local = local_branch_exists(branch)
        if has_local and not args.force:
            if not is_ancestor(f"refs/heads/{branch}", target_sha):
                raise CleanupError(
                    f"local branch {branch!r} is not merged into "
                    f"{args.target}; refusing to delete it without --force"
                )

        remote_sha: str | None = None
        remote_note = ""
        if args.no_remote:
            remote_note = "skipped (--no-remote)"
        elif not remote_origin_exists():
            remote_note = "skipped (no origin remote)"
        else:
            remote_sha = remote_branch_sha(branch)
            if remote_sha is None:
                remote_note = "absent on origin"
            elif not args.force:
                try:
                    merged = is_ancestor(remote_sha, target_sha)
                except CleanupError as error:
                    raise CleanupError(
                        f"remote branch {branch!r} at {remote_sha[:12]} cannot "
                        f"be verified as merged into {args.target} "
                        f"({error}); use --force to delete it"
                    ) from error
                if not merged:
                    raise CleanupError(
                        f"remote branch origin/{branch} at {remote_sha[:12]} "
                        f"is not merged into {args.target}; refusing to delete "
                        "it without --force"
                    )

        reason = bead_reason(branch, args.target, target_sha, args.pr)

        if not args.dry_run and args.bead:
            if shutil.which("bd") is None:
                raise CleanupError(
                    "bd was not found on PATH; cannot close requested beads"
                )

        print(f"branch: {branch}")
        print(f"target: {args.target} ({target_sha[:12]})")
        for wt in present_worktrees:
            verb = "would remove" if args.dry_run else "removing"
            print(f"worktree: {verb} {wt.path}")
        for wt in stale_worktrees:
            verb = "would prune" if args.dry_run else "pruning"
            print(f"worktree: {verb} missing {wt.path}")
        if has_local:
            flag = "-D" if args.force else "-d"
            verb = "would delete" if args.dry_run else "deleting"
            print(f"local branch: {verb} {branch} (git branch {flag})")
        else:
            print(f"local branch: {branch} is absent")
        if args.no_remote or not remote_origin_exists():
            print(f"remote branch: {remote_note}")
        elif remote_sha is not None:
            verb = "would delete" if args.dry_run else "deleting"
            print(f"remote branch: {verb} origin/{branch}")
        else:
            print(f"remote branch: origin/{branch} is absent")
        if args.bead:
            verb = "would close" if args.dry_run else "closing"
            for bead in args.bead:
                print(f"bead: {verb} {bead}")
        else:
            print("beads: none supplied; skipping")

        if args.dry_run:
            print("dry run: no changes made")
            return 0

        for wt in present_worktrees:
            remove_args = ["worktree", "remove"]
            if args.force:
                remove_args.append("--force")
            remove_args.append(str(wt.path))
            git(*remove_args)
            print(f"removed worktree {wt.path}")

        if stale_worktrees:
            git("worktree", "prune")
            remaining = {
                wt.path for wt in list_worktrees() if wt.branch == f"refs/heads/{branch}"
            }
            still_present = [
                wt.path for wt in stale_worktrees if wt.path in remaining
            ]
            if still_present:
                raise CleanupError(
                    "stale worktree records remain: "
                    + ", ".join(str(path) for path in still_present)
                )
            for wt in stale_worktrees:
                print(f"pruned missing worktree record {wt.path}")

        if has_local:
            flag = "-D" if args.force else "-d"
            git("branch", flag, branch)
            print(f"deleted local branch {branch}")

        if remote_sha is not None:
            git("push", "origin", "--delete", branch)
            print(f"deleted remote branch origin/{branch}")

        if args.bead:
            for bead in args.bead:
                try:
                    result = subprocess.run(
                        ["bd", "close", bead, "--reason", reason],
                        text=True,
                        stdout=subprocess.PIPE,
                        stderr=subprocess.PIPE,
                    )
                except FileNotFoundError as error:
                    raise CleanupError(
                        f"bd was not found on PATH while closing {bead}"
                    ) from error
                if result.returncode != 0:
                    detail = (result.stderr or result.stdout).strip()
                    message = f"bd close {bead} failed"
                    raise CleanupError(
                        f"{message}: {detail}" if detail else message
                    )
                print(f"closed bead {bead}")

        print(f"cleanup complete for {branch}")
        return 0
    except CleanupError as error:
        print(f"error: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
