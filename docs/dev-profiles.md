# Worktree development profiles and local checks

How one developer works on several XMMS features in parallel worktrees on
one desktop with Meson profiles, the optional Just command runner, and the
shared build scheduler. The design in
[docs/parallel-development.md](parallel-development.md) is normative; this
page records what is implemented and where state lives.

## Commands

`just` is the developer command runner for the Meson build. Meson and Ninja
remain the direct interface: each profile configures `build/<profile>/` and
`meson compile`, `meson test`, and `meson install` work without Just.

| Command | What happens |
| --- | --- |
| `just` / `just --list` | List commands. |
| `just doctor` | Check Meson >= 1.3.2, Ninja, a C compiler, pkg-config, the required FFmpeg 6.1+ development libraries (`libavformat-dev`, `libavcodec-dev`, `libavutil-dev`, `libswresample-dev`) for standard builds and the required GTK4/GLib/GModule/epoxy/X11/Xext/zlib dependencies, and report optional feature dev packages (`libvorbis-dev` for the Vorbis comment editor, `libmikmod-dev`) plus ccache, debugger and clangd recommendations with Ubuntu install suggestions. Run it when an optional feature cannot compile locally. Never installs anything; exits nonzero only when required items are missing. |
| `just setup [profile]` | Configure `build/<profile>/` (`debug` default; also `release`, `debugoptimized`, `asan`, `ubsan`, `tsan`, `coverage`, `ci`). |
| `just build [profile]` | Configure a missing profile, then build through the shared native slot, per-worktree lock, 10-minute bounds and profile logs. `XMMS_BUILD_JOBS` may lower the approved six-job cap. |
| `just run [profile] [args...]` | Build, release the slot and lock, then launch `build/<profile>/xmms/xmms-classic` with the worktree's `XMMS_USER_DIR`/`TMPDIR` and `XMMS_SOCKET_ABSTRACT` cleared. |
| `just test [--verbose] [test names...]` | Build the selected profile (`XMMS_PROFILE`, default `debug`) and the selected tests' non-default artifacts on demand through the scheduler, then run focused Meson tests with `--no-rebuild` under bounds. With no names it runs the 11-test canonical `smoke` suite. Pytest-backed selections provision the locked `.venv` on first use through `tests/meson/run-test.sh` and run through `tests/pytest/run-cases.sh`. Successful non-terminal runs print a compact summary; `--verbose` or `XMMS_VERBOSE=1` prints the full Meson output. |
| `just test-suite <suite>` | Run one canonical Meson suite: `unit`, `integration`, `plugins`, `audio`, `audio-stress`, `ui`, `pixel`, `smoke`, `packaging`, or `portability`, or a named audio selection or shared `pr`/`full` selection. Freshens the selected artifacts before the bounded `--no-rebuild` run. Unknown suites are rejected. |
| `just test-audio-library PATH [args...]` | Build the selected profile, then scan an explicit local music directory read-only through the built XMMS input plugins with a discard sink. It never follows symlinks, contacts network services or writes settings/playlists/reports; counts print only aggregate outcomes and local paths stay local. |
| `just smoke` | Run the canonical 11-test smoke suite through the Meson test runner, freshening on-demand targets first; GUI tests start their own Xvfb as needed. |
| `just check` | Run the local verification gate in order: build `debug`, `just lint`, and the `smoke` suite. Compose existing recipes, fail fast, and print each step. |
| `just preflight` | Run the deterministic offline final-revision preflight on the incremental `build/preflight/` profile. It checks required prerequisites, the four static guards, the Cppcheck baseline, changed-code quality checks, an explicit ffaudio-enabled build, the shared PR selection (35 core tests and 18 `audio-fast` tests) and the 10-test offline packaging contract suite, for 63 selected tests, then verifies selected results, required TAP cases and enabled-feature skips. Requires `uv` and a provisioned worktree `.venv` or warm uv cache for the pytest-backed PR cases. Fails on missing prerequisites, required or unexpected skips, failed checks and missing enabled-feature artifacts; reports selected tests, slowest checks, documented optional feature skips and elapsed time. |
| `just ci` | Run the full required verification with the same commands GitHub Actions runs (shared `tools/ci-steps.sh` steps): the ci.yml encoding, comment-ratio, file-length and architecture guards; C lint; the offline source archive verification; the Meson dual build with GCC and Clang (an absent Clang is an honest skip, never an install); and the FFmpeg-enabled (8.x locally, 6.1 or 8.x in CI) and FFmpeg-minimal build checks that fail unexpected skips. The full suite includes the pytest scenarios through the locked uv environment, provisioned on demand when `.venv` is absent. Runs natively under the shared native slot and the approved gate bound, keeps credentials and publishing in the workflows. |
| `just checks-for-diff [base]` | Report the changed-path scope against `base` (default `origin/main`) and print the matching local checks using the shared classifier rules. For player changes it prints affected areas, path reasons, the shared local/CI test selection plan and deferred area coverage, then maps changed test and source paths through `tools/find-test-targets.py` to direct `just test <targets>` candidates; shared-file targets that map to multiple tests are listed separately or summarized with a reminder to choose relevant tests or run `just smoke`. For agent-tooling changes it prints the matching standalone contract tests, and for docs changes it prints the documentation checks. Falls back conservatively to all player areas and generic test guidance when the base or a path is unknown. |
| `just deep-check` | Run the extended gate in order: ASan, UBSan, coverage, the controlled warning policy for available GCC/Clang compilers, TSan, and Valgrind; optional TSan/Valgrind skips exit zero honestly. |
| `just test-audio-hardware [args...]` | Opt-in release validation on real ALSA and PipeWire-backed ALSA audio with packaged builds. It plays sound, records device/backend versions and unavailable checks, writes a sanitized report under `dist/reports/`, and is never run by automated CI. See [audio-hardware-validation.md](audio-hardware-validation.md). |
| `just test-radio-live URL [args...]` | Separately opt-in live station validation with an explicit URL: verifies real station metadata, cancellation, backend availability and the sanitized report. Never run by automated CI. |
| `just release-check` | Verify that `VERSION` agrees with Meson's `VERSION` reader, Snap metadata, and a non-empty `CHANGELOG.md` release entry. |
| `just release-prepare <version>` | Update `VERSION` and `CHANGELOG.md`, write ignored `release-notes.md`, and run the release check. No commit, tag, workflow dispatch, or publication is performed. |
| `just dist` | Build `xmms-$VERSION.tar.gz` and verify it offline without Git metadata: configure with Meson, compile, run the required tests, verify a staged install, check build cleanup and source integrity, and report archive and core binary SHA-256 checksums. Supports `SOURCE_DATE_EPOCH`. |
| `just package <format>` | Shared entry point for `deb`, `appimage`, `snap`, or `all`: create the ignored `dist/` layout, check the format's tools, then run the format recipe. The recipes build and verify `dist/deb/`, `dist/appimage/`, and `dist/snap/`. |
| `just package-check <format>` | Report missing tools for `deb`, `appimage`, `snap`, or `all` with Ubuntu install suggestions, without installing anything. |
| `just package-clean [format]` | Remove generated `dist/` artifacts for one format or `all` (default), preserving unrelated files. See [PACKAGING.md](PACKAGING.md) for the layout and `tools/package-smoke.sh`. |
| `just warning-policy [args...]` | Build clean temporary profiles with `-Dwerror=true` for each available compiler and report the recorded warning flags; missing compilers are skipped without installing anything. |
| `just asan [tests...]` | Build and run the compiled smoke tests (or named compiled tests) under AddressSanitizer/LeakSanitizer with bounded runtime options and narrow suppressions; fails on findings. |
| `just ubsan [tests...]` | Build and run the same bounded set under UndefinedBehaviorSanitizer with `halt_on_error=1`; fails on findings. |
| `just tsan [tests...]` | Probe and build ThreadSanitizer support, then run the bounded set; skips cleanly with an install-free message when the compiler or runtime is unsupported. |
| `just valgrind [tests...]` | Build the debug profile's compiled smoke tests (or named tests) and run each under Valgrind memcheck with per-test logs under `build/valgrind/`; skips when Valgrind is unavailable. |
| `just coverage [tests...]` | Build the `coverage` profile, run the canonical `unit` suite (or named compiled tests), and write HTML, Cobertura XML, gcovr JSON, and summary line/branch reports per component and aggregate under `build/coverage/reports/`. |
| `just lint [--base REF\|--all]` | Run the mandatory Cppcheck baseline when C sources changed, changed-code clang-format and clang-tidy, and the available ShellCheck, shfmt, actionlint, `meson format`, and `just --fmt --check` checks. |
| `just pinned [lint\|build]` | Run lint (default) or configure and build in the pinned `ci-noble` image with `podman` (`ghcr.io/xmms-classic/xmms-classic/ci-noble@sha256:7dc77834c54234b00e33c7ae78ce3d486748527ca25d9c6e8023c8526a96ad15`), matching the CI Cppcheck 2.13.0 environment. Fails with an Ubuntu install hint when `podman` is missing. |
| `just format [--base REF\|--all]` | Format only changed C lines with clang-format; untracked files are formatted in full and renames use the new path. |
| `just format-check [--base REF\|--all]` | Check changed C lines with `clang-format --dry-run --Werror` without writing files. |
| `just clang-tidy [--base REF\|--all]` | Run changed-code clang-tidy against `build/<profile>/compile_commands.json` (`XMMS_PROFILE`, default `debug`). |
| `just bench-build [args...]` | Run `tools/bench-meson.py` for one default native scenario (`--sections metadata,native --configs default --native-reps 1`), bounded by the focused-run limit, writing `build/bench-build/results.json`; extra arguments are appended to the script arguments. |
| `just debug [profile] [args...]` | Build through the scheduler, release the slot and lock, then launch the player under `gdb` (or `lldb`, or `XMMS_DEBUGGER`) with the worktree profile environment. Debugger sessions are not bounded. |
| `just debug-prefs [profile] [args...]` | Same as `debug` for `build/<profile>/prefs/xmms-prefs`. |
| `just debug-vis [profile] [args...]` | Same as `debug` for `build/<profile>/vis/xmms-vis`. |
| `just debug-test <name> [args...]` | Build `XMMS_PROFILE` (default `debug`), then debug the compiled executable in `build/<profile>/tests/` from that directory; shell-only tests are rejected with the matching `just test` hint. |
| `just clangd [profile]` | Ensure the profile setup exists, then write a gitignored `.clangd` with a relative `CompilationDatabase: build/<profile>`. No absolute paths are committed. |
| `just setup-mcp` | Configure the isolated `build/mcp` with `-Dgtk-mcp=enabled`, detecting gtk-mcp from pkg-config, `XMMS_GTK_MCP_PREFIX`, `$HOME/.local`, or normal search paths. Missing files fail with an actionable message and install nothing. Also initializes this worktree's separate MCP profile. |
| `just run-mcp [args...]` | Build `build/mcp` through the scheduler, release the slot and lock, add the detected gtk-mcp library directory to `LD_LIBRARY_PATH`, and launch the MCP-enabled player with this worktree's persistent MCP profile. It refuses to launch rather than falling back to the development or installed profile if isolation cannot be established. |
| `just reset-mcp` | Reset only this worktree's persistent MCP profile (settings, playlists and control sockets) to fresh defaults. Refuses while an inspection player or its control socket is active; the development profile and other worktrees are untouched. |
| `just clean [profile]` | Bounded `meson compile --clean` for the selected profile only. |
| `just distclean` | Remove the known profile directories and isolated `build/mcp` under `build/`; leave worktree profiles and unrelated files alone. |

