---
name: code-review
description: Review changes against XMMS standards and the Beads spec.
---

Review the diff between `HEAD` and a fixed point the user supplies:

- Standards: does the code follow this repository's documented standards?
- Spec: does the work implement the originating Beads issue or spec?

Start one fresh Standards reviewer and one fresh Beads Spec reviewer in parallel
for the initial complete diff. Keep each reviewer responsible for its own
findings through fixes and final clearance. Do not merge or rerank findings
across axes. End with total findings per axis and the worst issue in each.

## Compact handoff

Build a compact handoff before delegating so reviewers do not rebuild context
from raw source. Include:

- fixed point and exact reviewed revision (`git rev-parse HEAD`);
- full `git diff --stat <fixed-point>...<revision>` output;
- changed-file list, for example `git diff --name-status <fixed-point>...<revision>`;
- risk hotspots or hunks with paths and line ranges, and the reason each matters
  (ABI or plugin surface, GTK threads, playlist locks, config or skin
  compatibility, tests, docs);
- that axis's prior findings and clearance state: fresh initial review, open
  finding IDs, or cleared revision. Keep the other axis's verdict hidden until
  both initial verdicts exist.

Use this shape, with examples in `docs/agents/reviewer-reuse.md`:

```text
Review <Standards|Spec> on <fixed-point>...<revision> (<short revision>).
Revised revision: <full hash>; fixed point: <full hash>.
Diff stat:
<git diff --stat output>
Changed files:
<git diff --name-status output>
Risk hotspots: <path:range or hunk> - <why it matters>
Prior state: <fresh review | finding IDs and status | cleared at <hash>>
Commands: git diff <fixed-point>...<revision>; git log <fixed-point>..<revision> --oneline.

Inspect the complete diff before reporting. Use graft first for structural
context, then narrow ranges for missing details. Do not re-read whole source
files.
```

## Review scope and context

- Read every changed file and hunk in the complete diff directly. Direct diff
  reading covers changed hunks; the handoff only prioritizes them.
- For structure, behavior, callers or change impact, run
  `graft ask "<question>" --source` (or `graft grep`, `skeleton`, `callers`)
  first. Ask one question per distinct need and trust returned spans.
- After graft, read only narrow ranges around changed lines with Grep context,
  `sed -n`, or Read offsets. Do not re-read all raw source or unrelated files.
- For docs, new, unindexed or missing paths, fall back to targeted Grep or
  range reads. If a moved path disappeared, use `graft grep` to locate it
  before reading.

## Reviewer sessions, revisions and clearance

Record each reviewer session ID with its axis, exact reviewed revision, request
type, and verdict or finding IDs. Clearance is one explicit verdict per axis,
tied to the exact revision it covers.

1. Initial review: start two fresh subagents in parallel, one per axis, on the
   complete diff and commit list, using the compact handoff. Do not reuse an
   unrelated session or let one axis see the other's verdict first. Save both
   session IDs, axes, and reviewed revision.
2. Fix rounds: after a fix, re-run only the axis or axes affected by the
   changed hunks, meaning their findings or acceptance criteria are touched.
   Send the same reviewer sessions the previous and new revisions,
   `git diff <previous>..<new>`, the updated handoff, and prior findings and
   clearance state. Ask each reviewer to resolve only its own findings and
   report new regressions on its axis. Do not re-run an unaffected axis.
3. Final clearance: obtain one explicit clearance or remaining-findings verdict
   per axis from its existing session on the exact revision it covers. Any edit
   after clearance makes that clearance stale; the affected axis must re-clear
   on the final revision. If both axes are affected, both re-clear. Record each
   axis's cleared revision and why an unaffected axis did not re-review.

Do not start another full initial review when a fix lands. A fresh full round
loses earlier findings and duplicates work.

### Lost or interrupted reviewer session

Recover the existing axis before starting anything new:

- If the session was interrupted, resume the same session when supported. Treat
  partial output as in-progress findings, not clearance.
- Look up the saved session ID with `opencode session list` and export its
  transcript with `opencode session export <id> --sanitize` (or the saved local
  export) to recover its findings, verdict, and reviewed revision.
- If the session is genuinely unavailable, start one clearly named recovery
  session for that axis only, seeded with the compact handoff, its earlier
  findings and verdict history, reviewed revision, and current diff. Continue
  from unresolved findings; do not rerun the other axis or restart a full
  initial round. Record that it is a recovery session.
- Start a fresh full initial round only when evidence shows the prior findings
  or verdict cannot be trusted, or scope changed substantially. Record that
  evidence and why recovery was insufficient. Never silently replace earlier
  findings to clear them.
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

Point the Standards reviewer at the relevant repository documents:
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
- Tests follow `docs/TESTING.md` and `docs/test-classification.md`: focused
  `just test`, inventory coverage and exact case/skip policy, native versus
  pytest classification kept current, pytest scenarios only through the locked
  uv environment (no global pytest or hand-edited `uv.lock`), non-default test
  targets with explicit `depends:`, no binary fixtures, deterministic offline
  behavior, documented skips, and no wall-clock assertions in registered tests.
- File-length/comment-ratio guards and `just lint` evidence are present.
- No credentials, personal paths, uploaded reports, or `.beads` files in the
  diff.

## Subagent briefs

Initial Standards prompt: include the compact handoff, diff command, commit
list, standards file list, and smell baseline. Ask for per-file or hunk
violations citing the standard, plus judgement-call smells, skipping anything
tooling enforces. Require complete diff inspection, graft-first structural
checks, narrow ranges, and fallback for docs, new or missing paths. Under 400
words.

Initial Spec prompt: include the compact handoff, diff command, commit list,
and Beads spec/acceptance criteria. Ask for missing or partial requirements,
scope creep, and wrong implementations that look complete. Quote the spec line
for each finding. Apply the same context rules as Standards. Under 400 words.

Follow-up prompt to the same session: name the reviewer axis, previous reviewed
revision, new revision, relevant changed hunks, and updated handoff. Copy only
the findings assigned to that axis and ask for resolution status plus any new
axis finding. Do not send an unaffected axis.

Final clearance prompt to the same session: give the final revision, point to
the full diff and relevant changed hunks with context, list all earlier findings
for the axis, and ask for explicit clearance or remaining findings on that exact
revision.

The clean and fix walkthroughs, including compact handoff and recovery
examples, are in `docs/agents/reviewer-reuse.md`.
