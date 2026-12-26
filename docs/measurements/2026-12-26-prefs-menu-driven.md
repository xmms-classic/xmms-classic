# Options -> Preferences through the real menu path

Ticket: follow-up to xmms-classic-krf.1.1 (Trace Preferences), epic
xmms-classic-krf. The 2026-12-25 baseline
(2026-12-25-prefs-launch-baseline.md) recorded the Preferences
interaction through the remote-command trigger seam and listed
menu-driven input under "Not measured", because no XTest driver existed
for the skinned menurow. This batch closes that gap: every open, OK,
already-open and cancel interaction is driven with real input events
through the player's own popup menu, and the core records
`interaction.begin origin=menu` for each.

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
5. Escape cancel of the warm session.

The flyout rows are theme-sized buttons without a stable coordinate
mapping, so item selection uses the flyout's own keyboard navigation
(xmms/flyout_menu_nav.c) instead of pointer coordinates; the request
still enters through the flyout row action with `origin=menu` and the
same correlation chain the baseline skip described as already
instrumented. The pointer opens the menu itself with the press-hold-
release click the skip called out.

tools/summarize-prefs-trace.py derives every interactive span from the
monotonic stage traces, as before. Wall-clock boundaries gain one
addition: `activate` is noted immediately before the Return tap that
activates the Preferences row, so `x11-activate-to-mapped` isolates the
application response from the driver's menu navigation. Raw per-run
traces and summary.json stay in docs/measurements/data/ (untracked);
committed evidence is this report plus menu-samples.json (the aggregate
of this batch) and menu-trace-run-001.jsonl (one full raw trace).

## Environment

- Machine: AMD Ryzen 5 3600 (6 cores / 12 threads), 30 GiB RAM (the
  2026-12-25 baseline machine).
- OS/kernel: Linux 7.3.0-23-generic, Ubuntu-based, headless measurement
  under Xvfb 1280x1024x24 via tests/meson/run-test.sh, no window
  manager.
- Build: debug profile, GTK 4.24.1, GSK_RENDERER=cairo, GTK_A11Y=none.
- Cores under test: xmms-classic and xmms-prefs built from this
  worktree at 24aca61. The Preferences code paths under measurement
  (xmms/prefs_launch.c, prefs/) are byte-identical to the baseline
  revision 0c8b37d; the commits in between added tracing stages for
  visualizers and desktop input and do not alter the Preferences
  behavior. The harness commits on top do not touch them.
- Date of runs: 2026-12-26.

## Results

Aggregates over 10 runs. All interactive spans are microsecond
monotonic-trace derivations; every open in the batch carried
`origin=menu` (3 per run): the driver asserts it for the cold and warm
opens, and the committed raw trace shows all three.

| span | n | p50 | p95 | max |
| --- | --- | --- | --- | --- |
| cold.core-interaction-to-spawn | 10 | 11.0 ms | 11.6 ms | 11.6 ms |
| cold.core-spawn-to-prefs-start | 10 | 17.6 ms | 18.6 ms | 18.6 ms |
| cold.gtk-init | 10 | 55.0 ms | 58.4 ms | 58.4 ms |
| cold.register | 10 | 69.6 ms | 72.9 ms | 72.9 ms |
| cold.plugin-lists-and-window | 10 | 357.2 ms | 358.9 ms | 358.9 ms |
| cold.window-build-to-first-frame | 10 | 20.0 ms | 21.3 ms | 21.3 ms |
| cold.start-to-first-frame | 10 | 447.3 ms | 448.4 ms | 448.4 ms |
| cold.core-interaction-to-first-frame | 10 | 475.6 ms | 477.2 ms | 477.2 ms |
| warm.core-interaction-to-prefs-start | 10 | 28.1 ms | 29.2 ms | 29.2 ms |
| warm.gtk-init | 10 | 55.1 ms | 57.9 ms | 57.9 ms |
| warm.register | 10 | 69.8 ms | 72.4 ms | 72.4 ms |
| warm.plugin-lists-and-window | 10 | 358.1 ms | 359.0 ms | 359.0 ms |
| warm.window-build-to-first-frame | 10 | 20.1 ms | 21.6 ms | 21.6 ms |
| warm.start-to-first-frame | 10 | 447.9 ms | 450.4 ms | 450.4 ms |
| ok.click-to-apply-end | 10 | 285.4 ms | 290.9 ms | 290.9 ms |
| ok.apply-span | 10 | 285.4 ms | 290.9 ms | 290.9 ms |
| ok.apply-to-exit | 10 | 2.8 ms | 3.3 ms | 3.3 ms |
| escape.click-to-exit | 10 | 2.9 ms | 3.2 ms | 3.2 ms |
| ipc.waited-total (whole run) | 10 | 966.4 ms | 972.5 ms | 972.5 ms |
| ipc.waited-max (single request) | 10 | 10.8 ms | 11.7 ms | 11.7 ms |

