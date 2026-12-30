# Explicit enlarge restore after restart

Ticket: xmms-classic-9fbp.18. Related deferral: xmms-classic-9fbp.17.
Related stale-sync fix: xmms-classic-9fbp.9.

## Failure signature

PR 354 job `163236298864` failed `/scale-layout/explicit-override-enlarge-restore`
at `tests/test-scale-layout-policy.c`, saved `skin_enlarge` `"TRUE"` instead
of `"FALSE"`. The case configures `skin_scale=1.5`, `skin_autoscale=TRUE`,
`skin_enlarge=FALSE` and `window_scale=2`, toggles to the enlarged 3x default,
toggles back to the saved 2x layout, quits and checks the saved settings.

## Tested revisions

- Base/integration tip: `4cc60987d397e864a7e4593baff161c6710aa61c`
  (`integration/xmms-classic-9fbp`, includes the xmms-classic-9fbp.9
  `settings_sync.c` snapshot validation).
- Fix commit: `903e720de52091483d3ab31a56025ad35c733c94` on branch
  `ticket/xmms-classic-9fbp.18`.

## Cause and fix

`config_merge_plan_capture()` marked a key dirty only when its desired value
differed from the loaded baseline, except for an explicit
`MERGE_LOCAL_PENDING` marker with no baseline. A deliberate Ctrl+D edit that
returned `skin_enlarge` to its startup baseline could therefore be captured
as a clean change. When the async config writer had already saved the first
toggle, the clean merge kept the saved `TRUE` instead of writing `FALSE`.

A second race remained when a clean save was coalesced over an uncommitted
dirty snapshot. The pending entry then held the plan generation rather than
`MERGE_LOCAL_PENDING`; the coalesced shutdown snapshot ignored that pending
edit, lost its order, and again kept the earlier saved `TRUE` value.

`xmms/config_merge.c` now treats every pending plan entry as dirty in the
regular and sparse capture paths, so the deliberate edit keeps its order and
wins against the earlier local journal value. The frozen stale-sync gate in
the regression also proves that an older `config.sync` snapshot cannot change
the result.

## State before and after restart

The regression captures the explicit override before toggling, after restore,
before quitting, and after restarting from the saved config:

| State | Windows | Saved `[xmms]` values |
| --- | --- | --- |
| Initial / restored baseline | main `300,200 550x232`; equalizer `300,432 550x232`; CoverViewerXP `850,200 600x464`; playlist `300,664 1150x464` | `skin_scale=1.5`, `skin_autoscale=TRUE`, `skin_enlarge=FALSE`, `window_scale=2` |
| Enlarged toggle | 3x default at `455,24` (`main 825x348`, equalizer `455,372 825x348`, CoverViewerXP `1280,24 825x696`, playlist `455,720 1650x696`) | not asserted while enlarged |
| After quit, before fix | baseline boxes restored | `skin_enlarge=TRUE` (failure) |
| After quit, fixed | baseline boxes restored | same four values with `skin_enlarge=FALSE` |
| After restart, fixed | baseline boxes restored on launch | same four values with `skin_enlarge=FALSE` |

## Regression and measurements

The updated `/scale-layout/explicit-override-enlarge-restore` holds a stale
`skin_enlarge=TRUE` journal through a FIFO gate while both Ctrl+D toggles run,
then asserts the saved config before and after restart. It is also registered
in the representative case set so PR runs execute this case.

Attempts used isolated test profiles and private Xvfb displays from
`tests/meson/run-test.sh` at `2560x1440x24`.

| Build | Condition | Attempts | Result |
| --- | --- | ---: | --- |
| Base `4cc60987`, debug | Direct focused case | 3 | Failed 3/3 with `skin_enlarge` `"TRUE" == "FALSE"` at the saved-config check |
| Partial pending-local fix, debug | Direct focused case | 5 | Passed 5/5 |
| Partial pending-local fix, archive debugoptimized | 4 workers x 10 runs, 8 CPU busy loops | 40 | Failed 1/40 at the same saved-config check |
| Final fix `903e720d`, archive debugoptimized | 4 workers x 25 runs, 8 CPU busy loops, two rounds | 200 | Passed 200/200 |
| Final fix `903e720d`, exact archive container | `Ubuntu 24.04`, GCC 13.3.0, GTK 4.14.5, Meson 1.3.2, `--cpus=4`; full executable | 1 | Passed 1/1 in 20.17 s |
| Final fix `903e720d`, exact archive container | Same container; 4 workers x 10 focused runs, 8 CPU busy loops | 40 | Passed 40/40 |
| Final fix `903e720d`, host archive debugoptimized | Full `test-scale-layout-restart` executable | 3 | Passed 3/3 in 20.53 s, 20.51 s, 21.80 s |
| Final fix `903e720d`, host archive debugoptimized | Representative executable | 1 | Passed 1/1 in 10.23 s |

The archive profile used the source-archive settings on the host
(`Ubuntu 26.10`, GCC 15.3.0, GTK 4.24.1, Meson 1.10.1, 12 CPUs):

```sh
meson setup build/archive-18 --prefix=/usr --libdir=lib \
  --buildtype=debugoptimized -Dgtk-mcp=disabled --wrap-mode=nodownload
meson compile -C build/archive-18 -j4
LC_ALL=C.UTF-8 meson test -C build/archive-18 --no-rebuild --print-errorlogs \
  test-scale-layout-restart
```

The container run extracted commit `903e720d` with `git archive` into a
temporary directory (`<TMPDIR>/repro18`), mounted that directory at `/src`, used the same
Meson flags, and ran inside `localhost/xmms-classic-deb:24.04-meson` with
`--network=none --cpus=4`. That container supplies the original CI runner
toolchain (Ubuntu 24.04, GCC 13.3.0, GTK 4.14.5, Meson 1.3.2); the host
archive profile supplies the current host toolchain.

## Local checks

| Check | Command | Result |
| --- | --- | --- |
| Focused config and layout tests | `just test test-config-sync test-prefs-config-sync test-config-persist test-prefs-config test-config-persist-recovery test-two-core-launch test-scale-layout-restart test-scale-seams` | Passed 8/8 |
| Integration focused tests | `just test test-scale-layout-restart test-scale-seams test-config-sync` | Passed 3/3 on the restored PR tree |
| Pinned C lint | `just pinned lint` | Passed, Cppcheck 2.13.0, 45 reviewed suppressions matched |
| Guards | `sh tools/ci-steps.sh file-length-guard`; `comment-ratio-guard`; `encoding-guard`; `architecture-guard` | Passed |
| Quarantine check | `sh tools/meson-test-selection.sh --check-quarantine` | Passed, 2 active, 0 restored to required PR |

## Coverage retained and rollback

- On integration, `test-scale-layout-restart` was restored to required PR
  coverage with all 12 cases: its `pr-deferred` marker, dated quarantine entry
  and `test-scale-layout-restart-representative` alias were removed after this
  verified fix removed the stale baseline-edit failure. Full and nightly still
  run all 12 cases, and `/scale-layout/explicit-override-enlarge-restore` is
  required by the inventory and strict PR result checks.
- The other `xmms-classic-9fbp.17` quarantine entries remain active through
  2027-01-13 UTC with their owner, defect, expiry and protection metadata.
- Rollback is `git revert 903e720de52091483d3ab31a56025ad35c733c94`. No config
  format, migration, ABI, socket or journal format changed.
