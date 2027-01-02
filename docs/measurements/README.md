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

[Verification metrics baseline](2026-12-30-verification-metrics-baseline.md)
records the pre-batch-one PR timing, retry and cancellation baseline, the
round-trip format and the before/after comparison procedure for
`tools/verification-metrics.py`. The aggregate baseline is
`2026-12-30-verification-metrics-baseline.json`.
[Verification batch evidence](2026-12-31-verification-batch-evidence.md)
collects the archive, duplicate-check, classification, shared-compilation,
tooling-size and retention before/after measurements for `xmms-classic-9fbp`,
including residual gaps and rollback.

[Meson build and test baseline](2027-01-01-tzkp-build-test-baseline.md)
records the tzkp epic baseline for configure, clean, no-change, source, plugin
and header rebuilds, ccache, concurrent worktrees, focused recipes, smoke,
preflight selection and the full suite; raw samples are in
`2027-01-01-tzkp-baseline.json` and `2027-01-01-tzkp-workloads.json`.
[Post-batch measurement](2027-01-01-tzkp-post-batch-build-test.md) compares
the landed on-demand-build and pytest changes against that baseline, decides
the declared 2x thresholds and records the fixed regressions; raw samples are
in `2027-01-01-tzkp-post-batch-build.json` and
`2027-01-01-tzkp-post-batch-workloads.json`. The active summary and
reproduction commands are in [build-baseline.md](../build-baseline.md).
[Final verification and closeout](2027-01-01-tzkp-final-verification.md)
records the final verification matrix, packaging and offline archive evidence,
default build/run audit, the final comparison with the baseline and post-batch
measurements, and rollback links for epic `xmms-classic-tzkp`; raw samples are
in `2027-01-01-tzkp-final-build.json` and
`2027-01-01-tzkp-final-workloads.json`.

[Visualizer baseline](2026-12-26-visualizers.md) compares classic callbacks,
direct GL and offscreen EGL. [Raw traces](vis-2026-12-26/) cover all three runs.

[Disabled-overhead A/B](2026-12-26-disabled-overhead.md) pins the traced
build against main and measures Preferences open and window toggling
with the tracer off. [Raw pairs](2026-12-26-disabled-overhead.txt)
include a partial earlier run.

[ffaudio package validation](2026-12-31-ffaudio-packages.md) records the
native, Debian, AppImage and Snap builds, staged shared-library licensing,
codec availability, footprint, equalizer and legacy-plugin checks.

[WAV input retirement](2026-12-31-ffaudio-wav-retirement.md) records the
legacy/ffaudio 12-bit, extensible, float, companded and malformed-header
comparison, rollback revision, equalizer change and staged native checks.

[Player playback CPU and wakeup baseline](2027-01-01-playback-baseline.md)
records steady-state per-thread CPU, context switches and trace counts for
short and long titles, visualizer analyzer/off and equalizer off/flat active
using the opt-in `tools/measure-playback.py` isolated measurement tool; raw
per-trial files stay ignored and the committed summary is
`2027-01-01-playback-baseline.json`.
[Player heartbeat separation](2027-01-01-playback-heartbeat.md) compares the
same workloads after moving UI display refresh to 4 Hz with cached values and
gating the ~30 Hz in-process visualizer timer; the committed summary is
`2027-01-01-playback-heartbeat.json`.
[Visualization capture gating](2027-01-02-vis-capture.md) compares the same
workloads after gating decoder PCM capture on a consumer predicate, writing
native S16 directly into the ring and selecting frames by binary search; its
committed summaries are `2027-01-02-vis-capture-before.json` and
`2027-01-02-vis-capture-after.json`.

[Output worker event-driven wait](2027-01-01-output-wait.md) records the
before/after `Output/core` worker CPU and wakeups for `xmms-classic-4q1l.2`
using a paced `core_sink` output plugin; its committed tool summaries are
`2027-01-01-output-wait-before.json` and `2027-01-01-output-wait-after.json`.
[ffaudio producer notification wake](2027-01-01-producer-wake.md) records the
before/after `ffaudio` producer CPU and wakeups for `xmms-classic-4q1l.3`
using the optional output notification extension and the same paced sink; its
committed tool summaries are `2027-01-01-producer-wake-before.json` and
`2027-01-01-producer-wake-after.json`.
[Title-scroll visibility and cadence](2027-01-02-title-scroll.md) records
long-title main-thread CPU, context switches and `input.draw`/`input.paint`
counts before and after gating the scroll timer and slowing smooth steps; its
tool summaries are `2027-01-02-title-scroll-before.json` and
`2027-01-02-title-scroll-after.json`.
[Smooth title-scroll cadence restoration](2027-01-02-title-scroll-smooth.md)
records the same long-title workload after restoring 30 ms one-pixel smooth
steps with the visibility gating unchanged; its tool summaries are
`2027-01-02-title-scroll-smooth-before.json` and
`2027-01-02-title-scroll-smooth-after.json`.

[Equalizer decibel migration](2026-12-29-equalizer-db.md) compares mpg123
with and without equalization against the historical input benchmark after
the native dB migration; its seek workload was recorded as missing coverage
because the shared input harness asserted during seek warm-up.
[Current decoder and equalizer performance](2026-12-31-ffaudio-performance.md)
records the integrated legacy/ffaudio/Vorbis runs, loopback radio, package
footprint, equalizer legacy/native curves, the stereo channel-isolation fix
and proposed retirement budgets. Raw evidence is in
`ffaudio-bench-current.json`, `ffaudio-bench-eq.json`,
`ffaudio-bench-stereo-before.json`, `ffaudio-bench-stereo-fixed.json` and
`ffaudio-bench-footprint.json`; the 96-trial
`ffaudio-bench-legacy.json` remains unchanged.
[Vorbis retirement](2026-12-31-vorbis-retirement.md) records the reversible
removal, comment editor and File Info coverage, ReplayGain/booster parity,
equalizer coverage change, the Ogg HTTP startup fix, rollback revision and
remaining sign-off blockers.

[MPEG equalizer migration comparison](2026-12-31-mpg123-eq-parity.md) records
the pre-retirement mpg123/ffaudio responses at matching physical frequencies
and several sample rates, individual bands, preamp, combined curves, migrated
presets, stereo isolation and legacy callback parity. The raw measurements
are in `2026-12-31-mpg123-eq-parity.json`; explicit approval of the changed
preset responses and signed-off benchmark budgets remain open.
[mpg123 retirement verification](2026-12-31-mpg123-retirement.md) records
the merged implementation checks, rollback revision and remaining release
blockers.

## Running a trace

Set `XMMS_TRACE=1` and `XMMS_TRACE_FILE=<path>`. Processes the core spawns
inherit both plus the correlation ID, so one file joins every side of an
interaction. The harnesses under `tools/` (`measure-prefs.py`,
`measure-input.py`, `measure-vis.sh`, `measure-disabled.py`) drive the
recorded interactions in isolated Xvfb sessions, and their summarizers print
nearest-rank percentiles. Each report's Reproduce section has the exact
commands. To trace a new interaction, emit stages with `xmms_trace_stage()`
or the `XMMS_TRACE_CALLBACK` span macro; `libxmms/trace_input.c` shows the
input-age and after-paint patterns. Keep private content out of stage
details, and leave tracing off unless you are measuring.
