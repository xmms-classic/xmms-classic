---
name: to-spec
description: "Turn the current conversation into a spec and publish it to Beads: no interview, just synthesis of what you've already discussed."
disable-model-invocation: true
---

Synthesize the current conversation and codebase understanding into a spec.
Do not interview the user; confirm only the testing seams if they are still
unclear.

## XMMS Classic workflow

- The issue tracker is Beads (`bd`). Run `bd dolt pull` before tracker work.
  Read `docs/agents/issue-tracker.md` and `docs/agents/triage-labels.md` when
  needed, and use `bd dolt push` after publishing.
- Use the project glossary (`GLOSSARY.md`), ADRs, and existing architecture
  docs vocabulary. Use `graft` to understand the current code before writing.
- Publish the spec as a Beads issue. Use an epic for a multi-ticket effort and
  a feature/task for a smaller one. Long bodies can be passed with
  `bd create "..." --body-file - ...`; set dependencies, acceptance criteria,
  and labels with `bd` flags, not hand-edited files.
- Apply the `ready-for-agent` label with `bd tag <id> ready-for-agent` unless
  the user asks for triage first. Do not create `.scratch` spec files or
  markdown TODO trackers.
- Record the chosen testing seams in the spec. Existing test seams are better
  than new ones. For XMMS, tests live under `tests/` (black-box scenarios in
  `tests/pytest/`, native tests elsewhere) and register in `tests/meson.build`
  and `tests/expected-inventory.json`; choose the layer from
  `docs/test-classification.md` and keep pytest scenarios on the locked uv
  environment.

## Spec template

Use this structure in the Beads issue body:

```markdown
## Problem Statement

The problem from the user's perspective.

## Solution

The solution from the user's perspective.

## User Stories

1. As an <actor>, I want a <feature>, so that <benefit>

## Implementation Decisions

The modules, interfaces, behavior, constraints, and decisions that matter.
Do not include stale file paths or code snippets unless a small state/diagram
shape encodes a decision better than prose.

## Testing Decisions

What good behavior looks like, which public seams are tested, and which
existing tests are prior art.

## Out of Scope

What this spec does not cover.

## Further Notes

Constraints, migration notes, or open context.
```

Keep the spec specific to XMMS Classic. Respect Meson-only development and the
approved build/test structure. When done, report the created Beads id and
push tracker changes with `bd dolt push`.
