# First drag startup synchronization

Ticket: xmms-classic-9fbp.10 (Investigate the first drag after startup under
concurrent test load).

## Tested revision

- Base and integration tip: `e67a8ff1ac22ee6b66bb5d373fa553f9c9479954`
  (`integration/xmms-classic-9fbp`).
- Fix commit: `963a5dca8c6aaf7ac4bcaba5bb7016097b1bbd35` on branch
  `ticket/xmms-classic-9fbp.10`.
- Tests ran on Ubuntu 24.04 with GCC 15.3.0, Meson 1.10.1, GTK 4.24.1,
  GLib 2.90.0, `build/debug`, isolated runner profiles and private Xvfb
  displays at `2560x1440x24`.

## Cause

`first_drag_config` wrote CoverViewerXP `window_width=250 window_height=200`
and playlist `playlist_width=250 playlist_height=120`. Both violate the
configured minimum sizes (CoverViewerXP 250x230 after clamping, playlist
275x116), so the geometry parser treated them as invalid and substituted
defaults (CoverViewerXP 360x360 at no saved position, playlist 300x232).

The invalid CoverViewerXP geometry also made startup schedule asynchronous
upgrade placement. That placement picks `x = 1175` from the right edge of the
equalizer at `900 + 275`, `y = 20` from the player, and keeps the 360x360
fallback size. An immediate drag test can measure the window at `0,0`, then
lose the CPU under load. The placement timer moves the window to `1175,20`
before the test sends its pointer press, so the press misses the window and the
test reports `got 1175,20 360x360 want 40,30 360x360`.

After the geometry fix, a second synchronization gap appeared under load.
`wait_stable` only waits for the X11 toplevel box. The GTK drawing area can
still be before its first frame, so pointer events reach the X window without
reaching the drawing area's event controllers. The window stayed at its
configured `900,400` and the drag produced no movement.

The product behavior is to place a window whose saved geometry is invalid and
to ignore pointer events before the target widget has painted. The test was
measuring and pressing before those startup steps had completed.

## Change

`tests/test-first-drag-e2e.c` now:

- Uses valid configured geometry: playlist 275x120, CoverViewerXP 250x230.
- Waits for the target window's `input.paint` trace stage before measuring and
  pressing, using a private trace file under the test's temporary root.
- Asserts the configured playlist and CoverViewerXP boxes before each gesture.

No production source changed. The immediate first gesture still presses the
title bar and checks the moved box before release. The post-release check still
requires the settled box and the box after 300 ms to equal the dragged box.

## Reproduction and results

Load runs invoked the representative case with 8 concurrent test processes and
24 CPU busy loops:

```sh
cd build/debug/tests
env GTK_A11Y=none MALLOC_PERTURB_=0 XMMS_TEST_ISOLATION=1 \
  XMMS_UI_CASE_SET=representative \
  sh ../../../tests/meson/run-test.sh --xvfb --geometry 2560x1440x24 -- \
  ./test-first-drag-e2e
```

Isolated runs used `meson test -C build/debug --no-rebuild --print-errorlogs
test-first-drag-e2e` (full matrix, scales 1-3) or one direct representative
run.

| Condition | Revision | Attempts | Result |
| --- | --- | ---: | --- |
| Isolated full test | before, `e67a8ff1` | 3 | 3 passed, 27.5 s each |
| Isolated representative | before, `e67a8ff1` | 1 | 1 passed, 9.5 s |
| 8 concurrent tests, no spinners | before, `e67a8ff1` | 8 | 8 passed |
| 8 concurrent tests, 24 CPU loops | before, `e67a8ff1` | 8 | 6 failed, 2 passed |
| Isolated full test | after, `963a5dca` | 1 | passed, 31.5 s |
| 8 concurrent tests, 24 CPU loops | after, `963a5dca` | 8 | 8 passed |
| 8 concurrent tests, 8 CPU loops | after, `963a5dca` | 16 | 16 passed |

The 6 pre-fix load failures split evenly: 3 failed
`/first-drag/after-startup-scales` with `got 1175,20 360x360 want 40,30
360x360`, and 3 failed `/first-drag/stationary-press-scales` on the held box.
The same 24-loop load passed 8/8 after the fix.

Focused verification after the fix:

| Command | Result |
| --- | --- |
| `just test test-first-drag-e2e test-first-drag-e2e-representative test-ui-schedule test-placement-cancel-e2e` | `Ok: 4, Fail: 0, Skipped: 0` |
| `just pinned lint` | Passed, Cppcheck 2.13.0, 45 reviewed suppressions matched |
| `sh tools/ci-steps.sh file-length-guard` | Passed |
| `sh tools/ci-steps.sh comment-ratio-guard` | Passed |
| `sh tools/ci-steps.sh encoding-guard` | Passed |

## Coverage retained and rollback

- `test-placement-cancel-e2e` still covers first-run layout cancellation and
  upgrade placement cancellation by drag, resize, shade, scale, maximize and
  fullscreen. Its representative case passed 8/8 under the same 8-concurrent,
  8-loop load.
- `test-first-drag-e2e` keeps all four windows at scales 1-3 in the full
  matrix and the scale-1 representative cases in PR runs.
- The `xmms-classic-9fbp.17` temporary PR deferral of `test-first-drag-e2e` is
  unchanged. Restoring PR coverage requires a new decision after the deferral
  expires or evidence justifies it.
- Rollback is `git revert 963a5dca8c6aaf7ac4bcaba5bb7016097b1bbd35` for the
  test change. No product rollback is needed.
