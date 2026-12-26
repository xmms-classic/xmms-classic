# Options -> Preferences interaction: first baseline

Ticket: xmms-classic-krf.1.1 (Trace Preferences), epic xmms-classic-krf.
Revision: see the verification section. This is the before-evidence the
epic gates behavioral changes on; it records measurements, it changes no
player behavior beyond the opt-in instrumentation it ships.

## How to reproduce

```sh
just build
sh tools/measure-prefs.sh 10
```

The harness (tools/measure-prefs.sh) starts a private Xvfb display and,
per run, a fresh core process with disposable HOME, XDG_*_HOME,
XMMS_USER_DIR, and a fresh TMPDIR (so the control socket identity
`$TMPDIR/xmms_<user>.<session>` is private). Each run enables the
opt-in tracing (XMMS_TRACE=1, XMMS_TRACE_FILE=<run>/trace.jsonl) and
drives these scenarios in order:

1. cold open: first Preferences request of the freshly started core
   (remote command seam, origin=remote), then the unchanged OK via the
   Return key, which activates the window's default OK button;
2. warm open: second Preferences request of the same core;
3. already-open: request while the warm session is open (no spawn);
4. Escape cancel of the warm session.

tools/summarize-prefs-trace.py derives every span from the monotonic
stage traces; the wall-clock boundaries only cover X11 window mapping
and closing, which cross-process monotonic timestamps cannot observe.
Raw per-run traces and summary.json stay in docs/measurements/data/
(untracked); committed evidence is this report plus one representative
raw trace and the aggregate JSON next to it.

## What each span means

- `core-interaction-to-spawn`: core receives the input (menu dispatch
  or remote command) until g_spawn_async returns.
- `core-spawn-to-prefs-start`: fork/exec plus process startup until the
  client's first traced stage.
- `gtk-init`, `register`, `plugin-lists-and-window`,
  `window-build-to-first-frame`: the client's startup stages.
- `start-to-first-frame`: prefs process start until the first frame the
  GTK frame clock renders after map. That is "first usable paint". It
  is not identical to compositor presentation; the X11 wall
  observations bound the observable mapping instead.
- `ok.click-to-apply-end`: Return key stage to the apply batch's last
  acknowledgement (the interactive cost of OK).
- `escape.click-to-exit`: Escape to process exit (no apply work).
- `ipc.waited-total` / `ipc.waited-max`: sum and maximum of the
  client-side round-trip waits across the whole run.
- `config.flush-count` / `config.disk-write-count`: deferred and disk
  writes observed. The tracer instruments the deferred flush path
  (prefs_config.c), so a changed batch produces flush and disk spans;
  startup and non-Preferences saves of the core are not traced.

## Environment

- Machine: AMD Ryzen 5 3600 (6 cores / 12 threads), 30 GiB RAM.
- OS/kernel: Linux 7.3.0-23-generic, Ubuntu-based, Xorg-less headless
  measurement under Xvfb 1280x1024x24 (24 Hz synthetic, no window
  manager; windows map at requested size).
- Build: debug profile, GCC 15.3.0, Meson 1.10.1, GTK 4.24.1,
  GSK_RENDERER=cairo (Xvfb has no GL), GTK_A11Y=none.
- Cores under test: xmms-classic and xmms-prefs built from this
  worktree; no plugins beyond the default set; no playback running.
- Date of runs: 2026-12-25.

## Results

Aggregates over 10 runs (2026-12-25). All spans are microsecond
monotonic-trace derivations; p95 over n=10 is the 95th-percentile
order statistic of ten samples.

