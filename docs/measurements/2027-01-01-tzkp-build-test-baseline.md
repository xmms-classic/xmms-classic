# Meson build and test baseline (tkzp.1.1)

Baseline for the `xmms-classic-tzkp` epic, recorded before any pytest or
on-demand-build prototype work. Meson+Ninja remain authoritative
([ADR 0011](../adr/0011-meson-and-ninja.md)); this record freezes current
warm and cold timings so tickets 2.2 and 2.5 can compare against them.

Measured at revision `da51e4c2`
(`Merge pull request #364 from xmms-classic/fix/santa-dj-lag`), the tip of
`integration/xmms-classic-tzkp` when the batch started, on a clean extracted
copy; the calling checkout was untouched by the measurement runs.

Raw samples, full repetition data, commands, exit codes, scheduler waits,
cache deltas and peak RSS live in:

- [`2027-01-01-tzkp-baseline.json`](2027-01-01-tzkp-baseline.json):
  `tools/bench-meson.py` output, covering clean, no-change, source, plugin
  and header rebuild scenarios, ccache cold/warm and three concurrent
  worktrees.
- [`2027-01-01-tzkp-workloads.json`](2027-01-01-tzkp-workloads.json):
  `tools/bench-tzkp-workloads.py` output, covering the focused `just test`
  recipe, smoke, preflight selection, the clean full suite and two
  concurrent worktrees with distinct edits.

## Environment and toolchain

| Item | Value |
| --- | --- |
| Host | Ryzen-3600, Ubuntu 26.10, x86-64 |
| Kernel | 7.3.0-27-generic |
| CPU | AMD Ryzen 5 3600 6-Core Processor, 12 logical CPUs |
| Memory | 31,734,200 KiB total |
| Compiler | gcc (Ubuntu 15.3.0-4ubuntu1) 15.3.0 |
| Meson / Ninja | 1.10.1 / 1.13.2 |
| just | just 1.45.0 |
| ccache | not installed (cache scenarios skipped) |
| Scheduler | native max 6 jobs, slot wait 600 s, shared `XMMS_SCHED_DIR` |

Both drivers record this metadata at run time; the JSON `metadata` blocks
are authoritative. All builds ran uncached: `CC=gcc` with ccache disabled
for native scenarios, `XMMS_CCACHE=0` for worktree and recipe scenarios.

## Method

Two committed drivers, both running real recipes against scratch worktrees
extracted with `git archive` from the measured revision:

- `tools/bench-meson.py --revision da51e4c2 --out docs/measurements/2027-01-01-tzkp-baseline.json
  --configs default --native-reps 3 --work-dir /tmp/opencode/tzkp-baseline --keep`
- `python3 tools/bench-tzkp-workloads.py --revision da51e4c2
  --out docs/measurements/2027-01-01-tzkp-workloads.json
  --work-dir /tmp/opencode/tzkp-workloads --keep`

Native and worktree builds use `CC=gcc` with ccache disabled or an isolated
`CCACHE_DIR`; the workload driver goes through the shared scheduler
(`XMMS_CCACHE=0`, one shared `XMMS_SCHED_DIR`) exactly like a developer
shell. Each timed step is wrapped in GNU `time` (`%e %U %S %M %P %x`).
`max_rss_kb` is GNU time `%M`: the largest single process RSS among the
timed command and its descendants, not the sum over the tree. Compile and
link edge counts come from the profile's `.ninja_log`; ccache hit/miss
counts come from `ccache --print-stats` deltas; scheduler wait comes from
`events.log` `acquire native ... waited=` lines.

## Results

All timings are wall-clock seconds through GNU `time`; each scenario was
repeated three times (focused warm recipe five times) with the median,
min and max recorded. Peak RSS is the largest single process in the tree.

### `bench-meson.py` build scenarios (default config, `debugoptimized`)

| Scenario | Median | Min–max | Peak RSS (KiB) |
| --- | --- | --- | --- |
| `meson setup` (configure) | 3.469 | 3.428–3.470 | — |
| Clean full build (`-j6`) | 83.686 | 83.233–86.045 | 155,172 |
| No-change rebuild | 0.314 | 0.314–0.314 | 49,448 |
| Rebuild after `libxmms/xentry.c` edit | 0.865 | 0.815–0.866 | 116,720 |
| Rebuild after `Input/tonegen/tonegen.c` edit | 0.715 | 0.715–0.765 | 117,516 |
| Rebuild after `xmms/xmms.h` edit | 19.605 | 19.401–19.607 | 134,060 |
| Focused `tests/test-xentry` compile | 0.414 | 0.414–0.414 | 52,644 |
| Focused `tests/test-xentry` run | 0.032 | 0.032–0.032 | 24,940 |

A shared-header touch rebuilds ~24% of the clean build; a single source or
plugin edit stays under one second. The header rebuild is the main
on-demand-build target for tzkp.2.2.

### `bench-tzkp-workloads.py` recipe workloads

Peak RSS keeps the same meaning as above. Phase edge counts are deltas of
the profile's `.ninja_log` between consecutive steps; the counts after
warm runs show the no-op rebuild stays at zero edges.

