## Project

XMMS is a Linux multimedia audio player built with C and GTK4.
It supports classic WinAmp skins, playlists, equalization, and dynamically loaded plugins.
Stack: C, GTK4, GLib2, GNU Autotools, libtool, and GitHub Actions.

## Preparing for a task

Work happens in a fresh git worktree branched from `origin/main` under `.worktrees/`;
`configure` and the generated `Makefile.in` files are tracked, so run
`./configure && make` at the worktree root before running tests. Git hooks
rebuild the tree after merges, rebases and branch switches through
`tools/ensure-build.sh`; set `XMMS_SKIP_BUILD_HOOK=1` to skip that build. Git
hooks are managed by beads: `core.hooksPath` points at `.beads/hooks`.

Work is tracked in bd (Beads), see `docs/agents/issue-tracker.md` for the workflow.
Triage uses the five canonical roles as bd labels (`docs/agents/triage-labels.md`).

# Debugging the project

- Use `gtk-mcp` skill when inspecting, testing or debugging a running GTK4 application.
- The gtk-mcp agent is off by default: build with
  `./configure --enable-gtk-mcp --with-gtk-mcp-prefix="$HOME/.local"` and run with
  `LD_LIBRARY_PATH="$HOME/.local/lib" ./xmms/xmms`; a plain `./configure` turns it off.

## Completing a task

1. Keep changes limited to the assigned task.
2. If changed file is over 500 lines long, remove most of the comments from the
   involved code files before planning refactoring and code architecture improvements.
3. Run the full gate once: skip it for docs-only changes, meaning the diff
   touches only `*.md` files or other non-code scopes; proofread the diff
   instead.
4. Review the branch with the `code-review` skill (Standards + Spec, fixed
   point `origin/main`) and fold findings in before pushing. Docs-only
   changes use one pass instead of both axes: check each factual claim
   against the doc it cites.
5. Assemble the evidence captured along the way into before/after pairs.
6. Commit with a clear message (conventional commits), rebase onto the latest
   `origin/main`, and rerun the gate (the docs-only skip in step 2 applies).
7. Push (`git push -u origin <branch>`; after rebasing a pushed branch,
   `--force-with-lease`). Open the PR with the `pr` skill's body template
   (summary, evidence, merge danger) and run the title and body through
   `unslop` before posting.
8. Tracker data rides Dolt, not git: `bd dolt pull` before tracker work in a
   session, `bd dolt push` after it. Beads never adds files to a task PR
   (`.beads/*.jsonl` are local-only). Full rules live in
   `docs/agents/issue-tracker.md`.
9. Remove the worktree after the PR merges.

## Repository exploration and context guidelines

Route the task, then work: Choose the cheapest path that fits. Do not explore "just in case".

| Task                                        | First move                                                                                  |
| ------------------------------------------- | ------------------------------------------------------------------------------------------- |
| A symbol or behavior you can already name   | Locate it (`graft` or Grep), read only the range you need, edit, run one focused test.      |
| An unfamiliar area                          | Delegate discovery to the `explore` agent, then read only the files and symbols it returns. |
| Architecture, security, or reader contracts | Read the one relevant doc (below), then inspect only the affected module.                   |
| Multi-file refactor                         | Plan first; keep discovery separate from editing.                                           |

Exploration rules:

- `Grep`/`Glob` respect `.gitignore`. Use them. Never `ls -R`, `find`, or crawl the tree.
- Read the smallest range that answers the question, not whole large files.
- Never run the same search with reworded queries. If 2-3 searches have not found it, stop and launch `explore`.
- For structural questions (who calls what, where a behavior lives), use `graft` before grep or a file read.

`graft/` is a prebuilt graph of this repo, kept in sync with the code. Use the **graft CLI**; most tasks need one call.
Refer to the `graft` skill for the full guide. Trust the answer and act; do not re-open/re-grep a file to double-check a span graft already gave.

## Commands and verification

| Action | Command |
| --- | --- |
| Configure | `./configure` |
| Run | `./xmms/xmms` |
| Build | `make -j"$(nproc)"` |
| Test | `xvfb-run --auto-servernum make check` |
| Lint | `make lint` |
| Preflight | `make -j"$(nproc)" && xvfb-run --auto-servernum make check && make lint` |
| Distribution gate | `xvfb-run --auto-servernum make distcheck` |
| Package build | `make deb` |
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

Invoke the `unslop` skill over anything a person will read before you commit,
post, or send it: commit messages, the PR title and body, README and doc edits,
code comments, and the closing reply. Apply it to text you wrote or changed,
not to prose you did not touch.

## External knowledge

Only for library, API, or dependency questions, not routine repo work: Context7
for current library docs, GitHits for dependency internals, Firecrawl
(`firecrawl-search`) for the public web. Cross-check when more than one applies.
Full policy: `docs/RESEARCH.md`.

## Lazy documentation

Do not read docs at session start. Load only the one that matches the task, and skip it when `graft` already answers the question.

- Coding standards: `docs/STANDARDS.md`
- Module boundaries and process model: `docs/ARCHITECTURE.md`.
