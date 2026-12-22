# Worktree development profiles and local container checks

How one developer works on several XMMS features in parallel worktrees on
one desktop: `make run`, `make test-local TESTS=...` and `make gate-local`,
as approved in [docs/parallel-development.md](parallel-development.md).
The design there stays normative; this page records what is implemented and
where state lives.

## Commands

| Command | What happens |
| --- | --- |
| `make run` | Bring the native build up to date (10-minute bound behind the per-worktree build lock and the shared native slot), then launch `./xmms/xmms-classic` with this worktree's development profile. A failed or timed-out rebuild stops the launch. |
| `make build` | The same bounded native build without launching the player — for preparing a debugger session or validating the scheduler. |
| `make test-local TESTS=test-xentry` | Build and run the named tests in a fresh disposable container (10-minute bound, 2 minutes per test executable). Names resolve against the tests/Makefile inventory; unknown or empty selections are rejected. |
| `make test-local` | Run the documented smoke suite in the same environment: `test-xentry`, `test-util-header`, `test-xmms-paths`, `test-charset-repair`, `test-ctrlproto`, `test-ctrlsocket-address`, `test-text-filter`, `test-jtf-search`, `test-eq-state`, `test-vis-frame`. |
| `make gate-local` | The full CI gate — configure, build, check, lint, offline archive verification — in clean containers, one per step, within a 45-minute overall bound. Nothing is reused across gate runs. |

Every bound kills the owned process tree and any container on timeout,
keeps a log naming the stalled operation, and fails without retrying.
Manual playback and debugger sessions are exempt.

## Meson profiles with Just

`just` is an optional command runner for the Meson build; the `make`
commands above stay available during the migration.

