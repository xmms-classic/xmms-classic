# Final verification and closeout for xmms-classic-tzkp

Closeout for epic `xmms-classic-tzkp` and task `xmms-classic-tzkp.4.2`, after
`xmms-classic-tzkp.4.1` and the integrated phase work. This record is the
completion evidence for the epic; the parent session closes the Beads entries.
The final code, test and packaging revision is
`a12b0808168271289824e4abb674f94a19f3d84f`
(`fix(packaging): stage merged-usr and gcc base copyright notices`) on branch
`tzkp-4-2-final`. Documentation-only commits after it add this report and its
links.

Related records:

- Baseline: [2027-01-01-tzkp-build-test-baseline.md](2027-01-01-tzkp-build-test-baseline.md)
  and raw [2027-01-01-tzkp-baseline.json](2027-01-01-tzkp-baseline.json),
  [2027-01-01-tzkp-workloads.json](2027-01-01-tzkp-workloads.json).
- Post-batch: [2027-01-01-tzkp-post-batch-build-test.md](2027-01-01-tzkp-post-batch-build-test.md)
  and raw [2027-01-01-tzkp-post-batch-build.json](2027-01-01-tzkp-post-batch-build.json),
  [2027-01-01-tzkp-post-batch-workloads.json](2027-01-01-tzkp-post-batch-workloads.json).
- Final raw samples: [2027-01-01-tzkp-final-build.json](2027-01-01-tzkp-final-build.json)
  and [2027-01-01-tzkp-final-workloads.json](2027-01-01-tzkp-final-workloads.json).
- Policy and classification: [TESTING.md](../TESTING.md),
  [testing-strategy.md](../testing-strategy.md),
  [test-classification.md](../test-classification.md),
  [test-classification.json](../test-classification.json) and
  [build-baseline.md](../build-baseline.md).