Focused recipe (`just test test-xentry`) in a scratch worktree:

| Step | Wall (s) | Compile/link edges | Peak RSS (KiB) |
| --- | --- | --- | --- |
| Cold from empty build (`just setup` + first `just test`) | 66.35 (setup 3.57) | 1697 / 193 | 132,324 |
| Warm recipe, 5 reps | median 1.766, 1.766–1.767 | 0 / 0 | 111,260 |
| After `libxmms/xentry.c` edit | 2.217 | 2 / 1 | 111,160 |
| After `xmms/xmms.h` edit | 24.34 | 251 / 38 | 125,352 |
| After `tests/test-xentry.c` edit | 26.643 | 250 / 38 | 125,056 |
| After `Input/tonegen/tonegen.c` edit | 2.62 | 2 / 1 | 111,260 |
| After `tests/fixture-input-plugin.c` edit | 2.469 | 2 / 1 | 111,232 |
| Direct `meson compile tests/test-xentry` (control) | 0.415 | — | 52,644 |

The recipe adds ~1.3 s of fixture, staging and harness overhead over the
0.4 s direct compile on a fully warm tree. The `tests/test-xentry.c` edit
pulling ~250 compile edges is an anomaly worth investigating under
tkzp.2.2: editing one focused test source should not fan out beyond its
executable, and it makes the focused recipe slower than a shared-header
edit. Test runs used the default debug profile through the shared
scheduler with the header edit applied earlier in the same tree.

Other recipes (scratch worktree, default profile):

| Workload | Result |
| --- | --- |
| `just smoke` cold first run | 75.644 s (build + run) |
| `just smoke` warm, 3 reps | 1.817 / 1.818 / 1.819 s (median 1.818) |
| Preflight PR selection (`meson-test-selection.sh pr --no-rebuild`), 3 reps | 229.0–244.1 s, median 243.936 s, exit 0 |
| Clean full suite: `just build debug` | 83.137 s (1697 compile / 193 link edges) |
| Clean full suite: `meson test -C build/debug` | 888.232 s, 224 tests |

The warm smoke is far inside its 30 s reference; the cold first run is
build-dominated. The PR selection costs about 4 minutes of wall time per
invocation even with `--no-rebuild` because it executes the selected
suites, so it dominates the 5-minute preflight goal before any build time
is added.

Phase coverage: scheduler wait, configure, compile, link, execution and
total wall time are separated above. Fixture setup, staging and cleanup
stay inside the measured recipe time; the drivers do not time them
separately, which is a known gap if tzkp.2.2 needs a finer split.

### Concurrent worktrees with distinct edits

Two scratch worktrees under one shared scheduler (`XMMS_SCHED_DIR`), cold
`just build debug` in parallel: 71.972 s (no queue wait) and 155.135 s
(72 s queued behind the 6-job native slot). After distinct single-file
edits (`libxmms/xentry.c` in the first, `Input/tonegen/tonegen.c` in the
second): 0.965 s and 1.908 s with at most 1 s of queue wait. The shared
slot limit serializes cold builds; warm edit-rebuild cycles do not
contend.

### Compiler cache

Skipped: ccache is not installed on this host, so cold and warm cache
behavior is not part of this baseline. The recorded skip is in the JSON
(`skips`); if ccache is introduced later this section needs re-measuring.

## Comparison thresholds

Declared before any prototype lands, from the measured baselines above. A
change in tzkp.2.2 or tzkp.2.5 regresses if any threshold is exceeded on
the same host class; re-measure with the same drivers before declaring.

| Workload | Baseline (median) | Regression threshold (2× median) |
| --- | --- | --- |
| `just test test-xentry` (warm) | 1.766 s | > 3.6 s |
| `just smoke` (warm) | 1.818 s | > 3.7 s |
| Preflight PR selection (`pr --no-rebuild`) | 243.936 s | > 490 s |
| No-change `meson compile` | 0.314 s | > 1.0 s |
| Rebuild after one source/plugin edit | 0.72–0.87 s | > 2.0 s |
| Rebuild after `xmms/xmms.h` edit | 19.605 s | > 40 s |

The warm reference goals (5 s focused, 30 s smoke, 5 min preflight) are
already met with margin; the binding constraints for prototypes are the
2× thresholds above, and the ~4-minute PR selection means the preflight
goal leaves under one minute of build budget.

## Suite status at the measured revision

The clean full-suite run executed 224 tests: 223 passed, 1 failed.
`test-scale-seams` (`/scale-seams/hidden-cover-without-track-rejoins`,
SIGABRT after 17.31 s under Xvfb) matches the recorded quarantine in
`tests/expected-inventory.json` (issue `xmms-classic-9fbp.9`, expires
2027-01-13): the 12-case full executable is scheduled outside required PR
core, and full and nightly selections are expected to see it fail until
expiry. No unexpected failures or skips were observed.

## Reproducing

Both commands above reproduce the run from any clean checkout of the
revision; scratch worktrees and logs stay under the `--work-dir` tree and
are removed unless `--keep` is passed.
