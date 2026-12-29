# Architecture CI enforcement verification

Ticket: xmms-classic-krf.13.1 (Enforce architecture rules in CI), plus
related review fixes for xmms-classic-krf.7.4.

## Change

The architecture guard strips comments, literals and `#if 0` disabled
preprocessor regions before checking self-IPC, blocked GUI calls, callback
context and named queue capacity contracts. Queue checks now use the same
`strip_source()` path as `check_file()`, so commented-out or disabled queue
constants and admission checks fail instead of passing on dead text.

The reviewed exception list replaces the `xmms/cmdline_actions.c` wildcard
with exact reviewed `xmms_remote_*` call and caller pairs, and describes the
config writer flush exception as an explicit shutdown/teardown flush. The
main-thread config write hook was removed from `xmms/main.c`; plugin and
legacy config reads/writes no longer block the GTK loop waiting for the async
writer. Configuration persistence still merges independent changes against
the loaded baseline.

Required tests no longer use wall-clock duration thresholds or fixed sleeps to
sequence UI and shutdown races: shutdown tests use timer-ordering and trace
events, and the keyboard focus test polls `XGetInputFocus` with a bounded
wait.

## Environment

Tested base: `d2705cb39173cefd5b2d02499d095aa439682350` on branch
`krf-review-fix-standards` (working tree changes over that base).

Host: Ubuntu 24.04, Linux 7.3.0-23-generic x86_64, GCC 15.3.0, Meson 1.10.1,
Just 1.45.0, Python 3.14.8, GTK 4. Focused Meson tests ran through the shared
scheduler and isolated `tests/meson/run-test.sh` with private profiles,
displays and sockets.

## Focused commands and results

| Check | Command | Result |
| --- | --- | --- |
| Architecture guard fixtures | `python3 tests/test-architecture-guard.py -v` | Passed: 5 tests, including repository exceptions and queue fixtures |
| Repository guard | `python3 tools/check-architecture.py` | Passed: 666 files checked, 59 documented exceptions |
| CI guard step | `sh tools/ci-steps.sh architecture-guard` | Passed; internal fixture run 5 tests OK |
| File length guard | `sh tools/ci-steps.sh file-length-guard` | Passed |
| Comment ratio guard | `sh tools/ci-steps.sh comment-ratio-guard` | Passed |
| Encoding guard | `sh tools/ci-steps.sh encoding-guard` | Passed |
| Required focused tests | `just test test-architecture-guard test-config-persist-recovery test-eq-store-migration test-vis-host-early-exit test-prefs-launch test-vis-host-lifecycle test-inventory` | Passed: `Ok: 7, Fail: 0, Skipped: 0` |
| Related control, config and visualizer tests | `just test test-config-persist test-vis-host-toggle test-vis-host-restore test-ctrlserver test-ctrlsocket test-cvr-default test-config-sync` | Passed: `Ok: 7, Fail: 0, Skipped: 0` |
| C lint and changed-code quality | `just lint` | Passed: Cppcheck 2.21.0 baseline via `tools/run-c-lint.sh`; Meson and Just formatting ok; optional clang-format, clang-tidy, shellcheck, shfmt and actionlint not installed |
| Change scope | `just checks-for-diff` | Reported player scope and recommended the focused architecture, config, equalizer and inventory tests plus `just lint` |

## Guard contract evidence

The guard fixtures prove the deterministic failure classes without timing
thresholds:

- self-IPC inside a comment or `#if 0` region is ignored;
- queue capacity and admission code that is commented out fails with
  `queue-capacity`;
- queue capacity or admission code inside `#if 0` fails with
  `queue-capacity`;
- an admission check re-enabled in the `#else` branch of `#if 0` passes;
- the unchanged valid work-pool and control-outbox fixtures pass;
- stale reviewed exceptions fail.

## Risks and follow-ups

`config_persist_writer_flush()` still performs a synchronous condition wait
in the explicit flush API used by shutdown and teardown paths. Removing the
main-window write hook removes the ordinary plugin/preferences file-write
caller from the GTK thread, but non-shutdown equalizer preset load/free paths
and `sm_save_yourself` in `xmms/sm.c` outside this change's ownership can
still call the explicit flush API. Making that API asynchronous or moving
those callers off the GTK thread needs coordinated changes in
`xmms/config_persist.*`, preset-store code and session-manager save code.
