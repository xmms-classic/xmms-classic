---
name: code-review
description: "Review XMMS Classic changes since a fixed point on two axes: Standards and Beads Spec."
---

Review the diff between `HEAD` and a fixed point the user supplies:

- Standards: does the code follow this repository's documented standards?
- Spec: does the work implement the originating Beads issue or spec?

Run both axes as parallel subagents with fresh context, then report them side
by side under `## Standards` and `## Spec`. Do not merge or rerank findings
across axes. End with total findings per axis and the worst issue in each.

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
  no binary fixtures, deterministic offline behavior, documented skips.
- File-length/comment-ratio guards and `just lint` evidence are present.
- No credentials, personal paths, uploaded reports, or `.beads` files in the
  diff.

## Subagent briefs

Standards prompt: include diff command, commit list, standards file list, and
smell baseline. Ask for per-file/hunk violations citing the standard, plus
judgement-call smells, skipping anything tooling enforces. Under 400 words.

Spec prompt: include diff command, commit list, and Beads spec/acceptance
criteria. Ask for missing or partial requirements, scope creep, and wrong
implementations that look complete. Quote the spec line for each finding.
Under 400 words.
