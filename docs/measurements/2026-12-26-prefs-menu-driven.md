# Options -> Preferences through the real menu path

Ticket: follow-up to xmms-classic-krf.1.1 (Trace Preferences), epic
xmms-classic-krf. The 2026-12-25 baseline
(2026-12-25-prefs-launch-baseline.md) recorded the Preferences
interaction through the remote-command trigger seam and listed
menu-driven input, the changed OK and the graceful shutdown under "Not
measured". This batch closes all three: every open is driven with real
input events through the player's own popup menu, the changed OK
carries a real keyboard edit into the changed-batch write, and the
core quits through its real graceful path. Launch timing now
distinguishes mapped, first usable and presented.

## How to reproduce

```sh
just build
sh tools/measure-prefs.sh 10
```

The harness (tools/measure-prefs.sh) provides the same isolated session
as the baseline: private Xvfb display, per-run disposable HOME, XDG_*,
XMMS_USER_DIR and TMPDIR (so the control socket identity is private),
GSK_RENDERER=cairo, GTK_A11Y=none, opt-in tracing via XMMS_TRACE and
XMMS_TRACE_FILE. The driver (tools/measure-prefs.py) then drives, per
run:

1. cold open: right-click press-and-release on the skinned menurow at
   (100, 8) of the player window; the general flyout maps; the driver
   sends Home, eight Down steps and Right inside the flyout's keyboard
   grab to reach the Options submenu (Preferences is its focused first
   row) and Return activates it, which dispatches
   `prefs_client_show("menu")`;
2. unchanged OK: the Return key on the mapped Preferences window
   activates the default OK button;
3. warm open: the same menu path a second time on the same core;
4. already-open: the menu path while the warm session is still open;
   the core records `core.prefs-already-open` and spawns nothing;
5. Escape cancel of the warm session;
6. changed open: the menu path a third time; the driver selects the
   Options page, toggles "Smooth title scroll" with real keyboard
   input (one Tab from the page entry, then Space) and presses the OK
   button, so OK carries a pending edit into the changed batch;
7. graceful shutdown: the driver sends the in-band quit command (the
   same CMD_QUIT the menu Exit takes) and the core runs its real
   graceful exit, including the save-on-exit.

The flyout rows are theme-sized buttons without a stable coordinate
mapping, so menu item selection uses the flyout's own keyboard
navigation (xmms/flyout_menu_nav.c); the menu open itself is pointer
driven. The changed edit needs one pointer positioning step: the
sidebar list cycles Tab within its rows, so keyboard focus cannot
reach the page content on its own; the driver clicks the Options row
and the seconds entry of the "Pause between songs" row to place the
keyboard focus inside the page, and the toggle itself is the Tab +
Space keyboard walk the baseline skip asked for. OK is pressed with
the pointer because Return cannot reach the default OK once a widget
holds focus: Return is a button-activation key and would toggle the
check again, and GTK4 entries do not activate the default widget. The
unchanged OK keeps its pure keyboard path (Return with no focus in the
window activates the default OK).

tools/summarize-prefs-trace.py derives every interactive span from the
monotonic stage traces. Wall-clock boundaries gain the changed open's
pairs (trigger, activate, window-mapped, window-gone); the activate
boundary is noted immediately before the Return tap that activates the
Preferences row, so `x11-activate-to-mapped` isolates the application
response from the driver's menu navigation. Raw per-run traces and
summary.json stay in docs/measurements/data/ (untracked); committed
evidence is this report plus menu-samples.json (the aggregate of this
batch) and menu-trace-run-001.jsonl (one full raw trace).

## What each span means

- `prefs.mapped` traces the window mapping; the tick-callback stage
  `prefs.first-usable` marks the moment the mapped window's widgets
  are sensitive (it runs before the frame paints); the new frame-clock
  after-paint stage `prefs.presented` marks the first completed paint
  (the same signal xmms/trace_input.c uses for popups). Mapped, first
  usable and presented are reported separately.
