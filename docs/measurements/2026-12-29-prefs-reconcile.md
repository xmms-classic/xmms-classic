# Preferences Apply reconciliation verification

Ticket: xmms-classic-krf.6.4 (Resolve interrupted Apply).

## Tested revision

Tested revision: `c0957e2ff280b89ff1131f7819154c8919003f1e` on branch
`fix/krf-review-prefs`, based on `1a72384`.

Host environment: Ubuntu 26.10, Linux 7.3.0-23-generic, GCC 15.3.0,
Meson 1.10.1, Ninja 1.13.2, GTK 4.24.1, Cppcheck 2.21.0. GUI tests used the
isolated Xvfb display, temporary HOME/TMPDIR and control socket provided by
`tests/meson/run-test.sh`.

## Local checks

| Check | Command | Result |
| --- | --- | --- |
| Focused client, save, launch and inventory checks | `just test --verbose test-prefsclient test-prefsclient-baseline test-prefs-save-local test-prefs-save-trace test-prefs-launch test-inventory` | Passed, 6 of 6 tests. `test-prefsclient` ran 41 cases, including truncated reply body, mixed outcome, cancel before acceptance and reconnect pending; `test-prefs-save-local` ran 19 cases including truncated body and dropped connection; `test-prefs-launch` ran 7 cases including `/prefslaunch/interrupted-apply-reconcile` |
| Live preset settings regression | `just test --verbose test-prefs-preset-live` | Passed, 1 of 1 test |
| C lint and changed-code quality | `just lint` | Passed Cppcheck 2.21.0, Meson 1.10.1 changed-code formatting and Justfile formatting |
| Text, comment ratio and file length guards | `sh tools/ci-steps.sh encoding-guard`, `sh tools/ci-steps.sh comment-ratio-guard`, `sh tools/ci-steps.sh file-length-guard` | Passed |
| Changed-path scope check | `just checks-for-diff` | Passed; reported player scope and the matching local test and lint suggestions |

## Skipped local tools

| Tool | Reason | Install hint |
| --- | --- | --- |
| `clang-format` | Not installed on host | `sudo apt install clang-format` |
| `clang-tidy` | Not installed on host | `sudo apt install clang-tidy` |
| `shellcheck` | Not installed on host | `sudo apt install shellcheck` |
| `shfmt` | Not installed on host | `sudo apt install shfmt` |
| `actionlint` | Not installed on host | Install from https://github.com/rhysd/actionlint/releases |

These optional tools were skipped by `just lint`, so local coverage is not
complete CI coverage.

## Pinned CI

Not run for this branch. No workflow run, image digest or job result is
recorded.

## Risks

- Reconciliation only reads back batches whose edits share one section and
  have unique keys. Other batches, including multi-section or duplicate-key
  batches, report `PREFS_CLIENT_ERROR_UNCERTAIN` without changing baselines;
  this limitation is recorded in `docs/architecture/external-control.md`.
- Shutdown waits for pending Apply and reconciliation requests up to twice the
  client timeout plus 500 ms. If the core stays unreachable after that bound,
  the process exits without completing reconciliation.
- The launched interrupted-Apply test uses XTest clicks at the current
  Preferences layout coordinates and short UI settle sleeps. A layout or theme
  change may require updating those coordinates.