| Command | What happens |
| --- | --- |
| `just` / `just --list` | List commands. |
| `just doctor` | Check Meson >= 1.3.2, Ninja, a C compiler, pkg-config and the required GTK4/GLib/GModule/epoxy/X11/Xext/zlib dependencies, and report optional ccache, debugger and clangd recommendations with Ubuntu install suggestions. Never installs anything; exits nonzero only when required items are missing. |
| `just setup [profile]` | Configure `build/<profile>/` (`debug` default; also `release`, `debugoptimized`, `asan`, `ubsan`, `tsan`, `coverage`, `ci`). |
| `just build [profile]` | Configure a missing profile, then build through the shared native slot, per-worktree lock, 10-minute bounds and profile logs. `XMMS_BUILD_JOBS` may lower the approved six-job cap. |
| `just run [profile] [args...]` | Build, release the slot and lock, then launch `build/<profile>/xmms/xmms-classic` with the worktree's `XMMS_USER_DIR`/`TMPDIR` and `XMMS_SOCKET_ABSTRACT` cleared. |
| `just test [test names...]` | Build the selected profile (`XMMS_PROFILE`, default `debug`) through the scheduler, then run focused Meson tests with `--no-rebuild` under bounds. With no names it runs the canonical `smoke` suite. |
| `just test-suite <suite>` | Run one canonical Meson suite: `unit`, `integration`, `plugins`, `audio`, `ui`, `pixel`, `smoke`, `packaging`, or `portability`. Unknown suites are rejected. |
| `just smoke` | Run the canonical ten-test smoke suite through the Meson test runner; GUI tests start their own Xvfb as needed. |
| `just check` | Run the local verification gate in order: build `debug`, focused sanity tests, `just lint`, and the `smoke` suite. Compose existing recipes, fail fast, and print each step. |
| `just ci` | Run the full required verification with the same commands GitHub Actions runs (shared `tools/ci-steps.sh` steps): the ci.yml encoding, comment-ratio and file-length guards; the Autotools configure, build, test and lint path; the offline source archive verification; and the Meson dual build with GCC and Clang (an absent Clang is an honest skip, never an install). Runs natively under the shared native slot and the approved gate bound, keeps credentials and publishing in the workflows, and leaves the pinned-distro half to `make gate-local`. |
| `just deep-check` | Run the extended gate in order: ASan, UBSan, coverage, the controlled warning policy for available GCC/Clang compilers, TSan, and Valgrind; optional TSan/Valgrind skips exit zero honestly. |
| `just release-check` | Verify that `VERSION` agrees with `configure.in`, generated `configure`, Meson's `VERSION` reader, Snap metadata, and a non-empty `CHANGELOG.md` release entry. |
| `just release-prepare <version>` | Update `VERSION`, `configure.in`, generated `configure`, and `CHANGELOG.md`, write ignored `release-notes.md`, and run the release check. No commit, tag, workflow dispatch, or publication is performed. |
| `just dist` | Build `xmms-$VERSION.tar.gz` and verify it offline without Git metadata: configure, compile, run required tests, stage and uninstall an install, check `distclean` cleanup and source integrity, and report archive and core binary SHA-256 checksums. Supports `SOURCE_DATE_EPOCH`. |
| `just package <format>` | Shared entry point for `deb`, `appimage`, `snap`, or `all`: create the ignored `dist/` layout, check the format's tools, then run the format recipe. The recipes build and verify `dist/deb/`, `dist/appimage/`, and `dist/snap/`. Existing `make` package targets stay available. |
| `just package-check <format>` | Report missing tools for `deb`, `appimage`, `snap`, or `all` with Ubuntu install suggestions, without installing anything. |
| `just package-clean [format]` | Remove generated `dist/` artifacts for one format or `all` (default), preserving unrelated files and the existing `make` artifact directories. See [PACKAGING.md](PACKAGING.md) for the layout and `tools/package-smoke.sh`. |
| `just warning-policy [args...]` | Build clean temporary profiles with `-Dwerror=true` for each available compiler and report the recorded warning flags; missing compilers are skipped without installing anything. |
| `just asan [tests...]` | Build and run the compiled smoke tests (or named compiled tests) under AddressSanitizer/LeakSanitizer with bounded runtime options and narrow suppressions; fails on findings. |
| `just ubsan [tests...]` | Build and run the same bounded set under UndefinedBehaviorSanitizer with `halt_on_error=1`; fails on findings. |
| `just tsan [tests...]` | Probe and build ThreadSanitizer support, then run the bounded set; skips cleanly with an install-free message when the compiler or runtime is unsupported. |
| `just valgrind [tests...]` | Build the debug profile's compiled smoke tests (or named tests) and run each under Valgrind memcheck with per-test logs under `build/valgrind/`; skips when Valgrind is unavailable. |
| `just coverage [tests...]` | Build the `coverage` profile, run the canonical `unit` suite (or named compiled tests), and write HTML, Cobertura XML, gcovr JSON, and summary line/branch reports per component and aggregate under `build/coverage/reports/`. |
| `just lint [--base REF\|--all]` | Run the mandatory Cppcheck baseline, changed-code clang-format and clang-tidy, and the available ShellCheck, shfmt, actionlint, `meson format`, and `just --fmt --check` checks. |
| `just format [--base REF\|--all]` | Format only changed C lines with clang-format; untracked files are formatted in full and renames use the new path. |
| `just format-check [--base REF\|--all]` | Check changed C lines with `clang-format --dry-run --Werror` without writing files. |
| `just clang-tidy [--base REF\|--all]` | Run changed-code clang-tidy against `build/<profile>/compile_commands.json` (`XMMS_PROFILE`, default `debug`). |
| `just bench-build [args...]` | Run `tools/bench-build.py` for one default native scenario (`--sections metadata,native --configs default --native-reps 1`), bounded by the focused-run limit, writing `build/bench-build/results.json`; extra arguments are appended to the script arguments. |
| `just debug [profile] [args...]` | Build through the scheduler, release the slot and lock, then launch the player under `gdb` (or `lldb`, or `XMMS_DEBUGGER`) with the worktree profile environment. Debugger sessions are not bounded. |
| `just debug-prefs [profile] [args...]` | Same as `debug` for `build/<profile>/prefs/xmms-prefs`. |
| `just debug-vis [profile] [args...]` | Same as `debug` for `build/<profile>/vis/xmms-vis`. |
| `just debug-test <name> [args...]` | Build `XMMS_PROFILE` (default `debug`), then debug the compiled executable in `build/<profile>/tests/` from that directory; shell-only tests are rejected with the matching `just test` hint. |
| `just clangd [profile]` | Ensure the profile setup exists, then write a gitignored `.clangd` with a relative `CompilationDatabase: build/<profile>`. No absolute paths are committed. |
| `just setup-mcp` | Configure the isolated `build/mcp` with `-Dgtk-mcp=enabled`, detecting gtk-mcp from pkg-config, `XMMS_GTK_MCP_PREFIX`, `$HOME/.local`, or normal search paths. Missing files fail with an actionable message and install nothing. |
| `just run-mcp [args...]` | Build `build/mcp` through the scheduler, release the slot and lock, add the detected gtk-mcp library directory to `LD_LIBRARY_PATH`, and launch the MCP-enabled player with the worktree profile environment. |
| `just clean [profile]` | Bounded `meson compile --clean` for the selected profile only. |
| `just distclean` | Remove the known profile directories and isolated `build/mcp` under `build/`; leave worktree profiles and unrelated files alone. |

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

Profiles are independent of the worktree development profile: selecting
`release` keeps the same profile ID, settings, temporary directory and logs.
When `ccache` is installed it uses the shared XDG cache (override with
`XMMS_CCACHE_DIR`) with `CCACHE_BASEDIR` set to the worktree root; the `ci`
profile and `XMMS_CCACHE=0` use an uncached path. `ccache` is optional.

## Formatting and quality checks