- `ok.*` spans cover the unchanged OK of the cold session;
  `changed.*` spans cover the changed OK of the third session;
  `escape.click-to-exit` covers the cancellation.
- `shutdown.total` is `shutdown.begin` to `shutdown.teardown` in the
  core's graceful exit; `shutdown.disk-write-total` is the save-on-
  exit duration; `shutdown.teardown` is the post-save teardown (vis
  host, control socket, plugins, session management). The save is a
  plain file write; there is no fsync or rename step to time.
- `config.flush-count` counts the prefs client's deferred flushes (one
  changed batch per run); `config.disk-write-count` counts all traced
  config writes (the changed batch plus the quit save).

## Environment

- Machine: AMD Ryzen 5 3600 (6 cores / 12 threads), 30 GiB RAM (the
  2026-12-25 baseline machine).
- OS/kernel: Linux 7.3.0-23-generic, Ubuntu-based, headless measurement
  under Xvfb 1280x1024x24 via tests/meson/run-test.sh, no window
  manager.
- Build: debug profile, GTK 4.24.1, GSK_RENDERER=cairo, GTK_A11Y=none.
- Cores under test: xmms-classic and xmms-prefs built from this branch
  on integration/xmms-classic-krf at 24aca61. The binaries include
  this batch's instrumentation (the prefs presented stage and the core
  shutdown stages); both are opt-in trace stages that add no work when
  tracing is off, and no behavior code changed. The Preferences code
  paths under measurement (xmms/prefs_launch.c, prefs/) are otherwise
  byte-identical to the baseline revision 0c8b37d.
- Date of runs: 2026-12-26.

## Results

Aggregates over 10 runs. All interactive spans are microsecond
monotonic-trace derivations; every open in the batch carried
`origin=menu` (4 per run: cold, warm, already-open, changed), and the
driver asserts the origin on the cold and warm opens.

### Launch: mapped, first usable, presented

| span | n | p50 | p95 | max |
| --- | --- | --- | --- | --- |
| cold.core-interaction-to-spawn | 10 | 11.4 ms | 13.0 ms | 13.0 ms |
| cold.core-spawn-to-prefs-start | 10 | 17.2 ms | 18.6 ms | 18.6 ms |
| cold.gtk-init | 10 | 56.1 ms | 59.0 ms | 59.0 ms |
| cold.register | 10 | 71.0 ms | 73.6 ms | 73.6 ms |
| cold.plugin-lists-and-window | 10 | 355.8 ms | 360.6 ms | 360.6 ms |
| cold.window-build-to-first-usable | 10 | 19.2 ms | 20.3 ms | 20.3 ms |
| cold.window-build-to-presented | 10 | 28.7 ms | 29.6 ms | 29.6 ms |
| cold.start-to-first-usable | 10 | 446.4 ms | 448.8 ms | 448.8 ms |
| cold.start-to-presented | 10 | 455.8 ms | 458.4 ms | 458.4 ms |
| cold.core-interaction-to-first-usable | 10 | 475.8 ms | 477.9 ms | 477.9 ms |
| cold.core-interaction-to-presented | 10 | 485.3 ms | 487.5 ms | 487.5 ms |
| warm.core-interaction-to-prefs-start | 10 | 28.3 ms | 30.4 ms | 30.4 ms |
| warm.gtk-init | 10 | 54.7 ms | 57.6 ms | 57.6 ms |
| warm.register | 10 | 69.2 ms | 72.1 ms | 72.1 ms |
| warm.plugin-lists-and-window | 10 | 358.6 ms | 359.6 ms | 359.6 ms |
| warm.window-build-to-first-usable | 10 | 20.0 ms | 21.6 ms | 21.6 ms |
| warm.window-build-to-presented | 10 | 29.4 ms | 32.1 ms | 32.1 ms |
| warm.start-to-first-usable | 10 | 447.9 ms | 449.6 ms | 449.6 ms |
| warm.start-to-presented | 10 | 457.2 ms | 460.7 ms | 460.7 ms |

