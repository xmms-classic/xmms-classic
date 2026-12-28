---
name: implement-spec
description: "Implement the result of /to-spec and /to-tickets in XMMS Classic using parallel subagents and an integration branch."
disable-model-invocation: true
---

You have been provided a spec with tickets. In XMMS Classic the durable tracker
is Beads (`bd`). Read tickets with the narrowed `bd show` pattern in
`docs/agents/issue-tracker.md` and load only the fields the work needs. If no
spec or ticket set exists, stop and ask the user to provide it (or use the
project's Beads workflow to create it).

The goal is the entire spec implemented on a single integration branch, with
every ticket resolved the way Beads closes work. For a batch of related tasks,
the target is one integration PR to `main`, not one PR per ticket, so full CI
runs once for the integrated result.

The tickets are not a list of steps. They are a task graph with blocking
relationships. There is always a frontier of tickets whose blockers are closed.

## XMMS Classic rules

- Work in fresh Git worktrees under the main checkout's `.worktrees/<slug>`
  directory. One branch and worktree per implementer subagent.
- The project is Meson-only. Do not restore or maintain Autotools
  compatibility.
- Follow `AGENTS.md`, `docs/STANDARDS.md`, and `docs/parallel-development.md`.
  Use `graft` for architecture questions and `graft ask`/`grep` rather than
  crawling the tree.
- Parent session owns Beads: run `bd dolt pull` before tracker work, claim
  tickets with `bd update <id> --claim`, add comments with `bd comment`, close
  with `bd close`, and run `bd dolt push` after tracker changes. Child
  subagents must not mutate Beads or commit `.beads` files.
- Default to three active implementer subagents at a time, matching the
  repository's three-worktree parallel target. Lower to two when tickets share
  files, tests, or other integration hotspots, and allow the user to override
  the limit. Launch the next implementer whenever a slot frees. Subagents run
  in the background where the harness supports it.
- Keep commits conventional and run written text through `unslop` before
  committing or posting.
- Every ticket gets focused local checks chosen by `just checks-for-diff`:
  `just test <name>` or `just smoke` for player code, standalone tests for
  agent tooling, and proofreading plus the encoding guard for docs. Full CI
  belongs to the integration PR unless the user asks for an earlier run. Verification
  reports separate tested revision, local commands and results, skipped tools
  with reasons, and pinned CI image, run, and job evidence; see
  `docs/agents/verification-reports.md`.

## Steps

1. Read the spec and ticket graph from Beads. Inspect dependencies, comments,
   acceptance criteria, and overlapping files. Order dependent work correctly
   and keep unrelated work out of this integration batch.

2. Check for an existing integration branch with
   `git branch -r --list 'origin/integration/xmms-classic-*'`. Reuse the
   matching branch or create one from the latest `origin/main`:
   `integration/xmms-classic-<epic-or-batch>`. Worktrees branch from it, not
   from `main`. If a ticket depends on another ticket, start it only after the
   blocker is integrated.

3. Use a fresh implementer subagent for each ready frontier ticket. Create its
   worktree from the integration branch. Prompt it with context pointers to
   the bead (`bd show <id>`), spec, and relevant files rather than duplicating
   the whole spec. Tell it to:
   - work only in its assigned worktree and branch;
   - confirm the worktree is based on the current integration branch tip,
     resetting its branch onto it before starting if needed;
   - build the ticket test-first with focused tests (the `tdd` skill is
     available when useful);
   - not touch Beads, other worktrees, or the main checkout;
   - not open a PR to `main`; push its branch to `origin` and report branch,
     commit, a summary of changed paths and risk, checks, conflicts, and
     blockers instead of whole files or full diffs;
   - merge the current integration branch tip into its branch before reporting
     done when that branch has advanced.

4. As each implementer completes, integrate its work into the integration
   branch. Keep parent review small: read `git diff --stat` first, then only
   targeted risky hunks, and check the reported risk and evidence; the
   Standards and Spec reviewers in step 6 audit the complete diff. The parent
   session may merge directly, or use a merger subagent for a complex
   conflict. Resolve conflicts against the current integration state, rerun
   the ticket's focused checks, and push the integration branch. Remove the
   dissolved child worktree and branch after integration. Do not stack child
   PRs on each other.

5. When the integration branch advances and changes the frontier, launch more
   implementer subagents for the newly ready tickets, still respecting the
   concurrency limit. Example prompt shape:
   `Implement bead xmms-classic-<id> in worktree <absolute path> on branch
   <branch>, based on <integration branch>. Read the bead with bd show, follow
   AGENTS.md, work Meson-only, run focused tests, commit conventionally, push
   your branch, and report commit, summarized changed paths and risks, checks,
   and blockers. Do not edit Beads or open a PR to main.`

6. Once all tickets are complete on the integration branch, run the project's
   `code-review` skill over the integrated diff and address findings. Start a
   fresh Standards reviewer and a fresh Beads Spec reviewer in parallel to
   audit the complete diff, and save both session IDs with their axes and
   reviewed revision.
   Send each fix and its changed hunks to the same reviewer sessions with enough
   context to check interactions; obtain one final clearance per axis on the last
   revision. Any edit after clearance invalidates stale clearance. Follow the
   review skill's recovery steps for a lost session instead of silently
   starting another full round. Rebase or merge the latest `origin/main` if
   needed and run combined focused checks.

7. Open one PR from the integration branch to `main` using the `pr` skill
   template (summary, evidence, merge danger), listing every bead and its
   commit. Run the title and body through `unslop`. Push Beads comments
   separately with `bd dolt push`; never add `.beads` files to the PR. Wait for
   the required CI gate once, fix failures on the integration branch, and merge
   when green.

8. After merge, close every ticket in Beads with a comment linking the
   integration PR and merge commit, push Beads state, and remove all remaining
   implementer worktrees and batch branches. Use
   `python3 tools/cleanup-merged-worktree.py --bead <id> <branch>` (preview
   with `--dry-run`) per merged branch to remove its worktree, delete local and
   origin branches, and close the linked bead; pass `--pr <ref>` to include the
   PR in the close reason.

## If PRs were already opened to main

If separate PRs already exist for the batch, complete them one by one: merge
the first green PR, rebase the next branch onto the latest `origin/main` so
stacked commits drop out, resolve conflicts, rerun focused tests, push with
`git push --force-with-lease`, wait for required checks, and merge. Do not
rewrite another person's branch without coordination.
