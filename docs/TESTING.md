# Testing XMMS Classic

For the division of local, PR, nightly and release checks, see the
[testing strategy](testing-strategy.md). The commands below describe the
current implementation.

Tests are registered in [`tests/meson.build`](../tests/meson.build) with the
expected inventory in [`tests/expected-inventory.json`](../tests/expected-inventory.json);
the current 238-test classification (197 native, 41 pytest scenarios) is in
[test-classification.md](test-classification.md). Suites are `unit`,
`integration`, `plugins`, `audio`, `audio-stress`, `ui`, `pixel`, `smoke`,
`packaging`, and `portability`; a test can belong to several suites. Native C
and shell tests live under `tests/`; black-box Python scenarios live under
`tests/pytest/` and run through the locked uv environment and TAP launcher.
The named `audio-fast`, `audio-standard`, `audio-full`, `audio-corrupt`, and
`audio-output` selections are described below, and `audio-stress` is the
extended sanitizer/failure-injection suite described under
[Extended audio stress and sanitizers](#extended-audio-stress-and-sanitizers).
Build prerequisites and options are in [BUILDING.md](BUILDING.md); package
builds and smoke checks are in [PACKAGING.md](PACKAGING.md).

## Commands

```sh
just test                           # build debug and run the canonical smoke suite
just test test-xentry test-eq-state # focused tests
just test-suite unit                # one canonical suite
just test-suite pr                  # current PR player selection
just test-suite pr-deferred         # window checks temporarily outside PRs
just test-suite full                # unrestricted manual selection
just test-suite audio-fast          # only the fast audio portion of PR CI
XMMS_TEST_SELECTION=pr just ci      # local required PR gate
just ci                             # local manual gate, unrestricted by default
just test-audio                     # standard deterministic local audio tests
just test-audio-full                # all offline audio tests, including bounded read
just test-audio-corrupt             # generated damage and malformed metadata
just test-audio-output              # output timing/failure simulation without a sound server
just smoke
just preflight                      # deterministic offline final-revision preflight
just check                          # build, lint, smoke
meson test -C build/debug --print-errorlogs
meson test -C build/debug --suite plugins
```

Focused Just tests build the selected profile (`XMMS_PROFILE`, default
`debug`) through the shared scheduler and run `meson test --no-rebuild`.
Because default builds stay player-and-runtime-only, every test caller first
establishes the selected tests' on-demand artifacts; see
[Fresh on-demand test artifacts](#fresh-on-demand-test-artifacts) below.
Plain `meson test -C build/<profile> <name>` also works from a configured
profile: Meson builds the named test and its declared dependencies, including
non-default test targets. `meson test --no-rebuild` requires a preceding build
or a freshness proof (see below). GUI tests start their own Xvfb display
through `tests/meson/run-test.sh` and do not need an outer `xvfb-run`. Tests
that need X11 or Xvfb report an explicit skip when the display helper is
unavailable.

`just preflight` runs the deterministic offline final-revision check on the
incremental `build/preflight/` profile: static guards, lint, a ffaudio-enabled
build, the shared PR selection (38 core tests plus the 18-test `audio-fast`
suite) and the offline packaging contract suite, for 66 selected tests and
their required TAP cases. It requires `uv` and a provisioned worktree `.venv`
or warm uv cache for the pytest-backed PR cases; provision the environment
once with `tools/provision-pytest-env.sh` before an offline run. Preflight
rejects missing prerequisites, failed checks, omitted cases and required or
unexpected skips, while allowing documented optional feature skips only when
the matching feature artifact is absent. It leaves user profiles untouched and
keeps stress, live services and hardware outside the run. See
[dev-profiles.md](dev-profiles.md) for the focused, routine and final-revision
workflow.

## Fresh on-demand test artifacts

Default builds produce player and runtime artifacts only. Every target in
`tests/meson.build` sets `build_by_default: false`, and every test that
consumes a build product through its command, arguments or environment
declares that product in `depends:` (executables, staged plugin stamps and
generated fixtures). `tools/check-test-targets.py` runs as the required
`test-build-target-audit` test and rejects a new default test target or a
test that refers to a `tests_build_dir/` product without `depends:`. When
adding a test, put build/staging dependencies in `depends:` and keep test-only
targets non-default; plain `just build` and `just run` must stay free of test
artifacts. Every test and build caller establishes freshness before relying on
`--no-rebuild`:

- `tools/test-selection-targets.py` resolves a test selection (names,
  `--suite`, or `--all`) against the build directory's Meson introspection
  and prints the exact build.ninja outputs the selected tests declare via
  `depends:` — executables, staged plugins and generated fixtures.
- `tools/ensure-test-artifacts.sh` builds those outputs with `ninja`
  (no-op when already fresh). It is the freshness proof shared by callers
  that run `meson test --no-rebuild` directly.
- `tools/meson-test-selection.sh` freshens the pr selection (core and
  quarantine tests plus `--suite audio-fast`) or the full selection before
  running, so preflight and `just test-suite pr|full` are fresh by
  construction. Unsupported diagnostic selections are rejected earlier by
  the dev-just name validation; unknown test or suite names fail with a
  clear error and exit status 2.
- `tools/dev-just.sh` freshens named tests, suites and diagnostics through
  the shared scheduler, per-worktree lock and bounded logs before the
  bounded `--no-rebuild` run.
- `tools/preflight.sh` freshens `--suite packaging` before its packaging
  contract suite.
- `tests/meson/run-test.sh` rejects a missing pytest environment with an
  actionable message telling you to run `tools/provision-pytest-env.sh`; it
  never downloads or auto-provisions. Provision once (online, or `--offline`
  with a warm uv cache) before running pytest-backed selections.
- Run `sh tools/ensure-test-artifacts.sh <build-dir> <name>...`,
  `--suite <suite>` or `--all` directly before a hand-invoked
  `meson test --no-rebuild` when you are not using a Just or selection
  helper.

Caller audit for remaining `--no-rebuild` uses:

| Caller | Freshness |
| --- | --- |
| `tools/build-appimage.sh` | `meson compile` immediately before `meson install --no-rebuild` |
| `tools/source-archive.sh` | `meson compile` of the verify tree before `meson install --no-rebuild`; test phase freshens through `meson-test-selection.sh` |
| `tools/ffmpeg-build-check.sh` | `meson compile -C "$build_dir"` before each test block |
| `tools/nightly-audio-stress.py` | `meson compile` of the sanitizer build tree before each `--no-rebuild` matrix |
| `tools/dev-build.sh`, `tools/dev-meson.sh` | Build default targets only; never run tests |
| `tools/classify-changes.sh` | Does not run Meson builds or tests |
| `.github/workflows/*.yml` | Run builds and tests through the helpers above |

`--no-rebuild` without a preceding build or freshness proof remains an
explicit expert override: `meson test --no-rebuild` invoked by hand after a
known-fresh build.

## Python tests with uv and pytest

Black-box CLI, process, filesystem, control-socket, UI and generated-media
scenarios live under `tests/pytest/`. The application build and native test
suites stay independent of uv and pytest; ADR 0011 keeps Meson and Ninja
authoritative, and Meson still selects and schedules every test.
`tests/meson/run-test.sh` keeps ownership of private profiles, displays,
deadlines and descendant cleanup. See [test-classification.md](test-classification.md)
for which tests are pytest scenarios and which remain native.

### Pytest layout and environment

| Path | Purpose |
| --- | --- |
| `pyproject.toml`, `uv.lock` | Locked Python test environment (`pytest>=8,<9`, Python >= 3.11, `pythonpath = ["tests/pytest"]`). |
| `tools/provision-pytest-env.sh` | Local worktree environment sync, offline sync and validation. |
| `tools/ci-provision-pytest.sh` | CI/archive cache warm: installs pinned uv when absent, seeds the uv-managed Python, proves offline re-provisioning, then runs `--check`. |
| `tests/pytest/run-cases.sh` | Meson-launched wrapper that selects the provisioned environment interpreter and runs `tap_runner.py`. |
| `tests/pytest/tap_runner.py` | Validates the environment stamp and translates pytest results to TAP with stable slash-prefixed case paths. |
| `tests/pytest/conftest.py`, `fixture_support.py` | Fixtures and helpers: isolated HOME/profile, temporary sockets, child process groups with deadlines and generated WAV files. |
| `tests/pytest/x11_support.py`, `window_support.py`, `scale_scenario.py`, `prefs_fake_server.py`, `coverviewerxp_*.py`, `jtf_search_ui.py` | Shared X11/XTest, window, scale, preferences fake-server and UI scenario helpers. |
| `tests/pytest/test_*.py` | Scenario files and the sample/tooling cases. |

The environment is worktree-local at `.venv/` (gitignored). Override it with
an absolute `XMMS_PYTEST_VENV_DIR` when a test needs a disposable environment
outside the source tree; `tools/source-archive.sh` uses that for extracted
archives. The stamp `.venv/xmms-pytest.stamp` fingerprints `uv.lock`,
`requires-python` from `pyproject.toml` and `tests/pytest/tap_runner.py`.
Provisioning serializes on a lock under `${TMPDIR:-/tmp}` keyed by the
environment path, builds into a sibling temporary directory, writes the
stamp, and atomically renames the environment into place, so parallel test
processes cannot observe a half-built venv.

Provision or validate the environment:

```sh
tools/provision-pytest-env.sh             # first provision; may download
tools/provision-pytest-env.sh --offline   # warm run; no network access
tools/provision-pytest-env.sh --check     # validate without changing
uv lock --check                           # verify uv.lock matches pyproject.toml
```

`uv.lock` is committed and must never change during a test run. Provisioning
uses `uv sync --frozen`; a test run never updates the lockfile and never
falls back to a global `pytest`. Missing `uv`, a missing or stale environment
or a wrong interpreter fails with an actionable message. Warm runs are fully
offline: the first online provision populates the uv wheel and interpreter
caches, and later `--offline` runs download nothing. `UV_CACHE_DIR` and
`UV_PYTHON_INSTALL_DIR` control those caches; CI keeps both inside
`.uv-cache` and keys the cache on `uv.lock`.

To update dependencies, edit `pyproject.toml`, run `uv lock`, commit both
files, and re-provision with `tools/provision-pytest-env.sh` (online once,
then verify `--offline --check`). `tests/meson/run-test.sh` never provisions:
a missing `.venv/bin/python` fails with the actionable provision command, so
provision a fresh worktree once before running pytest-backed selections. Warm
selections run offline from the existing `.venv`.

Run pytest through the TAP launcher, always with the environment interpreter
(or through `just test <name>`, which does this for you):

```sh
.venv/bin/python tests/pytest/tap_runner.py tests/pytest/test-sample-cases.py -k passes
tests/pytest/run-cases.sh -k passes tests/pytest/test-sample-cases.py
just test test-pytest-cli-cases
```

The complete `test-sample-cases.py` file intentionally includes failing and
teardown-failing cases to exercise the TAP mapping; `-k passes` selects a
passing case for a quick smoke check.

stdout carries TAP version 14 with one stable slash-prefixed path per pytest
parameter (for example `ok 1 /cli/help/short`); pytest node IDs and captured
output stay in the `# ` diagnostic blocks. Collection errors, setup and
teardown failures surface as `not ok` results and a non-zero exit;
`run-test.sh` keeps reporting timeouts through its own diagnostics.

### Adding a Python scenario and case path

1. Add `tests/pytest/test_<name>.py` with pytest functions and, when needed,
   `pytest.mark.parametrize` ids. Use `fixture_support.py`/`conftest.py`
   fixtures (`isolated_home_fixture`, `test_profile`, `unix_socket`,
   `child_factory`, `wav_fixture`) and existing scenario helpers instead of
   adding private copies or binary fixtures. Keep tests offline and
   deterministic: generated media, private temporary paths, explicit
   deadlines, no wall-clock assertions, no live sound server or external
   network.
2. Choose a stable case path. `tap_runner.py` derives it from the pytest node
   ID: files under `tests/pytest/` drop that prefix and `.py`; each component
   drops a leading `test_` or `test-` and splits on `_` and `-`; the function
   name is appended the same way; parameters follow, split on `_` and `-`.
   For example `tests/pytest/test_cli.py::test_help[short]` becomes
   `/cli/help/short`, and `test-sample-cases.py` parametrized `short` becomes
   `/sample/cases/parametrized/short`. Pick function and parameter names to
   make those paths readable and treat them as stable after registration.
3. Register the test in `tests/meson.build` with `test_runner` and
   `tests_source_dir / 'pytest' / 'run-cases.sh'` followed by the pytest
   arguments/file. Add `--xvfb` (and `--geometry` or `--require <path>` when
   the scenario needs them) before the launcher; pass built paths through
   `env:` such as `XMMS_CLASSIC_BIN`, `XMMS_PROFILE_CLIENT`,
   `XMMS_PACING_OUTPUT`, `XMMS_SOURCE_ROOT` and `XMMS_BUILD_ROOT`. Declare every
   consumed executable, plugin stage or generated fixture in `depends:`, set
   `build_by_default: false` on its target, choose the suites, timeout and
   `is_parallel: false` to match nearby scenarios. The
   `test-build-target-audit` guard enforces the non-default and `depends:`
   rules.
4. Add or update the matching entry in `tests/expected-inventory.json`:
   suites identical to Meson, `policy` (`required` or `optional`),
   `required_cases` with the exact slash paths, `exact_cases: true` for exact
   scenarios, and `skip_policies`/`allowed_case_skips` with exact reason text
   and either `missing_command` or `absent_artifacts`. Update `pr`/`pr.areas`,
   `ui_case_sets` or `nightly` metadata when the scenario affects selection.
   Keep `docs/test-classification.md` and `.json` current. Run
   `sh tests/test-inventory.sh . build/<profile>` and
   `tools/check-test-inventory.py --meson-build-dir build/<profile>` for the
   registered/executed contract.
5. Run `just test <name>` while iterating (it freshens the on-demand native
   artifacts; provision the locked uv environment once first), then run
   the affected selection and `sh tools/ci-steps.sh meson-test build/ci full`
   before handing off a broad change. For an offline check on a fresh
   checkout, provision once with network available, then run with the warm
   cache; a missing or stale environment fails rather than skipping.

### Failure diagnostics

Provisioning failures name the missing `uv`, stale/missing environment or
failing `uv sync` command and tell you to run `tools/provision-pytest-env.sh`;
`tools/provision-pytest-env.sh --check` validates without changing anything.
Pytest failures keep the TAP case path (`not ok N /...`) on stdout, the
original node ID and captured output in the following `#` diagnostic block,
and a non-zero process exit. Timeouts and stuck descendants are reported by
`tests/meson/run-test.sh` with its `TIMEOUT`/`WATCHDOG` diagnostics.
`tools/test-report.py` preserves pytest node IDs in failure reports, and
`tools/meson-test-selection.sh` prints a failed test's full stdout and stderr
from Meson's JSON log. See [Diagnosable test failures](#diagnosable-test-failures).

The guard tests
(`meson test -C build/debug test-pytest-env-guard test-pytest-tap-mapping test-pytest-wiring`)
cover the provisioning refusals, TAP mapping and registration contract.

### CI and nightly provisioning

The `Pytest scenarios (ubuntu-24.04)` job in `ci.yml` restores the workspace
uv cache, runs `tools/ci-provision-pytest.sh` (installs pinned uv 0.13.10 when
the image lacks it, seeds the uv-managed Python, proves the warm cache can
re-provision offline and validates with `--check`), configures and builds
`build/pytest` offline, then runs the required pytest registrations
`test-pytest-env-guard`, `test-pytest-tap-mapping`, `test-pytest-sample-cases`,
`test-pytest-wiring` and `test-pytest-cli-cases` with `--no-rebuild`. A
missing or stale environment fails the job instead of skipping the pytest
tests. Release-gates and nightly Meson/archive jobs restore the same
`UV_CACHE_DIR` inside `.uv-cache` and run `tools/ci-provision-pytest.sh`
before a test selection that includes pytest scenarios or before offline
archive verification, so the extracted tree can provision its locked
environment without network access. The dedicated CI job and the release-gate
PR selection together keep the pytest harness contracts and migrated scenarios
required; nightly runs the same full set through the locked environment.

## Audio selections

The audio recipes build the selected profile and then use
`meson test --no-rebuild --suite`. Every `audio-fast` test also has
`audio-standard` and `audio-full`, and every standard test also has
`audio-full`. This keeps local and PR commands on the same Meson test paths.

* PR fast (`audio-fast`, 18 tests). Playback and probing:
  `test-input-plugin`, `test-ffmpeg-probe`, `test-ffmpeg-decoder`,
  `test-ffaudio-file-info`, `test-ffaudio-configure`, and
  `test-ffaudio-ownership`. Loopback HTTP/HTTPS cancellation is
  `test-ffaudio-network`. Generated fixtures and
  representative damage are `test-audio-fixtures`, `test-vorbis-comments`,
  `test-ffaudio`, `test-ffaudio-variations`, and `test-audio-tags`.
  AAC/ALAC/ADTS coverage runs through the ffaudio harness, including
  trailing data with `moov` before and after `mdat`, truncated and
  invalid box trees, encryption markers, DRM/video-only rejection, stream
  selection, `.m4v`, attached pictures, equalizer bypass and an enabled
  migrated curve; File Info covers malformed duration and bitrate as unknown.
  Simulated output: `test-audio-output`. Metadata and linkage:
  `test-audio-artwork`, `test-abi-compat`, and
  `test-plugin-linkage`. Playlist baselines and host recovery:
  `test-playlist-model` and `test-ffaudio-playlist`. The ffaudio cases include
  the #240 M4A trailing-data regression and the #241 stuck-output EOF and
  drain regressions. `test-ffaudio-network` covers loopback TLS verification, redirects,
  HTTP proxies and HTTPS CONNECT tunnels, stalled DNS/connect/headers/
  prebuffer/reads, truncation, disconnect, retry and EOF, plugin startup and
  paused stops, no-network selection/metadata, and cleanup without a leaked
  worker. Offline loopback radio stations cover HTTP/HTTPS ICY titles,
  bounded malformed metadata, unknown duration, disabled seeks, pause,
  reconnect limits, error reporting, file switches and shutdown cleanup.
  `test-ffaudio` also covers preference defaults, legacy upgrade,
  repeated migration, rollback preservation, title overrides, WAV 12-bit
  known samples, extensible/float/companded parity, malformed headers and
  WAV equalizer bypass with an enabled migrated curve;
  `test-ffaudio-configure` exercises the GTK4 dialog, and
  `test-ffaudio-ownership` checks enabled and disabled input ownership for
  playback, title and File Info and that disabling ffaudio leaves no legacy
  WAV fallback claimant. `test-ffaudio` also runs the independent
  ffaudio policy matrix: clean
  PCM, seek, metadata, playable variation and rejection for every approved
  pair, plus bidirectional coverage, identity, per-pair channel and automated
  unmatched-entry controls. Policy paths use
  `/ffaudio/policy/<demuxer>/<codec>/<case>` and shared-variation paths use
  `/ffaudio-variations/<demuxer>/<codec>`. PR CI runs this suite in the Meson
  job and in the enabled FFmpeg job, where
  `check-ffmpeg-results.py --require-suite audio-fast`
  rejects missing cases, any test or case skip, duplicate identities and
  executed cases outside `required_cases` and `allowed_case_skips` for
  inventory entries marked `exact_cases`.
* Local standard (`audio-standard`, 28 tests). The fast tests plus
  `test-output-core`, `test-output-coherence`, `test-output-drain`,
  `test-output-convert`, `test-alsa-volume`, `test-alsa-mixer-probe`,
  `test-audio-library`, `test-id3-edit`, `test-disk-writer-naming`, and
  `test-vorbis-fileinfo-async`.
* Local full (`audio-full`, 31 tests). The standard tests plus
  `test-ffaudio-format-playlist`, `test-ffaudio-bounded`, and
  `test-ffmpeg-builds`. The bounded 30-second
  generated clip and its read-byte limits remain outside PR fast. The shared
  variation matrix runs in fast, standard, and full.
* Damage (`audio-corrupt`, 6 tests). `test-audio-fixtures`,
  `test-vorbis-comments`, `test-ffaudio`, `test-ffaudio-playlist`,
  `test-ffaudio-variations`, and `test-audio-tags`.
* Simulated output (`audio-output`, 6 tests). `test-audio-output`,
  `test-ffaudio`, `test-ffaudio-playlist`, `test-output-core`,
  `test-output-coherence`, and `test-output-drain`.

Meson suites select whole test executables, not individual GLib cases. The
`.29` regressions and the shared generated media matrix use
`audio_fast_suites`; the bounded read workload remains in `audio_full_suites`.
Damaged inputs also carry `audio-corrupt`; host EOF and stuck-output
transitions carry `audio-output`. The complete `test-ffaudio-variations`
executable now runs in PR fast as well as standard and full.

The fast selection uses only generated local inputs and simulated output. It
excludes live radio, personal music directories, real audio hardware and
performance thresholds. `test-output-pacing` drives the simulated output
fixture with real-time pacing bounds, so it belongs to none of these new
selections.
`test-audio-library` uses its generated temporary fixtures; the explicit-root
`just test-audio-library` command remains separate. Full is the offline local
suite, not the extended stress suite described under
[Extended audio stress and sanitizers](#extended-audio-stress-and-sanitizers).

### Required PR and manual selections

The Clang PR job, nightly selection check and `just test-suite pr` use
[`tools/meson-test-selection.sh`](../tools/meson-test-selection.sh).
The PR selection is recorded once in `tests/expected-inventory.json`: an
explicit stable core and the `audio-fast` suite. The core maps the critical
player behaviours to reliable checks:

| Critical behaviour | PR checks |
|---|---|
| Start/stop, child cleanup and control client | `test-bare-launch`, `test-cmdline-launch`, `test-ctrlproto`, `test-ctrlsocket-address`, `test-ctrlsocket` |
| Preferences and persistence | `test-config-sync`, `test-config-persist`, `test-config-persist-recovery`, `test-prefsclient`, `test-prefsclient-baseline` |
| Playback, media policy and required cases | `audio-fast`, including the enabled policy and exact-case checks |
| Golden comparisons | `test-golden-parity`, `test-pixel-baselines`, reference media comparisons in `audio-fast` |
| Playlist recovery | `test-playlist-model`, `test-ffaudio-playlist` |
| Representative UI | `test-window-geometry`, `test-window-layout`, `test-window-recovery`, `test-golden-parity` and the representative UI checks in the mapping below |
| Core smoke helpers | The eleven `smoke` suite tests, including `test-pytest-cli-cases` |

The first pass runs the explicit core; the second runs `audio-fast`, including
real host playlist recovery. The C lint worker runs the tree scan and the
`test-c-lint` fixture contracts; targeted CI changes also select
`test-runner-timeout`. The remaining inventory stays in full and nightly runs.
Inspect and compare
the PR and full selections without running tests:

```sh
sh tools/meson-test-selection.sh build/ci pr --list
```

The report prints the PR core, PR suite, full and deferred test lists plus the
behaviour mapping and UI representative/full case sets. Suite membership and
the full/deferred lists come from Meson's registered tests, while the inventory
keeps independent suite, required-case, behaviour, quarantine and documented
skip expectations; a mismatch fails the report. It also fails if a mapped test
or UI case is missing from the selection, if a test is missing from the
inventory or Meson registration, or if the PR selection is not a subset of
the full selection. CI runs the same report in the release-gates Meson worker
and nightly job.

Pull-request changes also select targeted tests for the affected areas:
`window`, `audio`, `plugins`, `packaging`, `ci` and `build`.
`tools/classify-changes.sh --areas` maps changed paths to those areas and
falls back to all areas for unknown player paths, empty input and
non-pull-request events; docs and isolated agent-tooling paths select none.
`tests/expected-inventory.json` maps each area under `pr.areas` to targeted
tests, which are added to the explicit PR core only when that area changes.
The base core, `audio-fast` suite and full selection stay unchanged.

CI triage prints the classifier's `--explain` reasons and deferred areas, and
passes the selected areas through `XMMS_CHANGE_AREAS` to the same selection
helper. `just checks-for-diff` prints the matching local areas, path reasons,
selection plan and deferred tests through `tools/check-scope.sh`. Inspect a
plan without building or running tests:

```sh
sh tools/meson-test-selection.sh --plan "window audio"
sh tools/classify-changes.sh --explain pull_request xmms/mainwin.c
```

The strict result check rejects an omitted selected area test. To roll back
the targeted additions, remove `XMMS_CHANGE_AREAS` from the release-gates
Meson job or remove the `pr.areas` mapping; the existing base PR selection
and full/nightly coverage remain.

### Representative UI schedule

Window and interaction checks that repeat work across scales, windows or
large matrices are split by schedule. The original tests keep their complete
matrices in the full and nightly selections. New `<source>-representative`
Meson registrations reuse the same test executables with
`XMMS_UI_CASE_SET=representative`; unset keeps the complete matrix, so a
focused `just test` run remains unrestricted. The representative registrations
and `test-window-recovery-e2e` (three cases with no scale matrix; its
representative alias was removed) are the split UI e2e entries in the PR core.
`test-enlarge-wm-layout` and `test-scale-layout-restart` were restored to
required PR coverage as full executables after their verified fixes, so they
have no representative alias. All GUI tests still use their private runner
profiles, displays and `is_parallel: false`; no test parallelism was added.

| Behaviour | PR representative cases | Nightly full matrix |
|---|---|---|
| First run | `fresh-scale1-seams-and-relaunch`, `first-run-drag`, `fresh-profile-restart-enlarge`, `legacy-unset-migrates-cleanly` | All scale 2/3 fresh cases, all eight placement-cancel cases and scales 1-3 of window startup |
| First drag | `first-drag-e2e-representative` at scale 1 (after-startup and stationary press), `placement-cancel-e2e-representative` | `test-first-drag-e2e` at scales 1-3 and all eight placement-cancel cases |
| Enlargement and baseline restoration | Full `test-scale-layout-restart` (12 cases, 19 launches) restored to PR, including explicit override, shaded restart, resize, legacy opt-out and triple toggle | Same 12 `test-scale-layout-restart` cases |
| Restart | `existing-session-preserves-coordinates`, `fresh-scale1-seams-and-relaunch`, `fresh-profile-restart-enlarge`, `restart-enlarged-restores-baseline`, `startup-restores-intended` | All window startup cases at scales 1-3, all scale layout cases, all CVRLayout cases and all window recovery cases |
| Group movement | `group-move-follows-edge-docked`, `moves-docked-group`, `edge-group-shifts-and-restores`, `resize-moves-spanning-playlist` | All CoverViewerXP snap cases at scales 1-3 and all scale layout/group cases |
| Recovery | `recovers-inaccessible`, `malformed-coordinates-recover-safely` | All window recovery, window recovery behaviour, monitor recovery and malformed/legacy startup cases |
| CoverViewerXP snap and resize | 8 snap cases at scale 1 (14 launches), 2 resize cases with 16 stepped motions (2 launches) | All 12 snap cases at scales 1-3 (44 launches), 2 resize cases with 160 stepped motions (2 launches) |
| Jump to File 100k UI search | Representative 1,000-entry case (1 launch) | Full 100,000-entry case (1 launch) |

The complete mapping, representative cases, full cases and matrix counts are
recorded in `tests/expected-inventory.json` under `ui_case_sets` and printed
by `sh tools/meson-test-selection.sh <build-dir> pr --list`.
`test-enlarge-wm-layout` and `test-scale-layout-restart` were restored to
required PR coverage after the verified `xmms-classic-9fbp.19` and
`xmms-classic-9fbp.18` fixes removed their quarantine entries and
`pr-deferred` markers. The two checks still deferred by
`xmms-classic-9fbp.17` (`test-first-drag-e2e` and `test-scale-seams`) keep
their `pr-deferred` suite, dated quarantine entries until 2027-01-13 UTC, and
nightly/full coverage; the first-drag representative alias is a separate PR
entry and does not replace the deferred full test. Nightly
`--check-deferred` requires every UI full matrix source to execute all
`full_cases` without skips and still reports `pr-deferred` windows 2/2.
`tests/test-ui-schedule.sh` guards the mapping, deferral markers, case
parity and selection checks. To roll back the split, restore the previous `pr`
core list in `tests/expected-inventory.json` (or remove the representative
test names and `test-ui-schedule` from it) and reload Meson; the full
selection and the env helper's unset default are unchanged.

`XMMS_PR_REQUIRE_RESULTS=1` enables strict PR result verification after a
successful PR run (the release-gates Meson worker sets it). It rejects omitted
PR tests, omitted required TAP cases, failed tests, unexpected test or case
skips, duplicate or malformed TAP cases and unlisted exact cases. Without the
variable, local profiles keep printing documented optional feature skips.
Verify saved logs explicitly with:

```sh
sh tools/meson-test-selection.sh build/ci pr --check-results
```

Other suites run locally for relevant changes and in `just test-suite full`.
Developers and agents must run affected checks before submitting UI, audio,
window or shared changes. `just test-suite ui` runs the complete UI suite.
`just test-suite pr-deferred` groups two known intermittent window checks
for focused investigation and local coverage. Each one has a dated entry in
the top-level `quarantine.entries` mapping in `tests/expected-inventory.json`;
see [Temporary test quarantine](#temporary-test-quarantine).

| Changed behaviour | Local command | Investigation |
|---|---|---|
| Scaling, docking and seam alignment | `just test test-scale-seams` | `xmms-classic-9fbp.9` |
| Initial placement and drag handling | `just test test-first-drag-e2e` | `xmms-classic-9fbp.10` |

Nightly runs the full selection with GCC and then runs:

```sh
sh tools/meson-test-selection.sh build/ci full --check-deferred
```

That check proves every test deferred from the PR selection appears in the
full results; both `pr-deferred` window scenarios must execute and pass
without skips, while other deferred tests may only skip with a documented
optional-feature policy. Classification keeps only positively identified
docs/site and agent-tooling changes off the player tier; unclassified or
shared changes (shared C libraries, `tests/meson.build`, the expected
inventory, CI and packaging scripts) take the broader player fallback and run
the PR selection. To roll back the selection contract, restore the previous
`pr` mapping in `tests/expected-inventory.json`; the helper, local commands
and workflows read that one mapping.

### Temporary test quarantine

Quarantine is separate from optional-feature skips. A quarantined test keeps
its `pr-deferred` marker and stays in the full and nightly selections; its
exemption from required PR coverage is recorded in the top-level `quarantine`
mapping's `entries` list in `tests/expected-inventory.json`. Optional-feature
tests continue to
use their documented `skip_policies`, and a quarantined test that skips in the
full selection still fails deferred coverage.

Each quarantine entry must name the test, a non-empty `owner`, defect `issue`,
UTC `expires` date (`YYYY-MM-DD`, active through that date), `evidence` with at
least one observed failure in `observed_failures`, an `assessment` of the
change, equivalent `protection` for critical behaviours, and a local
reproduction `local_command`. A passing retry cannot create or justify an
entry: evidence must cite an observed failure, and unsupported evidence fields
are rejected. Active entries are excluded from required PR core and suite
invocations and run in a separate `meson test --logbase pr-quarantine`
invocation. Their pass, fail and skip results are printed and kept in
`meson-logs/pr-quarantine.json`; a failure does not fail the required PR
result, while a missing quarantine result does fail strict PR result checking.
Full and nightly runs still execute the tests, and `--check-deferred` requires
active quarantined tests to execute without skips. Expired entries are
rejected and the tests return to the required PR selection, restoring blocking
coverage. Removing an entry after a verified fix restores the test to the PR
core through its `pr-deferred` marker; restore or remove that marker and update
`pr.core` as needed. To roll back quarantine reporting, remove the `quarantine`
entries and restore the affected tests to `pr.core`; the existing selection
helper and full/nightly coverage remain.

Inspect and validate quarantine metadata without running tests:

```sh
sh tools/meson-test-selection.sh --check-quarantine
sh tools/meson-test-selection.sh build/ci pr --report-quarantine
sh tools/meson-test-selection.sh build/ci full --report-quarantine
```

`XMMS_QUARANTINE_NOW=YYYY-MM-DD` overrides the UTC clock for deterministic
expiry checks. Release gates run `--report-quarantine` after the test step even
when it fails, and nightly runs `--report-quarantine` after deferred coverage.

The Clang worker uses ccache with a restored Actions cache. Cached objects
do not replace compilation and tests still run on the clean checkout. The
nightly GCC and Clang jobs key their compiler caches by commit and save them
immediately after a successful build, before tests, so retrying a flaky test
job can restore the compiled objects from the same commit. The weekly
`.github/workflows/cache-cleanup.yml` workflow runs `tools/prune-actions-caches.py`
to keep the newest two entries per compiler-cache family and hold total cache
usage below 9 GiB, leaving headroom under the 10 GB repository limit while
preserving the shared uv cache.

The PR archive job runs only when build, installation, packaging, archive or
workflow inputs change. It checks extraction, offline compilation, installed
files, the staged player and `xmms-config` `--version` smoke checks, cleanup
and checksums, leaving player tests to Clang. Nightly and manual release gates
run it even without a packaging diff and keep the full extracted-source suite.
Run `XMMS_ARCHIVE_TEST_SELECTION=pr just dist` for packaging changes. Use
`just dist` to exercise the full suite from the extracted archive when
changing test resources or investigating archive-only failures.
`tools/source-archive.sh` logs extraction, setup, build, tests and install
phases and preserves logs and the failure report under
`XMMS_ARCHIVE_LOG_DIR` (default `build/archive-verification-logs`) before
workspace cleanup; CI uploads them as artifacts.

`ci.yml` keeps the FFmpeg 6.1/8 enabled checks, the minimal-feature build and
the FFmpeg 6.1 incremental rebuild check; required player smoke and fast audio
coverage runs in the release-gates Clang worker. Required enabled builds reject
unexpected audio test and case skips. DEB, AppImage and snap rehearsals run
for packaging changes, release branches, nightly and manual dispatch. The
DEB rehearsal uses `DEB_BUILD_OPTIONS=nocheck`; player tests run in Clang and
release packaging retains its package test run. Audible
`just test-audio-hardware` validation stays opt-in.

Locally, `just test-suite pr` and `just test-suite full` use the same helper and
the current profile, so documented optional skips remain visible.
`XMMS_TEST_SELECTION=pr just ci` configures the enabled, strict required PR
gate, while `just ci` defaults to `full`. Direct archive verification accepts
`XMMS_ARCHIVE_TEST_SELECTION=pr`; `just dist` and archive verification default
to `full`.

### Diagnosable test failures

`tests/meson/run-test.sh` keeps a `--xvfb` child's stderr connected to the
caller and emits structured `FAILURE` diagnostics with status, command,
phase, elapsed time, limit, display, profile, load and tracked processes.
`tests/pytest/tap_runner.py` keeps pytest node IDs and captured output in the
`#` diagnostic blocks while stdout carries only TAP case paths.
`tools/meson-test-selection.sh` prints the failed test's full stdout and
stderr from Meson's JSON test log on any failure, falling back to the
`result` field for Meson versions before `is_fail` was added, so Meson's
failure snippet cannot truncate or omit them in CI, the archive check or
local runs.

`tools/test-report.py` reads Meson JSON, TAP, `run-test.sh` diagnostics and
raw CI logs. Failure reports include the case, build/profile, display, load or
concurrency, elapsed time, evidence path, closest reproduction command and
isolated-run differences. Previous attempts stay visible after a retry, partial
logs show active work, and incomplete logs or missing required results fail the
check. `tools/source-archive.sh` and `tools/ci-steps.sh` distinguish phases,
preserve failed results and write reports before cleanup; `run-test.sh` emits
structured `FAILURE` diagnostics with the same context.

`tools/verification-metrics.py` reads local result logs, reports and phase
records, GitHub run/attempt/job metadata, nightly reports and quarantine
manifests. It reports player-only median and p95 time to required results,
queue time, time to green with retries, first failures, cancellations, slow
tests and overnight regressions separately, without summing parallel worker
durations. Missing data stays explicit:

```sh
python3 tools/verification-metrics.py --local-dir build/ci/verification-logs
python3 tools/verification-metrics.py \
    --baseline docs/measurements/2026-12-30-verification-metrics-baseline.json
```

Quarantine entries live in `tests/expected-inventory.json` under
`quarantine.entries` with owner, issue, expiry, intermittency evidence,
change assessment, equivalent protection and local reproduction command.
Active entries still run separately on PRs and report failures; expired or
unsupported entries fail validation and return tests to required PR coverage.

### Runner timeouts and stuck-test diagnostics

`tests/meson/run-test.sh` runs each command in its own session/process group
and polls it until exit or its 170-second default runner deadline, ten seconds
below the usual 180-second Meson timeout. This covers non-Xvfb tests too,
including tests that start their own Xvfb display. `tests/meson.build` defines
the long and extended Meson budgets with their matching runner deadlines once
(`test_timeout_long`/`test_timeout_long_args`, `290` for 300-second tests, and
`test_timeout_extended`/`test_timeout_extended_args`, `230` for
`test-profile-coexistence`). Registrations pass the command directly; the
runner still accepts `--` as an optional separator. `--timeout SECONDS`
overrides the deadline (`0` disables it), and the deadline includes Xvfb lock
and startup setup. On timeout the runner prints `run-test.sh: TIMEOUT:
command=... phase=... elapsed=... limit=... processes=...`, sends TERM then
KILL to the test's root, session and token-tracked descendants, reaps it,
releases the Xvfb lock and removes private temporary paths. A watchdog enforces
the same cleanup for a SIGKILLed or frozen runner and emits `run-test.sh:
WATCHDOG: command=... phase=...` with the same fields before recovering.
Processes that escape into another process group or session are still found by
the runner token inherited from the spawned test. Tests that exit success or
failure with leaked children no longer keep Meson's output pipes open.

Tests can report the current phase by writing a short label to
`$XMMS_TEST_PHASE_FILE`, which the runner creates in the private temporary
directory and includes in timeout, watchdog and signal diagnostics. C spawn
tests use `test_set_phase()`; pytest scenarios keep their case and captured
output in TAP diagnostics while the runner owns display and deadline
reporting. The shared spawn helper also sets `PR_SET_PDEATHSIG` and verifies the original
parent PID on children so a crashed test does not leave a player or window
manager behind. Xvfb/X11 e2e waits stay bounded: `XNextEvent` calls drain
events after `XPending` in tests or belong to standalone `mini-wm`, and
blocking `XOpenDisplay` or `XSync` calls are bounded by the runner deadline
and session/token cleanup. `test-runner-timeout` deterministically exercises a
TERM-ignoring fake stuck test and child tree, leaked stdout children, processes
that escape their process group or session (including a clean-environment
session escape), Xvfb timeout cleanup, setup lock
timeout, a TERM-ignoring Xvfb readiness probe with KILL escalation, lock and
temporary-path cleanup, and SIGSTOP-frozen runner watchdog recovery with
diagnostics. `test-runner-xvfb` covers normal, aborted and
SIGKILLed runner display lifecycle.


### Build and test measurements

The current Meson build and test baseline, the declared 2x regression
thresholds and the post-batch comparison are recorded in
[build-baseline.md](build-baseline.md) and
[docs/measurements/2027-01-01-tzkp-build-test-baseline.md](measurements/2027-01-01-tzkp-build-test-baseline.md) /
[docs/measurements/2027-01-01-tzkp-post-batch-build-test.md](measurements/2027-01-01-tzkp-post-batch-build-test.md).
Reproduce with `tools/bench-meson.py` and `tools/bench-tzkp-workloads.py`
against clean extracted revisions; raw samples live beside the reports.
These measurements are evidence and comparison thresholds, not CI wall-clock
assertions.

Standard builds enable ffaudio and require FFmpeg because it provides WAV,
AAC/ALAC, MPEG audio and Vorbis playback. A minimal build configured with
`-Dffaudio=disabled` skips `test-ffaudio`,
`test-ffaudio-configure`, `test-ffaudio-file-info`, `test-ffaudio-network`,
`test-ffaudio-ownership`, `test-ffaudio-playlist`, `test-ffaudio-variations`,
and `test-ffaudio-format-policy` wherever selected; full also skips
`test-ffaudio-bounded`. These are the documented optional-feature skips. A
focused `just test <name>` that selects a skipped ffaudio test prints the exact
re-enable command, such as
`meson configure build/debug -Dffaudio=enabled`.
Use
`sh tools/ffmpeg-build-check.sh enabled build/audio-enabled` for the strict
enabled fast run, then `meson test -C build/audio-enabled --no-rebuild --suite
audio-full` for the full offline selection.

### Playlist recovery and media variations

`test-playlist-model` covers playlist loading, saving, sorting, and queue
helpers. `test-ffaudio-playlist` separately drives the real input dispatcher
and `playlist_eof_reached()` with simulated output. Its bounded sequences
cover good → unusual → good, good → rejected → good, all-invalid termination,
and two valid tracks with a stuck output flag. They assert actual output
opens, position advances, final PCM, current metadata, and info-text cleanup;
the all-invalid case also verifies that later polls do not restart playback.
Only the files for one small sequence exist at a time, with fixture-context
and test-runner cleanup on success and failure.

`test-ffaudio-variations` runs in fast, standard, and full and compares clean
references with trailing padding, unknown optional chunks, misleading suffixes,
and damaged optional metadata for each shared WAV PCM and native FLAC fixture;
other container formats use their policy and format cases below. Its inventory
entry uses `exact_cases`, and enabled fast CI requires all listed cases without
skips.
Recognition, title and fallback, duration, File Info, full and post-seek PCM,
and EOF are compared. Truncated required audio must be rejected or reach
bounded EOF without exceeding the reference PCM. The AAC/M4A #240 and output
#241 regressions now run through ffaudio in its original selections; bounded
reads, encryption rejection, and local-only protocol checks remain covered.

The shared fixture table also records policy cases for MP2, Layer I and MPEG
in WAV, AIFF, WavPack, Musepack SV7/SV8, AC-3, E-AC-3, Monkey's Audio
APE and ASF/WMA v1/v2. Offline generated fixtures cover eight little-endian
RIFF/WAVE encodings, native FLAC, MP2, Layer I, MPEG in WAV, AIFF/AIFC,
WavPack, Musepack SV7/SV8, AC-3, E-AC-3, APE and ASF/WMA v1/v2, plus the
existing MP3, Ogg Vorbis, Ogg Opus, MP4-family AAC/ALAC and ADTS AAC pairs;
signed 8-bit and big-endian/RIFX WAV variants and MPEG Layer I in WAV are
outside the claimed matrix. Fixture
identity and TAP paths use demuxer and codec, so equal codec names in
different containers cannot share a fixture or overwrite a result.
The fast policy test separately records expected production pairs, header
masks, probe limits, per-pair channel limits and case coverage rather than
deriving expectations from the production array. FLAC coverage includes valid
Vorbis comments larger than the WAV probe budget and rejection beyond FLAC's
explicit 4 MiB metadata budget.

## Generated audio fixtures

Audio tests build short PCM fixtures in memory with `AudioFixturePcm` from
[`tests/audio-fixture.h`](../tests/audio-fixture.h), then encode one clean file
per case through the local `ffmpeg` CLI. The helper supports exact frame
counts, sample rates, mono or stereo channel tones, silence and impulses. It
derives named deterministic edits one at a time from a clean file and declares
an expectation for each edit: equivalent decoded audio for harmless trailing
bytes, metadata fallback for broken optional tags, and graceful rejection or
bounded recovery for damaged required data. Every edit verifies the intended
container structure and logs the recipe, tool version, mutation, seed and
rerun command.

`tests/test-audio-fixtures` exercises the helper directly. `test-ffaudio`,
`test-ffaudio-file-info`, `test-vorbis-comments` and the M4A trailing-data
regression use the same generated files, including a 311 ms clip
drained through a 500 ms output buffer. `test-vorbis-comments` edits generated
Ogg Vorbis fixtures through the standalone comment writer and checks Unicode
round-trips, field removal, audio preservation and ReplayGain field
validation; the writer and editor are linked into ffaudio, and
`test-vorbis-fileinfo-async` exercises the editable Vorbis File Info dialog
through that plugin. The ffaudio FLAC cases generate exact 16-bit mono/stereo files
and a 24-bit rounding fixture from source PCM. Longer clips remain only where
a real seek target is needed. The 30-second bounded-read probe is the separate
`test-ffaudio-bounded` executable in `audio-full`, outside PR fast. No binary
fixtures are stored in the repository.

Shared metadata tests also generate FLAC, Vorbis, Opus, AAC, ALAC, ADTS and
ASF/WMA fixtures with the FFmpeg CLI. They check Unicode text, missing and
empty fields, artist fallback, malformed and overflowing disc values,
duplicate and invalid UTF-8 comments, and malformed containers. Duplicate
comment fixtures are deterministic in-place edits of a generated FLAC file.
ASF native-key fixtures are generated with the FFmpeg CLI and checked for
`title`, `artist`, `author`, `album`, `WM/AlbumTitle`, `track`,
`WM/PartOfSet`, `genre`, `WM/Year`, `comment` and `composer`. The WMA tests
also insert deterministic ASF Metadata Library descriptors on stream 0 and
stream 1, reject content encryption objects, video-only and audio/video ASF
files, rejected WMA codec tags and multichannel headers, and patch ASF File
Properties and Stream Properties fields to keep missing or oversized
duration and malformed bitrate values bounded in title and read-only File
Info.

Ogg Opus fixtures are encoded from deterministic S16 PCM with libopus through
the local FFmpeg CLI. Tests derive chained streams by concatenating two
generated files with distinct serial numbers, patch OpusHead output gain and
zero audio page granules with a recomputed Ogg page CRC, and compare decode
output against the FFmpeg 8.1.2 CLI. The header gain and unknown-duration
mutations check each gain applies once and avoid duration overflow without
storing binary fixtures.

`tests/meson/run-test.sh` gives each test process a private `TMPDIR` and
removes it on success, failure or termination. The fixture helper also removes
its case directory and root when a test finishes, so files stay limited to one
case or a small playlist batch. FFmpeg-enabled CI jobs install the `ffmpeg`
CLI, the libav development packages and `glib-networking`; a missing required
encoder fails the test instead of skipping. Locally, install `ffmpeg` when
running FFmpeg or ffaudio tests.

Decode-only formats need an offline source, not a skip. The preferred
alternative is a deterministic byte-level writer in the fixture helper: record
the container specification and revision, generator command, seed, mutations,
reference decoder and expected PCM hash. The other alternative is a
redistributable source fixture with a permanent upstream URL and revision,
redistribution license, SHA-256 and a script or documented commands that
reproduce it offline. Keep the reference PCM and its provenance with the test
expectations. Do not commit an unattributed binary or generate one from a
personal music collection. Until one of these sources and all required cases
exist, a decode-only pair stays out of the production allowlist; an enabled
required case must fail rather than report an unsupported encoder as a skip.

### Deterministic decode-only fixtures

The decode-only pairs use deterministic byte-level writers in
[`tests/test-ffaudio-fixture-writers.c`](../tests/test-ffaudio-fixture-writers.c)
and [`tests/test-ffaudio-ape-fixture.c`](../tests/test-ffaudio-ape-fixture.c).
The policy matrix logs the writer recipe, reference FFmpeg version, mutation,
seed and rerun command for each case; no binary fixture is committed.

| Fixture | Generator specification | Reference decoder and expected PCM |
| --- | --- | --- |
| MPEG-1 Layer I, 48 kHz mono, 1 s | 125 frames of `ff ff 14 c0` followed by 28 zero bytes (32 kbps, 384 samples/frame, zero allocation); optional deterministic ID3v2.4 title/artist/album/track/date frames | FFmpeg 8.1.2 `mp1` decoder via `ffmpeg -i fixture -f s16le -`; 48000 frames of silence (96000 zero bytes), SHA-256 `55873fecc61a79e87ca550c7072e38ccdd7ecb600ace286fe4717952a97c42b0` |
| Musepack SV7, 48 kHz stereo, 1 s | `MP+` version `0x07`, 42-frame little-endian count, 16-byte extradata (48 kHz rate bits, zero max bands, last frame length 1152), 42 continuous 4-byte-word frames with max bands 0; optional APEv2 tag | FFmpeg 8.1.2 `mpc7` decoder; 48384 stereo frames of silence (193536 zero bytes), SHA-256 `8de5e216df7365778a9df2a50922cc390a2a900c1854ce3c1d19b1da882722e1` |
| Musepack SV8, 48 kHz mono, 1 s | `MPCK` plus SH, SO/ST seek table, 42 keyframe AP chunks (max band 0) and SE chunks; SH samples 48384; optional APEv2 tag | FFmpeg 8.1.2 `mpc8` decoder; 48384 mono frames of silence (96768 zero bytes), SHA-256 `128470c7b90385bf32e5de0e625c1a1827cc26eb1b4d9732c08ddfd353b7a3c7` |
| Musepack SV8, 48 kHz stereo, 1 s | Same as mono with SH channel nibble set to stereo | FFmpeg 8.1.2 `mpc8` decoder; 48384 stereo frames of silence (193536 zero bytes), SHA-256 `8de5e216df7365778a9df2a50922cc390a2a900c1854ce3c1d19b1da882722e1` |
| Monkey's Audio APE 3.80-3.99, 48 kHz mono or stereo, 1 s | `MAC ` header with deterministic silent frames: version 3.80-3.82 OOK array zeros, 3.86-3.89 OOK per-sample zeros, 3.90-3.99 pure-silence frame flags; optional APEv2 footer tag | FFmpeg 8.1.2 `ape` decoder; 48000 mono frames of silence (96000 zero bytes), SHA-256 `55873fecc61a79e87ca550c7072e38ccdd7ecb600ace286fe4717952a97c42b0`; 48000 stereo frames (192000 zero bytes), SHA-256 `ea0787f65f73b0013d03b359490e3125211b28ad5c1502ffb1544c0ded4192f5` |

The two-second cases double the frame count. The trailing-data mutation appends
313 bytes with seed `0x29`; Musepack malformed/truncated cases corrupt the SH
version or SV7 extradata and halve the fixture, then require rejection or a
bounded terminal error. APE cases cover versions 3.80 through 3.99, 8/16/24-bit
headers, unsupported 32-bit headers, malformed header fields and truncated
files; they decode silence with the FFmpeg 8.1.2 `ape` decoder. Reference
decoder commands and expected PCM hashes were recorded with FFmpeg 8.1.2.

ASF/WMA fixtures use deterministic S16 PCM encoded by the local FFmpeg CLI
with `wmav1` or `wmav2` at 48 kHz in `asf`, with optional metadata. The
48 kHz mono and stereo reference decodes 47104 frames for a one-second
source and is compared with FFmpeg 8.1.2; the tests allow up to 1024 frames
of shortfall and 8192 frames of seek alignment. Native ASF metadata fixtures
insert a Metadata Library object (GUID from the ASF specification) with one
UTF-16LE descriptor and update the header object count and size. Missing or
oversized duration patches the ASF File Properties play/send duration and
preroll fields; malformed bitrate patches the Stream Properties WAVE format
average-bytes-per-second field. Encryption rejection inserts the ASF
Content Encryption or Extended Content Encryption object into the header;
video rejection encodes ASF with WMV2 video, and rejected WMA variants patch
the stream format tag. No binary fixtures are stored, and the local evidence
uses FFmpeg 8.1.2 with the enabled CI matrix covering FFmpeg 6.1 and 8.x.

## FFmpeg build checks

`tools/ffmpeg-build-check.sh` runs the offline FFmpeg checks shared by CI and
`just ci`. The `enabled` mode configures with `-Dffaudio=enabled` and
`--prefix=/usr --libdir=lib`, builds, and runs `audio-fast`, including the
local-only probe, cancellation, decoder, generated fixtures, ffaudio, network,
tags, artwork, ABI, plugin linkage, simulated output, playlist-model baseline,
and real host playlist recovery. It also runs
the independent `test-ffaudio-format-policy` contract. The enabled tests cover
the native dB and stereo isolation equalizer suites, expected plugin exports,
legacy callback fallback, all Winamp presets and ReplayGain with EQ.
`tools/check-ffmpeg-results.py --require-suite audio-fast --require
test-ffaudio-format-policy` combines both result logs, derives the required
tests from the inventory and requires their TAP cases to pass with no test or
case skips. For `test-ffaudio`, `test-ffaudio-network`,
`test-ffaudio-variations` and `test-ffaudio-format-policy`, `exact_cases: true`
allows executed cases listed in `required_cases` or `allowed_case_skips` and
rejects every other executed case. This is opt-in per inventory entry,
so `test-audio-output` and other entries without the flag retain their
intentional extra cases. Duplicate TAP identities and duplicate test results
are errors. The full inventory validator honors the same exact-case flag.

The enabled mode then stages the plugin with `meson install` and verifies the
installed player, `libxmms` SDK, ffaudio plugin, retired AAC, WAV, mpg123 and
Vorbis input absence, audio tag provider, `get_iplugin_eq_db_v1` header
declaration and expected
plugin exports. It checks `readelf -d` to keep FFmpeg out of the installed
player and SDK, checks ffaudio links libavcodec without libFLAC, and runs the
staged `xmms-classic --version` and `xmms-config --version` smoke checks. The
`minimal` mode disables ffaudio and the other optional plugins, verifies the
build and staged install contain no FFmpeg plugin, provider, helper artifact or
retired AAC/WAV/mpg123/Vorbis input artifacts, checks the installed player and SDK still
have no FFmpeg linkage, and accepts only the documented unavailable-feature
skips while the ABI and linkage checks still pass.

CI runs the enabled check with FFmpeg 6.1 on Ubuntu 24.04 and with FFmpeg
8.x on Ubuntu 26.04, plus the minimal check on Ubuntu 24.04. The configured
pkg-config floors are the exact FFmpeg 6.1 library versions: libavformat
60.16.100, libavcodec 60.31.102, libavutil 58.29.100 and libswresample
4.12.100. The pinned `ci-noble` image builds and verifies the same enabled and
minimal checks, including the staged plugin contract. Offline archive
verification enables ffaudio, requires the ffaudio sources and published
format documentation in the archive, verifies the staged plugin exports and
linkage, and checks the player and SDK have no direct FFmpeg dependency.
`tools/ffmpeg-build-check.sh versions 6.1` (or `8`) checks the installed
series and floors directly. The published format matrix and equalizer
availability by decoder are in [ffaudio-formats.md](ffaudio-formats.md).

## Test inventory and skips

`tests/test-inventory.sh` compares Meson's registered tests and suites and the
executed `testlog.json` with the expected inventory. Optional feature tests
(for example ALSA or OpenGL plugins) carry documented skip policies and reasons;
undocumented skips fail inventory verification. `just ci` runs the same
verification as CI for a complete executed result set.

### Expected inventory schema

`tests/expected-inventory.json` is the independent source for test identity,
selection and skip expectations; `tools/check-test-inventory.py` validates it
against Meson introspection or `meson test --list` and against
`testlog.json`. Its top-level fields are:

- `tests`: one entry per registered test keyed by Meson test name. Each entry
  has `suites` (must match Meson registration), `policy` (`required` or
  `optional`), optional `skip_policies` for optional tests with exact `reason`
  text and either `missing_command` or `absent_artifacts`, `required_cases`
  (TAP paths that must execute and pass), optional `exact_cases: true` to
  reject any executed case outside `required_cases` and `allowed_case_skips`,
  and `allowed_case_skips` with exact
  `case`/`reason` pairs for documented optional case skips. Required tests
  cannot skip; required cases cannot skip; undocumented test or case skips,
  duplicate TAP identities, missing required cases and unlisted exact cases
  fail validation. A required feature test still registers in
  feature-disabled builds so the inventory join matches every
  configuration; running that registration's skip in a full-selection
  results validation fails by design.
- `smoke`: the canonical smoke suite names; must match the tests carrying the
  `smoke` suite.
- `pr`: `core` required PR tests, `suites` such as `audio-fast`, and
  `areas` targeted additions for changed-path areas. `pr-deferred` and
  `quarantine.entries` govern temporary deferral; every quarantine entry needs
  `test`, owner, defect issue, UTC expiry, observed-failure evidence,
  assessment, equivalent protection and `local_command`.
- `ui_case_sets`: representative/full UI case mapping and matrix counts for
  PR/ nightly schedules.
- `nightly`: check metadata, artifacts, `results_path` and expected coverage
  including the preserved archive `*/meson-logs/testlog.json`.
- `version`: inventory schema version.

When adding or replacing a test, update its entry and any `pr`/`ui_case_sets`/
`nightly` metadata together with `tests/meson.build` and
`docs/test-classification.md`/`.json`. Inspect selection and quarantine
metadata without running tests via
`sh tools/meson-test-selection.sh <build-dir> pr --list` and
`sh tools/meson-test-selection.sh --check-quarantine`.

### Test environment and profiles

`tests/meson/run-test.sh` starts every test with a fresh private profile.
It creates a temporary directory beneath the caller's `TMPDIR`, sets
`TMPDIR` to it, creates a 0700 `HOME` with an empty `$HOME/.xmms` settings
directory and a 0700 `XDG_RUNTIME_DIR`, and removes all of them on success,
failure or termination. Before the test runs it clears inherited
`XMMS_USER_DIR`, `XMMS_CONFIG`, `XMMS_DATA_DIR`, `XMMS_PLUGIN_DIR`,
`XMMS_LOCALE_DIR`, `XMMS_SOCKET_ABSTRACT`, `SNAP_INSTANCE_NAME`,
`XDG_CONFIG_HOME`, `XDG_DATA_HOME`, `XDG_CACHE_HOME` and `XDG_STATE_HOME`.
The Meson test environment also sets `XMMS_TEST_ISOLATION=1`, so direct
launches of build-tree binaries stay in the test profile instead of
resolving the worktree development profile; a test that exercises worktree
resolution unsets that marker for its child.
Settings and XDG paths therefore resolve beneath the private `HOME`, and
control sockets use filesystem paths beneath the private `TMPDIR` instead
of the caller's installed profile. Unrelated environment values pass
through. If the temporary directory, home or runtime directory cannot be
created, the runner exits nonzero with a diagnostic before the test
command runs; it never falls back to inherited paths.

Those defaults are runner guarantees, not setup each test must repeat.
Tests can create nested fixtures or subprofiles by overriding `HOME`,
`TMPDIR`, `XMMS_USER_DIR` or the XDG variables for their own child
processes. Two players in one test can deliberately share a profile by
giving them the same settings directory and `TMPDIR`. Each GUI test gets a
private Xvfb display through the same runner. `test-runner-env` guards the
private defaults, concurrent probes, subprofiles, intentional sharing,
cleanup and setup failure; `test-runner-temp` guards temporary directory
cleanup; `test-two-core-launch` exercises two players sharing one profile.

Build-tree tests resolve vis host plugin assets from the checkout with
`XMMS_DATA_DIR` unset. Set `XMMS_DATA_DIR` only for missing/corrupt fallback
tests. Tests must not expect caller values that the runner clears. The
`just test-suite full` wrapper cannot run with a hostile `XDG_DATA_HOME`
because `tools/worktree-profile.sh` derives its state directory from it by
design; run `meson test` directly for hostile-environment passes. The
runner clears the overrides for the whole suite either way. `test-dev-just`
also checks direct profile tooling: separate persistent MCP profiles per
worktree, reset limited to the selected MCP profile, active-session refusal
for reset/delete, and failure before any fallback to development or installed
settings. `test-profile-coexistence` runs simulated installed, disposable
worktree, two MCP and automated-test players concurrently with per-profile
settings, playlists, sockets, restarts, MCP reset across worktrees, direct
versus wrapper launches and a forced isolation failure; it uses the ordinary
binary when an MCP-enabled build is absent.

## Opt-in tracing and timing assertions

`libxmms/trace.h` provides the opt-in cross-process tracer: `XMMS_TRACE`
enables it, `XMMS_TRACE_FILE` picks the JSONL destination, and
`XMMS_TRACE_CORRELATION` joins parent and child processes into one file.
Tracing stays off by default; disabled runs must create no file and add no
measurable overhead
([measured](measurements/2026-12-26-disabled-overhead.md)). Trace files are
private by construction: the default destination is a 0600 mkstemp file, and
explicit paths must be regular, owner-owned and single-link.

Registered tests assert trace stages, ordering and correlation. They do not
assert wall-clock durations; measured evidence belongs in
`docs/measurements/`, produced by the harnesses under `tools/` in isolated
sessions, never in CI assertions.

## Guards and quality checks

- `tests/test-encodings.py` and `tools/check-encodings.py` check text encodings
  and the committed catalogs against `po/POTFILES.in`/`po/Makevars`.
- `tools/check-comment-ratio.py` and `tools/check-file-length.py` enforce the
  repository comment and file-length rules; their contract tests run in the
  suites and in `just ci`.
- `tools/check-architecture.py` and its contract test
  `tests/test-architecture-guard.py` enforce self-IPC, blocked GUI operations,
  callback context and queue capacity deterministically in normal CI. Narrow
  reviewed exceptions live in `tools/architecture-exceptions.tsv`; timing
  thresholds stay out of ordinary CI.
- `tools/check-plugin-config-writes.py` and its contract test
  `tests/test-plugin-config-writer-guard.py` reject new whole-profile config
  rewrites in bundled plugin sources while allowing protected sparse updates,
  private plugin files and standalone plugins. Reviewed ambiguous private
  writes live in `tools/plugin-config-write-exceptions.tsv`.
- `just lint` runs mandatory Cppcheck when C sources changed plus
  changed-code formatting and analysis checks; optional tools that are missing
  are skipped with hints. `just pinned lint` runs the authoritative Cppcheck
  2.13.0 profile in the digest-pinned CI image and also rejects stale
  suppression entries that no longer match an active diagnostic. `just
  checks-for-diff` reports the changed-path scope and matching local checks,
  including `just pinned lint` for player changes, concrete registered test
  targets for changed test and source files and matching standalone contract
  tests for agent-tooling paths; docs changes skip player build gates, and
  agent-tooling changes run the lightweight tooling contract tests in Release
  gates.
- `just format`, `just format-check`, and `just clang-tidy` operate on changed
  lines against `origin/main` (or `--base`/`XMMS_QUALITY_BASE`).

## Diagnostics and coverage

```sh
just asan
just ubsan
just tsan            # skips cleanly if unsupported
just valgrind        # skips cleanly if unavailable
just coverage
just deep-check
just warning-policy
```

These use isolated profiles under `build/<profile>/`; details, suppression
files and report locations are in [diagnostics.md](diagnostics.md).

## Nightly coverage report

The [nightly workflow](../.github/workflows/nightly.yml) keeps the existing
GCC full test run and adds comprehensive development coverage without
becoming release automation:

- GCC full selection on Ubuntu 24.04 (`Nightly Meson build`), including the
  deferred UI matrices, audio full/corrupt/output suites, the migrated pytest
  scenarios and the 100k UI search. The job restores the shared uv cache and
  runs `tools/ci-provision-pytest.sh` before the suite, so a missing or stale
  pytest environment fails instead of skipping as 77. The existing
  `--check-deferred` and `--report-quarantine` checks remain.
- Clang full selection with the shared compiler cache (`Nightly Clang full
  suite`), covering the compiler compatibility matrix.
- FFmpeg 6.1 enabled on Ubuntu 24.04 and FFmpeg 8 enabled on Ubuntu 26.04
  (`Nightly FFmpeg * enabled`) plus the minimal-dependency build without
  optional FFmpeg, ALSA, OpenGL, MikMod or the Vorbis comment editor
  (`Nightly minimal dependencies`).
- The offline source archive on Ubuntu 24.04 (`Nightly offline archive`). The
  job warms the same uv cache with `tools/ci-provision-pytest.sh`; full
  archive verification provisions the extracted tree's locked pytest
  environment offline into a venv outside the extracted source and stages
  `meson-logs/*.json`, including `testlog.json`, under
  `archive-verification-logs/*/meson-logs/` before cleanup for the coverage
  report.
- Bounded ASan and UBSan smoke stress checks plus the extended audio stress
  and sanitizer matrix (`Nightly stress and sanitizers`, `xmms-classic-tqz.34`)
  described below.
- Package rehearsals continue in their separate nightly workflow.

Every nightly check records a short-lived status artifact named
`nightly-status-<id>` with the real GitHub job status. The `Nightly coverage
report` job runs with `if: always()` after all checks, downloads the `nightly-*`
artifacts, and runs `tools/nightly-report.py` with the inventory metadata in
[`tests/expected-inventory.json`](../tests/expected-inventory.json). All
nightly artifacts expire after 7 days, the workflow permissions stay
read-only (`actions: read` only looks up the last successful nightly run). The
workflow uploads short-lived GitHub Actions artifacts (logs, status, coverage
report and the green GCC staged build); no step publishes a release, package or
store artifact.

The report prints and uploads `nightly-coverage-report` (JSON, Markdown and
text) and appends the Markdown to the run summary. It shows selected versus
executed tests and cases (selected versus executed) for each full or
compatibility selection, the last
good revision from the previous successful nightly run (`unknown` when none
exists), all moved cases and whether each actually ran, and the check status
table. A simulated missing check, a failed job, a skipped or missing test or
case, or a moved case that did not execute produces a visible failure with its
evidence path, owner, tracking path (`beads:<issue>`) and local reproduction
command. The report step exits non-zero when anything is missing or failed.
Owners and tracking paths come from the inventory `nightly.checks` metadata
and the active `quarantine` entries.

### Targeted manual nightly dispatch

The scheduled cron always runs the complete nightly pipeline. Manual
`workflow_dispatch` defaults to `jobs=all` and accepts a comma-separated list
of job names or groups (write it without spaces):

- `all` / `full`: every nightly job and the full coverage report (default).
- `build`: `meson` and `clang-cache`; `compat`: `ffmpeg-compat` and `minimal`.
- Individual jobs: `meson`, `archive`, `clang-cache` (alias `clang`),
  `ffmpeg-compat` (alias `ffmpeg`), `minimal`, `stress` (alias `sanitizers`).

To iterate on stress/sanitizer fixes against a branch without waiting for the
rest of the matrix:

```sh
gh workflow run nightly.yml --ref <branch> -f jobs=stress
```

Other dispatch examples:

```sh
gh workflow run nightly.yml --ref <branch>                         # jobs=all
gh workflow run nightly.yml --ref <branch> -f jobs=all             # explicit full pipeline
gh workflow run nightly.yml --ref <branch> -f jobs=meson,stress    # selected jobs
gh workflow run nightly.yml --ref <branch> -f jobs=compat          # FFmpeg 6.1/8 and minimal
```

Targeted runs skip unrelated jobs; a stress-only dispatch runs the stress job
and coverage report without depending on any other nightly job. Every
selected job still uploads its short-lived `nightly-status-<id>` and log
artifacts. The coverage report still runs with `if: always()` and passes the
selection to `tools/nightly-report.py`, which requires and reports only the
selected checks, so unrun jobs are not falsely reported as failures while
failures in selected jobs still fail the report. Full scheduled runs keep
requiring the complete seven-check matrix and the moved-case/full-selection
reporting contract. The concurrency group includes the event name and
selection input, so targeted dispatches do not cancel the scheduled full run,
and same-ref manual reruns with the same `jobs` input still cancel older
attempts. The last-good nightly baseline lookup ignores runs named
`Nightly target ...` and keeps successful scheduled and full manual runs
(`jobs=all` or `full`) eligible, so a targeted manual success cannot become
the full-nightly baseline.

Inspect or replay the report locally against saved logs:

```sh
python3 tools/nightly-report.py \
  --inventory tests/expected-inventory.json \
  --results build/ci/meson-logs/testlog.json \
  --revision "$(git rev-parse HEAD)" \
  --last-good-revision <previous-green-sha>
sh tests/test-nightly-report.sh .
sh tests/test-nightly-workflow.sh .
```

`sh tests/test-nightly-report.sh .` simulates a healthy run, a missing check,
a failed compatibility job, a failed test, a missing required case, a missing
selected test and an unexecuted moved case, and checks that
`tools/verification-metrics.py` can consume the report as nightly evidence.

<a id="extended-audio-stress-and-sanitizers"></a>
### Extended audio stress and sanitizers

`tools/nightly-stress.sh` runs the ASan and UBSan smoke suites and then
`tools/nightly-audio-stress.py`. The stress job in `nightly.yml` calls that
wrapper with a 60-minute job timeout and uploads the short-lived
`nightly-stress-logs` artifact. The script uses Meson only: it configures
throwaway ASan and UBSan build trees with `ffaudio` enabled and builds the
selected test and plugin targets.

Run the same suite locally with a fixed seed and recorded versions:

```sh
python3 tools/nightly-audio-stress.py \
  --out-dir nightly-stress/audio --seed 0x240 --rounds 3 --sanitizers asan,ubsan
sh tools/nightly-stress.sh
```

The default seed is `0x240`; `--seed` or `XMMS_AUDIO_STRESS_SEED` selects a
deterministic seed and extra rounds derive further seeds. `manifest.json`
records the seed list, fixture recipe, tool versions (FFmpeg, GCC, Meson,
Ninja, Python, Git and kernel), local reproduction command, coverage map,
phase exit codes and elapsed times. The fixture recipe uses the generated PCM
and local FFmpeg CLI fixtures from `tests/audio-fixture.h`; seeded edits add
trailing data, broken optional tags and damaged required structures. No
personal media, external hosts, publications or binary fixtures are used.

The `audio-stress` Meson tests cover the sanitizer failure-injection paths
tracked by `xmms-classic-tqz.22`. `test-audio-stress` covers seeded fixture
corruption, repeated decoder open/seek/close cycles, injected AVIO
allocation-like (`ENOMEM`), `EIO`, `EAGAIN` and truncation failures during
partial initialization, and deterministic non-blocking send `EAGAIN` timeouts
and cancellation. `test-audio-sanitizer` sweeps `av_max_alloc` limits across
local AVIO buffer allocation, custom input opening and decoder
packet/frame/codec/resampler conversion, checks partial-state cleanup on each
early exit, injects production local and loopback stream AVIO context
allocation failure after buffer success through a linker-wrapped test seam,
and repeats plugin pause, seek, drain, switching, unload and shutdown
lifecycles. `test-ffaudio-format-policy` runs the independent format
policy matrix, Musepack seeking and malformed/truncated cases under the same
sanitizers. The nightly matrix also runs `test-vorbis-comments` editor write
and open-failure cleanup, malformed Ogg granule/bitrate and large sparse-file
probe regressions, and `test-vorbis-fileinfo-async` editable File Info dialog
lifecycles; malformed header/tag metadata, `test-ffaudio-variations`
late-corrupt AAC/MP4 tails, local HTTP truncation and stalled connections,
`test-audio-output` blocked-output and seek-while-draining cases,
`test-ffaudio-playlist` pause/switch/EOF cases, and `test-ffaudio-ownership`
repeated plugin load, disable and unload with ASan/LSan or UBSan. Local and
network stop, cancellation and cleanup cases assert completed output, flush
and closed-worker state without wall-clock thresholds; selection and metadata
tests assert zero loopback connections and stalled-header playback returns
before network I/O, verifying no GTK-thread network I/O. `send EAGAIN` stress
found and covers the `ff_net_write` wait error path. Local stop-target and
sanitizer evidence is kept separate from pinned CI evidence in
[the sanitizer failure-injection measurement](measurements/2026-12-31-sanitizer-failure-injection.md).

Bounds are explicit: a 2700-second overall budget and 900-second per-command
deadline (both safety limits, not performance thresholds), 2 MiB tail-capped
per-command logs, a 64 MiB output budget, private `TMPDIR` and sanitizer build
trees removed on success or failure, and child process groups terminated on
timeout or failure. `tools/nightly-stress.sh` also caps `stress.log` sections
via `XMMS_STRESS_LOG_BYTES` (default 524288 bytes) and marks any truncated
section. The nightly job window of 30 to 60 minutes is an upper-bound CI planning
window, not a measured local runtime: the 60-minute workflow timeout and
2700-second budget bound the full stress job, while the bounded local matrix
runs in a few minutes, as recorded in
[the 2026-12-31 measurement](measurements/2026-12-31-audio-stress.md) and
[the sanitizer evidence](measurements/2026-12-31-sanitizer-failure-injection.md).
That local runtime is evidence, not an enforced performance gate. Performance benchmarks stay separate and optional (`just bench-build`, `tools/bench-input.py`).

<a id="nightly-coverage-and-restoring-pr-coverage"></a>
### Restoring PR coverage and rollback

Verify that moved cases run in every full selection through the report and
`sh tools/meson-test-selection.sh build/ci full --check-deferred`. If nightly
execution is missing (a required check has no status artifact or reports
failure/cancelled/skipped), treat the coverage gap as a failure rather than
silencing it and restore PR coverage for the affected case: use the report's
owner and tracking path, restore the affected
case to required PR coverage by removing its `pr-deferred` marker and dated
`quarantine` entry, or add the full-matrix source test or failing case to the
PR representative `required_cases` and `pr.core` mapping in
`tests/expected-inventory.json`. Run
`sh tools/meson-test-selection.sh --check-quarantine`,
`sh tests/test-ui-schedule.sh .`, and the strict PR result check with
`XMMS_PR_REQUIRE_RESULTS=1`, then dispatch
`gh workflow run nightly.yml --ref <branch>` to confirm nightly execution,
or `gh workflow run nightly.yml --ref <branch> -f jobs=stress` for a
stress/sanitizer-only check while iterating on a nightly fix.

When a regression escapes to nightly, compare the report and
`tools/verification-metrics.py --nightly-report` with the last good revision,
add the failing test or case to required PR coverage as above, and keep the
nightly full matrix running. Temporary deferral needs the existing quarantine
evidence with an owner, defect issue, expiry, assessment, protection and local
reproduction command; a passing retry is not evidence. Keep the failing case
in nightly and restore PR blocking when the fix lands.

Nightly retains the GCC full suite, archive and quarantine/deferred checks
plus the Clang, FFmpeg 6.1/8, minimal and stress matrices, with the locked
pytest environment provisioned before they run and the archive testlog
preserved. Rollback is limited to removing the added jobs and
`nightly-coverage-report` step from `.github/workflows/nightly.yml`, the
`nightly` metadata in `tests/expected-inventory.json`, and
`tools/nightly-report.py`, `tools/nightly-status.sh`,
`tools/nightly-stress.sh`, `tools/nightly-audio-stress.py`,
`tests/test-audio-stress.c`, `tests/test-audio-sanitizer.c`, their Meson
registrations and inventory entries, and `tests/test-nightly-*.sh`; the
existing GCC full, archive, Clang cache, quarantine and deferred-selection
behaviour remain intact, and PR selection is unchanged.

## Real audio hardware and live radio

`just test-audio-hardware` is a separate opt-in release-validation command for
real ALSA and PipeWire-backed ALSA audio using packaged builds. It plays
audible clips and is never part of `just test`, `just ci` or GitHub Actions.
`just test-radio-live URL` adds explicit live station metadata and cancellation
checks. See [audio-hardware-validation.md](audio-hardware-validation.md) for
commands, backend availability recording, sanitized release evidence and the
CI safety rules.

## Offline source archive

`just dist` verifies the distributed source archive from a clean extraction:
offline Meson setup, compile, required tests, staged install, build cleanup,
source integrity and checksums. Full verification requires `uv` and either a
warm uv cache (warm it once with `tools/ci-provision-pytest.sh`) or an existing
environment; `tools/source-archive.sh` provisions the extracted tree's locked
pytest environment offline into a temporary venv outside the extracted source,
so the source manifest stays clean, and stages `meson-logs/*.json` (including
`testlog.json`) before cleanup. Missing uv or a cold cache fails with an
actionable message and never falls back to a global pytest.
`XMMS_ARCHIVE_TEST_SELECTION=pr` runs packaging-only checks without player
tests. See [BUILDING.md](BUILDING.md) for archive details and
[dev-profiles.md](dev-profiles.md) for the `just dist` workflow.

## Rollback for on-demand builds and pytest

The migration is reversible per layer. Do not leave a partial rollback that
removes the freshness proof while test targets stay non-default.

Build and on-demand rollback:

- Restore default test targets by removing `build_by_default: false` from the
  test executables and static libraries in `tests/meson.build` (or revert
  `bce7aceb` and `fdfb3882`). A clean default build then compiles the test tree
  again instead of the player and runtime only. Revert `d7ae49ba` to restore
  repeated test-object compilation.
- Return test callers to pre-building everything by restoring the pre-batch
  `tools/dev-just.sh`, `tools/meson-test-selection.sh`, `tools/preflight.sh`,
  `tools/ensure-test-artifacts.sh`, `tools/test-selection-targets.py` and
  `tests/meson/run-test.sh` from before `785ad0f3` and `15c300a7`. Remove the
  freshness contract tests `tests/test-fresh-artifacts.sh` and
  `tests/test-fresh-callers.sh` together with their inventory entries. Keep
  the `--no-rebuild` caller audit in this document accurate.
- Keep the benchmark drivers, raw JSON under `docs/measurements/` and declared
  thresholds when rolling back behavior. The final verification record in
  [2027-01-01-tzkp-final-verification.md](measurements/2027-01-01-tzkp-final-verification.md)
  shows which comparison passes the rollback reverts.

Pytest rollback:

- To stop using pytest without losing coverage, restore the native drivers from
  the parent of their migration commit and remove the matching pytest
  registrations, inventory entries, required cases and classification rows in
  the same change. The migration commits are `5547b917` (B1 launch and
  enqueue), `8f261d3c` (OpenGL quit and profile coexistence), `025c3ae7` (B3a
  dialogs and popups), `4cfcef98` (B1/B5 launch and UI), `edc70af6` (B2a
  windows), `954ffc2b` (live presets, layered on B3a) and `f44b070c` (B2b
  CoverViewerXP and scale). Re-run the restored native tests and update
  `docs/test-classification.md` and `.json`; never restore a driver without
  its failure controls.
- To remove the pytest foundation, also delete `pyproject.toml`, `uv.lock`,
  `tests/pytest/`, `tools/provision-pytest-env.sh`,
  `tools/ci-provision-pytest.sh`, the `test-pytest-*` registrations and
  inventory entries, and the pytest provisioning and result steps in
  `.github/workflows/ci.yml`, `release-gates.yml`, `nightly.yml`,
  `tools/source-archive.sh`, `tests/meson/run-test.sh` and
  `tools/ci-steps.sh`. Application builds and packages must stay independent
  of uv and pytest, and a fallback to global pytest stays forbidden.
- Keep the parity evidence, classification history and measurement records as
  the record of what the migration proved.

The epic and ticket closeout links are in
[2027-01-01-tzkp-final-verification.md](measurements/2027-01-01-tzkp-final-verification.md).
