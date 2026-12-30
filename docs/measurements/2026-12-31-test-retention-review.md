# Test retention review by failure mode

Ticket: xmms-classic-9fbp.13 (Review test retention by failure mode and
remove redundant cases).

## Scope and method

Reviewed every registered test in `tests/expected-inventory.json`, its
`required_cases` entries, the representative UI case sets and the
independent selection, quarantine, packaging and release contracts. The
review started with the serialized GUI cases, then launch/control and
preferences, audio, and tools/infrastructure. Each case was classified as
keep, simplify, merge, move or delete; deletions require a surviving check
with the same failure mode, not merely a similar test name.

No production C source or workflow was changed.
`tests/test-scale-layout-restart.c` was left to xmms-classic-9fbp.18; the
newer integration tip carrying that work was merged before final
verification.

### Environment

- Host: Ubuntu 26.10, GCC 15.3.0, Meson 1.10.1, Ninja 1.13.2, GTK 4.24.1,
  GLib 2.90.0, Xvfb 21.1.24.
- Profile: `build/debug`, configured by `just setup debug` (AAC and ffaudio
  enabled; Ogg Vorbis and MikMod optional plugins absent).
- Runner: `tests/meson/run-test.sh` with isolated profiles and private Xvfb
  displays; emulated/simulated audio only.
- Review base: `2b49efa09ec5a70e0572029a54e5615117114ce0`.
  Integration tip merged for final checks:
  `d85730f2c7958d8c9ff818442762ae855c4dcd3b`, which adds
  xmms-classic-9fbp.18's explicit-override representative case and fix.

## Baseline

The full debug suite on the review base registered 227 tests, 1458 required
case entries, 34 PR core tests, 20 audio-fast tests and 9 representative UI
case sets. A baseline full run passed the first 110 tests before the tree was
edited for this review; it was stopped then to avoid running old binaries
against the new inventory and contract files. One pre-existing contract
failure appeared in that run: `test-dual-ci` failed at 13/227 because its
expected window-area core count was still `41` tests although the window area
adds eight tests to the 34-test core (42). That stale expectation was
corrected to `42`; the suite passes after the change.

The affected baseline durations were captured before rebuilding:
`test-window-recovery-e2e` 6.19 s, its duplicate
`test-window-recovery-e2e-representative` alias 6.17 s, and the old
five-case `test-dock-resnap` executable 7.16 s. The three quarantined window
checks (`test-first-drag-e2e`, `test-scale-seams`,
`test-scale-layout-restart`) passed in the baseline run; no new intermittent
failure was observed and the dated quarantine entries (expiry 2027-01-13)
were not changed.

## Batch 1: serialized GUI cases

### Removed

1. **`test-window-recovery-e2e-representative` (delete duplicate alias).**
   The source executable `test-window-recovery-e2e` registers its three cases
   (`moves-docked-group`, `recovers-inaccessible`,
   `startup-restores-intended`) unconditionally and does not read
   `XMMS_UI_CASE_SET`. The representative alias ran the identical three cases
   with the same runner arguments; `representative_cases` and `full_cases`
   were identical. The PR core now names `test-window-recovery-e2e` directly,
   so PR coverage and frequency are unchanged (three cases, three player
   launches, every PR), while full/nightly/local full runs no longer execute
   the same cases twice. Surviving protection: the full source registration
   and its required cases in `tests/expected-inventory.json`.
   Before/after: the full selection saves 6.17 s per run; full
   registrations 227 -> 226; representative UI sets 9 -> 8; the PR core
   stays at 34 tests.

2. **`/dock-resnap/autoscaled-start-is-flush` (delete duplicate prefix case).**
   This case launched `VERTICAL_CHAIN_CONFIG` with `Xft.dpi: 192` and asserted
   `assert_flush_doubled_stack`. `/dock-resnap/enlarge-toggle-from-double-baseline`
   launches the same config and DPI on a 2560x1440 display, asserts the same
   doubled-stack flush state before toggling, then also verifies the
   enlarge/restore toggles. Both displays resolve scale 2 and the fixed
   chain positions fit inside both workareas, so the removed case had no
   distinct geometry, threshold or failure mode. Surviving protection:
   `enlarge-toggle-from-double-baseline`'s initial fluent-stack assertions
   plus its post-toggle assertions; single- and triple-baseline cases remain
   for the other baseline levels. Execution frequency: `test-dock-resnap`
   remains in the `ui` and `integration` suites, the nightly full selection
   and the `window` PR area mapping; it now has four cases instead of five.
   Before/after duration: 7.16 s (5 cases, old executable) and 6.14 s
   (4 cases) in focused runs, saving 1.02 s per test execution.

### Kept apparent duplicates and distinct risks

