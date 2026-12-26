# Measurements

Recorded measurement evidence for responsiveness work.

- [100,000-entry reference run](2026-12-26-reference.md) compares isolated
  interactions, combined playback and a stalled control client.
- `2026-12-25-prefs-launch-baseline.md` is the first Options -> Preferences
  baseline (ticket xmms-classic-krf.1.1), with environment, method,
  distributions, anomalies, and the verification report.
- `baseline-samples.json` is the machine-readable aggregate of that
  baseline's 10-run batch.
- `trace-run-001.jsonl` is one full raw stage trace from the same batch,
  as the example of the JSONL format the opt-in tracer emits
  (XMMS_TRACE=1, XMMS_TRACE_FILE=<path>).
- [Preferences through the real menu path](2026-12-26-prefs-menu-driven.md)
  closes the menu-driven-input skip of the baseline and adds the changed
  OK with a real keyboard edit plus the core's graceful shutdown
  timing; launch timing now separates mapped, first usable and
  presented. `menu-samples.json` is the aggregate,
  `menu-trace-run-001.jsonl` one raw run.

Raw per-run captures are written to `data/`, which is untracked; keep
only aggregates and representative traces in git.

[Desktop input during playback](2026-12-26-input.md) covers the player,
CoverViewerXP and wmxmms. The [raw trace](2026-12-26-input.jsonl) includes
all three panel visibility cases.

[Visualizer baseline](2026-12-26-visualizers.md) compares classic callbacks,
direct GL and offscreen EGL. [Raw traces](vis-2026-12-26/) cover all three runs.

[Disabled-overhead A/B](2026-12-26-disabled-overhead.md) pins the traced
build against main and measures Preferences open and window toggling
with the tracer off. [Raw pairs](2026-12-26-disabled-overhead.txt)
include a partial earlier run.
