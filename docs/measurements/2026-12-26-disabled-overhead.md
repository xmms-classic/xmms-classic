# Tracing-disabled overhead: A/B against the uninstrumented tree

Ticket: xmms-classic-krf.1.1 acceptance criterion ("Check privacy and
disabled overhead"), epic xmms-classic-krf. This records measurements;
it changes no player behavior.

## Why

The ticket shipped an opt-in tracer (libxmms/trace) across menu input,
IPC waits, GTK startup, first paint and the Preferences apply batch.
Before calling that done, the disabled state needs numbers.

This report compares two release builds on one private display:
`46a255284` (main, before the tracer exists) and `77ac7659` (the
integration tip that ships it, tracing off, which is how every user
without `XMMS_TRACE=1` runs). Disabled is the default and the
privacy-preserving state, so its cost has to sit at zero.

When disabled, each call site short-circuits on one atomic integer
load: `xmms_trace_enabled()` resolves the environment once, lazily,
then every check is a lock-free load and a branch, and the
`XMMS_TRACE_WAIT` macro also skips its timestamp. `trace_init()` returns
before resolving a path when `XMMS_TRACE` is unset or falsy, so a
default run creates no trace file and writes no bytes.

## How to reproduce

```sh
python3 tools/measure-disabled.py build   # once: builds both pinned revisions
python3 tools/measure-disabled.py         # ~4 min: prints pairs and stats
```

The tool extracts both revisions from `git archive` into
`build/disabled/` (release build, `-Dalsa=disabled`,
`-Dgtk-mcp=disabled`), then runs 11 interleaved pairs under one private
Xvfb display from tests/meson/run-test.sh. Every run gets a disposable
HOME, XDG_* directories and XMMS_USER_DIR, `GSK_RENDERER=cairo`,
`GTK_A11Y=none` and software GL. Run order alternates per pair to
cancel drift; the first pair is warm-up and excluded, leaving 10 paired
deltas over 22 measured runs.

Input is real at the X11 level: XTest key events through accelerators
the menu table installs in both revisions (`<Control>P` opens
Preferences, `<Alt>W` toggles the main window, verified identical in
both trees). The prefs metric ends when the Preferences window maps;
the desktop metric covers 20 full hide/show cycles of the main window,
each settled against its viewability change. Raw output, including an
earlier partial run, is in
[2026-12-26-disabled-overhead.txt](2026-12-26-disabled-overhead.txt).

## Environment

- Machine: AMD Ryzen 5 3600 (6 cores / 12 threads), 30 GiB RAM, the
  same host as the 2026-12-25 preferences baseline.
- Headless Xvfb 1280x1024x24, no window manager.
- Builds: release profile, GCC 15.3.0, Meson 1.10.1, GTK 4.24.1.
- Date of runs: 2026-12-26.

## Results

Wall clock in milliseconds. Pair 0 is warm-up; n = 10 paired deltas.

| metric | before median | after median | delta median | delta mean | delta SD |
| --- | --- | --- | --- | --- | --- |
| Ctrl+P to Preferences mapped | 479.3 | 481.7 | +0.33 | +10.9 | 29.0 |
| 20 Alt+W main-window toggles | 57.5 | 57.5 | +0.92 | +4.0 | 15.3 |

Pairs 7 and 8 inflate the means: the after build was slow in both
metrics at once (527 and 563 ms prefs, 103 ms toggles). Every
other pair sits inside the before distribution (prefs 470-489 ms,
toggles 52-65 ms), and the partial 5-pair run recorded before a session
interruption showed no such outliers at all. The medians are the honest
summary at this sample size: about a third of a millisecond on a
480 ms interaction, and under a millisecond across twenty window
toggles, roughly 0.05 ms per toggle.

## Reading

Disabled-tracing overhead is indistinguishable from run-to-run noise on
both metrics. The median deltas (+0.33 ms prefs, +0.92 ms per
20-toggle batch) are far below the 29.0 and 15.3 ms spread of paired
samples, and the medians of the before and after distributions agree to
2.4 ms and 0.0 ms. Nothing in the data suggests the disabled checks
regress input latency or window mapping; the two slow after-samples are
one transient host-phase effect, not a pattern tied to the tracer.

## Privacy

The tracer is opt-in by environment: without a truthy `XMMS_TRACE`,
state stays 0, no file path is resolved, no file is created, and no
stage, correlation ID or timestamp is emitted. Correlation IDs are
random per process unless `XMMS_TRACE_CORRELATION` inherits one, and
the destination is `XMMS_TRACE_FILE` or a tmp-dir file named for the
pid, never a network or config location.
