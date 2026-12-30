# Rapid enlarge toggles under test load

Ticket: xmms-classic-9fbp.19 (Reproduce repeated enlarge layout toggles under
PR test load).

## Tested revision

- Base and integration tip: `628db27a6a00b3d58e192e5d2a5beba0f1a4f27b`
  (`integration/xmms-classic-9fbp`).
- Fix commit: `e7bce5472c7da169ff72e34bd02f84b7f887f343` on branch
  `ticket/xmms-classic-9fbp.19`. The branch then merged the newer integration
  tip `4cc60987d397e864a7e4593baff161c6710aa61c` in
  `47d33a6091b8a13e3a1b5eec8fa9a086bfcb6504`; that tip includes the
  `xmms-classic-9fbp.9` stale-snapshot stat validation in `settings_sync.c`.
- Tests ran on Ubuntu 24.04 with GCC 15.3.0, Meson 1.10.1, GTK 4.24.1,
  GLib 2.90.0, `build/debug`, isolated runner profiles and private Xvfb
  displays at `6144x3456x24` with `GDK_SCALE=2`.

## Cause

Two separate problems produced the same failed final assertion at
`test-enlarge-wm-layout.c:355`.

The old rapid-toggle loop polled until four window boxes stayed equal for
five 20 ms samples. It did not require the expected enlarged entry layout, so
under load it could return while the player was still at the initial scale-2
baseline. The failure entry `M 400,300 550x232 EQ 400,532 PL 1000,1000
CVR 1400,500` was therefore initially an observation-timing failure. Changing
the test to wait for the entry layout with a 10 s deadline made this visible:
the same baseline could persist for the full deadline.

With all 11 Ctrl+D callbacks confirmed in the opt-in trace, the product still
ended at scale 2. Rapid toggles save `config.sync` after each change. When a
toggle returned `skin_enlarge` to the value already recorded as the baseline
while an earlier save was still in flight, `config_merge_plan_capture()`
treated the key as clean and dropped its pending local order. The earlier
`config.sync` snapshot could then be read and applied live by
`settings_sync.c` through `prefs_config_sync_value()`. That restored the old
`skin_enlarge` value and menu action state, so a later toggle requested the
value already in effect and `skinnedwin_set_scale_all()` saw no scale change.
Eleven callbacks produced ten scale transitions and the final baseline
layout.

## Change

- `tests/test-enlarge-wm-layout.c` waits for the enlarged entry layout with
  `wait_for_entry()` after the burst instead of accepting any stable boxes.
  It installs the shared X error handler that ignores transient `BadWindow`
  errors during window-tree lookup and asserts that no unexpected X error
  occurred.
- `xmms/config_merge.c` marks non-derived keys with a local order dirty even
  when their desired value returns to the baseline. The deliberate local edit
  keeps its new order and pending state until the newest snapshot commits.
- `xmms/config_merge_state.c`, `xmms/config_save.c` and
  `xmms/settings_sync.c` reject a journal key whose recorded order is older
  than the newest order already observed or accepted for that key before
  applying it live. The merged `xmms-classic-9fbp.9` change also discards a
  journal read whose file stat changed before it was applied.

Window layout and entry geometry behavior did not change. No assertion was
relaxed, no timeout was raised and no retry was added.

## Reproduction and results

The representative case was run directly from `build/debug/tests`:

```sh
env GTK_A11Y=none MALLOC_PERTURB_=0 XMMS_TEST_ISOLATION=1 \
  sh ../../../tests/meson/run-test.sh --xvfb --geometry 6144x3456x24 -- \
  ./test-enlarge-wm-layout -p /enlarge-wm-layout/rapid-toggles-converge
```

Load runs launched 8 concurrent test processes in bounded batches beside 8 or
24 CPU busy loops on the shared 12-CPU host. Host load average ranged roughly
from 15 to 40 during the batches because other worktrees were also active.