| span | n | p50 | p95 | max |
| --- | --- | --- | --- | --- |
| cold.core-interaction-to-spawn | 10 | 11.7 ms | 14.0 ms | 14.0 ms |
| cold.core-spawn-to-prefs-start | 10 | 17.2 ms | 19.8 ms | 19.8 ms |
| cold.gtk-init | 10 | 54.9 ms | 60.0 ms | 60.0 ms |
| cold.register | 10 | 69.8 ms | 75.3 ms | 75.3 ms |
| cold.plugin-lists-and-window | 10 | 345.6 ms | 350.3 ms | 350.3 ms |
| cold.window-build-to-first-frame | 10 | 20.7 ms | 22.3 ms | 22.3 ms |
| cold.start-to-first-frame | 10 | 437.3 ms | 445.1 ms | 445.1 ms |
| cold.core-interaction-to-first-frame | 10 | 465.5 ms | 478.8 ms | 478.8 ms |
| warm.core-interaction-to-prefs-start | 10 | 28.8 ms | 30.0 ms | 30.0 ms |
| warm.gtk-init | 10 | 54.4 ms | 60.9 ms | 60.9 ms |
| warm.register | 10 | 69.5 ms | 76.7 ms | 76.7 ms |
| warm.plugin-lists-and-window | 10 | 347.8 ms | 351.2 ms | 351.2 ms |
| warm.window-build-to-first-frame | 10 | 20.1 ms | 22.0 ms | 22.0 ms |
| warm.start-to-first-frame | 10 | 437.5 ms | 446.1 ms | 446.1 ms |
| ok.click-to-apply-end | 10 | 286.8 ms | 291.6 ms | 291.6 ms |
| ok.apply-span | 10 | 286.8 ms | 291.6 ms | 291.6 ms |
| ok.apply-to-exit | 10 | 3.0 ms | 3.3 ms | 3.3 ms |
| escape.click-to-exit | 10 | 3.0 ms | 3.3 ms | 3.3 ms |
| ipc.waited-total (whole run) | 10 | 957.5 ms | 965.1 ms | 965.1 ms |
| ipc.waited-max (single request) | 10 | 10.2 ms | 11.4 ms | 11.4 ms |

Wall-clock X11 observations (request to window mapped, key press to
window gone; includes harness polling granularity of about 20 ms plus
the key helper's focus settle of 50 ms):

| observation | n | p50 | p95 | max |
| --- | --- | --- | --- | --- |
| cold.x11-mapped | 10 | 511.1 ms | 532.6 ms | 532.6 ms |
| ok.x11-closed | 10 | 614.6 ms | 620.3 ms | 620.3 ms |
| warm.x11-mapped | 10 | 513.2 ms | 537.5 ms | 537.5 ms |
| escape.x11-closed | 10 | 84.1 ms | 86.3 ms | 86.3 ms |

Counts per run (stable across all ten runs):

- 101 client-to-core control requests per run (startup reads plus the OK
  batch);
- 0 deferred config flushes during interactions. Unchanged OK and
  Escape wrote nothing, so the flush and disk-write stages never fired;
- core.prefs-already-open recorded for every already-open request, with
  no second spawn.

Reading of the first numbers (attribution is later tickets' work):

- The dominant cost of opening Preferences is the client's
  plugin-lists-and-window stage (p50 346 ms of the 437 ms prefs-side
  startup), not GTK initialization (55 ms) and not the spawn overhead
  (29 ms).
- An unchanged OK costs 287 ms of round trips for its batch, all of it
  waiting on the core's sequential request handling (per-request wait
  max 11.4 ms, 101 requests per run). No disk write follows an
  unchanged OK: the deferred flush is skipped because no value changed.

## Interactive vs deferred work

The interactive response of OK (click-to-apply-end, p50 286.8 ms) and
Escape (click-to-exit, p50 3.0 ms) is bounded by request round trips
and window teardown; both complete with zero deferred writes. When a
run does change a value, the deferred flush carries its own spans
(config.flush.begin/end around apply_live_changes and save_config,
config.disk-write.begin/end around the save itself), so deferred
timing stays separable from the interactive response; the changed-path
tests exercise those spans (tests/test-prefs-config.c,
tests/test-prefs-save-trace.c). SIGTERM teardown runs no graceful
exit, so no shutdown write appears in this batch (see Not measured).

## Anomalies over 1 s

None observed in 10 runs: the largest interactive span is
cold.core-interaction-to-first-frame at 478.8 ms max, the largest wall
observation is ok.x11-closed at 620.3 ms max. The reported multi-second
Preferences stalls did not reproduce in this isolated environment at
this revision; every stage stayed under 1 s.

## Not measured, and why

- Menu-driven input (mouse click on the skinned menu button): skipped
  in this batch. The skinned widgets are custom drawing, invisible to
  gtk-mcp, the Options menu has no installed keyboard accelerator to
  drive the action with real key input, and no verified XTest
  coordinate mapping exists for the skinned menurow's press-hold-
  release popup. The instrumentation covers the menu path
  (mainwin_menu_cb dispatches with origin=menu and the same correlation
  chain), and the remote seam used here enters the same
  prefs_client_show funnel. Completed 2026-12-26:
  2026-12-26-prefs-menu-driven.md drives the full scenario set through
  the real menu path.
- Native Wayland: skipped. The player core restricts itself to the X11
  backend (xmms/main.c calls gdk_set_allowed_backends("x11")), and no
  nested compositor (weston/cage) is installed; launching the unmodified
  core on the live desktop session is not an isolated measurement. This
  comparison becomes possible once the core gains a Wayland backend.
- Changed OK end to end: the harness cannot flip a widget in the real
  xmms-prefs process (same input limitations as the menu path). The
  changed path is covered by tests: tests/test-prefs-save-trace.c
  drives the real prefs window code against a fake server (one
  differing set after an edit), and tests/test-prefs-config.c covers the
  core-side changed/unchanged decision and the deferred flush.
- Graceful-shutdown disk write: the harness stops the core with
  SIGTERM, which does not run the graceful exit path, so no shutdown
  write is recorded (disk-write-count 1 per run = the startup save).
  Deferred write timing on graceful exit stays open until a quit
  command seam exists. That startup save was itself an artifact of
  this harness's config-name mismatch (the file it wrote as
  xmms.conf is not the file the loader reads, so the core saved a
  fresh config at startup); both gaps are closed with correct
  accounting in 2026-12-26-prefs-menu-driven.md.

