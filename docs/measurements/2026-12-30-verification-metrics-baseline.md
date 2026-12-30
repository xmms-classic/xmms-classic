# Verification metrics baseline and automation

Ticket: xmms-classic-9fbp.12 (Track time to required results and first-attempt
reliability). This records the pre-batch-one baseline for the selective PR
verification work and the deterministic contract for the new local metrics
tool.

## Automation

`tools/verification-metrics.py` reads local result files, GitHub workflow
run/attempt/job metadata exported with `gh`, and optional quarantine, nightly
and baseline files. It reports:

- local phase durations, slow tests from Meson JSON durations, failure
  signatures and preserved first failures from reruns;
- per-revision wall-clock first-attempt required-result time, queue time,
  time to green including retries, retries, first failures and cancellations;
- parallel worker durations and maximum concurrency, listed individually and
  never summed into the elapsed time;
- quarantine entries with active, expired and invalid expiry states;
- overnight regressions from nightly run metadata or nightly reports, with
  missing nightly data explicit;
- comparison with a previous JSON baseline after each batch, marking missing
  current or baseline fields instead of inventing a delta.

Standard percentile is nearest-rank (`--json` exposes both the raw seconds and
the `--baseline` compatible schema). Missing measurements are printed as
`unknown` and listed under `missing data`; `--strict` exits non-zero when any
missing data remains.

`tools/ci-steps.sh meson-test` now writes `verification-logs/report.json`, copies
the current Meson result logs under `verification-logs/results/`, generates
`verification-logs/summary.md`, and appends that summary to
`GITHUB_STEP_SUMMARY` when GitHub provides it. The existing uploaded
`clang-verification-logs` and `archive-verification-logs` artifacts therefore
carry the machine-readable inputs without changing workflow files. The existing
report text, failure preservation and exit statuses are unchanged.

Local usage:

```sh
python3 tools/verification-metrics.py --local-dir build/preflight/verification-logs
python3 tools/verification-metrics.py \
  --local-dir build/ci/verification-logs \
  --quarantine tests/expected-inventory.json \
  --baseline docs/measurements/2026-12-30-verification-metrics-baseline.json
python3 tools/verification-metrics.py --format markdown --local-dir build/ci/verification-logs
```

GitHub usage (read-only API export, no token written):

```sh
gh api repos/xmms-classic/xmms-classic/actions/runs/<run-id> > run.json
gh api repos/xmms-classic/xmms-classic/actions/runs/<run-id>/attempts/<n> > attempt.json
gh api repos/xmms-classic/xmms-classic/actions/runs/<run-id>/attempts/<n>/jobs > jobs.json
python3 tools/verification-metrics.py --github run.json --github jobs.json
```

## Sampling method

Read-only `gh api` sampling on 2026-12-30 from `xmms-classic/xmms-classic`:
all `pull_request` workflow runs of `CI` and `Release gates` created from
`2026-12-30T00:00:00Z` to `2026-12-30T15:00:00Z`. That produced 52 runs, 59
workflow attempts and 25 revisions after grouping by head commit. 24 revisions
were player-tier; one (`27d30d3`, `docs/xmms-classic-ci-strategy`) took the
docs fast path. Three nightly runs (`52769652979`, `52735585284`,
`52509862696`) supplied overnight job metadata.

Definition of the reported times:

- **First-attempt required-result time**: earliest required workflow creation
  to the latest required job completion in first attempts, including queue time
  and all parallel workers without adding their durations. Only completed
  non-cancelled first attempts enter the median and p95; failures with a
  completed result count, cancellations and incomplete results do not.
- **Queue time**: earliest job start minus workflow creation, reported
  separately and not subtracted from elapsed time.
- **Time to green**: earliest first-attempt creation through the last required
  result of the final successful attempt, including retry waits.
- **Cancellations**: cancelled jobs and runs are listed separately and excluded
  from completed duration samples.
- **First failures**: failed job and step names from GitHub metadata. Test-level
  signatures require downloaded logs or artifacts; where those are missing the
  test-level cause is recorded as unknown.

## Baseline (before batch one)

| Metric | Value |
| --- | --- |
| Sample revisions | 25 (24 player, 1 docs fast path) |
| Player-only completed first-attempt sample | 17 |
| Player-only first-attempt median | 919.0 s (15m19s) |
| Player-only first-attempt p95 | 1123.0 s (18m43s) |
| Queue sample / median / p95 | 17 / 3.0 s / 20.0 s |
| First-attempt failures | 12 of 17 known player revisions (70.6%) |
| Time-to-green sample / median / p95 | 10 / 1049.0 s (17m29s) / 3465.0 s (57m45s) |
| Retries | 9 extra attempts across 6 revisions |
| Cancellations | 35 cancelled job events across 7 revisions |

