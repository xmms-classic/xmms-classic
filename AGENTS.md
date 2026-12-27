## Project

XMMS is a Linux multimedia audio player built with C and GTK4.
It supports classic WinAmp skins, playlists, equalization, and dynamically loaded plugins.
Stack: C, GTK4, GLib2, Meson, Ninja, and GitHub Actions.

## Preparing for a task

Work happens in a fresh git worktree branched from the task's integration branch under
`.worktrees/`. Batch related tasks on one `integration/xmms-classic-<batch>` branch
created from `origin/main`: child worktrees branch from it, its children merge back
into it, and the batch opens one final PR and CI gate. The parent session owns Beads
mutations (`bd dolt pull` before tracker work, comments and closures once per
integrated batch, `bd dolt push` after); child sessions never mutate Beads. Worktree
builds live out of tree under `build/<profile>/`; run `just build` or
`meson setup build/debug` to configure a profile. Git hooks do not rebuild the tree;
builds and runs are explicit and bounded through the shared scheduler (`just build`,
`just run`, backed by `tools/dev-meson.sh` and `tools/dev-just.sh`). Git hooks are
managed by beads: `core.hooksPath` points at `.beads/hooks`.

Work is tracked in bd (Beads), see `docs/agents/issue-tracker.md` for the workflow.
Triage uses the five canonical roles as bd labels (`docs/agents/triage-labels.md`).

# Debugging the project

- Use `gtk-mcp` skill when inspecting, testing or debugging a running GTK4 application.
- The gtk-mcp agent is off by default; configure an isolated build with
  `just setup-mcp` and launch it with `just run-mcp`, or directly with
  `meson setup build/mcp -Dgtk-mcp=enabled -Dgtk-mcp-prefix="$HOME/.local"`
  and run with `LD_LIBRARY_PATH="$HOME/.local/lib" ./build/mcp/xmms/xmms-classic`.
  Normal profiles pass `-Dgtk-mcp=disabled`.
- When an optional plugin cannot compile locally, run `just doctor` for missing
  dev packages such as `libvorbis-dev` or `libmikmod-dev` and Ubuntu install hints.

## Completing a task

1. Keep changes limited to the assigned task.
2. Keep C sources within the enforced guards. Both
   `tools/check-file-length.py` and `tools/check-comment-ratio.py` cover
   tracked `.c`/`.h` files except `intl/` and `third_party/`.
   `tools/check-file-length.py` caps each covered file at 500 lines
   (`tools/file-length-baseline.txt` entries are grandfathered growth caps
   that may shrink but not grow), and `tools/check-comment-ratio.py` keeps
   comments below 5% of each covered file (license headers and `/* XPM */`
   markers are excluded from the ratio). When a changed file approaches or
   exceeds its cap, split or refactor the code instead of deleting comments;
   prune a baseline entry once its file drops to 500 lines or leaves the
   tree. Both guards run in `just ci`, CI, and the pre-push hook. Run
   `sh tools/ci-steps.sh file-length-guard` or
   `sh tools/ci-steps.sh comment-ratio-guard` to check them locally.
3. Before pushing, run `just checks-for-diff` for the changed-path scope and
   recommended checks. For player code run focused `just test <name>` or
   `just smoke`, and `just lint` when C changed. For docs proofread and run the
   encoding guard. Agent-tooling changes run their own standalone tests, not
   whole-tree player gates. See `docs/dev-profiles.md`.
4. Commit with a clear message (conventional commits), rebase onto the latest
   target branch (the task's integration branch, or `origin/main` when that is
   the target), and rerun the selected checks.
5. Push (`git push -u origin <branch>`; after rebasing a pushed branch,
   `--force-with-lease`). Open the PR with the `pr` skill's body template
   (summary, evidence, merge danger) and run the title and body through
   `unslop` before posting.
6. Tracker data rides Dolt, not git: `bd dolt pull` before tracker work in a
   session, `bd dolt push` after it. Beads never adds files to a task PR
   (`.beads/*.jsonl` are local-only). Full rules live in
   `docs/agents/issue-tracker.md`.