- **Unit geometry versus e2e interaction.** `test-resize-snap`,
  `test-playlist-snap`, `test-window-layout`, `test-window-geometry`,
  `test-window-recovery`, `test-cvr-default-layout`, `test-cvr-upgrade`, and
  `test-cvr-default-config` test pure rules directly; the matching
  `-e2e`/`-snap`/`-resize` executables verify real player startup, X11
  events, focus/drag delivery and persisted config. Both failure modes
  matter: a rule regression and a wiring/event regression.
- **CoverViewerXP snap and resize matrices.** The twelve snap cases and two
  resize cases cover distinct gesture families (stack height, both orders
  and sides, independent axes, disabled, distance/minimum, workarea
  boundaries, move size, drag across playlist, detached resize, spanning
  playlist resize, right-neighbour width, playlist spanning width) and
  stepped motions. The representative schedule keeps eight scale-1 snap
  cases and 16-step resize; full/nightly keeps scales 1-3 and 160 steps.
  `test-resize-snap` and `test-playlist-snap` remain the direct geometry
  rules; `test-coverviewerxp-resize` is the X11 event path.
- **Window startup, recovery, monitor recovery and early exit.**
  `test-window-startup-e2e`, `test-window-startup-scale-e2e`,
  `test-window-recovery-e2e`, `test-window-recovery-behavior-e2e`,
  `test-window-monitor-recovery-e2e`, and `test-skinnedwin-layout` cover
  different triggers (saved coordinates, changed scale history, explicit
  bring-into-view, offscreen drag, monitor disconnect/reconnect, legacy
  unset/malformed fields) and different assertions (saved intended versus
  recovery metadata versus saved config). They stay.
- **Scale seams, manual matching and layout restart.** `test-scale-seams`
  checks automatic contact roundtrips and the historical `.9` stale-snapshot
  regression; `test-scale-manual-match` checks manual cover-size matching
  before a scale toggle; `test-scale-layout-restart` and its policy file
  check enlargement/baseline restoration and the `.18` explicit-override
  regression. `test-dock-resnap` checks the distinct flush stack after
  single/double/triple baseline toggles and playlist resize.
- **First run, first drag and placement cancellation.** The fresh default
  layout, representative first drag, placement-cancel variants and
  `test-enlarge-wm-layout` each protect a different startup or WM
  transition. The `.10` first-drag and `.19` enlarge-toggle regressions stay.
- **Menu, popup, dialog, visualizer and runner UI tests.** No duplicate case
  paths or duplicate test functions were found; shared helper functions are
  compilation-sharing work for xmms-classic-9fbp.14, not redundant cases.
  `test-cvr-menu-popover` cases keep distinct immediate and stalled-loop
  layout paths.

## Batch 2: launch, control and preferences

All cases are kept. `test-bare-launch`, `test-cmdline-launch`,
`test-ctrlproto`, `test-ctrlsocket-address`, `test-ctrlsocket` and
`test-ctrlserver*` cover different process, socket, framing and server
failure modes. `test-config-sync*` splits conflicts, ordering, recovery,
migration, plugin saves and startup; `test-config-persist*` and
`test-config-persist-recovery` cover atomic writes and retry/shutdown
failure modes; `test-prefsclient*`, `test-prefs-config*` and the live
`test-prefs-*` checks cover client protocol and real player synchronization.
No two tests share an identical required case path or a duplicate test body.
The PR critical-behaviour mapping is preserved unchanged.

## Batch 3: audio

All audio cases are kept. The independent expectations per supported format
required by ADR 0013 remain: `test-aac` (AAC/ALAC/ADTS, `.240` trailing-data
and `.241` stuck-output/drain regressions), `test-ffaudio` (independent
ffaudio plugin policy and format matrix, including trailing-data,
stuck-output, migration and the approved-pair policy matrix), and
`test-ffaudio-variations` (shared generated variation matrix) probe
separate layers. `test-codec-file-info` tests the AAC plugin File Info
dialog, while `test-ffaudio-file-info` tests the ffaudio plugin; shared
helper code is not duplicate coverage. `test-audio-output` repeats
simulated-output controls across ffaudio/AAC/WAV because each output path
is independently approved; `test-output-core`, `test-output-drain` and
`test-output-convert` test different output-core contracts.
`test-ffaudio-eq*`, `test-input-eq-db` and `test-eq-presets*` likewise cover
separate plugin/native/ABI layers. No audio cases were removed; execution
frequency and required-case checks are unchanged.

## Batch 4: tools, infrastructure and release contracts