Python scenarios use the same commands: `just test test-pytest-cli-cases`
freshens the built player and runs the CLI cases through the locked uv
environment. `.venv` is worktree-local and gitignored; override it with an
absolute `XMMS_PYTEST_VENV_DIR` if needed. `tests/meson/run-test.sh` runs
`tools/provision-pytest-env.sh` on first use, so a fresh worktree provisions
on the first pytest-backed selection; later warm runs need no network and use
the existing environment or warm uv cache. Provision or validate explicitly
with `tools/provision-pytest-env.sh`, `--offline` or `--check`; update
`uv.lock` only with `uv lock` after editing `pyproject.toml`. Never call a
global `pytest`. The layout, case-path mapping, fixtures and offline/CI
provisioning are in [TESTING.md](TESTING.md#python-tests-with-uv-and-pytest);
native versus pytest retention is in
[test-classification.md](test-classification.md).

`just test-audio-library PATH` requires the explicit root, uses a temporary
empty settings directory, skips symbolic links and special files, and never
sends data over the network or writes a report file. The denominator is
`probed`: every regular file under the root that the scanner reached, excluding
symlinks, special files and files left unvisited after cancellation. Each
probed file contributes to exactly one of `fully_decoded`, `unsupported`,
`metadata_failures`, `decode_errors`, `stalls` (per-file timeout or killed
decoder) or `cancelled`; `skipped` counts excluded symlinks and non-regular
entries. Only aggregate counts are printed, so individual paths stay local.
Pass `--timeout-ms MS` after `PATH` to change the 30-second per-file timeout;
stalled files are killed and scanning continues with the next file.

Normal profiles explicitly pass `-Dgtk-mcp=disabled` and refuse to build a
profile directory whose `config.h` has `HAVE_GTK_MCP` enabled; rerun
`just setup <profile>` to reconfigure it, or use `build/mcp` for MCP work.
Normal profiles keep sanitizer and coverage flags off. The diagnostic recipes
use separate `asan`, `ubsan`, `tsan`, and `coverage` directories, document
their runtime options, suppression files, report paths, skips, and current
smoke-suite scope in [diagnostics.md](diagnostics.md). That guide also
covers the `just check` and `just deep-check` gates, the controlled warning
policy, and the recorded audio optimization flag comparison.
`just test`, `just test-suite`, `just smoke`, and `just debug-test` select the
profile with `XMMS_PROFILE` (default `debug`); the debug recipes otherwise
take an optional profile argument like `just run`. Test builds use the
per-worktree lock and scheduler, while test runs and benchmarks use the
approved focused-run bounds; debugger sessions are exempt, like manual
playback.

`just test`, `just test-suite`, and `just smoke` print a compact summary when
standard output is not a terminal. The summary gives Ok, Fail, and Skipped
counts, skipped or failed test names, skip hints for disabled opt-in
features, and a short log path. Failures, terminal runs, `--verbose` on those
test commands, and `XMMS_VERBOSE=1` print the full Meson table and bounded-run
log. Use `just test --verbose test-xentry`, `just test-suite --verbose pr`, or
`just smoke --verbose` to request the full output for one run.
`XMMS_VERBOSE=1` applies to every test path that uses the bounded Meson runner,
including focused sanitizer runs and coverage.

## Final-revision preflight

Use focused `just test <name>` runs while iterating; repeat only affected checks.
Use `just smoke` for a routine local check. After the final code
change, run `just preflight` once before pushing a player revision; it leaves
user profiles untouched and keeps test state in the runner's private
temporary profile.

`just preflight` selects the `preflight` build profile under `build/preflight/`
(or `XMMS_PREFLIGHT_PROFILE`), defaulting to an incremental debugoptimized
configuration with `-Dgtk-mcp=disabled -Dffaudio=enabled`.
It requires `git`, Meson, Ninja, a C compiler, `pkg-config`, `python3`, `uv`,
`cppcheck`, `ffmpeg`, `ffprobe`, `Xvfb`, `xauth`, `just`, `flock`, `timeout`,
`tar`, `gzip`, `sha256sum`, `nm`, `awk`, `sed` and basic shell utilities, plus
the FFmpeg 6.1-or-8.x library floors checked by
`tools/ffmpeg-build-check.sh versions`. The PR selection includes pytest CLI
cases, so provide a provisioned worktree `.venv` or warm uv cache first
(`tools/provision-pytest-env.sh`); a missing or stale environment fails the
pytest step instead of skipping. Missing prerequisites fail before any build
and nothing is installed.

The steps are the encoding, comment-ratio, file-length and architecture
guards; the mandatory Cppcheck baseline; changed-code quality checks; the
incremental feature-enabled build; the shared PR core and `audio-fast`
selection; the offline `packaging` contract suite; and result verification.
Verification rejects failed or missing tests, omitted or skipped required TAP
cases, undocumented skips, and skips whose documented missing command or
absent feature artifact is actually present. It also requires the enabled
ffaudio artifact and reports documented optional-feature skips, selected test
names, the slowest tests and per-step plus total elapsed time. Stress, live
radio, network services and real audio hardware stay out of preflight. The
recorded baseline and post-batch timings, thresholds and reproduction commands
are in [build-baseline.md](build-baseline.md) and [measurements/](measurements/README.md).

Profiles are independent of the worktree development profile: selecting
`release` keeps the same profile ID, settings, temporary directory and logs.
When `ccache` is installed it uses the shared XDG cache (override with
`XMMS_CCACHE_DIR`) with `CCACHE_BASEDIR` set to the worktree root; the `ci`
profile and `XMMS_CCACHE=0` use an uncached path. `ccache` is optional.

## Formatting and quality checks

`just lint` keeps Cppcheck mandatory through `tools/run-c-lint.sh` and its
reviewed `tools/cppcheck-suppressions.txt` baseline whenever changed paths
include C sources, then runs the incremental quality checks in
`tools/run-quality.py`. When no C source changed it reports
`cppcheck skipped: no changed C sources`; `just lint --all`, `just ci`, and CI
still run the whole-tree baseline. Normal runs summarize absent optional tools
in one line and point to `just doctor` or `just lint --verbose` for per-tool
install hints. Passing Meson formatting checks print only the file path; add
`--verbose` to restore line ranges. Use `just checks-for-diff` to choose local
checks for docs, agent tooling, or player changes. `.clang-format` matches
`.editorconfig`: tabs, eight-column tab width, Linux-style braces, and no
forced line wrapping. `.clang-tidy` enables the bug-prone and clang-analyzer
checks, and `meson.format` matches the existing two-space Meson style.

Changed-code commands compare the working tree with the merge-base of
`--base REF` or `XMMS_QUALITY_BASE`, defaulting to `origin/main`. Untracked and
newly added files are checked in full; renames inspect the new path and only
lines that changed. `--all` checks every tracked and untracked file instead.
clang-format and clang-tidy receive only changed line ranges; ShellCheck, shfmt
and `meson format` ignore findings outside changed lines so legacy files are
not mass-formatted. `meson format` failures keep the changed line ranges and
diff. actionlint checks all `.github/workflows/*.yml` files and
`just --fmt --check` checks the Justfile. clang-tidy uses the selected Meson
profile's `build/<profile>/compile_commands.json`; when it is missing, run
`just setup <profile>` or select a configured profile with `XMMS_PROFILE`.

Optional tools that are absent are skipped and nothing is installed
automatically; normal `just lint` runs print one summary of the skipped tools
with `just doctor` and `--verbose` pointers, while `just lint --verbose` prints
a per-tool install hint. A present tool with an older version fails with the
required minimum and tested version (an older Meson without `meson format`
still skips with an explanation); a present tool with findings fails the gate.
Explicit `just format`, `just format-check`, and `just clang-tidy` commands
require their tool rather than skipping it.

The classifier treats local Just commands, developer and agent tooling under
`tools/`, and their standalone contract tests as agent tooling. Those changes
skip player build gates locally and in CI, while Release gates runs
`sh tools/ci-steps.sh tooling-tests` in a lightweight tooling worker. Shared
CI, guard, release, and packaging scripts remain on the player tier.

| Tool | Minimum | Tested | Notes |
| --- | --- | --- | --- |
| clang-format | 18.0.0 | 22.1.8 | Changed-line C formatting. |
| clang-tidy | 18.0.0 | 22.1.8 | Changed-line C analysis with the Meson compile database. |
| shellcheck | 0.9.0 | 0.11.0 | Changed lines in `tools/*.sh` and `tests/**/*.sh`. |
| shfmt | 3.7.0 | 3.14.1 | Changed lines in shell scripts, repository flags `-i 0 -fn -ci`. |
| actionlint | 1.7.0 | 1.7.7 | All GitHub Actions workflow files. |
| meson | 1.5.0 | 1.10.1 | `meson format` on changed Meson files; older Meson (including 1.3.2) skips with an explanation. |
| just | 1.22.0 | 1.45.0 | `just --unstable --fmt --check`. |

The Ubuntu 24.04 Cppcheck baseline is authoritative. `just pinned` runs the
pinned-image lint or build with the same image digest as CI, so host Cppcheck
2.21 differences do not hide the 2.13.0 gate result. Before pushing C changes,
run `just pinned lint`: `just lint` warns when host Cppcheck differs from
2.13.0, and `just checks-for-diff` lists the pinned command for player
changes. `tools/run-c-lint.sh` rejects suppressions for missing files or lines
on every host; under the pinned 2.13.0 profile it also rejects stale
suppressions that no longer match an active diagnostic.

## Shared build slots

All worktrees on one host coordinate through
`tools/dev-scheduler.sh`: a state directory outside every worktree
(`~/.cache/xmms-classic/build-scheduler/`) holds one native lock and one
container lock, queue markers per waiting request, and an events log.
The approved host limits are enforced as code: one foreground native
build with up to six jobs, one background container build with up to
four jobs under a four-CPU quota (`--cpus` on every runner-started
container; the job caps are hard caps — an override may lower them,
never raise them). Waiting for a slot is bounded by the approved
10-minute slot wait; interactive requests (the default) outrank queued
background requests (`XMMS_BUILD_PRIORITY=background` for polite
automation), and a deferring background waiter still times out under
its own budget. Slots ride kernel `flock`, so cancellation, timeout and
a crash release them without cleanup; stale queue markers are pruned by
owner-pid liveness and age. `just run` releases the slot and closes the
per-worktree lock before it execs the player, so playback never holds a
build slot. `just build` is the launch-free bounded native build.

## Hook-build retirement

Git hooks do not rebuild the tree: `post-merge` and `post-checkout` keep only
their beads tracker sections, and `post-rewrite` is gone. After a checkout,
merge or rebase a direct launch may run stale code — `just run` and
`just build` are the freshness gates. The design and acceptance criteria live
in [docs/parallel-development.md](parallel-development.md).

## Development profiles

Each worktree has a persistent ID created at setup, stored in the worktree's
Git admin area (`<main-repo>/.git/worktrees/<name>/xmms-profile-id`), outside
the checkout. Removing the worktree and checking out a fresh one at the same
path mints a fresh ID. The profile data itself lives in the home directory
and survives worktree removal until explicitly deleted:

```text
~/.local/share/xmms-classic/worktree-profiles/<id>/
  user/     XMMS_USER_DIR: settings, playlists
  tmp/      private TMPDIR: filesystem control sockets, no shared
            abstract socket names
  logs/     build logs from just run/build
  runs/     per-run state; failure runs are kept, success is cleaned up
  mcp/
    user/   separate XMMS_USER_DIR for GTK inspection
    tmp/    separate TMPDIR for inspection control sockets
    logs/   build logs from just setup-mcp/run-mcp
    runs/   per-run inspection state
    active.pid  live inspection player record for reset/delete protection
~/.cache/xmms-classic/worktree-profiles/<id>/
  focused/  private writable build copy reused by focused runs only;
            wiped automatically after an interrupted build
```

`tools/worktree-profile.sh` manages the registry: `ensure` (idempotent,
run by the Just recipes), `mcp-ensure` (idempotent, creates the separate MCP
profile and prints its paths), `mcp-reset` (remove and recreate only the MCP
profile), `list` (retained profiles by ID and last known path),
`delete <id>` (profile plus cache, explicit only), and
`prune-cache <id|path>` (drop only the container build cache, for example
after a direct `git worktree remove`). Deletion and cache pruning refuse while
a development or MCP player or its control socket is active; MCP reset refuses
the same way for that worktree's MCP profile and leaves the development
profile alone. Inspection launches fail with a diagnostic instead of falling
back when the MCP profile cannot be created or validated.

The player core and the control clients it spawns inherit `XMMS_USER_DIR`
and `TMPDIR`, so a worktree's player, its preferences client and its vis
clients share one private profile and one private control socket. Direct
uninstalled launches of `build/<profile>/xmms/xmms-classic`,
`prefs/xmms-prefs`, `vis/xmms-vis` or `wmxmms/wmxmms` resolve the same
persistent worktree profile before reading settings or sending commands, so
IDE and debugger starts agree with `just run` across build variants. A
replacement checkout at the same path gets a fresh profile ID. Installed
and packaged binaries, including portable builds, keep the normal
`~/.xmms` profile and default forwarding.

An explicit `XMMS_USER_DIR` value is preserved for settings, while the
control socket still uses the worktree profile's private `tmp`; matching MCP
paths keep their own `mcp/tmp`. `XMMS_CONFIG` is a build helper variable not
read at runtime, so it does not skip worktree resolution.
`XMMS_TEST_ISOLATION=1`, set by the Meson test environment, skips automatic
resolution so tests keep their private environment. `just run`, debugger
launches and MCP launches already set that explicit environment. For an
inspection player, use the MCP paths printed by
`tools/worktree-profile.sh mcp-ensure`; `just run-mcp` unsets
`XMMS_SOCKET_ABSTRACT` and `XMMS_CONFIG` so it cannot fall back to an
installed player's settings or shared abstract socket. Symlinked or
canonically overlapping profile directories are rejected. If the worktree
profile cannot be created, validated or written, the direct launch exits
with a diagnostic before reading the user's settings or opening or
contacting a control socket.

## Concurrent profile coexistence

`tests/pytest/test_profile_coexistence.py`
(`just test test-profile-coexistence`) is the local coexistence scenario. It runs a simulated installed player, two
disposable Git worktree profiles through the `just run` wrapper backend, two
separate MCP profile players and a direct automated-test-profile player at
once on the runner's private Xvfb display, using generated silent WAV
fixtures and a null ALSA device. It changes one shared preference and
playlist entry per profile, checks targeted control commands, restarts
manual and inspection profiles, refuses and performs MCP resets across
worktrees, compares direct and wrapper launches in the source worktree with
private roots, and forces a profile failure while other players stay active.

Expected isolation and safe failure behaviour:

- Settings and playlists live only under each profile's settings root.
  Changes persist across restart and never appear in another profile.
- Control commands follow the profile's private filesystem `TMPDIR`, not its
  settings directory. A client with another profile's settings directory but
  a profile's socket `TMPDIR` reaches that socket's player; an unrelated
  `TMPDIR` reaches no player.
- The MCP profile is separate from the worktree development profile. Reset
  refuses while its player or socket is live and otherwise removes only the
  MCP settings, playlists and sockets. A relaunched MCP player starts fresh
  while other profiles keep their state.
- Broken profile roots and failed inspection launches exit nonzero with a
  diagnostic before reading or writing fallback settings or contacting an
  active player's socket.

The scenario uses only temporary `HOME`, XDG roots, disposable worktrees and
sentinel directories; it never addresses the real user profile or network
services. When a `build/mcp` MCP-enabled binary and gtk-mcp prefix are
available (for example `XMMS_GTK_MCP_PREFIX=$HOME/.local just test
test-profile-coexistence` after `just setup-mcp` and building that tree), the
MCP player launches through `run-mcp` and is checked to load the agent
library. Otherwise the same profile checks use the ordinary binary and the
MCP-enabled check reports as skipped, so ordinary builds remain usable with
MCP disabled.

## Source archive and package checks

`just ci` runs the encoding, comment-ratio, file-length and architecture
guards, C lint, the Meson GCC/Clang build and test trees, and the offline
source archive verification (`tools/source-archive.sh`), using the same
`tools/ci-steps.sh` steps as GitHub Actions. The full suite includes the
pytest scenarios through the locked uv environment. `just dist` builds and
verifies the archive locally; full verification requires `uv` and a warm uv
cache (warm it with `tools/ci-provision-pytest.sh` or provision once online),
provisions the extracted tree's environment offline into a temporary venv
outside the source, and preserves `meson-logs/testlog.json`. Packaging-only
archive checks accept `XMMS_ARCHIVE_TEST_SELECTION=pr`. `just package
<format>` builds and gates each maintained package format in containers where
the host differs from Ubuntu 24.04. All require no credentials; publishing
stays in the workflows.
