# XMMS Classic testing strategy

Aim for a trustworthy answer in minutes on a player PR. The PR gate runs an
explicit stable core, the fast audio suite and targeted area checks, keeps the
archive check to packaging inputs, avoids duplicated lint and caches Clang
compilation. Black-box Python scenarios run through the locked uv environment
and TAP launcher; native tests keep the in-process, ABI, byte-exact and tooling
checks. Nightly runs the full suite, offline archive, package rehearsals and
compatibility, dependency and stress matrices. See
[current commands and exclusions](TESTING.md#required-pr-and-manual-selections)
and the [test classification](test-classification.md).

## Where to test

| Stage | Target coverage | Time goal |
|---|---|---|
| While editing | Affected tests on a warm build, with test targets built on demand | Under 5 seconds |
| Routine local check | Canonical smoke suite on a warm build | Under 30 seconds |
| Before a player PR | One deterministic offline preflight on the final revision, including lint and relevant packaging checks | Under 5 minutes warm |
| Required player PR checks | Clean build, quality checks, critical behaviours and affected areas | Under 8 minutes median first, then 2 to 3 minutes typical and under 5 minutes at p95 |
| Nightly | Full suite, other configurations, extended UI combinations, stress and archive checks | Aim for under 30 minutes |
| Release | Pristine export, full extracted suite, staged installation and [distribution verification](releases.md) | Allow time to finish |

`just preflight` implements the final-revision local preflight on an
incremental build with 64 selected tests (36 PR core, 18 `audio-fast` and 10
packaging contract tests). It requires `uv` and a provisioned worktree `.venv`
or warm uv cache for the pytest-backed cases. Recorded baseline and post-batch
timings, regression thresholds and reproduction commands are in
[build-baseline.md](build-baseline.md) and [docs/measurements/](measurements/README.md).
Use `just checks-for-diff` for affected checks while iterating. Humans and
agents follow the same rules. Repeat a specific scenario when diagnosing it;
record the revision, settings, skips and failed attempts. Keep physical audio
devices, live radio and external services out of routine verification.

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
runner changes. Use broader checks when classification is uncertain. Keep
the fast paths for documentation and isolated agent tooling. Shared CI and
packaging scripts can affect the player.

## What belongs in the tooling

Meson registers and schedules every test. Ninja builds incrementally, Just
provides developer commands and GitHub Actions runs CI. Derive local and CI
selection from the same rules and keep independent expectations that catch
missing coverage. Default builds produce the player and runtime artifacts
only: every test-only target is non-default and every test declares its build
and staging dependencies, so callers establish freshness before
`--no-rebuild` and `just build`/`just run` never carry test artifacts.

Native GLib and shell tests cover ownership, lifetime, ABI, callbacks, GTK
threading, real-time pacing, low-level structures, byte-exact pixel or audio
expectations, sanitizer internals and build/lint/runner/packaging tooling
contracts. Black-box behaviour observable through the player CLI, process,
files, control socket, X display, UI workflow or generated media belongs in
`tests/pytest/` and runs through the locked uv environment and TAP launcher.
Never use a global pytest or let a test mutate `uv.lock`. Keep custom support
for isolated test profiles, displays, process cleanup and simulated output.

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
stderr before cleanup. Pytest failures keep TAP case paths, node IDs and
captured output; a provisioning failure is a test failure, never a skip. Use
local results and CI artifacts to retain failure history and distinguish
cancellations, timeouts and missing results.

A retry cannot erase a failure. Before taking an intermittent check out of
required PRs, assess whether the change caused it. Record the evidence,
owner, issue, expiry, remaining protection and local command. Keep the case
running overnight. Require reliable replacement coverage for critical
behaviour. An optional dependency skip has a different meaning and needs a
documented reason. Investigate nightly failures against the last good
revision and restore PR protection when coverage is missing.

## Measurement and delivery order

Use recorded measurements to judge whether a change improves verification.
The Meson build and test baseline and post-batch comparison are recorded in
[build-baseline.md](build-baseline.md), the [tzkp baseline](measurements/2027-01-01-tzkp-build-test-baseline.md)
and the [post-batch report](measurements/2027-01-01-tzkp-post-batch-build-test.md);
reproduce them with `tools/bench-meson.py` and `tools/bench-tzkp-workloads.py`.
Keep declared 2x thresholds and recorded skips visible when re-measuring.

For CI reliability, use GitHub Actions attempt and job timestamps for
comparable player revisions. Measure from the first workflow's creation to the
last required result, including queue time. Report queue time separately and
avoid adding concurrent job durations. Record first-attempt outcome, time to
green including retries, cancellations, sample size and newly discovered
nightly failures. Aim for zero unexplained failures, silent required skips
and routine retries. Reorder the next batch by time saved and reruns avoided.