All contract tests are kept. `test-preflight`, `test-quarantine`,
`test-verification-gates`, `test-dual-ci`, `test-ci-wait`,
`test-quality-tools`, `test-dev-just`, `test-dev-scheduler`,
`test-diagnostics`, the runner/Xvfb/process tests and the packaging/release
tests (`test-build-parity`, `test-package-*`, `test-release-tools`,
`test-source-archive`, `test-installed-headers`, `test-*-isolation`) assert
independent policy expectations and release coverage. The few repeated
static assertions (for example `Justfile` recipe exposure checked by both
packaging and tooling suites) keep each suite meaningful when run alone.
These suites were used as negative-check evidence below. Runner, selection,
preflight and workflow scripts were not edited; retention changes update
only inventory/contract counts where the registration count changed.

## Registrations, cases, duration and intermittent failures

| Item | Before | After | Evidence |
| --- | ---: | ---: | --- |
| Registered full-selection tests | 227 | 226 | `tests/expected-inventory.json`, Meson registrations |
| Required case entries | 1458 | 1454 | 1 retired case + 3 duplicate alias entries |
| PR core tests | 34 | 34 | one name swapped: alias -> full recovery test |
| PR total tests | 54 | 54 | core 34 + audio-fast 20 |
| Full deferred tests | 173 | 172 | full minus PR |
| Representative UI case sets | 9 | 8 | window recovery has no separate matrix |
| PR representative / full recovery cases | 3 + 3 | 3 | alias removed |
| `test-dock-resnap` cases | 5 | 4 | `autoscaled-start-is-flush` removed |
| Affected duration | recovery 6.19 s + alias 6.17 s; dock-resnap 7.16 s (5 cases) | recovery 5.12 s once; dock-resnap 6.14 s (4 cases) | full/nightly saves the 6.17 s alias repeat and 1.02 s dock case |
| Intermittent failures | no window failure in baseline first attempt; one stale `test-dual-ci` count fixed | none in focused after checks | quarantine entries unchanged |

Contract-count updates: `tests/test-ui-schedule.sh` (8/8 full matrices),
`tests/test-nightly-report.sh` (226 selected/executed),
`tests/test-verification-gates.sh` (226 full, 172 deferred),
`tests/test-quarantine.sh` (172 deferred) and
`tests/test-dual-ci.sh` (window area adds eight tests to the 34-test core,
so its stale `41` expectation is corrected to `42`).

## Negative checks and remaining execution frequency

| Check | Command and environment | Result |
| --- | --- | --- |
| Surviving dock protection mutation | Temporarily changed `assert_flush_doubled_stack` expected main width from 550 to 551, rebuilt `test-dock-resnap`, ran `meson test -C build/debug --no-rebuild --print-errorlogs test-dock-resnap`; reverted | Failed `/dock-resnap/enlarge-toggle-from-double-baseline` at `tests/test-dock-resnap.c:237` (`main_box->width == 551`, got 550), exit 1. Reverted run passed 1/1 in 6.14 s. |
| UI schedule contract | `sh tests/test-ui-schedule.sh .` | Exit 0; negative cases rejected omitted representative UI case and omitted full-startup case, while verifying `8/8` full matrices and 8 case sets. |
| Selection/gate contract | `sh tests/test-verification-gates.sh .` | Exit 0; rejected omitted required TAP case, unexpected skip, missing/skipped PR-deferred scenario, missing mapped behaviour and a failing PR worker. |
| Quarantine contract | `sh tests/test-quarantine.sh .` | Exit 0; rejected expired quarantine, restored-test PR failure and quarantined test skip; deferred coverage `172` tests and `8/8` full matrices OK. |
| Preflight contract | `sh tests/test-preflight.sh .` | Exit 0; rejected failed tests, omitted required case, required test skip, built-feature skip and missing prerequisites. |
| Nightly report contract | `sh tests/test-nightly-report.sh .` | Exit 0; rejected missing moved case, required case and selected test; selected/executed tests now 226. |
| Dual-CI contract | `sh tests/test-dual-ci.sh .` | Exit 0 after fixing the stale `41` -> `42` core expectation; rejected missing selected-area result, required PR failure and failing drag assertion. |
| Inventory contract | `sh tests/test-inventory.sh . build/debug` | Exit 0: `226 expected tests match Meson build build/debug`. |
| Focused after run | `meson test -C build/debug --no-rebuild --print-errorlogs test-window-recovery-e2e test-dock-resnap` | Exit 0: both OK (5.12 s and 6.13 s). |
| Selection report | `sh tools/meson-test-selection.sh build/debug pr --list` | Exit 0: PR core 34, PR suites 20, PR total 54, full 226, deferred 172, 8 UI case sets, comparison OK; `test-window-recovery-e2e` is the core entry. |