- Rollback notes: [TESTING.md](../TESTING.md#rollback-for-on-demand-builds-and-pytest)
  and [build-baseline.md](../build-baseline.md#final-verification-and-rollback).

## Environment and provisioning state

| Item | Value |
| --- | --- |
| Host | Ryzen-3600, Ubuntu 26.10, x86-64 |
| CPU / memory | AMD Ryzen 5 3600, 12 logical CPUs / 31,734,200 KiB |
| Compiler | gcc 15.3.0 (Ubuntu 15.3.0-4ubuntu1); clang not installed |
| Meson / Ninja / just | 1.10.1 / 1.13.2 / 1.45.0 |
| uv / pytest | uv 0.13.10 / locked pytest 8.4.2 from `uv.lock` |
| Cppcheck | host 2.21.0; pinned image `ghcr.io/xmms-classic/xmms-classic/ci-noble@sha256:7dc77834c54234b00e33c7ae78ce3d486748527ca25d9c6e8023c8526a96ad15` provides 2.13.0 |
| uv cache | warm offline cache at `/tmp/opencode/uvprov-integration` |
| Worktree pytest environment | `.venv` provisioned offline from the warm cache; `tools/provision-pytest-env.sh --check` and `uv lock --check` pass |
| Missing optional tools | `clang-format`, `clang-tidy`, `shellcheck`, `shfmt`, `actionlint`, `ccache`; optional MikMod development files |

The worktree `.venv` was already provisioned and synced offline; the archive
run provisioned a fresh locked environment offline into
`/tmp/xmms-source-verify.../venv`, outside the extracted source tree.

## Local verification matrix

All commands ran on the host against the closeout tree; the final preflight
ran on `a12b0808` with the final docs present in the worktree.

| Check | Command | Result | Time |
| --- | --- | --- | --- |
| Final preflight | `just preflight` (with `UV_CACHE_DIR` warm) | Passed, exit 0, 63 selected tests (35 PR core, 18 `audio-fast`, 10 packaging), 847 required TAP cases, 0 documented optional skips; quarantine `test-scale-seams` failure reported separately as non-blocking | 368.02s (profile elapsed 368s) |
| Smoke | `just smoke` | Passed, exit 0, `Ok: 11, Fail: 0, Skipped: 0` | 21.74s cold warmup; 3.222s median warm in workloads |
| Required pytest CLI | `just test test-pytest-cli-cases` | Passed, exit 0, `Ok: 1, Fail: 0` | 2.14s |
| Launch and remote enqueue | `just test test-bare-launch test-pytest-enqueue-cases` | Passed, exit 0, `Ok: 2, Fail: 0` | 11.56s |
| Known blocker tests | `just test test-prefs-save-local test-output-pacing` | Passed, exit 0, `Ok: 2, Fail: 0`; `test-output-pacing` required cases run on the simulated output fixture | 9.94s |
| Focused Python suite | `just test test-pytest-env-guard test-pytest-tap-mapping test-pytest-wiring test-pytest-sample-cases` | Passed, exit 0, `Ok: 4, Fail: 0` | 3.00s |
| Focused C suite | `just test test-xentry test-ctrlproto test-eq-state test-cmdline-launch` | Passed, exit 0, `Ok: 4, Fail: 0` | 5.53s |
| Packaging contract tests | `just test test-package-ffaudio test-package-commands test-package-gate test-package-prereqs test-package-recipes` | Passed, exit 0, `Ok: 5, Fail: 0` | warm focused run |
| Source archive contract | `sh tests/test-source-archive.sh .` | Passed, exit 0, including offline provisioning and preserved archive testlog fixtures | 20s class |
| Nightly report fixtures | `sh tests/test-nightly-report.sh .` and `sh tests/test-nightly-workflow.sh .` | Passed, exit 0, `ok` for healthy, missing, failed, skipped, duplicate, collection-error, teardown, moved-case and pytest-case fixtures | 1.3s / 2.9s |
| Inventory validation | `sh tests/test-inventory.sh . build/debug` and `python3 tools/check-test-inventory.py --meson-build-dir build/debug` | Passed, exit 0, `inventory: 235 expected tests match Meson build build/debug` | 0.06s / 0.04s |
| Classification join | `meson introspect --tests build/debug` joined to `docs/test-classification.json` and expected inventory | Passed: 235 registered, 235 classified, 235 inventoried; native 196, pytest 39, split 0 | python3, no uv/pytest |
| Quarantine metadata | `sh tools/meson-test-selection.sh --check-quarantine` | Passed, 2 active dated quarantines (`test-first-drag-e2e`, `test-scale-seams`), 0 restored | 0.03s |
| Static guards | `sh tools/ci-steps.sh encoding-guard`, `comment-ratio-guard`, `file-length-guard`, `architecture-guard` | Passed, exit 0 | 4s / 8s / 7s / 3s |
| Host lint | `just lint` | Passed, exit 0, Cppcheck 2.21.0 baseline, Meson and Just formatting; optional tools skipped | 35.96s |
| Pinned lint | `just pinned lint` | Passed, exit 0, Cppcheck 2.13.0 in the pinned image and suppression checks | 49.06s |
| Diff scope | `just checks-for-diff origin/integration/xmms-classic-tzkp` | Passed, exit 0, player scope with affected areas window audio plugins packaging ci build; recommended focused, lint, pinned lint and guards | 0.18s plus final docs check |
| Full suite | `sh tools/ci-steps.sh meson-setup build/ci && sh tools/ci-steps.sh meson-build build/ci && sh tools/ci-steps.sh meson-test build/ci full` (`gcc`, `debugoptimized`, ffaudio enabled) | Setup 3s, build 17s, tests 905s (`Ok: 234`, `Fail: 1`, known quarantine `test-scale-seams`); total 925.89s. The benchmark full-suite run on `a12b0808` repeated `Ok: 234`, `Fail: 1`. | 925.89s total |
| Offline source archive (PR selection) | `XMMS_ARCHIVE_TEST_SELECTION=pr sh tools/source-archive.sh dist` | Passed, exit 0; setup, build, staged install, cleanup and source-integrity verification passed | 27.75s |
| Offline source archive (full) | `sh tools/source-archive.sh dist` with warm `UV_CACHE_DIR` | Offline provisioning and all 234 non-quarantine tests passed; exit 1 only because the known quarantine `test-scale-seams` failed in the extracted build (`Ok: 234`, `Fail: 1`). Preserved `build/archive-verification-logs/20270101T202435Z-553297/meson-logs/testlog.json` with pytest cases. | 930.21s |
| Default build audit | `just clean debug && just build debug` | Passed, exit 0; 395 compile objects, 0 link edges, 0 files in `build/debug/tests`, 169 test targets all non-default in Meson introspection | 17.92s |
| Default run audit | `xvfb-run -a just run --version` and headless `xvfb-run -a timeout 8 just run` | `--version` exited 0 with `xmms-classic 0.2.0`; headless launch stayed alive until timeout (124), no test artifacts created | warm |
| Missing/stale uv controls | `PATH=/usr/bin:/bin sh tools/provision-pytest-env.sh --check`; missing directory and tampered-stamp checks; `tap_runner.py` against stale stamp | All refused with actionable errors and exit 1, including `uv is not installed`, `no pytest environment`, `stale against uv.lock`; no global pytest fallback | quick |
| Debian package (no checks) | `DEB_BUILD_OPTIONS=nocheck just package deb` | Passed, exit 0; built runtime and development `.deb` artifacts, lintian and staged package smoke checks passed; payload audit passed and package lists contain no uv, pytest, venv or worktree environment | 91.48s |
| AppImage | `just package appimage` | Passed, exit 0; check-appimage and package audit status `passed`; no uv, pytest, venv or worktree content | 101.60s |
| Snap | `just package snap` | Passed, exit 0; check-snap and package audit status `passed`; no uv, pytest, venv or worktree content. Snapcraft emitted classic/gpu/unused-library linter advisories, not errors. | 421.10s |

Final package audit reports (all `schema: xmms-package-audit-v1`, `status:
passed`, `errors: []`): `dist/reports/deb-report.json`,
`dist/reports/appimage-report.json`, `dist/reports/snap-report.json`.
The Debian runtime package `Depends` lists distribution libraries and runtime
resources only; `dpkg-deb -c` found no uv, pytest, venv or worktree entries.
AppImage extraction contained only MIME XML names mentioning Python, no Python
runtime, uv, pytest or venv. Snap squashfs extraction contained no matching
entries.

## Skips and environment blockers

| Tool or check | Outcome | Reason and coverage impact |
| --- | --- | --- |
| `clang` build/Clang full matrix | Not run locally | `clang` is not installed on the host. Local evidence is GCC 15.3 only; pinned CI dual-build and nightly Clang remain the Clang coverage and this local report is not full CI coverage. Install `clang` to cover locally. |
| `clang-format`, `clang-tidy`, `shellcheck`, `shfmt`, `actionlint` | Skipped optional lint tools | Not installed on the host; `just lint` and preflight report this explicitly while mandatory Cppcheck and formatting checks pass. Install hints are in `just doctor` or the tool documentation. |
| `ccache` scenarios | Recorded skip | `ccache` is not installed; both benchmark JSON files record the skip. |
| Debian package build with checks | Blocked, exit 2 | `just package deb` runs `dh_auto_test` in the pinned `ci-noble` image with `--network=none`; the image has no `uv`, so pytest provisioning and uv-dependent contract tests fail (50 failed, 1 skipped, 184 passed). The reproducible package build command with `DEB_BUILD_OPTIONS=nocheck` (the packaging rehearsal setting) passed and all package audits passed. This is an environment blocker, not a weakened check. |
| `test-scale-seams` in full/archive runs | Known quarantined host failure | Case `/scale/seams/hidden/cover/without/track/rejoins` fails with the recorded hostile X11/DRI3 host behavior on this machine. It is an active quarantine `xmms-classic-9fbp.9` (expires 2027-01-13) and is reported separately in PR/preflight; full suite and archive report `Ok: 234, Fail: 1`. The full archive run still proves offline uv/pytest provisioning and preserves the test log; PR archive selection proved cleanup and source integrity. |
| Pinned CI workflow evidence | Unknown, not claimed | No GitHub Actions run or job logs were collected for this closeout; the parent PR pipeline remains the pinned CI evidence. The local pinned lint used the image digest above. |

## Defects found and fixed during closeout

1. Removed the retired `.3.7` test helpers left behind after scenarios moved to
   pytest: `tests/resize-snap-fixture.c`, `tests/resize-snap-fixture.h`,
   `tests/test-x11-obstacle.h` and `tests/window-regression-support.h`, and
   removed deleted-driver paths from active pytest docstrings and helper
   comments.
2. Fixed the nightly report fixture's stale moved-case path from the retired
   C case name to `/first/drag/e2e/stationary/press/scales`, restoring the
   pytest-case nightly fixture pass.
3. Fixed offline source archive verification: `tools/source-archive.sh` set
   `XMMS_PYTEST_VENV_DIR` only for the provisioning command and then exported
   an unset variable, so parallel tests provisioned `.venv` inside the
   extracted tree and raced. The path is now assigned and exported before
   provisioning. Worktree-only profile launch cases now skip with the
   documented reason `source is not a Git worktree` in non-Git extractions,
   with matching `allowed_case_skips` inventory entries, mirroring the existing
   profile-coexistence contract. `tests/test-source-archive.sh` guards both
   behaviors.
4. Fixed package copyright staging and audit lookup for merged-usr library
   paths and Ubuntu GCC runtime ELF notes: `tools/build-appimage.sh` resolves
   `/lib` to `/usr/lib` and stages source-package notices, and
   `tools/package-audit.py` accepts the installed `gcc-N-base` notice for a
   `gcc-N` ELF note. `tests/test-package-ffaudio.sh` guards both rules.
   AppImage and Snap package audits now pass with complete notices.

## Final measurements against .1.1 and .2.5

Benchmark drivers ran at revision `a12b0808` on clean `git archive`
extractions with the same host class and commands as
[build-baseline.md](../build-baseline.md). Raw samples are in the final JSON
files linked above.

### Native build scenarios

Medians of three repetitions, wall seconds; ccache skipped.

| Scenario | Baseline (.1.1) | Post-batch (.2.5) | Final (.4.2) | Final vs baseline |
| --- | ---: | ---: | ---: | ---: |
| `meson setup` configure | 3.469 | 3.469 | 3.470 | 1.00x |
| Clean default build (`-j6`) | 83.686 | 22.564 | 22.360 | 0.27x |
| No-change rebuild | 0.314 | 0.314 | 0.314 | 1.00x |
| `libxmms/xentry.c` rebuild | 0.865 | 0.765 | 0.815 | 0.94x |
| `Input/tonegen/tonegen.c` rebuild | 0.715 | 0.715 | 0.715 | 1.00x |
| `xmms/xmms.h` rebuild | 19.605 | 8.581 | 8.531 | 0.44x |
| Focused `tests/test-xentry` compile | 0.414 | 0.815 | 0.815 | 1.97x |
| Focused `tests/test-xentry` run | 0.032 | 0.032 | 0.032 | 1.00x |

### Recipe, selection and full-suite workloads

| Workload | Baseline (.1.1) | Post-batch (.2.5) | Final (.4.2) | Threshold | Status |
| --- | ---: | ---: | ---: | ---: | --- |
| `just test test-xentry` warm recipe, median of 5 | 1.766 | 2.117 | 2.167 | 3.6 s | Pass |
| `just smoke` warm, median of 3 | 1.818 | 2.220 | 3.222 | 3.7 s | Pass |
| Preflight PR selection (`pr --no-rebuild`), median of 3 | 243.936 | 231.637 | 232.566 | 490 s | Pass |
| Full suite setup | 3.669 | 3.570 | 3.569 | n/a | Pass |
| Full suite `just build debug` | 83.137 | 17.900 | 18.303 | n/a | Pass |
| Full suite `meson test` | 888.232 | 899.347 | 901.752 | n/a | Pass |
| Full suite total (setup + build + test) | 975.038 | 920.817 | 923.624 | n/a | Pass |

Focused cold from an empty worktree was 20.204s final versus 21.162s
post-batch and 66.350s baseline. Final edit deltas were source 3.119s,
header 9.883s, test 9.983s, plugin 3.019s and fixture 2.568s, compared with
post-batch 3.019s, 9.632s, 9.533s, 2.919s and 2.518s. Two concurrent cold
worktree builds finished in 18.421s and 36.878s with a 19s queue wait, and
two concurrent distinct-edit builds in 1.708s and 0.804s. All declared 2x
thresholds pass and the warm goals remain met. The smoke median is about 1s
above the post-batch median but still below the declared 3.7s threshold; no
build or verification regression is shown.

The final full-suite run registers 235 tests and 1927 cases: 234 pass and the
known quarantine `test-scale-seams` fails on this host. The 169 test targets
remain non-default and default builds produce 395 compile objects with zero
test artifacts, matching the post-batch structure.

## Epic closeout

- Epic `xmms-classic-tzkp` is implemented on
  `integration/xmms-classic-tzkp` by the integrated phase tasks, including
  `.1.1` baseline, `.2.5` post-batch measurement, `.3.7` migration and `.4.1`
  documentation and policy.
- This task `xmms-classic-tzkp.4.2` supplied the final verification matrix,
  retired-helper cleanup, inventory/classification consistency and packaging
  audit fixes above. The parent session owns the Beads closeout comments and
  epic close.
- Rollback procedures and epic closeout links are recorded in
  [TESTING.md](../TESTING.md#rollback-for-on-demand-builds-and-pytest),
  [build-baseline.md](../build-baseline.md#final-verification-and-rollback)
  and this report.
