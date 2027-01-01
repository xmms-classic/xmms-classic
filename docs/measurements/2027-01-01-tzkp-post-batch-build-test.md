# Meson build and test post-batch measurement (tzkp.2.5)

Follow-up to [`2027-01-01-tzkp-build-test-baseline.md`](2027-01-01-tzkp-build-test-baseline.md),
using the same drivers, host class and declared 2x thresholds. Measured at
`6cc2ef1078ab549cd7cb0050c6919d74cc9405b2`, which merges the integration tip
`3aef9e1c` and the regression fixes recorded below. Raw samples, timings, exit
codes, scheduler waits, phase edge counts and peak RSS live in:

- [`2027-01-01-tzkp-post-batch-build.json`](2027-01-01-tzkp-post-batch-build.json):
  `tools/bench-meson.py` output for configure, clean, no-change, source,
  plugin, header, focused test and concurrent worktrees. ccache is skipped.
- [`2027-01-01-tzkp-post-batch-workloads.json`](2027-01-01-tzkp-post-batch-workloads.json):
  `tools/bench-tzkp-workloads.py` output for the focused recipe, smoke,
  preflight PR selection, the clean full suite and concurrent worktrees.

## Environment and method

| Item | Value |
| --- | --- |
| Host | Ryzen-3600, Ubuntu 26.10, x86-64 |
| Kernel | 7.3.0-27-generic |
| CPU | AMD Ryzen 5 3600 6-Core Processor, 12 logical CPUs |
| Memory | 31,734,200 KiB total |
| Compiler | gcc 15.3.0 (Ubuntu 15.3.0-4ubuntu1) |
| Meson / Ninja / just | 1.10.1 / 1.13.2 / 1.45.0 |
| ccache | not installed, cache scenario skipped in JSON |
| Scheduler | native max 6 jobs, slot wait 600 s, one `XMMS_SCHED_DIR` |
| Cache state | uncached: `CCACHE_DISABLE=1` native, `XMMS_CCACHE=0` worktrees |

Commands:

```sh
python3 tools/bench-meson.py --revision HEAD \
  --out docs/measurements/2027-01-01-tzkp-post-batch-build.json \
  --configs default --native-reps 3 \
  --work-dir /tmp/opencode/tzkp-post-batch/meson-final --keep

UV_CACHE_DIR=/tmp/opencode/uvprov-integration \
python3 tools/bench-tzkp-workloads.py --revision HEAD \
  --out docs/measurements/2027-01-01-tzkp-post-batch-workloads.json \
  --work-dir /tmp/opencode/tzkp-post-batch/workloads-final --keep
```

The workload run needs a warm offline uv cache because the migrated pytest
tests and the source-archive test provision their environment without network
access. `UV_CACHE_DIR` is inherited by every scratch worktree. `max_rss_kb` is
GNU time `%M`, the largest single process RSS in the timed tree. All worktrees
are fresh `git archive` extractions of the measured revision.

## Results against baseline

### Native build scenarios

Medians of three repetitions, wall seconds through GNU `time`. Peak RSS is the
largest process in the tree.

| Scenario | Baseline | Post-batch | Ratio | Peak RSS (KiB) |
| --- | --- | --- | --- | --- |
| `meson setup` configure | 3.469 | 3.469 | 1.00x | 70,512 |
| Clean default build (`-j6`) | 83.686 | 22.564 | 0.27x | 144,944 |
| No-change rebuild | 0.314 | 0.314 | 1.00x | 49,428 |
| `libxmms/xentry.c` edit rebuild | 0.865 | 0.765 | 0.88x | 116,272 |
| `Input/tonegen/tonegen.c` edit rebuild | 0.715 | 0.715 | 1.00x | 117,736 |
| `xmms/xmms.h` edit rebuild | 19.605 | 8.581 | 0.44x | 134,248 |
| Focused `tests/test-xentry` compile | 0.414 | 0.815 | 1.97x | 116,884 |
| Focused `tests/test-xentry` run | 0.032 | 0.032 | 1.00x | 24,884 |

