---
name: code-review
description: "Review XMMS Classic changes since a fixed point on two axes: Standards and Beads Spec."
---

Review the diff between `HEAD` and a fixed point the user supplies:

- Standards: does the code follow this repository's documented standards?
- Spec: does the work implement the originating Beads issue or spec?

Start one fresh Standards reviewer and one fresh Beads Spec reviewer in parallel
for the initial diff. Keep each reviewer responsible for its own findings through
fixes and final clearance. Do not merge or rerank findings across axes. End with
total findings per axis and the worst issue in each.

## Reviewer sessions and revisions

Record each reviewer session ID with its axis and the exact revision it reviewed
(`git rev-parse HEAD`), for example in the review summary or task notes.

1. Initial review: start two fresh subagents in parallel, one for each axis, on
   `git diff <fixed-point>...<revision>` and `git log <fixed-point>..<revision> --oneline`.
   Do not reuse an unrelated session or let one axis see the other's verdict
   first. Save both session IDs, axes, and reviewed revision.
2. Fix rounds: send the relevant findings and changed hunks to the same reviewer
   sessions. Include the previous reviewed revision, the new revision, the diff
   between them, and enough surrounding context to check interactions with the
   rest of the changes. Ask each reviewer to resolve only its own findings and
   report new regressions on its axis. Record the new revision and request.
3. Final clearance: after the last fix, send the changed hunks and the full diff
   to each existing reviewer session and ask for explicit clearance or remaining
   findings for that axis on the exact final revision. Keep one clearance per
   axis on that revision. Any subsequent edit or commit invalidates stale
   clearance; send the new diff to the same reviewer sessions and get clearance
   for the new revision.

Do not start another full initial review when a fix lands. A fresh full round
loses earlier findings and duplicates work.

### Lost reviewer session

Try to recover before creating anything new:

- Look up the saved session ID with `opencode session list` and export its
  transcript with `opencode session export <id> --sanitize` (or the saved local
  export) to recover its findings, verdict, and reviewed revision.
- If the session is genuinely unavailable, start one clearly named recovery
  session for that axis, seeded with the previous request, findings, reviewed
  revision, and current diff. Continue from unresolved findings only. Record
  that it is a recovery session and keep the earlier verdict history; never
  silently start another full initial round.
- If the needed context cannot be recovered, stop and report the gap to the
  user instead of pretending a fresh round clears it.

## Fixed point and spec

- If the user gives a fixed point, use `git diff <fixed-point>...HEAD` and
  `git log <fixed-point>..HEAD --oneline`. For an integration branch, use
  `origin/main` unless told otherwise. Ask if no fixed point is supplied.
- Find the spec from commit/PR references to Beads ids
  (`xmms-classic-...`) via `bd show <id> --json`, or from a path the user
  supplied. If no spec exists, skip the Spec subagent and say so.
- Beads comments and acceptance criteria are part of the spec. Never edit
  Beads during review; report findings only.

## Standards sources

Search and include the relevant repository documents in the Standards prompt:
`AGENTS.md`, `docs/STANDARDS.md`, `docs/architecture/`, `docs/TESTING.md`,
`docs/BUILDING.md`, `docs/PACKAGING.md`, and `docs/diagnostics.md`. Apply the
standard judgement-call smell baseline (Mysterious Name, Duplicated Code,
Feature Envy, Data Clumps, Primitive Obsession, Repeated Switches, Shotgun
Surgery, Divergent Change, Speculative Generality, Message Chains, Middle
Man, Refused Bequest); a documented repo standard always wins and baseline
smells are not hard violations.

XMMS-specific checks the Standards subagent should verify when applicable:

- Conventional commits, no direct changes to `main`, no Autotools work.
- Public ABI/plugin vtable/symbol/config/skin compatibility preserved.
- GTK work stays off background threads; playlist locks are not held across
  slow I/O.
- Tests follow `docs/TESTING.md`: focused `just test`, inventory coverage,
  no binary fixtures, deterministic offline behavior, documented skips, and
  no wall-clock assertions in registered tests.
- File-length/comment-ratio guards and `just lint` evidence are present.
- No credentials, personal paths, uploaded reports, or `.beads` files in the
  diff.

## Subagent briefs

Initial Standards prompt: include diff command, commit list, standards file
list, and smell baseline. Ask for per-file/hunk violations citing the standard,
plus judgement-call smells, skipping anything tooling enforces. Under 400 words.

Initial Spec prompt: include diff command, commit list, and Beads spec/acceptance
criteria. Ask for missing or partial requirements, scope creep, and wrong
implementations that look complete. Quote the spec line for each finding.
Under 400 words.

Follow-up prompt to the same session: name the reviewer axis and previous
reviewed revision, give the new revision and relevant changed hunks, copy only
the findings assigned to that axis, and ask for resolution status plus any new
axis finding.

Final clearance prompt to the same session: give the final revision and full
diff (or relevant hunks plus context), list all earlier findings for the axis,
and ask for explicit clearance or remaining findings on that exact revision.

The clean/fix walkthrough with recorded session IDs and requests is in
`docs/agents/reviewer-reuse.md`.