The presented marker trails first usable by about 9.5 ms (p50) in
both sessions.

### Interactions: unchanged OK, changed OK, cancellation

| span | n | p50 | p95 | max |
| --- | --- | --- | --- | --- |
| ok.click-to-apply-end | 10 | 285.5 ms | 297.0 ms | 297.0 ms |
| ok.apply-span | 10 | 285.5 ms | 297.0 ms | 297.0 ms |
| ok.apply-to-exit | 10 | 2.9 ms | 3.1 ms | 3.1 ms |
| changed.click-to-apply-end | 10 | 287.9 ms | 295.0 ms | 295.0 ms |
| changed.apply-span | 10 | 287.9 ms | 295.0 ms | 295.0 ms |
| changed.apply-to-exit | 10 | 3.0 ms | 3.7 ms | 3.7 ms |
| escape.click-to-exit | 10 | 2.9 ms | 2.9 ms | 2.9 ms |
| ipc.waited-total (whole run) | 10 | 1598.4 ms | 1611.5 ms | 1611.5 ms |
| ipc.waited-max (single request) | 10 | 13.3 ms | 22.3 ms | 22.3 ms |

The changed OK carries the pending "Smooth title scroll" edit: the
core records `config.set detail=changed=xmms key=smooth_title_scroll`
in every run (asserted by the driver), and the deferred flush writes
the changed batch (config.flush-count 1, with the batch save at about
0.2 ms). Its interactive cost matches the unchanged OK within variance
(287.9 ms vs 285.5 ms p50): the batch push dominates, not the diff.

### Graceful shutdown

| span | n | p50 | p95 | max |
| --- | --- | --- | --- | --- |
| shutdown.total | 10 | 290.6 ms | 515.1 ms | 515.1 ms |
| shutdown.disk-write-total | 10 | 0.2 ms | 0.2 ms | 0.2 ms |
| shutdown.teardown | 10 | 290.2 ms | 514.6 ms | 514.6 ms |

The core's graceful exit (in-band quit command to process end) takes
about 290 ms, and effectively all of it is teardown work (visualizer
host, control socket, plugins, session management): the save-on-exit
itself writes in about 0.2 ms. Automatic shutdown and disk completion
are recorded as separate stages with separate durations, as the epic
requires.

### Wall-clock X11 observations

The trigger-inclusive `x11-mapped` rows contain the driver's menu
navigation (flyout render, ten XTest key taps with settle sleeps,
roughly 1.5-1.8 s of harness time); they are not comparable to the
baseline's 511 ms. The `x11-activate-to-mapped` rows start at the
Return tap that activates the Preferences row and are the menu-path
counterpart of the baseline's x11-mapped:

| observation | n | p50 | p95 | max |
| --- | --- | --- | --- | --- |
| cold.x11-mapped (navigation included) | 10 | 2258.8 ms | 2283.5 ms | 2283.5 ms |
| cold.x11-activate-to-mapped | 10 | 501.3 ms | 503.8 ms | 503.8 ms |
| ok.x11-closed | 10 | 592.0 ms | 613.8 ms | 613.8 ms |
| warm.x11-mapped (navigation included) | 10 | 1813.3 ms | 1815.5 ms | 1815.5 ms |
| warm.x11-activate-to-mapped | 10 | 508.2 ms | 509.1 ms | 509.1 ms |
| changed.x11-mapped (navigation included) | 10 | 1824.2 ms | 1835.1 ms | 1835.1 ms |
| changed.x11-activate-to-mapped | 10 | 518.0 ms | 530.6 ms | 530.6 ms |
| changed.x11-closed | 10 | 579.6 ms | 602.7 ms | 602.7 ms |
| escape.x11-closed | 10 | 133.9 ms | 134.6 ms | 134.6 ms |

Counts per run (stable across all ten runs):

- 166 client-to-core control requests per run (startup reads plus one
  unchanged OK batch and one changed OK batch);
