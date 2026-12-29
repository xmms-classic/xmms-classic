# Shutdown with work pending verification

Ticket: xmms-classic-krf.7.4 (Exit with work pending).

## Change

Normal player shutdown now runs one state machine on the GTK main loop.
`mainwin_quit_cb()` stops new work, quiesces and cancels queued control
commands, notifies clients in band, stops playback and plugin dialog work,
and schedules configuration, equalizer preset, playlist and visualizer host
shutdown. Each pending save and child reaches completion through main-loop
ticks and watches rather than blocking the GTK loop.

Configuration, equalizer preset and playlist writers finish their latest
pending snapshot in shutdown mode. A failed final attempt stays unresolved
with its last error retained. The shutdown error window reports all
unresolved saves, keeps Retry available and defaults to Exit Anyway so a
clean exit is still possible. The last valid files remain in place.

Visualizer hosts use one shared 250 ms escalation deadline during shutdown,
then force-reap any child that ignored SIGTERM. Synchronous shutdown remains
as the final bounded fallback. Tests add fault and delay hooks for the
backup and rename paths without changing production behavior.

## Local checks

Tested revision: `03c741f` on branch `krf-7.4-exit-pending`, merged with
`integration/xmms-classic-krf` tip `3448833` (merge `d165b8d`). Host
environment: Ubuntu 24.04, GCC, Meson 1.10.1, GTK 4, isolated
`tests/meson/run-test.sh` profiles, private displays and sockets.

| Check | Command | Result |
| --- | --- | --- |
| Focused shutdown, persistence, equalizer, visualizer, control and inventory tests | `just test test-config-persist test-config-persist-recovery test-eq-store-migration test-vis-host-early-exit test-vis-host-lifecycle test-vis-host-restore test-vis-host-toggle test-prefs-launch test-prefs-config test-plugin-dialog test-pluginenum test-equalizer-presets test-eq-preset-incomplete test-eq-winamp-codec test-eq-preset-groups test-cvr-default test-cvr-upgrade test-cmdline-local test-ctrlsocket test-ctrlserver test-ctrlserver-registry test-inventory` | Passed; `Ok: 22, Fail: 0, Skipped: 0` |
| Final changed shutdown and equalizer tests after lint fixes | `just test test-config-persist-recovery test-eq-store-migration test-vis-host-early-exit test-prefs-launch` | Passed; `Ok: 4, Fail: 0, Skipped: 0` |
| Shutdown, equalizer, visualizer, inventory and architecture tests after merging integration | `just test test-config-persist-recovery test-eq-store-migration test-vis-host-early-exit test-prefs-launch test-inventory test-architecture-guard` | Passed; `Ok: 6, Fail: 0, Skipped: 0` |
| Full focused set rerun after merging integration | Same 22-test command above | Passed; `Ok: 22, Fail: 0, Skipped: 0` |
| C lint and changed-code quality | `just lint` | Passed; Cppcheck 2.21.0 baseline and changed-code Meson/just formatting ok |
| Guard checks | `sh tools/ci-steps.sh file-length-guard`; `sh tools/ci-steps.sh comment-ratio-guard`; `sh tools/ci-steps.sh encoding-guard` | Passed |
| Change scope | `just checks-for-diff` | Reported player scope and recommended focused tests and `just lint` |

The focused run covers:

- failed writes, ordered asynchronous flushing, shutdown retry after failure
  and a delayed write while a main-loop timer still runs;
- clean graceful shutdown and restart in the real player without a hang;
- a failed final config save that keeps the last valid file, shows the
  recovery window and exits cleanly after Exit Anyway, then migrates on
  restart;
- shutdown during the first equalizer config backup, backup failure with
  the original preserved and retry recovering on restart;
- a delayed equalizer preset replacement and a failed replacement that keeps
  the last valid store until retry succeeds;
- visualizer host shutdown escalation while the main loop keeps ticking, and
  the existing early-exit, restore, toggle and lifecycle checks;
- plugin unload and work shutdown rejection through the existing plugin
  dialog and plugin enumeration checks.

Skipped local tools reported by `just lint`: `clang-format`, `clang-tidy`,
`shellcheck`, `shfmt` and `actionlint` are not installed on the host.
Pinned CI has not run for this branch.

## Risks

- Shutdown waits for pending disk writes to complete or fail; a permanently
  stuck filesystem operation still keeps the error-free shutdown view alive,
  although GTK remains responsive.
- The final plugin cleanup and control-socket join remain synchronous after
  draining, as the process is about to exit.
- Playlist save failures are reported in the shutdown window but playlist
  persistence does not use the configuration writer's backoff machinery.
