# Build and test baseline

The current Meson build and test baseline for XMMS Classic, measured on clean
`git archive` revisions with the committed benchmark drivers. The baseline
record is [2027-01-01-tzkp-build-test-baseline.md](measurements/2027-01-01-tzkp-build-test-baseline.md)
(raw data in [2027-01-01-tzkp-baseline.json](measurements/2027-01-01-tzkp-baseline.json)
and [2027-01-01-tzkp-workloads.json](measurements/2027-01-01-tzkp-workloads.json)),
and the post-batch comparison is
[2027-01-01-tzkp-post-batch-build-test.md](measurements/2027-01-01-tzkp-post-batch-build-test.md)
(raw data in [2027-01-01-tzkp-post-batch-build.json](measurements/2027-01-01-tzkp-post-batch-build.json)
and [2027-01-01-tzkp-post-batch-workloads.json](measurements/2027-01-01-tzkp-post-batch-workloads.json)).
The historical pre-Meson phase 0 baseline remains in
[measurements/build-baseline.json](measurements/build-baseline.json),
[parity-validation.md](parity-validation.md) and
[inventory/autotools-phase0.md](inventory/autotools-phase0.md).

## Method

Both drivers run against scratch worktrees extracted from the measured
revision so the calling checkout stays clean. Each timed step runs through GNU
`time` (`%e %U %S %M %P %x`); compile and link edge counts come from
`.ninja_log`; scheduler waits come from `events.log`; ccache statistics come
from `ccache --print-stats` deltas. The baseline measured `da51e4c2`; the
post-batch report measured `6cc2ef10`, merging the integration tip and the
regression fixes recorded in that report.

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

The workload driver needs a warm offline uv cache because migrated pytest
tests and source-archive verification provision their locked environment
without network access; `UV_CACHE_DIR` is inherited by every scratch worktree.
Host class: Ryzen 5 3600, 12 logical CPUs, 31,734,200 KiB RAM, Ubuntu 26.10
x86-64, GCC 15.3.0, Meson 1.10.1, Ninja 1.13.2, just 1.45.0; ccache was not
installed, so cache scenarios are recorded as skipped. Native scenarios ran
uncached (`CCACHE_DISABLE=1`); worktree recipes used `XMMS_CCACHE=0` and one
shared `XMMS_SCHED_DIR` with six native jobs.

## Results and comparison thresholds

Medians of three repetitions (warm recipes five repetitions), wall seconds.
Thresholds were declared before the on-demand-build and pytest changes and
are 2x the baseline median; a change regresses if it exceeds them on the same
host class.

| Workload | Baseline | Post-batch | Ratio | 2x threshold | Status |
| --- | ---: | ---: | ---: | ---: | --- |
| `meson setup` configure | 3.469 | 3.469 | 1.00x | n/a | passed |
| Clean default build (`-j6`) | 83.686 | 22.564 | 0.27x | n/a | improved |
| No-change rebuild | 0.314 | 0.314 | 1.00x | 1.0 s | pass |
| `libxmms/xentry.c` edit rebuild | 0.865 | 0.765 | 0.88x | 2.0 s | pass |
| `Input/tonegen/tonegen.c` edit rebuild | 0.715 | 0.715 | 1.00x | 2.0 s | pass |
| `xmms/xmms.h` edit rebuild | 19.605 | 8.581 | 0.44x | 40 s | pass |
| Focused `tests/test-xentry` compile | 0.414 | 0.815 | 1.97x | 2.0 s | pass |
| Focused `tests/test-xentry` run | 0.032 | 0.032 | 1.00x | n/a | pass |
| `just test test-xentry` warm recipe | 1.766 | 2.117 | 1.20x | 3.6 s | pass |
| `just smoke` warm | 1.818 | 2.220 | 1.22x | 3.7 s | pass |
| Preflight PR selection (`pr --no-rebuild`) | 243.936 | 231.637 | 0.95x | 490 s | pass |
| Clean full suite (`meson test -C build/debug`) | 888.232 | 899.347 | 1.01x | n/a | pass |

The clean default build now produces the player and runtime plugins only: 395
compile and 0 link edges instead of the baseline full-tree 1697 compile and
193 link edges, because every test target is non-default and built on demand.
The focused compile is slower because the test executable and its objects are
no longer part of the default build; it stays under one second. Warm focused
and smoke recipes add about 0.4 s for the freshness check and the migrated
pytest smoke test; both remain inside their declared thresholds. Header and
test edits fan out to 110-111 compile edges instead of 250-251 after shared
test objects were introduced. Two concurrent cold worktree builds finished in
18.402 s and 36.679 s with an 18 s queue wait, and two concurrent distinct-edit
builds in 0.885 s and 1.648 s with a 1 s wait; three concurrent cold builds
finished in 18.062, 36.139 and 54.171 s with 0, 18 and 36 s queued.

The full suite registers 235 tests: 234 passed and 1 failed as the recorded
quarantine `test-scale-seams` (`/scale/seams/hidden/cover/without/track/rejoins`,
issue `xmms-classic-9fbp.9`, expires 2027-01-13). No other failures or skips
occurred. The test log's total build work is 1369 compile and 164 link edges
across the application plus all tests, versus the baseline 1697 compile and
193 link edges with 224 tests. The warm reference goals are met: focused
2.117 s against 5 s, smoke 2.220 s against 30 s, and PR selection 231.6 s
against 5 minutes.

## Regressions fixed before the post-batch measurement

1. `test-pluginenum` depended on the wrong executable after shared test
   object reuse (`945774fb`); it now names `pluginenum_exe`.
2. `tests/test-dual-ci.sh` fixtures lacked Meson introspection for the
   freshness resolver and predated `test-pytest-cli-cases` (`945774fb`);
   fixtures now provide introspection and run workspace-relative paths.
3. Parallel pytest provisioning could observe `.venv/bin/python` before the
   stamp existed (`6cc2ef10`); provisioning is now serialized and published
   atomically, and four concurrent invocations pass.

## Skips and caveats

- ccache scenarios are skipped because ccache was not installed; the skip is
  recorded in both JSON files.
- The archive and pytest workloads require a warm offline uv cache. A cold
  cache fails with actionable provisioning messages; warm it once with
  `tools/ci-provision-pytest.sh`.
- Full-suite summary counts come from the Meson test log (`Ok: 234`,
  `Fail: 1`). The driver's `suite_summary` regex does not match Meson 1.10's
  `Ok:`/`Fail:` summary format, so those two JSON fields are null.

## Final verification and rollback

The [final verification report](measurements/2027-01-01-tzkp-final-verification.md)
records the epic closeout matrix, commands, results, timings against this
baseline and the post-batch report, and the final measurement samples.
Rollback steps for the on-demand build and pytest changes are in
[TESTING.md](TESTING.md#rollback-for-on-demand-builds-and-pytest). They keep
application and package builds independent of uv and pytest, and restore
retired native drivers from Git history only together with their inventory,
classification and failure controls.
