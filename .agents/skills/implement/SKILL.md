---
name: implement
description: "Implement a Bead, spec, or ticket in XMMS Classic with test-first slices and focused checks."
disable-model-invocation: true
---

Implement the work described by the spec or ticket. If the user passes a Beads
id, fetch it with `bd show <id> --json`, state its title, and work from its
description and acceptance criteria. If the reference is ambiguous, ask.

## XMMS Classic workflow

- Follow `AGENTS.md` and `docs/STANDARDS.md`. Use `graft` for architecture
  questions; do not crawl the tree or duplicate searches.
- Work in the assigned worktree and branch. If invoked as an implementer
  subagent under `implement-spec`, work only in the path/branch from the
  parent prompt, stay based on the integration branch, do not mutate Beads,
  do not open a PR to `main`, and report branch, commit, focused checks, and
  blockers.
- For standalone work, claim the bead from the parent session (`bd update
  <id> --claim`), create an appropriate branch/worktree, and close the bead
  only after the PR merges. Never commit `.beads` files into the PR.
- The project is Meson-only. Do not restore Autotools compatibility.
- Use the `tdd` skill at pre-agreed seams: one failing test, then the minimal
  implementation, then repeat. Before pushing run `just checks-for-diff` and
  run the recommended checks: focused `just test <name>` or `just smoke` for
  player code, standalone tests for agent tooling, and proofreading plus the
  encoding guard for docs. Skip whole-tree player gates for non-player diffs.
  Choose native or pytest from `docs/test-classification.md`; add tests to
  `tests/meson.build` (non-default targets with explicit `depends:`) and
  `tests/expected-inventory.json` (suites, policy, exact cases and skip rules),
  and keep `docs/test-classification.*` current. Run pytest scenarios through
  the locked uv environment (`tools/provision-pytest-env.sh` once; `just test`
  requires the provisioned `.venv`); never call a global `pytest` or edit
  `uv.lock` by hand.
- Run `just lint` when C code or release tooling changed and handle relevant
  sanitizer/audio checks from the ticket. Do not ignore reproducible failures.
- Report verification as separate local checks, skips with reasons, and pinned
  CI evidence; see `docs/agents/verification-reports.md`. A local pass with
  unavailable tools is not complete CI coverage.
- Commit with a conventional commit message (`type(scope): description`), run
  prose through `unslop`, and use the `pr` skill for the PR body when opening
  a standalone PR. Call the `code-review` skill for the completed diff when
  appropriate.
- Clean up the worktree and branch after merge and update Beads with
  `bd dolt push`.
