# Preferences presentation verification

Ticket: xmms-classic-krf.5.5 (Present the right window).

## Change

Registered in-band Preferences helpers receive v2 event frames for page
selection and presentation over their retained registration socket, and an
orderly shutdown event when the core exits. Concurrent launch requests
coalesce while a spawn is pending; a later helper launch presents the existing
window instead of starting a duplicate. Legacy clients without the `inband`
capability keep the `SIGUSR1` Show All fallback. New helpers retry plain
registration against older cores. Registration is published to the registry
only after its status reply is queued, so a presentation frame cannot precede
the registration reply on the hold socket.

## Local checks

Tested implementation commit: `cff6d2d`, branch
`feat/krf-5-5-present-right-window`, merged into
`integration/xmms-classic-krf`. Host environment: Ubuntu 24.04, GCC 15.3.0,
Meson 1.10.1, Ninja 1.13.2, GTK 4.24.1, Cppcheck 2.21.0, just 1.45.0. Tests
used the debug Meson profile and the isolated test runner profiles, displays
and sockets.

| Check | Command | Result |
| --- | --- | --- |
| Preferences launch presentation and control registry | `just test test-ctrlserver-registry test-prefs-launch` | Passed; `Ok: 2, Fail: 0, Skipped: 0` |
| Related control client and Preferences checks | `just test test-ctrlserver test-prefsclient test-ctrlsocket-address` | Passed |
| Preferences reload and config checks | `just test test-prefs-general-reload test-prefs-config` | Passed; `Ok: 4, Fail: 0, Skipped: 0` |
| Test inventory | `sh tests/test-inventory.sh . build/debug` | 200 expected tests matched |
| C lint and changed-code quality | `just lint` | Passed; Cppcheck 2.21.0 baseline and changed-code Meson/just formatting ok |
| Guards | `sh tools/ci-steps.sh file-length-guard`; `sh tools/ci-steps.sh comment-ratio-guard`; `sh tools/ci-steps.sh encoding-guard` | Passed |

The focused run covers reopening Preferences, About and Visualization on the
requested page without a duplicate process, second-launch presentation,
orderly close and shutdown, concurrent launch coalescing, in-band Show All,
legacy `SIGUSR1` Show All fallback, capability registration and plain
registration fallback. Skipped local tools reported by `just lint`:
`clang-format`, `clang-tidy`, `shellcheck`, `shfmt` and `actionlint` are not
installed on the host. Pinned CI has not run for this branch yet.

## Risks

- Launch coalescing waits for the helper registration poll on the GLib main
  context with a ten-second timeout; a helper that registers and then stalls
  can still delay page presentation until its registration completes.
- In-band presentation and shutdown events extend the v2 event frame set
  additively; older cores and helpers fall back to plain registration and
  `SIGUSR1`.
