# Parallel XMMS development

**Adopted.** These commands are current practice; AGENTS.md points to them.

The goal is to work on three features on one Ubuntu desktop without waiting
for three full builds or letting automated tests disturb manual playback.
Use one branch and Git worktree per feature.

## A developer's day

The implemented commands, bounds and state layout are documented in
[docs/dev-profiles.md](dev-profiles.md).

| When | Command | What happens |
| --- | --- | --- |
| Trying a change | `just run` | Bring the Meson native build up to date and launch `build/debug/xmms/xmms-classic` with this worktree's development profile. |
| Checking a specific change | `just test <name>` | Build the affected named test's on-demand artifacts and run it in the selected profile; repeat only affected checks while iterating (under 5 seconds warm). Pytest scenarios provision the locked `.venv` on first use and run offline once warm. |
| Routine local check | `just smoke` | Run the canonical 11-test smoke suite in the same environment (under 30 seconds warm). |
| Final revision before pushing | `just preflight` | Incremental `build/preflight/` build with ffaudio enabled, static guards, lint, 63 selected PR/packaging tests (including pytest CLI cases) and offline packaging checks; requires `uv` and a provisioned `.venv` or warm uv cache, and rejects missing prerequisites, failed checks and required or unexpected skips (target under 5 minutes warm). |
| Reproducing a CI failure | `just ci` | Run the full gate locally on demand. |

Configure a profile with `just build` or `meson setup build/debug`.
A configured tree should need only an incremental build. While iterating,
run `just test <name>` for the affected tests or `just smoke` when no focused
test fits, and fix failures. After the last code change, run `just preflight`
once on the final revision; do not repeat the whole preflight for each edit.
Open a draft PR as soon as full feedback would help. Keep the non-player
shortcut.

Remove automatic builds from Git hooks, preserving tracker hooks. After a
checkout, amend, merge or rebase, a direct launch may run stale code and
resolves the same persistent worktree development profile as `just run`.
`just run` must stop if the rebuild fails. Allow headed debugging on the
host with the same profile as the launcher.

## Integration batches and post-merge cleanup

Related tasks share one `integration/xmms-classic-<batch>` branch created from
`origin/main`. Each task gets a child worktree and branch based on the current
integration tip; merge children back into the integration branch instead of
stacking PRs, and open one final PR and CI gate for the batch. The parent
session owns Beads mutations: run `bd dolt pull` before tracker work, comment
or close tickets once per integrated batch, and run `bd dolt push` after.
Child sessions never mutate Beads or commit `.beads` files.

Merge the batch PR with `gh pr merge --merge <pr>`, never with
`--delete-branch`. After a `--delete-branch` merge, `gh` tries to switch to
`main` and fails because `main` is checked out in the primary worktree, and
the remote branch stays behind. The cleanup helper deletes the branch from
`origin` itself.

After a branch merges, clean it up in one command:

```sh
python3 tools/cleanup-merged-worktree.py [--dry-run] [--target REF] \
  [--force] [--no-remote] [--pr REF] [--bead ID ...] <branch>
```

The helper verifies `git` ancestry against `origin/main` by default (or
`--target`), refuses unmerged branches and the main worktree, removes any
linked worktree with `git worktree remove` (including `--force` only when
requested), prunes stale worktree records for missing directories, deletes the
local branch with `-d` (`-D` with `--force`), and deletes the branch from
`origin` unless `--no-remote` is given or the branch is absent. After a
successful cleanup it runs `bd close <id> --reason ...` for each `--bead`.
`--dry-run` prints the plan without changing Git state or calling `bd`, and
already-cleaned branches are a successful no-op.

## What each worktree owns

Give each worktree a persistent ID at setup. Branch names and directory
paths can be reused. A new checkout at an old path must get a fresh ID.

* **Manual playback.** Keep settings and playlists in a private
  `XMMS_USER_DIR`. Give the player core and its control clients the same
  short private `TMPDIR` for filesystem control sockets. Avoid shared
  abstract socket names. Keep the real desktop and audio devices available.
* **Builds.** Keep native objects in the worktree. Give container builds
  separate storage per worktree, image digest and build configuration.
  Serialize writes to each build directory. Invalidate stale outputs after
  build system changes or interrupted builds.
* **Retirement.** Once the worktree has no active jobs or players, remove
  its build cache. Support pruning after direct `git worktree remove`.
  List retained development profiles by ID and last known path. Delete
  profiles only on explicit request.

On the initial 12-CPU host, allow one foreground build with up to six jobs
and one background container build with up to four jobs and a four-CPU
quota. Coordinate across worktrees. Queue excess builds, give interactive
requests priority and release slots on cancellation. Never hold a build
slot for the duration of playback.

## Automated tests

Use rootless Podman locally and the same digest-pinned Ubuntu Noble image
as CI. Pull it before starting an offline run. If the runtime, image or
isolation setup fails, report the cause and stop. Never retry on the desktop.