Execution frequency after the change: `test-window-recovery-e2e` runs in every
PR core (three cases, three player launches), in the full/nightly selection
once, and in the `ui`/`integration` suites once; its alias no longer doubles
nightly work. `test-dock-resnap` remains in `ui`, `integration`, nightly full
and the `window` affected-area PR selection; four cases run each time. The
remaining eight representative aliases are still PR-selected and still repeat
their representative subset in full runs until the parent applies the tool
change above (measured baseline duplicate time for five aliases was 42.07 s;
the three later aliases in the earlier `.3` measurement were 17.32 s snap,
17.32 s resize and 2.06 s search, about 79 s per full run together).

## Coverage retained, parent proposal and rollback

- **Coverage retained.** Every critical behaviour in the PR mapping remains
  mapped to a selected test; audio-fast remains 20 tests; smoke remains ten
  tests; all required TAP cases except the retired duplicate dock case and
  the duplicate alias references remain. Full and nightly still run the
  complete UI matrices, the three dated quarantined checks, all independent
  audio format/policy expectations and all release/packaging contracts.
- **Parent proposal (tools not owned by this ticket).** Full/nightly still
  execute the remaining eight `<source>-representative` aliases in addition
  to their full source matrices because `tools/meson-test-selection.sh`
  treats every registered test as full and runs `meson test` without a
  suite filter. Add a `representative` suite tag to those eight aliases in
  `tests/meson.build` and `tests/expected-inventory.json`, run the `full`
  selection with `--no-suite representative`, exclude tagged tests from the
  full list/comparison, and keep the aliases allowed in PR core. Measured
  baseline cost of those alias duplicates is 42.07 s for the five aliases measured in this baseline plus 36.70 s recorded for snap, resize and search in the `.3` measurement (about 78.8 s per full run); that follow-up is
  required before changing the tools and workflow scripts.
- **Rollback.** Revert this branch's commit, or restore the
  `test-window-recovery-e2e-representative` registration/inventory mapping
  and the `autoscaled-start-is-flush` function/case plus the contract counts
  (226 -> 227, 172 -> 173, 8 -> 9; dock cases 4 -> 5 and the `42` core
  expectation back to `41` if the unrelated stale count is reverted).
  Production behavior is untouched; no data migration is needed.

## Local verification

| Check | Environment | Result |
| --- | --- | --- |
| `sh tests/test-inventory.sh . build/debug` | Host, `build/debug` | Passed: `226 expected tests match Meson build build/debug` |
| `sh tests/test-ui-schedule.sh .` | Host | Passed: UI mapping, 8 case sets and negative result checks |
| `sh tests/test-verification-gates.sh .` | Host | Passed: selection, strict result, deferred and gate contracts |
| `sh tests/test-quarantine.sh .` | Host | Passed: quarantine metadata, expiry, restore and skip rejection |
| `sh tests/test-preflight.sh .` | Host | Passed: preflight contract and negative scenarios |
| `sh tests/test-nightly-report.sh .` | Host | Passed: nightly report at 226 selected/executed tests |
| `sh tests/test-dual-ci.sh .` | Host | Passed: classifier, area selection and release-gate contracts |
| `meson test -C build/debug --no-rebuild --print-errorlogs test-window-recovery-e2e test-dock-resnap` | Host, `build/debug`, isolated runner | Passed 2/2 (5.12 s and 6.13 s) |
| `sh tools/meson-test-selection.sh build/debug pr --list` | Host, `build/debug` | Passed: PR 34 core + 20 audio-fast = 54, full 226, deferred 172, 8 UI sets |
| `just checks-for-diff` | Host, default base `origin/main` | Exit 0; recommended player checks and guards listed |
| `just pinned lint` | Pinned CI image `ci-noble` via Podman, Cppcheck 2.13.0 | Passed; 45 reviewed suppressions match active diagnostics |
| `just lint` | Host, Cppcheck 2.21.0, Meson 1.10.1, Just 1.45.0 | Passed; optional clang-format, clang-tidy, shellcheck, shfmt and actionlint are not installed and were skipped |
| `just preflight` | Host, new `build/preflight` debugoptimized profile with AAC/ffaudio enabled | Passed, exit 0, elapsed 494 s (cold profile build); 63 selected tests (34 core, 20 audio-fast, 9 packaging), 632 required TAP cases verified, 1 documented Vorbis-comments skip and 1 Vorbis-gated required parity case reported |
| `sh tools/ci-steps.sh encoding-guard` | Host | Passed |

Skipped local tools: `clang-format`, `clang-tidy`, `shellcheck`, `shfmt`
and `actionlint` were absent on the host; their changed-line checks did not
run locally. `just pinned lint` covered the authoritative Cppcheck 2.13.0
baseline, and `just lint` covered the Meson/Just formatting checks.