| Condition | Revision or change | Attempts | Result |
| --- | --- | ---: | --- |
| Isolated representative | base, no change | 1 | passed, 2.73 s (isolated pass only) |
| 8 concurrent, 8 CPU loops | base, no change | 8 | 3 failed, 5 passed |
| 8 concurrent, 8 CPU loops | observation fix only | 8 | 2 failed, 6 passed |
| 8 concurrent, 8 CPU loops | observation fix only | 16 | 4 failed, 12 passed |
| 8 concurrent, 8 CPU loops | stale-order check only | 16 | 16 passed |
| 8 concurrent, 24 CPU loops | stale-order check only | 56 | 2 product failures, 1 harness `BadWindow` abort, 53 passed |
| 8 concurrent, 8 CPU loops | final fix | 16 | 16 passed |
| 8 concurrent, 24 CPU loops | final fix | 16 | 16 passed |
| 8 concurrent, 24 CPU loops, trace enabled | final fix | 24 | 24 passed |
| 8 concurrent, 8 CPU loops | final fix after merging integration tip | 16 | 16 passed |
| 8 concurrent, 24 CPU loops | final fix after merging integration tip | 16 | 16 passed |
| Isolated full matrix | final fix | 3 | 3 passed, each case 2.4-2.7 s |

Before the test observation fix, failing runs observed nearly the whole
baseline layout, with one run also showing the CoverViewerXP already at its
entry position: `CVR 1536,168` beside baseline main, equalizer and playlist.
After the observation-only change, failing runs timed out after 10 s at the
same full baseline layout. Tracing confirmed 11 shortcut activations and
showed the stale live config update. After the final fix, 56 loaded attempts
and 3 isolated full-matrix runs passed before the merge, and 32 more loaded
attempts passed after merging the newer integration tip. Every loaded pass ended at
`M 711,168 825x348 EQ 711,516 PL 711,864 CVR 1536,168` (one isolated run
rounded the right edge to `M 711,168 824x348` and `CVR 1535,168`, which the
existing entry rule accepts).

## Focused verification

| Command | Result |
| --- | --- |
| `just test test-config-sync test-prefs-config-sync test-config-persist test-config-persist-recovery test-prefs-config test-cvr-default test-enlarge-wm-layout test-scale-seams` | `Ok: 8, Fail: 0, Skipped: 0` after the merge |
| `just pinned lint` | Passed, Cppcheck 2.13.0, 45 reviewed suppressions matched |
| `just preflight` | Passed on the merged revision, 62 selected tests (33 core, 20 audio-fast, 9 packaging), 628 required TAP cases, 1 documented optional skip, elapsed 480 s |
| `just checks-for-diff` | Scope player; fallback all areas; targeted config and enlarge tests run |
| `sh tools/ci-steps.sh encoding-guard` | Passed |
| `sh tools/ci-steps.sh file-length-guard` | Passed |
| `sh tools/ci-steps.sh comment-ratio-guard` | Passed |

One post-merge run of `test-config-sync` failed
`/config-sync/eq-curve-retry-loses` when the expected failed flush returned
success; three consecutive reruns of the same test passed. That case uses the
persistence failure hook and does not take the changed dirty-plan path. It is
recorded here rather than hidden by the other passing runs.

## Coverage retained and rollback

- `test-enlarge-wm-layout` keeps all three cases in the full and nightly UI
  selections. The immediate entry/restore and CoverViewerXP-focus checks still
  require the same exact layout.
- The `xmms-classic-9fbp.17` quarantine and `pr-deferred` marker for
  `test-enlarge-wm-layout` remain unchanged in `tests/expected-inventory.json`
  and `tests/meson.build` because this task does not own those files. The
  evidence supports restoring PR coverage: remove the dated quarantine entry
  for `test-enlarge-wm-layout` and restore its `pr` core coverage (removing
  the `pr-deferred` suite marker where it is not otherwise deferred), then run
  `sh tools/meson-test-selection.sh --check-quarantine`,
  `sh tests/test-ui-schedule.sh .` and strict PR result verification.
- Rollback is `git revert e7bce5472c7da169ff72e34bd02f84b7f887f343`. No layout or window product code needs a
  separate rollback. The config change is limited to ordered local edits that
  return to baseline and rejection of older journal orders during live sync;
  legacy journals without order metadata keep the previous live-apply path.