The earlier strategy sample of 14 updates with both first attempts complete
had a 15m25s median; this independent Dec 30 window shows a comparable
15m19s median and adds a measured p95. The broader sample includes the
pre-trim and post-trim workflows in the same window, so compare future batches
against the same workflow set and window definition.

### Required acceptance examples

- **Parallel workers**: revision `4ad03faa72d7` (`fix/xmms-classic-ci-trim`,
  CI run `52769487724`, Release gates run `52769487760`) completed both
  required workflows in 283 s wall clock with 11 non-coordinated jobs and
  maximum concurrency 6. CI took 270 s and Release gates 283 s; the worker
  durations overlap and are not summed.
- **Retry**: revision `f91fbf85d128`
  (`integration/xmms-classic-shared-preferences`, CI run `52726605291`,
  Release gates run `52726605330`) failed first-attempt Offline archive
  verification after 1123 s, then passed attempt 2 in 791 s. Time to green was
  1986 s (33m06s), including the 20-minute retry wait.
- **Cancellation**: revision `390b8d3b3bc8`
  (`integration/xmms-classic-krf14`, CI run `52768613642`, Release gates run
  `52768613823`) had a successful CI run and a cancelled Release gates run
  with Meson and gates jobs cancelled. Its required-result time and time to
  green are `unknown`; both are excluded from completed samples and reported
  under cancellations.

### First failure signatures

Failed job/step signatures across attempts: `gates / Evaluate gates` 13,
`Meson build with Clang / Test suite` 10, `Offline archive / Offline archive
verification` 7, `C lint / C lint` 4, `CI / Meson setup, build and smoke /
Fast audio suite` 2, `CI / FFmpeg 6.1 enabled build / FFmpeg enabled offline
build and tests` 1.

### Missing data and overnight regressions

- Per-test durations and slow tests for the GitHub sample are `unknown`: no
  artifacts were available locally and the baseline API export does not carry
  test logs. `verification-metrics.py` consumes Meson result logs from local
  `verification-logs/results/` or downloaded artifacts once available.
- Quarantine status was `unknown` in the original GitHub baseline sample
  because no quarantine manifest existed before xmms-classic-9fbp.11 landed.
  The integrated tool now reads the tracked `quarantine.entries` mapping in
  `tests/expected-inventory.json` (and still accepts the older `quarantined`
  list format), reporting active, expired and invalid entries with their
  owner, issue and expiry separately.
- Overnight test-level signatures are `unknown`. Job metadata from three
  nightly runs (Dec 28-30) shows failed jobs `Nightly Meson build / Test suite`
  and `Nightly offline archive / Verify the offline source archive`; nightly
  workflows do not currently upload verification logs.
- Local phase durations are not part of the GitHub baseline sample; local
  contract tests cover phases.log, slow tests, reruns and the summary written
  by `ci-steps`.

## Before/after comparison and rollback

Re-run the tool after each batch on the same window or on the batch PR's
runs and pass the committed aggregate baseline:

```sh
python3 tools/verification-metrics.py \
  --github runs-and-jobs.json \
  --github nightly-runs.json \
  --baseline docs/measurements/2026-12-30-verification-metrics-baseline.json
```

The comparison prints current, baseline, delta and status for sample sizes,
median/p95, queue time, time to green, failure rate, retries and cancellations,
plus new and resolved failure and overnight signatures. Missing values stay
`missing_current` or `missing_baseline` instead of producing a numeric delta.

Coverage retained: `tools/test-report.py` keeps its existing output and
failure behavior and only adds optional `--json-output`; `ci-steps.sh` keeps
exit statuses, failure reports and preserved failure copies; no required check
or test selection changed; no service or network dependency was added to
tests. Contract tests are `tests/test-result-report.sh` and the new
`tests/test-verification-metrics.sh`, both run by `ci-steps.sh tooling-tests`.

Rollback: revert this change and remove the saved baseline JSON if desired.
Existing workflows, artifact names and required checks are untouched; the
previous `verification-logs` files remain valid. No workflow change is
required for the local summary; proposed workflow and `docs/TESTING.md`
updates (nightly log upload and usage docs) belong to the parent and
selection owner.

## Environment

Host: Ubuntu 24.04, Python 3.14.8, `gh` authenticated read-only to
`xmms-classic/xmms-classic`. Focused checks after merging the integration tip
`b3b391aa`: `sh tests/test-verification-metrics.sh .`,
`sh tests/test-result-report.sh .`, `sh tools/ci-steps.sh tooling-tests`,
`sh tools/ci-steps.sh encoding-guard`,
`sh tools/ci-steps.sh file-length-guard`,
`sh tools/ci-steps.sh comment-ratio-guard`. An earlier run of
`tests/test-preflight.sh .` on base `54e7339a` failed identically in an
extracted base tree; the merged selection changes from xmms-classic-9fbp.7
passed tooling-tests.
