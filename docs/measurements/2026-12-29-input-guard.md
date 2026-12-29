# Drag and menu input guard verification

Ticket: xmms-classic-krf.9.5 (Protect drag and menu input). Related:
xmms-classic-bjh.

## Change

Motion events no longer translate widget coordinates to root coordinates or
query the pointer on every update. Click events compute root coordinates once,
and key, scroll and focus events skip the root translation. Main-window motion
uses the delivered motion coordinates instead of a second pointer query.

Dock drags snapshot visible target window positions and sizes at press time
and reuse the cached moving-window sizes during motion. The dragged window
still reads the live root pointer while the button is held so queued motion
events cannot apply a stale window offset twice.

The playlist popup is updated from pointer motion events delivered to the
playlist window or popup instead of a 10 ms polling timer that queried the
device position. The popup offset is cached in parent logical coordinates so
skin scaling still maps pointer positions to popup items. Menu presentation
uses high idle priority; the deliberate 200 ms hover delay stays unchanged.

Tests add partial-cover cases for popup tracking, playlist shortcuts and dock
dragging. They also cover popup placement and highlight tracking at scale 2,
hover delay expiry and leave cancellation.

## Trace observations

The related report `xmms-classic-bjh` recorded lag and an undraggable cover
when another application obscured the other XMMS panels, and a panel split
that reproduced under Xvfb with Openbox and Fluxbox while 80-pixel drags
completed even before the grouping fix. The workload below exercises the
partial-coverage drag path corresponding to the `cover.move.partial` and
`cover.move.hidden` stages; the desktop session, compositor and renderer
from that report still need a manual check on the original Ubuntu host.

The desktop-input workload was run on the development host before and after
the change. The host was shared with other work, so the absolute latencies
are noisy; the values below are local trace observations, not a quiet-machine
percentile claim.

| Stage | Before p50 (us) | After p50 (us) |
| --- | ---: | ---: |
| `cover.motion` | 139 | 40 |
| `cover.move.visible` | 156 | 33 |
| `cover.move.partial` | 151 | 40 |
| `cover.move.hidden` | 117 | 55 |
| `menu.queue` | 42 | 36 |

The before trace also showed 401 player ticks over the run; the after trace
showed 431 ticks. Player ticks still exceeded 16 ms on both runs under host
load, so the trace does not establish a frame-budget improvement for playback
refreshes. The removed pointer queries and popup poll source are covered by
the focused interaction tests below.

## Local checks

Tested revision: `d1d115e839b4ddc75198b82b3da67e0bd5745959`, branch
`feat/krf-input-guard`, based on `258fcb6`. Host environment: Ubuntu 24.04,
GCC 15.3.0, Meson 1.10.1, Ninja 1.13.2, GTK 4.24.1, Cppcheck 2.21.0,
just 1.45.0. GUI tests used isolated profiles, displays and sockets.

| Check | Command | Result |
| --- | --- | --- |
| Focused interaction checks | `just test test-popup-interaction test-menu-flyout test-keyboard-shortcuts test-coverviewerxp-resize test-dock-move test-window-drag test-menu-flyout-edge test-equalizer-window test-skin-paint test-vis-redraw test-playlist-wheel test-ffaudio-playlist` | Passed: 11 ok, 0 failed, 1 skipped (`test-ffaudio-playlist` skipped because ffaudio is disabled in the debug profile) |
| Desktop input trace | `XMMS_MEASURE_OUT=/tmp/opencode/input-final python3 tools/measure-input.py` | Passed; drags reached the requested displacement and the trace summarizer completed |
| C lint and formatting | `just lint` | Passed Cppcheck 2.21.0, Meson and Just format checks |
| Diff scope | `just checks-for-diff` | Reported player scope with the expected focused test and lint recommendations |
| Changed-file guards | `python3 tools/check-file-length.py --baseline tools/file-length-baseline.txt`, `python3 tools/check-comment-ratio.py` on changed files | Passed; all changed files stayed under 500 lines or their existing caps and under the comment ratio limit |

Optional local tools `clang-format`, `clang-tidy`, `shellcheck`, `shfmt` and
`actionlint` are not installed on the host and were skipped by `just lint`.
Pinned CI has not run for this branch.