`just lint` keeps Cppcheck mandatory through `tools/run-c-lint.sh` and its
reviewed `tools/cppcheck-suppressions.txt` baseline, then runs the incremental
quality checks in `tools/run-quality.py`. `.clang-format` matches
`.editorconfig`: tabs, eight-column tab width, Linux-style braces, and no
forced line wrapping. `.clang-tidy` enables the bug-prone and clang-analyzer
checks, and `meson.format` matches the existing two-space Meson style.

Changed-code commands compare the working tree with the merge-base of
`--base REF` or `XMMS_QUALITY_BASE`, defaulting to `origin/main`. Untracked and
newly added files are checked in full; renames inspect the new path and only
lines that changed. `--all` checks every tracked and untracked file instead.
clang-format and clang-tidy receive only changed line ranges; ShellCheck, shfmt
and `meson format` ignore findings outside changed lines so legacy files are
not mass-formatted. actionlint checks all `.github/workflows/*.yml` files and
`just --fmt --check` checks the Justfile. clang-tidy uses the selected Meson
profile's `build/<profile>/compile_commands.json`; when it is missing, run
`just setup <profile>` or select a configured profile with `XMMS_PROFILE`.

Optional tools that are absent are skipped with an install hint, and nothing is
installed automatically. A present tool with an older version fails with the
required minimum and tested version; a present tool with findings fails the
gate. Explicit `just format`, `just format-check`, and `just clang-tidy`
commands require their tool rather than skipping it.

| Tool | Minimum | Tested | Notes |
| --- | --- | --- | --- |
| clang-format | 18.0.0 | 22.1.8 | Changed-line C formatting. |
| clang-tidy | 18.0.0 | 22.1.8 | Changed-line C analysis with the Meson compile database. |
| shellcheck | 0.9.0 | 0.11.0 | Changed lines in `tools/*.sh` and `tests/**/*.sh`. |
| shfmt | 3.7.0 | 3.14.1 | Changed lines in shell scripts, repository flags `-i 0 -fn -ci`. |
| actionlint | 1.7.0 | 1.7.7 | All GitHub Actions workflow files. |
| meson | 1.5.0 | 1.10.1 | `meson format` on changed Meson files; older Meson (including 1.3.2) skips with an explanation. |
| just | 1.22.0 | 1.45.0 | `just --unstable --fmt --check`. |

The Ubuntu 24.04 Cppcheck baseline is unchanged; `make lint` remains available
and authoritative during the migration.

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
owner-pid liveness and age. `make run` releases the slot and closes the
per-worktree lock before it execs the player, so playback never holds a
build slot. `make gate-local` holds the container slot per step, so a
focused `test-local` from another worktree can interleave between gate
steps. `make build` (`tools/dev-build.sh`) is the
launch-free form of the native build.

## Hook-build retirement

Since xmms-classic-bli.3 the Git hooks do not rebuild the tree:
`post-merge` and `post-checkout` keep only their beads tracker sections,
and `post-rewrite` (which never had one) is gone. After a checkout,
merge or rebase a direct launch may run stale code — `make run` and
`make build` are the freshness gates. The design and acceptance criteria
live in [docs/parallel-development.md](parallel-development.md).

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
  logs/     build logs from make run
  runs/     per-run container state; failure runs are kept, success is
            cleaned up
~/.cache/xmms-classic/worktree-profiles/<id>/
  focused/  private writable build copy reused by focused runs only;
            wiped automatically after an interrupted build
```

`tools/worktree-profile.sh` manages the registry: `ensure` (idempotent,
run by the make targets), `list` (retained profiles by ID and last known
path), `delete <id>` (profile plus cache, explicit only), and
`prune-cache <id|path>` (drop only the container build cache, for example
after a direct `git worktree remove`).

The player core and the control clients it spawns inherit `XMMS_USER_DIR`
and `TMPDIR`, so a worktree's player, its preferences client and its vis
clients share one private profile and one private control socket. Manual
`wmxmms` or debugger launches must export the same variables, printed by
`tools/worktree-profile.sh ensure`. Direct `./xmms/xmms-classic`
invocation is unchanged and still uses the usual `~/.xmms` profile.

## Container checks

Rootless Podman runs the same digest-pinned Ubuntu Noble image CI pins
(see `ci/Dockerfile` and the `IMAGE` line in
`.github/workflows/release-gates.yml`); override with `XMMS_CI_IMAGE` only
for deliberate local rebuilds. The image is pulled before an offline run
starts; a failed pull stops the run. Containers run with `--init --rm
--network=none`, no host session sockets, no audio devices and no ALSA
null override, matching CI device isolation.

Before each run the sources are snapshotted: tracked and untracked-but-not-
ignored files, including uncommitted edits and deletions, excluding build
products, Git metadata and local tracker state. If the tree changes during
capture the run fails and can simply be rerun. Focused runs sync that
snapshot into the per-worktree build copy and reuse its compilation
outputs; gate runs build from scratch in clean containers. Runtime state
stays out of the cache, each run gets its own Xvfb display, session bus,
HOME, runtime dir and TMPDIR, and per-test logs are kept for failures.
