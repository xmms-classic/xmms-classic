# XMMS Classic

Linux audio player with Winamp skins, playlists, EQ and dynamic plugins.
C, GTK4, GLib2, Meson, Ninja, GitHub Actions.

## Start

- Limit changes to the task. Create `integration/xmms-classic-<batch>` from
  `origin/main`. Branch fresh task worktrees under `.worktrees/` from it.
  Merge tasks back for one PR and CI run per batch.
- Only the parent session writes Beads. Run `bd dolt pull` before tracker work,
  comment and close once per integrated batch, then `bd dolt push`. Keep Beads
  files out of Git. See `docs/agents/issue-tracker.md` for `bd` commands and
  `docs/agents/triage-labels.md` for the five role labels.
- Invoke `unslop` before committing, posting or sending issues, code and tracker
  comments, docs, commit messages, PR titles and bodies, or final replies.
  Skip unchanged prose, progress updates and tool output.

## Find context

- Known symbol: use `graft` or Grep. For structure, behavior or change impact,
  use `graft` first. Ask one question per `graft ask "<question>" --source`.
  Trust returned spans without rereading. See the `graft` skill.
- Use Grep/Glob. Read only relevant ranges. Never repeat equivalent searches,
  use `find` or `ls -R`, or crawl the tree.
- Unfamiliar area or 2-3 failed searches: delegate discovery to `explore`,
  then inspect only the files and symbols it identifies.
- Architecture, security or reader contracts: consult the relevant doc, then
  inspect only the affected module.
- Multi-file refactors: plan first. Finish discovery before editing.
- Tracker updates, PR metadata and background notices: skip source lookup.

Load only the relevant doc on demand. Skip it if `graft` answered the question.
Quick start: `README.md`. Under `docs/`:

- Build, install, archives: `BUILDING.md`. Tests, skips, isolation, pytest
  layout and on-demand targets: `TESTING.md`. Native versus pytest policy and
  current classification: `test-classification.md`. Build/test baselines:
  `build-baseline.md`.
- Packages and staged smoke tests: `PACKAGING.md`. Publishing: `releases.md`.
- Code style: `STANDARDS.md`. Modules and processes: `ARCHITECTURE.md`.
- Meson migration and rollback: `BUILD-MIGRATION.md`, `adr/0011-meson-and-ninja.md`.

Only for external library, API or dependency questions: use Context7 for docs,
GitHits for internals and `firecrawl-search` for the web. Cross-check when
multiple sources apply. See `docs/RESEARCH.md`.

## Build and debug

- `just setup [profile]` configures `build/<profile>/`. Use the shared scheduler
  via `just build` and `just run`. Hooks in `.beads/hooks` never rebuild.
  Plugin build failures: `just doctor`. All recipes: `just --list`.
- Default builds produce the player and runtime artifacts only; test-only
  targets are non-default and have explicit `depends:`. `just test`, `just smoke`
  and `just test-suite` build selected tests on demand before running. Declare
  every built executable, plugin stage or fixture in `depends:` and keep new
  test-only targets `build_by_default: false`.
- Python scenarios are pytest cases under `tests/pytest/` run through the
  locked uv environment (`pyproject.toml`, `uv.lock`). `tools/provision-pytest-env.sh`
  creates the worktree `.venv` (or `--offline`/`--check`); `just test` requires
  the provisioned environment. Never call global `pytest` or edit `uv.lock` by hand; update
  the lock with `uv lock`. Layout, case paths, CI/nightly provisioning and
  fixtures: `docs/TESTING.md`. Native versus pytest retention and how to replace
  a native test: `docs/test-classification.md`.
- Live GTK4 inspection, testing or debugging: use the `gtk-mcp` skill.
  Run `just setup-mcp` then `just run-mcp` in the isolated MCP profile.
  Close that player before `just reset-mcp`; the development profile stays.
  Normal builds disable MCP.
- Stalls or slow interactions: use `diagnosing-bugs`. Tracer: `libxmms/trace.h`,
  harnesses: `tools/`, baselines: `docs/measurements/`.

## Verify and merge

1. Tracked `.c`/`.h` outside `intl/` and `third_party/`: keep comments below
   5% per file excluding license headers and `/* XPM */`. Limit files to 500
   lines unless `tools/file-length-baseline.txt` grants a higher cap. Never
   raise caps. Remove entries when files reach 500 lines or fewer or leave
   the tree. Near the cap, split or refactor without deleting comments.
   Run `sh tools/ci-steps.sh` with `file-length-guard` or `comment-ratio-guard`.
2. While iterating, run focused `just test <name>` (under 5 seconds warm) or
   routine `just smoke` (under 30 seconds warm); repeat only affected checks.
   Run `just checks-for-diff` before pushing and see `docs/dev-profiles.md`.
   Test changes: register in `tests/meson.build` and `tests/expected-inventory.json`
   (suites, policy, exact cases and skip rules), keep `test-classification.*`
   current, and run the affected native and pytest tests. Keep required tests
   and required cases non-skipping; only documented optional `missing_command`
   or `absent_artifacts` skips are allowed.
   - Player: before pushing the final revision, run `just preflight` after your
     last code change. It runs static guards, lint, an incremental build with
     ffaudio enabled, the shared PR selection (including the pytest CLI cases;
     requires `uv` and a provisioned `.venv` or warm uv cache) and offline
     packaging checks, rejecting missing prerequisites, failed checks and
     required or unexpected skips. Add `just pinned lint` before pushing C
     changes because host Cppcheck can differ from the pinned 2.13.0 gate.
   - Docs: proofread and run `sh tools/ci-steps.sh encoding-guard`.
   - Agent tooling: run its standalone tests only.
3. Use Conventional Commits. Rebase onto the latest integration branch or
   `origin/main` as appropriate. Rerun only the affected checks, then rerun
   `just preflight` on the final revision if code changed.
4. `git push -u origin <branch>`. Use `--force-with-lease` after rebasing a
   published branch. Use the `pr` skill's template for the batch PR.
5. Run `gh pr merge --merge <pr>`. Never use `--delete-branch`.
   Preview cleanup with `--dry-run`, then run
   `python3 tools/cleanup-merged-worktree.py --bead <id> --pr <pr> <branch>`
   to remove the worktree, delete local and remote branches and close linked beads.