- 1 deferred config flush per run (the changed batch) and 2 traced
  config writes per run (the changed batch plus the quit save); the
  shutdown save is counted separately as shutdown.disk-write-count 1;
- core.prefs-already-open recorded exactly once per run, with no second
  spawn.

## Comparison with the remote-seam baseline

- cold.core-interaction-to-first-usable: 475.8 ms menu vs 465.5 ms
  remote p50 (the baseline's `first-frame` stage is the same
  tick-callback marker, renamed). The difference sits within the
  run-to-run variance of these batches; the menu path and the remote
  seam enter the same prefs_client_show funnel and only the dispatch
  origin differs.
- cold.x11-activate-to-mapped 501.3 ms vs the remote baseline's
  x11-mapped 511.1 ms: the observable mapping cost is unchanged.
- ok.click-to-apply-end 285.5 ms vs 286.8 ms; escape.click-to-exit
  2.9 ms vs 3.0 ms: unchanged OK and cancellation behave identically
  regardless of how the dialog was opened.
- The dominant cost is still the client's plugin-lists-and-window stage
  (p50 355.8 ms of the 446 ms prefs-side startup), with GTK init at
  56 ms and spawn overhead at 17 ms.

## Anomalies over 1 s

- ipc.waited-total crosses 1 s in every run by construction: it is the
  sum over the whole run's 166 request waits, which now include two
  full OK batches (about 285 ms each). The per-request wait stayed at
  13.3 ms p50 / 22.3 ms max.
- The navigation-inclusive x11-mapped walls (listed above) contain the
  driver's deliberate menu traversal.
- One shutdown.total sample reached 515.1 ms (teardown variance); no
  interactive span crossed 1 s (largest: changed.click-to-apply-end at
  295.0 ms), and the disk write never did (about 0.2 ms).

## Not measured, and why

- Keyboard-only changed OK: the toggle is real keyboard input, but it
  needs two pointer positioning clicks first (select the Options page,
  place focus in the page). Keyboard-only entry into the page content
  does not exist in the current UI: the sidebar list cycles Tab within
  its rows (verified step by step with screenshots), focus exits the
  list only after its last row (which selects the About page), and the
  backward exit reaches only the Audio I/O page, whose Enabled toggle
  commits immediately over a dedicated plugin request instead of the
  config batch. A sidebar whose rows do not trap Tab would close this.
- Pointer-driven item selection inside the flyout: replaced by keyboard
  navigation (see How to reproduce); the menu open itself is pointer
  driven. A press-hold-release pointer path through the submenu rows
  would need a stable pixel mapping of theme-sized rows and stays open.
- Native Wayland: unchanged from the baseline. The player core is
  X11-only (gdk_set_allowed_backends("x11")) and no nested compositor
  is installed.

## Privacy

Stage details carry command numbers, counts, durations, stage names and
setting key names (no values). No file paths, titles, config values or
media information. All traces stay under the run's disposable
directories except the two evidence files committed next to this
report; menu-trace-run-001.jsonl was reviewed before committing.

## Verification report

Tested revision: integration/xmms-classic-krf at 24aca61 plus this
branch's changes; binaries under measurement are this worktree's
build/debug output, which includes the batch's two C instrumentation
changes (prefs/main.c, xmms/mainwin_window.c).

Local checks (all pass):

| Check | Command | Result |
| --- | --- | --- |
| Build | `just build` (debug profile) | pass |
| Focused tests | `just test test-trace test-prefsclient test-prefs-config test-prefs-launch test-prefs-trace` | pass |
| C lint | `just lint` | pass |
| Measurement | `sh tools/measure-prefs.sh 10` | 10/10 runs completed |
| Python syntax | `python3 -m py_compile tools/measure-prefs.py tools/summarize-prefs-trace.py` | pass |
| Shell syntax | `sh -n tools/measure-prefs.sh` | pass |
| Encoding guard | `sh tools/ci-steps.sh encoding-guard` | pass |
| Diff hygiene | `git diff --check` | pass |