Raw clean samples: 22.666, 22.564, 22.062 s. Raw header samples: 8.632,
8.581, 8.431 s. Raw focused compile samples: 0.815, 0.815, 0.815 s.

The clean default build now produces the player and runtime plugins only:
395 compile and 0 link edges instead of the baseline full tree of 1697 compile
and 193 link edges (`build_by_default: false` in tzkp.2.1). The focused compile
scenario is 0.4 s slower because the test executable and its objects are now
built on demand after the header rebuild rather than relinked from objects the
default build already compiled. It stays under one second and inside the
declared thresholds.

### Focused recipe and edits

`just test test-xentry` in a scratch worktree. Edge counts are cumulative
`ninja_log` counts; the edit deltas are in parentheses.

| Step | Baseline | Post-batch | Post compile/link delta |
| --- | --- | --- | --- |
| Cold from empty build (setup + first recipe) | 66.350 s (setup 3.569) | 21.162 s (setup 3.570) | cumulative 397 / 1 from empty |
| Warm recipe, 5 reps, median | 1.766 | 2.117 | 0 / 0 |
| After `libxmms/xentry.c` edit | 2.217 | 3.019 | +2 / +1 |
| After `xmms/xmms.h` edit | 24.340 | 9.632 | +111 / +1 |
| After `tests/test-xentry.c` edit | 26.643 | 9.533 | +110 / +1 |
| After `Input/tonegen/tonegen.c` edit | 2.620 | 2.919 | +2 / +1 |
| After `tests/fixture-input-plugin.c` edit | 2.469 | 2.518 | +1 / 0 |
| Direct `meson compile tests/test-xentry` control | 0.415 | 0.264 | n/a |

Warm samples: 2.117, 2.167, 2.117, 2.118, 2.117 s. The warm recipe adds
0.35 s over baseline for the freshness resolver and run-test checks introduced
by tzkp.2.3. It remains well inside both the 5 s goal and the declared 3.6 s
threshold. Header and test edits now fan out to 110-111 compile edges instead
of 250-251 after tzkp.2.2 shared the repeated test objects, halving those
rebuilds. Editing `tests/test-xentry.c` no longer builds other test
executables.

### Smoke, selection, full suite and concurrent recipes

| Workload | Baseline | Post-batch | Ratio | Threshold |
| --- | --- | --- | --- | --- |
| `just smoke` warm, 3 reps, median | 1.818 | 2.220 | 1.22x | > 3.7 s |
| Preflight PR selection (`pr --no-rebuild`), median | 243.936 | 231.637 | 0.95x | > 490 s |
| Full suite setup | 3.669 | 3.570 | 0.97x | n/a |
| Full suite `just build debug` | 83.137 | 17.900 | 0.22x | n/a |
| Full suite `meson test -C build/debug` | 888.232 | 899.347 | 1.01x | n/a |
| Full suite total (setup + build + test) | 975.038 | 920.817 | 0.94x | n/a |
| Two concurrent `just build debug`, cold | 71.972 / 155.135 (72 s wait) | 18.402 / 36.679 (18 s wait) | faster | n/a |
| Two concurrent distinct edit builds | 0.965 / 1.908 (1 s wait) | 0.885 / 1.648 (1 s wait) | 0.92x / 0.86x | n/a |

Raw smoke samples: 2.219, 2.220, 3.222 s. One repetition has a one-second
outlier; the median is still under the 3.7 s threshold and far under the 30 s
goal. Selection samples: 242.897, 231.637, 231.457 s, under the 5 min goal.
The first smoke run on the fresh worktree (warmup, including on-demand build)
was 21.859 s against 75.644 s at baseline.

