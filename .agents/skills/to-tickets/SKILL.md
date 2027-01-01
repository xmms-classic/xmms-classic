---
name: to-tickets
description: "Break a plan or spec into Beads tickets with native blocking links for parallel XMMS Classic implementation."
disable-model-invocation: true
---

Break a plan, spec, or conversation into a set of tracer-bullet tickets in
Beads. Each ticket is a narrow vertical slice, declares its blocking edges,
and is small enough for one fresh implementer context window.

## Process

1. Read the source context. Fetch any referenced Bead with `bd show <id>
   --json` and read its body, acceptance criteria, labels, and comments. Use
   `graft` when you need codebase context; use `GLOSSARY.md` vocabulary and
   respect ADRs.
2. Look for prefactoring that would make implementation easier. Do it first
   or make it a ticket that blocks the dependent work.
3. Draft vertical slices. Each slice should deliver end-to-end behavior that
   is demoable or verifiable on its own. Include tests in the slice, not in a
   separate horizontal ticket. Avoid choosing file paths or code snippets that
   will go stale.
4. Give each ticket explicit blocking edges. A ticket with no blockers can
   start immediately. Use native Beads dependencies:
   - `bd dep add <blocked-ticket> <blocker-ticket>` or
   - `bd dep <blocker-ticket> --blocks <blocked-ticket>`.
   For a wide mechanical refactor, use expand-migrate-contract slices and
   keep each batch green; use one integration branch when a final integrate
   and verify ticket is needed.
5. Present the proposed breakdown to the user in numbered order with title,
   blocked-by links, and the end-to-end behavior delivered. Ask whether the
   granularity and blocking edges are right, iterate until approved, and only
   then publish.
6. Publish the tickets to Beads from the parent session after `bd dolt pull`.
   Create blockers before blocked tickets so dependencies reference real ids.
   Use `bd create ... --parent <spec-id> --type task --priority ...` for each
   child, set the description to "What to build", put acceptance criteria in
   `--acceptance`, tag it `ready-for-agent`, and link blockers with `bd dep`.
   Do not close or modify the parent spec issue. Run `bd dolt push` when done.

## XMMS constraints

- Tracker state is Dolt-backed: only the parent session mutates Beads; child
  implementers receive ticket ids and work from `bd show`.
- The repository is Meson-only. Do not create Autotools-related work.
- Prefer tickets that can pass focused `just test <name>` checks; note whether
  the work is native or a pytest scenario under `tests/pytest/` per
  `docs/test-classification.md` (locked uv environment, never global pytest)
  and test-only targets need non-default `build_by_default: false` with explicit
  `depends:`. Full CI is deferred to the integration PR unless the user asks
  otherwise.
- Keep personal media, credentials, binary fixtures, and network-only tests
  out of tickets; use generated fixtures and local-only checks.

If the user passes a spec path or URL instead of a Beads id, read it first
and treat it as the source context for the tickets.