## Overhead when disabled

The tracing module caches one flag at process start; the disabled path
is a single branch with no environment lookup, locking, or I/O
(libxmms/trace.c). tests/test-trace.c asserts disabled-by-default
behavior (no trace file is created). A disabled run was not timed
separately for this baseline: with one branch per stage call the
expected overhead is far below the run-to-run variance recorded here;
if a later ticket needs the number, run the harness once with
XMMS_TRACE unset.

## Privacy

Stage details carry command numbers, counts, durations, and stage
names only. No file paths, titles, config values, or media
information. tests/test-trace.c exercises the JSON escaping; the
isolated session keeps all traces under the run's disposable
directories.

## Verification report

Tested revision: instrumentation commit `0c8b37d` on branch
feat/krf-11-prefs-trace. The measurement batch ran against exactly that
tree; the binaries under measurement (xmms-classic, xmms-prefs) are its
build output. The harness, helper tools, and this report are committed
on top of it and do not touch the measured code paths.

Local checks (all pass unless noted):

| Check | Command | Result |
| --- | --- | --- |
| Build | `just build` (debug profile) | pass |
| Focused tests | `just test test-trace test-prefsclient test-prefs-config test-prefs-launch test-prefs-save-trace test-prefs-trace test-cvr-default test-cvr-upgrade` | pass |
| C lint | `just lint` (Cppcheck baseline + changed-line checks) | pass |
| Inventory | `python3 tools/check-test-inventory.py --meson-build-dir build/debug` | pass (149 tests) |
| Encoding guard | `sh tools/ci-steps.sh encoding-guard` | pass |
| Measurement | `sh tools/measure-prefs.sh 10` | 10/10 runs completed |

Skipped tools: none for the checks above; native Wayland measurement
skipped with reason under "Not measured" (core is X11-only,
no nested compositor installed). CI gates run later at the integration
pull request and were not executed locally.

Committed evidence: this file, baseline-samples.json (the aggregate of
the 10-run batch), and trace-run-001.jsonl (one full raw trace of run
1, as an example of the stage format).