The full suite now registers 235 tests: 234 pass and 1 fails as the recorded
quarantine `test-scale-seams` (`/scale/seams/hidden/cover/without/track/rejoins`,
issue `xmms-classic-9fbp.9`, expires 2027-01-13). No other failures or skips
occurred. The test log's total build work is 1369 compile and 164 link edges
across app plus all tests, versus the baseline 1697 compile and 193 link edges
with 224 tests. tzkp.2.2 removed the repeated test-object compile edges and
the later pytest migrations removed native test executables while adding
cases.

The native three-worktree scenarios show the same improvement: cold builds
completed in 18.062, 36.139 and 54.171 s with 0, 18 and 36 s queued, versus
64.542 to 193.070 s with up to 129 s queued at baseline. Warm distinct-edit
builds were 0.864, 1.686 and 2.509 s.

## Threshold decisions

| Workload | Baseline | 2x threshold | Post median | Status |
| --- | --- | --- | --- | --- |
| `just test test-xentry` warm | 1.766 | 3.6 | 2.117 | Pass |
| `just smoke` warm | 1.818 | 3.7 | 2.220 | Pass |
| Preflight PR selection | 243.936 | 490 | 231.637 | Pass |
| No-change compile | 0.314 | 1.0 | 0.314 | Pass |
| Source or plugin edit | 0.72-0.87 | 2.0 | 0.715-0.765 | Pass |
| Shared header edit | 19.605 | 40 | 8.581 | Pass |

The warm reference goals are also met: focused 2.117 s vs 5 s, smoke 2.220 s
vs 30 s, preflight selection 231.6 s vs 5 min. No workload exceeds a declared
threshold. The two workloads that grew relative to baseline (warm focused by
0.35 s, warm smoke by 0.40 s) are explained by the added freshness check and
the migrated pytest smoke test; both stay inside threshold.

## Regressions found and fixed

The first post-batch workload run on the earlier integration tip exposed three
regressions attributable to the landed tickets. Each was fixed before the
final measurement above.

1. **`test-pluginenum` did not depend on its executable.** tzkp.2.1 reused the
   `exe` variable across executables, and `test-pluginenum` was declared after
   `test-xvfb-lifecycle`, so its `depends: [exe, ...]` resolved to
   `test-xvfb-lifecycle`. A clean full run ended with status 127 because
   `build/debug/tests/test-pluginenum` was never built. Named the target
   `pluginenum_exe` in commit `945774fb`. A fresh `just setup debug` followed
   by `just test test-pluginenum test-prefs-trace` now builds both binaries and
   passes.
2. **`tests/test-dual-ci.sh` fixture builds lacked Meson introspection.** The
   tzkp.2.3 selection freshness pass rejects `--no-rebuild` without
   `meson-info`, so five fixture checks failed. Its PR core expectation also
   predated `test-pytest-cli-cases`. Commit `945774fb` adds minimal
   introspection fixtures and runs the relative build paths from the fixture
   directory; the suite reports all checks passed.
3. **Parallel pytest provisioning raced on a fresh worktree.** A full run at
   `d5169390` failed `test-pytest-cli-cases` and `test-pytest-sample-cases`:
   one runner created `.venv/bin/python` during `uv sync` before writing the
   stamp, so parallel tests skipped provisioning and `tap_runner` rejected the
   incomplete environment as stale. Commit `6cc2ef10` serializes provisioning
   with `flock`, builds into a sibling temporary directory, writes the stamp,
   then renames the environment into place. Four concurrent invocations all
   exit 0 and publish one fresh environment; the final full suite passes both
   tests.

## Skips and caveats

- ccache scenarios are skipped because ccache is not installed. The skip is
  recorded in both JSON files.
- The archive and pytest workloads depend on an already warm offline uv cache.
  With a cold cache they fail with actionable provisioning messages; that is
  environment setup, not a build regression.
- The full-suite summary counts come from the Meson test log (`Ok: 234`,
  `Fail: 1`). The driver's `suite_summary` regex does not match Meson 1.10's
  `Ok:`/`Fail:` summary format, so those fields are null in the JSON, as they
  were in the baseline JSON.
