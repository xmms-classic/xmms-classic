---
name: implement-spec
description: "Implement the result of /to-spec and /to-tickets in XMMS Classic using parallel subagents and an integration branch."
disable-model-invocation: true
---

Coordinate one integration branch and one PR to `main` for the whole spec.
Delegate as soon as you know which tickets are ready, the constraints they
share and who owns each file. Leave implementation discovery to the subagents.
When reviewing session usage, compare parent context at first delegation
with the 20–40k token target. Delegate earlier when ready. Exceed the target
if a blocker or ownership conflict requires more investigation.

## Assign ready tickets

1. Only the parent writes Beads. Run `bd dolt pull` before tracker work.
   Use `bd show <id> --short` for a summary or the narrowed fields in
   `docs/agents/issue-tracker.md` for ticket IDs, status and blocking edges.
   Read just enough of the spec and acceptance criteria to identify shared
   constraints and file ownership. Check comments only for unresolved decisions.
   If the spec or tickets are missing, stop and ask for them.

   Skip source and test surveys. If ownership is unclear, run
   `graft ask "<question>" --source` once to settle it. Assign one owner per shared
   file or serialize conflicting edits. Don't delay an independent ticket
   while investigating another.

2. Check for an existing integration branch with
   `git branch -r --list 'origin/integration/xmms-classic-*'`. Reuse the
   matching branch or create one from the latest `origin/main`:
   `integration/xmms-classic-<epic-or-batch>`. Worktrees branch from it, not
   from `main`. If a ticket depends on another ticket, start it only after the
   blocker is integrated.

3. Claim each ready ticket with `bd update <id> --claim`. Create a fresh
   branch and worktree under `.worktrees/<slug>` from the integration tip.
   Launch a fresh implementer subagent per ticket in the background. Run up
   to three at once, two for shared tests or integration risks. Respect any
   limit the user sets. Pass the absolute worktree path, branch, integration
   tip, bead ID, pointers to the spec and files, ownership boundaries and
   shared constraints. Omit full documents and diffs. Tell each implementer to:
   - confirm the base and work only in its assigned worktree and branch;
   - read its ticket and acceptance criteria with narrowed `bd --readonly show` fields;
     never write Beads, commit `.beads` files or open a PR;
   - follow `AGENTS.md`, `docs/STANDARDS.md` and `docs/parallel-development.md`;
     use `graft ask "<question>" --source` first for structure, behavior and
     change impact. Finish discovery before editing;
   - work test-first with Meson only, choosing native or pytest scenarios from
     `docs/test-classification.md`; run Python scenarios through the locked uv
     environment and never call global `pytest`. Use `just checks-for-diff` and
     follow `AGENTS.md` for focused checks, `unslop` and Conventional Commits;
   - merge any newer integration tip, rerun affected checks, push to `origin`
     and report branch, commit, changed paths, risks, checks and blockers.
     Follow `docs/agents/verification-reports.md` for evidence.

## Integrate and review

4. As each implementer completes, integrate its work into the integration
   branch. Keep parent review small: read `git diff --stat` first, then only
   targeted risky hunks, and check the reported risk and evidence. Keep the
   diff stat, changed-file list and risk notes for the compact review handoff
   in step 6; the Standards and Spec reviewers audit the complete diff. The
   parent session may merge directly, or use a merger subagent for a complex
   conflict. Resolve conflicts against the current integration state, rerun
   the ticket's focused checks, and push the integration branch. Remove the
   dissolved child worktree and branch after integration. Do not stack child
   PRs on each other.

5. Fill free slots as soon as tickets are ready. Recheck blocking edges after
   each integration and repeat step 3 for newly unblocked work.

6. Once all tickets are complete on the integration branch, run the project's
   `code-review` skill over the integrated diff and address findings. Build its
   compact handoff upfront: reviewed revision, full `git diff --stat`,
   changed-file list, risk hotspots or hunks, and prior findings or clearance
   state. Start a fresh Standards reviewer and a fresh Beads Spec reviewer in
   parallel on the complete diff, and save both session IDs with their axes and
   reviewed revision. Send each fix only to the axis or axes affected by its
   changed hunks, using the same reviewer sessions; record one explicit
   clearance verdict per axis for the final revision. Any edit after clearance
   invalidates stale clearance; affected axes re-clear the new revision while
   unaffected axes keep their recorded clearance and reason. For a lost
   or interrupted session, follow the review skill's recovery steps instead of
   starting another full round. Rebase or merge the latest `origin/main` if
   needed and run combined focused checks.

   Measure review efficiency from session exports, for example with
   `tools/opencode/session_report.py --child`. Compare parent context growth
   after first delegation and across reviewer rounds per axis, plus reviewer
   tool calls and graft use. Target one initial round plus targeted
   affected-axis follow-ups, with parent growth driven by the compact handoff
   rather than raw source and reviewers using graft-first narrow checks. Treat
   new full rounds, fresh reviewer sessions after fixes, or parent growth
   outpacing the handoff as regressions to diagnose before proceeding.

7. Open one PR from the integration branch to `main` using the `pr` skill
   template (summary, evidence, merge danger), listing every bead and its
   commit. Run the title and body through `unslop`. Push Beads comments
   separately with `bd dolt push`; never add `.beads` files to the PR. Wait for
   the required CI gate once, fix failures on the integration branch, and merge
   when green.

8. After merge, post one batch comment linking the integration PR and merge
   commit, close the completed tickets, push Beads state and remove all remaining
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