1. Snapshot current sources, including uncommitted edits and new source
   files. Exclude host build products, Git metadata and secrets. Sync
   deletions too. If sources change during capture, retry or fail clearly.
2. Start a disposable container without networking, host session sockets,
   audio devices or access to the developer's home. Use a private writable
   build copy. Reuse compatible compilation outputs for focused runs only.
3. Give each run its own Xvfb display, session bus, home, runtime and
   temporary directories. Use silent audio output. Apply the same isolation
   to tests that offline archive verification launches. Keep runtime state
   out of the cache.
4. Resolve requested names against the test inventory. Reject unknown names
   and empty selections. Report the tests run and their exit status. Keep
   failure logs by worktree and run, then remove disposable state on exit.

## Required GitHub checks

Five recent successful PR runs had a median release gate time of 13m08s.
In [one run](https://github.com/xmms-classic/xmms-classic/actions/runs/50614441750),
tests took 5m47s and `distcheck` took 6m57s. Independent jobs can overlap
that work at the cost of another checkout, setup and runner slot.

After the March gate rework the median was re-measured on ten code PRs
(2026-12-24): median end-to-end gate time 6m33s, median Clang worker
5m45s, median GCC worker 5m16s. Because the two compilers ran in
parallel, dropping the GCC worker shaves worker capacity (one runner
slot per code PR) more than per-PR latency; the expected end-to-end
saving is small and mostly on runs where GCC was the slowest worker.
A post-change median should be recorded here once about ten code PRs
have run with the Clang-only gate.

For each draft or ready code PR, run the CI guards, the dedicated Pytest
scenarios job (which provisions the locked uv environment and requires the
pytest registrations), and the release jobs on standard GitHub-hosted Linux
runners:

```text
C lint (pinned image) ─────────────────────────────────────┐
source archive → offline verify (no Git) ──────────────────┼→ gates (noble pinned image)
Meson Clang build → headless tests (PR selection) ─────────┘
Pytest scenarios (uv provision → required pytest registrations) → required checks
```

Clang runs the [PR player selection](TESTING.md#required-pr-and-manual-selections),
including the migrated pytest scenarios; the dedicated Pytest job proves the
locked environment can be provisioned and re-provisioned offline. Release
gates and nightly archive workers warm the same uv cache before provisioning
the extracted tree offline.
The PR archive worker verifies the offline build, staged installation and
source integrity. Manual release gates also test the extracted player.
GCC coverage comes from the nightly workflow
(`nightly.yml`), which builds with GCC and runs the full test suite once
a night, reporting failures as workflow runs rather than required PR
checks. The summary requires the three heavy workers to pass for player and
release changes. Only positively identified docs, site, or agent-tooling
changes may take the fast path. The CI workflow uses the same shared classifier
(`tools/classify-changes.sh`) to skip the FFmpeg, Meson, and release-gate
workers for those pull requests while keeping the encoding, comment ratio,
file length and architecture guards unconditional. Docs and site-only changes
pass the summary
without workers. Agent-tooling changes are local Just commands, developer and
agent tooling, and their contract tests; they run the lightweight `tooling`
worker through `sh tools/ci-steps.sh tooling-tests`, and the summary requires
that worker to pass. Shared CI, guard, release, and packaging scripts stay on
the player tier. Run all heavy jobs for manual dispatch. Keep `Comment ratio
guard`, `File length guard` and `Architecture guard` required.

Cancel obsolete runs for the same workflow and PR only. Three concurrent
PRs can request twelve release workers. Let them queue when free capacity runs out.
Use no paid overflow. Recheck billing eligibility before changing repository
visibility or runner type.

## Rollout and acceptance

1. **Measure first.** Record cold and warm build time, focused test time,
   queue time and peak resource use with one and three worktrees. Compare
   the same edits after rollout. Report CI queue time separately from job
   duration. Keep the existing gate until its replacement passes.
2. **Introduce the launcher and container commands.** Run two players with
   different playlists while the third worktree tests. Pause one player
   and verify the other keeps playing. Verify no test window, audible
   output or host profile change. Change and delete source files, interrupt
   a build and reuse a worktree path. Check cache invalidation and cleanup.
3. **Validate scheduling.** Request builds from all three worktrees. Verify
   the shared limits, foreground priority and recovery after cancellation.
   Disable hook builds once the launcher handles stale binaries.
4. **Split CI.** Exercise a draft PR, a docs PR and a manual run. Fail each
   job independently and verify the required summary blocks merging.
   Push twice to one of two active PRs and check the other run survives.
   Compare elapsed times with the sequential baseline.
5. **Switch policy last.** Update contributor and agent instructions to
   replace repeated local full gates with focused checks. After the new
   workflow passes, enable strict up-to-date checks in the `main` ruleset.
   Merge one of two green PRs. Verify the other must update against `main`
   and pass again. The author updates the branch manually.

If the split workflow misreports results, restore the sequential gate under
the same required name. If local isolation fails, keep automated tests in CI
until the container runner is fixed.
