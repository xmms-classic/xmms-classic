# Verification batch evidence (xmms-classic-9fbp)

Integration branch evidence for batch one and the follow-up tooling tickets,
collected on 2026-12-30 and 2026-12-31. Pinned CI timings for the integrated
branch remain unknown until the batch PR workflow runs; local timings are
host observations, not CI replacements.

## Archive separation (xmms-classic-9fbp.1)

Baseline: PR 354 job `163236298864` (`Offline archive (ubuntu-24.04)`), head
`f237e5118b18c99db17bab19133d78b4ae710a1f`.

- Job wall time 11:36:00Z to 11:50:17Z = 14m17s; verification step 11:37:06Z
  to 11:50:15Z = 13m09s. Archive creation plus configure took about 8s, build
  about 2m30s, then player tests consumed about 10m33s before the drag
  assertion failed.
- After separation, host PR mode (`XMMS_ARCHIVE_TEST_SELECTION=pr sh
  tools/source-archive.sh dist <TMPDIR>/xmms-pr-archive.tar.gz`) completed in
  97s with 6 build jobs: packaging-only checks, staged install verification,
  cleanup/source-integrity verification and archive/checksum verification.
- `tests/test-source-archive.sh` and `tests/test-dual-ci.sh` prove a clean
  staged install passes, missing resources and bad staged versions fail the
  required summary, and an unrelated drag assertion is ignored by PR archive
  verification while still failing its selected player check. Full extraction
  verification remains the default for `just dist`, nightly and release.

## Local and CI duplicate checks (xmms-classic-9fbp.5)

- `just check`: before 4 steps and 2 Meson test invocations (13 executions:
  3 focused plus 10 smoke); after 3 steps (build, lint, 10-test smoke) in
  2.60s warm.
- Pinned C lint: before two Cppcheck 2.13.0 scans, measured 2m5.1s in the
  pinned image; after one unsuppressed scan feeding both the new-diagnostic
  and stale-suppression checks, measured 1m2.9s.
- `ci.yml`: removed the duplicate Meson smoke/fast-audio job; FFmpeg 6.1/8
  enabled checks, minimal-feature build and the FFmpeg 6.1 incremental rebuild
  remain. PR smoke and strict audio-fast coverage stay in release gates.
- Remaining apparent duplicates are intentional: FFmpeg 6.1 and 8 validate
  distinct version floors; nightly/archive full runs validate extracted
  Git-free sources; `test-c-lint` remains in full/nightly/archive contract
  coverage while the dedicated pinned worker runs the authoritative scan.
- Pinned CI job duration and merge-eligibility time after the change are
  unknown until CI runs on the batch PR.

## Change classification timings (xmms-classic-9fbp.7)

Fixture repository, 12 runs median on the host:

- Docs `check-scope.sh`: 22.67ms before, 31.26ms after; still docs-only.
- Player `check-scope.sh`: 180.30ms before, 234.01ms after; output grows from
  8 to 95 lines to show areas, reasons, selection plan and deferred coverage.
- Classifier alone: docs 1.19ms to 1.38ms; player 1.12ms to 1.40ms.
- Contract fixtures cover each area, mixtures, renames, deletions, untracked
  and unknown paths, empty input, unavailable bases and the conservative
  player fallback. CI timings for player and docs changes remain unknown until
  the batch PR runs.

## Shared test compilation (xmms-classic-9fbp.14)

Isolated temp build dirs, GCC 15.3.0, Meson 1.10.1, Ninja 1.13.2, 12-core
host, `-j6`, debugoptimized, AAC and ffaudio enabled, gtk-mcp disabled:

| Metric | Before | After |
| --- | ---: | ---: |
| Compile objects | 1843 | 1652 (-191, -10.4%) |
| Clean build | 163.16s | 143.42s (-19.74s, -12.1%) |
| No-op incremental compile | 0.96s | 0.42s |
| Touch `tests/test-menu-popup.c` | 3.17s | 1.28s |
| Touch `xmms/window_recovery.c` | 2.58s | 1.02s |

Duplicate source counts fell (for example `ctrlproto.c` 36 to 20,
`xmmsctrl.c` 27 to 14, `configfile.c` 33 to 20, `control_server.c` 7 to 2).
Affected tests passed under enabled debugoptimized, default debug and minimal
configurations, and `-Dwerror=true` compiled all 24 affected targets cleanly.

## Tooling simplification (xmms-classic-9fbp.15)

- Seven core tooling files: 10,880 lines / 307,187 bytes before; 10,882 lines
  / 307,273 bytes after. `tests/meson.build` 6528 to 6483 lines,
  `tests/meson/run-test.sh` 707 to 704 lines, `tools/meson-test-selection.sh`
  1308 to 1358 lines for registration validation.
- Test registrations pass commands directly to `run-test.sh` (optional `--`
  retained), long timeout tiers are defined once, and selection reports derive
  suite membership from Meson registrations while inventory suites remain an
  independent expectation checked for mismatch.
- `Justfile`, `tools/dev-just.sh`, `tools/dev-ci.sh` and `tools/ci-steps.sh`
  are unchanged; Just remains a thin shim. Process-tree, timeout, Xvfb and
  profile-isolation tests pass, including leak and watchdog recovery cases.
- No language migration was attempted.

## Retention review and residual gaps (xmms-classic-9fbp.13)

- Removed the exact duplicate `test-window-recovery-e2e-representative` alias
  (saving 6.17s per full run) and the duplicate
  `/dock-resnap/autoscaled-start-is-flush` case (7.16s to 6.14s). Kept tests
  with distinct failure modes as documented in
  `2026-12-31-test-retention-review.md`.
- Full registered tests are 225 with 171 deferred from PR and 7 remaining
  representative case sets. The remaining `<source>-representative` aliases
  still run redundantly in full/nightly because full selection executes all
  registered tests; measured duplicate cost is about 78.8s per full run.
  Excluding a `representative` suite from full/nightly needs coordinated
  changes in `tools/nightly-report.py`, `tools/meson-test-selection.sh` and
  their contract tests. It is deferred to the next batch so this batch keeps
  exact PR/full equivalence and a small rollback surface.
- `test-first-drag-e2e` and `test-scale-seams` remain the two active dated
  quarantine entries through 2027-01-13 UTC. `test-enlarge-wm-layout` and
  `test-scale-layout-restart` were removed from quarantine and restored to
  required PR coverage after their verified fixes and regressions.

## Rollback

Each ticket's measurement report records its own rollback. At batch level,
reverting the batch commits restores the PR #358/#355 state; no release,
schema, plugin ABI or configuration format migration is introduced.