7. Merge the PR with `gh pr merge --merge <pr>`, never with `--delete-branch`.
   After a `--delete-branch` merge, `gh` tries to switch to `main` and fails
   because `main` is checked out in the primary worktree, leaving the remote
   branch behind. Then run
   `python3 tools/cleanup-merged-worktree.py --bead <id> --pr <pr> <branch>`
   to remove the merged worktree, delete its local and origin branches, and
   close the linked beads. Preview with `--dry-run`; it refuses unmerged
   branches, the main worktree, and remote branches that are not merged unless
   `--force` is given. Push the Beads state with `bd dolt push`.

## Repository exploration and context guidelines

Route the task, then work: Choose the cheapest path that fits. Do not explore "just in case".

| Task                                        | First move                                                                                  |
| ------------------------------------------- | ------------------------------------------------------------------------------------------- |
| A symbol or behavior you can already name   | Locate it (`graft` or Grep), read only the range you need, edit, run one focused test.      |
| An unfamiliar area                          | Delegate discovery to the `explore` agent, then read only the files and symbols it returns. |
| Architecture, security, or reader contracts | Read the one relevant doc (below), then inspect only the affected module.                   |
| Multi-file refactor                         | Plan first; keep discovery separate from editing.                                           |
| A stall or slow interaction                 | The `diagnosing-bugs` skill; opt-in tracer `libxmms/trace.h`, harnesses under `tools/`, baselines in `docs/measurements/`. |
| Beads update, PR metadata, background notice | Use the named command or tool. No source lookup is needed; no `graft` call.                |

Exploration rules:

- Use `graft` for source questions only: locating code, understanding behavior, or judging change impact. Tracker-only work, PR metadata lookups, and background notifications alone need no `graft` call.
- `Grep`/`Glob` respect `.gitignore`. Use them. Never `ls -R`, `find`, or crawl the tree.
- Read the smallest range that answers the question, not whole large files.
- Never run the same search with reworded queries. If 2-3 searches have not found it, stop and launch `explore`.
- For structural source questions (who calls what, where a behavior lives), use `graft` before grep or a file read.

`graft/` is a prebuilt graph of this repo, kept in sync with the code. Use the **graft CLI** when a task needs source context; most source tasks need one call.
Refer to the `graft` skill for the full guide. Trust the answer and act; do not re-open/re-grep a file to double-check a span graft already gave.

## Commands and verification

| Action | Command |
| --- | --- |
| Configure | `just setup [profile]` or `meson setup build/debug` |
| Run | `just run` (this worktree's development profile) |
| Build | `just build` |
| Test (focused) | `just test test-xentry` |
| Full local gate | `just ci` |
| Lint | `just lint` |
| Coverage / sanitizers | `just coverage`, `just asan`, `just ubsan` |
| Package build | `just package deb` |
| Issue tracker | `bd ready`, `bd list --status open`, `bd create "..."` |

```sh
graft ask "<question>" --source   # one question per call; inlines the code crux
graft skeleton <file>             # a file's API in ~200 tokens
graft grep "<pattern>"            # exhaustive, ranked by coupling
graft callers <symbol> --depth 2  # blast radius before a rename or refactor
graft map                         # orientation in an unfamiliar area
gtk-mcp prime                     # prints the `gtk-mcp` full usage guide and tool index.
```

## Writing for humans

Invoke the `unslop` skill over durable human-facing writing before you commit,
post, or send it: Beads issues and comments, code comments, documentation and
README edits, commit messages, PR titles and bodies, and final replies. Skip
interim progress messages and tool chatter. Apply it to text you wrote or
changed, not to prose you did not touch.

## External knowledge

Only for library, API, or dependency questions, not routine repo work: Context7
for current library docs, GitHits for dependency internals, Firecrawl
(`firecrawl-search`) for the public web. Cross-check when more than one applies.
Full policy: `docs/RESEARCH.md`.

## Lazy documentation

Do not read docs at session start. Load only the one that matches the task, and skip it when `graft` already answers the question.

- Quick start: `README.md`
- Build options, installation, and source archives: `docs/BUILDING.md`
- Tests, suites, skip policy, and test isolation: `docs/TESTING.md`
- Packages and staged smoke checks: `docs/PACKAGING.md`
- Releases and publishing: `docs/releases.md`
- Completed Autotools-to-Meson migration history and rollback: `docs/BUILD-MIGRATION.md`, `docs/adr/0011-meson-and-ninja.md`
- Coding standards: `docs/STANDARDS.md`
- Module boundaries and process model: `docs/ARCHITECTURE.md`