Wall-clock X11 observations. The trigger-inclusive `x11-mapped` rows
now contain the driver's menu navigation (flyout render, ten XTest key
taps with settle sleeps, roughly 1.5-1.8 s of harness time); they are
not comparable to the baseline's 511 ms. The `x11-activate-to-mapped`
rows start at the Return tap that activates the Preferences row and are
the menu-path counterpart of the baseline's x11-mapped:

| observation | n | p50 | p95 | max |
| --- | --- | --- | --- | --- |
| cold.x11-mapped (navigation included) | 10 | 2265.9 ms | 2282.0 ms | 2282.0 ms |
| cold.x11-activate-to-mapped | 10 | 501.8 ms | 508.1 ms | 508.1 ms |
| ok.x11-closed | 10 | 610.7 ms | 615.9 ms | 615.9 ms |
| warm.x11-mapped (navigation included) | 10 | 1814.9 ms | 1825.1 ms | 1825.1 ms |
| warm.x11-activate-to-mapped | 10 | 509.3 ms | 519.7 ms | 519.7 ms |
| escape.x11-closed | 10 | 134.2 ms | 134.6 ms | 134.6 ms |

Counts per run (stable across all ten runs):

- 101 client-to-core control requests per run, as in the baseline;
- 0 config flushes and 0 disk writes per run, startup included: the
  harness places the config where the core reads it
  ($XMMS_USER_DIR/config), so the core starts with an existing config
  and no startup save fires. The baseline batch recorded 1 startup
  write per run because its config was written under a name the loader
  does not read; unchanged OK and Escape wrote nothing in either
  batch;
- core.prefs-already-open recorded exactly once per run, with no second
  spawn.

## Comparison with the remote-seam baseline

- cold.core-interaction-to-first-frame: 475.6 ms menu vs 465.5 ms
  remote p50. The difference sits within the run-to-run variance of
  these batches; the menu path and the remote seam enter the same
  prefs_client_show funnel and only the dispatch origin differs.
- cold.x11-activate-to-mapped 501.8 ms vs the remote baseline's
  x11-mapped 511.1 ms: the observable mapping cost is unchanged.
- ok.click-to-apply-end 285.4 ms vs 286.8 ms; escape.click-to-exit
  2.9 ms vs 3.0 ms; ipc.waited-max 10.8 ms vs 10.2 ms: unchanged OK and
  cancellation behave identically regardless of how the dialog was
  opened.
- The dominant cost is still the client's plugin-lists-and-window stage
  (p50 357.2 ms of the 447 ms prefs-side startup), with GTK init at
  55 ms and spawn overhead at 18 ms.

## Anomalies over 1 s

The only spans over 1 s are the navigation-inclusive x11-mapped walls
listed above, which contain the driver's deliberate menu traversal. No
application span crossed 1 s in 10 runs: the largest interactive span
is cold.core-interaction-to-first-frame at 477.2 ms max, the largest
app-relevant wall is warm.x11-activate-to-mapped at 519.7 ms max.

## Not measured, and why

- Pointer-driven item selection inside the flyout: replaced by keyboard
  navigation (see How to reproduce); the menu open itself is pointer
  driven. A press-hold-release pointer path through the submenu rows
  would need a stable pixel mapping of theme-sized rows and stays open.
- Native Wayland: unchanged from the baseline. The player core is
  X11-only (gdk_set_allowed_backends("x11")) and no nested compositor
  is installed.
- Changed OK end to end: unchanged from the baseline; the changed path
  is covered by tests (tests/test-prefs-save-trace.c,
  tests/test-prefs-config.c), and the harness cannot flip a widget in
  the real xmms-prefs process.
- Graceful-shutdown disk write: unchanged from the baseline; the driver
  stops the core with SIGTERM after the scenarios, which does not run
  the graceful exit path.

## Privacy

Stage details carry command numbers, counts, durations and stage names
only; the driver's own marks carry boundary names only. No file paths,
titles, config values or media information. All traces stay under the
run's disposable directories except the two evidence files committed
next to this report; menu-trace-run-001.jsonl was reviewed before
committing.

## Verification report

Tested revision: integration/xmms-classic-krf at 24aca61; binaries
under measurement are its build/debug output in this worktree. The
harness commit on top contains tools and documents only and does not
touch the measured code paths.

Local checks (all pass):

| Check | Command | Result |
| --- | --- | --- |
| Build | `just build` (debug profile) | pass |
| Focused tests | `just test test-trace test-prefsclient test-prefs-config test-prefs-launch` | pass (4/4) |
| Measurement | `sh tools/measure-prefs.sh 10` | 10/10 runs completed |
| Python syntax | `python3 -m py_compile tools/measure-prefs.py tools/summarize-prefs-trace.py` | pass |
| Shell syntax | `sh -n tools/measure-prefs.sh` | pass |
| Encoding guard | `sh tools/ci-steps.sh encoding-guard` | pass |
| Diff hygiene | `git diff --check` | pass |

No C sources changed in this batch, so Cppcheck lint has no changed
code to exercise; the focused suites above cover the instrumented
paths the harness drives, and their code is untouched here.
