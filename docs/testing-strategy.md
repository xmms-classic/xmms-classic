# XMMS Classic testing strategy

Aim for a trustworthy answer in minutes on a player PR. The current PR
gate runs an explicit stable core and fast audio, keeps the archive check to
packaging inputs, removes duplicated lint and caches Clang compilation.
Nightly runs the full suite, offline archive and package rehearsals. See
[current commands and exclusions](TESTING.md#required-pr-and-manual-selections).
The remaining work in `xmms-classic-9fbp` implements [ADR 0021](adr/0021-selective-pr-verification.md).

## Where to test

| Stage | Target coverage | Time goal |
|---|---|---|
| While editing | Affected tests on a warm build | Under 5 seconds |
| Routine local check | Fast core on a warm build | Under 30 seconds |
| Before a player PR | One deterministic offline preflight on the final revision, including lint and relevant packaging checks | Under 5 minutes warm |
| Required player PR checks | Clean build, quality checks, critical behaviours and affected areas | Under 8 minutes median first, then 2 to 3 minutes typical and under 5 minutes at p95 |
| Nightly | Full suite, other configurations, extended UI combinations, stress and archive checks | Aim for under 30 minutes |
| Release | Pristine export, full extracted suite, staged installation and [distribution verification](releases.md) | Allow time to finish |

`just preflight` implements the final-revision local preflight on an
incremental build. On 2026-12-30 a warm GCC 15.3.0 / Meson 1.10.1 / FFmpeg
8.1.2 run completed its 63 selected tests in 166–372 s depending on the
representative UI set and host load, within the five-minute warm target. Use
`just checks-for-diff` for affected checks while iterating. Humans and agents
follow the same rules. Repeat a specific scenario under investigation. Record
the revision, settings, skips and failed attempts. Keep physical audio devices,
live radio and external services out of routine verification.

## What a player PR must protect

- Start and stop the player, clean up child processes and exercise the control
  socket through a control client.
- Play, pause, seek, stop and advance tracks. Include rejection of malformed
  media, simulated output failure and recovery through the real playlist.
- Load, order, queue and save playlists. Persist preferences across restarts,
  migration and concurrent updates.
- Exercise plugin loading, lifecycle and ABI compatibility. Keep independent
  expectations for each supported audio format. Reject missing and skipped
  required cases in enabled builds.
- Keep pixel parity for the three skinned windows and representative real
  window interactions. Test geometry rules directly where possible. Preserve
  first run, enlargement, baseline restoration, edge-docked group movement
  and inaccessible-window recovery across the appropriate checks.

Add checks for the changed area: format and damage cases for decoders,
extended interaction cases for window code, ABI and linkage for plugins,
offline installation for packaging, and isolation and failure handling for
runner changes. Use broader checks when classification is uncertain.
Keep the existing fast paths for documentation and isolated agent tooling.
Shared CI and packaging scripts can affect the player.

## What belongs in the tooling

Meson registers and schedules tests. GLib supplies assertions and fixtures.
Use Ninja for incremental builds, Just for commands and GitHub Actions for
CI. Derive local and CI selection from the same rules. Keep independent
expectations that catch missing coverage. Retain custom support for isolated
test profiles, displays, process cleanup and simulated output until a
replacement demonstrates the same guarantees.

Use readiness signals, bounded state checks and controlled clocks in place
of guessed delays. Keep deadlines for hangs. During review, identify each
test's distinct failure mode and decide whether to keep, simplify, merge,
move or delete it. Record surviving protection when retiring a regression
test. Compare execution count, compilation work, maintenance cost and
escaped regressions. There is no quota for deletions.

## How to handle failures

Show selection reasons, active tests, elapsed time and the slowest checks.
Keep the failing phase, case, expected and observed values, build settings,
display, load and closest local reproduction command. Preserve stdout and
stderr before cleanup. Use local results and CI artifacts to retain failure
history and distinguish cancellations, timeouts and missing results.

A retry cannot erase a failure. Before taking an intermittent check out of
required PRs, assess whether the change caused it. Record the evidence,
owner, issue, expiry, remaining protection and local command. Keep the case
running overnight. Require reliable replacement coverage for critical
behaviour. An optional dependency skip has a different meaning and needs a
documented reason. Investigate nightly failures against the last good
revision and restore PR protection when coverage is missing.

## Baseline and delivery order

The December 29 and 30, 2026 sample paired 22 PR updates across
[CI](https://github.com/xmms-classic/xmms-classic/actions/workflows/ci.yml)
and [Release gates](https://github.com/xmms-classic/xmms-classic/actions/workflows/release-gates.yml).
Thirteen came from one branch. Of 14 updates with both first attempts
complete, median elapsed time was 15m25s. For nine ultimately successful
updates, median time including retries was 29m27s. Five Release gates runs
passed after failing on the same revision. This sample cannot establish a
stable p95 or explain the failures.

On [PR 354](https://github.com/xmms-classic/xmms-classic/actions/runs/52741692164/job/163236298816),
Clang took 14m59s. Testing accounted for 11m03s, including 8m54s in 51
serialized tests. Window and CoverViewerXP interactions accounted for
3m51s and the snap, resize and UI stress group took 2m07s. These are costs
from one run. The [archive worker](https://github.com/xmms-classic/xmms-classic/actions/runs/52741692164/job/163236298864)
finished only 44 seconds before Clang. Reducing either job alone leaves the
other on the path to merge.

1. Separate archive validation, reduce serialized GUI work, show actionable
   failures and remove proven duplication. Keep the existing required
   summary and failure propagation.
2. Select affected checks, introduce preflight, enforce quarantine expiry
   and make nightly failures actionable. Confirm deferred cases actually
   execute before moving more work off PRs.
3. Review remaining cases and share fixtures and compilation where flags
   and isolation permit. Simplify wrappers and contracts based on evidence.

After each batch, use GitHub Actions attempt and job timestamps for comparable
player revisions. Measure from the first workflow's creation to the last
required result, including queue time. Report queue time separately and
avoid adding concurrent job durations. Record first-attempt outcome, time
to green including retries, cancellations, sample size and newly discovered
nightly failures. Aim for zero unexplained failures, silent required skips
and routine retries. Reorder the next batch by time saved and reruns avoided.
