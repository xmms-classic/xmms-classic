# Visualizer shutdown verification

Ticket: xmms-classic-krf.11.3 (Stop visualizers without blocking GTK).

## Change

Disabling a vis host plugin now sends `SIGTERM` and returns. The child watch
reaps the process, and a 250 ms escalation timeout sends `SIGKILL` only when
the host has not exited. Stopping children are removed from the enabled set
and persisted immediately, while their late exits stay silent. A rapid
re-enable starts a fresh host; the old child's exit cannot clear it.

Core exit keeps the final fallback: signal every active and stopping child,
wait once against one shared 250 ms deadline, then `SIGKILL` and reap what
remains before the process exits.

## Local checks

Tested revision: `fcc96f72274f5f174f7048ee142b4123a64f4c22`, branch
`feat/krf-11-3-vis-shutdown`, based on `f9b103c5e1c8746be521a213f920066bc1986d62`
(`integration/xmms-classic-krf`). Host environment: Ubuntu 24.04 kernel
Linux 7.3.0-23-generic, GCC 15.3.0, Meson 1.10.1, Ninja 1.13.2, GTK 4.24.1,
Cppcheck 2.21.0, just 1.45.0. Tests used the debug Meson profile and the
isolated test runner profiles, displays and sockets provided by
`tests/meson/run-test.sh`.

| Check | Command | Result |
| --- | --- | --- |
| Vis host lifecycle, early exit, restore, toggle and test inventory | `just test test-vis-host-early-exit test-vis-host-lifecycle test-vis-host-restore test-vis-host-toggle test-inventory` | Passed; `Ok: 5, Fail: 0, Skipped: 0` |
| C lint and changed-code quality | `just lint` | Passed; Cppcheck 2.21.0 baseline and changed-code Meson/just formatting ok |
| Guard checks | `sh tools/ci-steps.sh file-length-guard`; `sh tools/ci-steps.sh comment-ratio-guard`; `sh tools/ci-steps.sh encoding-guard` | Passed |

The focused run covers a stubborn child where disable returns before the
grace and the main loop keeps ticking until timeout escalation reaps it, a
rapid disable and re-enable with the late exit ignored, early exit before the
child watch runs, silent restore and shutdown, and shutdown of mixed active
and stopping stubborn children under one shared bounded wait. The toggle test
also runs the real `xmms-vis` host on a throwaway Xvfb display.

Skipped local tools reported by `just lint`: `clang-format`, `clang-tidy`,
`shellcheck`, `shfmt` and `actionlint` are not installed on the host. Those
checks are not covered locally. Pinned CI has not run for this branch yet.

## Risks

- Per-host escalation runs on the GLib main context, so a stalled main loop
  delays `SIGKILL`; the core exit path still has its own bounded wait and
  forced reap.
- Core exit remains a synchronous bounded fallback of up to the 250 ms grace
  before force-reaping, because the process is about to leave the main loop.
