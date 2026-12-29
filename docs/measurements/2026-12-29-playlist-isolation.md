# Playlist and placement isolation verification

Ticket: xmms-classic-krf.8.1 (Separate saved playlists).

## Change

Session 0 keeps the existing `xmms.m3u` playlist, `[xmms]` configuration
section and `[coverviewerxp]` placement section. Secondary socket sessions
persist to `xmms.<session>.m3u`, `[xmms.session.<session>]` and
`[coverviewerxp.session.<session>]`, including playlist position and
player, playlist, equalizer and CoverViewerXP window placement. A secondary
instance that starts with the primary's default list cannot overwrite the
primary saved playlist on exit or save failure.

The isolated two-core launch fixture starts two cores in one disposable
settings directory with separate sockets, saves different lists, restarts in
both orders and reverses exit order. Placement checks cover both sessions.

## Local checks

Tested implementation commit: `951379c664eecc7ccc19c948d40faf66f8389749`,
branch `feat/krf-8-1-saved-playlists`, merged into
`integration/xmms-classic-krf`. Host environment: Ubuntu 24.04, GCC 15.3.0,
Meson 1.10.1, Ninja 1.13.2, GTK 4.24.1, Cppcheck 2.21.0, just 1.45.0. Tests
used the debug Meson profile and the isolated test runner profiles, displays
and sockets.

| Check | Command | Result |
| --- | --- | --- |
| Playlist persistence, isolated two-core launch, window geometry, sockets, CoverViewerXP lifecycle, layout and inventory | `just test test-playlist-model test-two-core-launch test-window-geometry test-ctrlsocket-address test-cvr-default test-cvr-upgrade test-window-layout test-inventory` | Passed; `Ok: 8, Fail: 0, Skipped: 0` |
| Related configuration and startup checks | `just test test-cmdline-launch test-prefs-launch test-prefs-config test-window-startup-e2e test-window-positions test-playlist-identity test-playlist-font-scale test-coverviewerxp test-cvr-settings-dialog test-cvr-close-lifecycle test-config-eq test-config-persist test-eq-store-migration` | Passed |
| C lint and changed-code quality | `just lint` | Passed; Cppcheck 2.21.0 baseline and changed-code Meson/just formatting ok |
| Guards | `sh tools/ci-steps.sh file-length-guard`; `sh tools/ci-steps.sh comment-ratio-guard`; `sh tools/ci-steps.sh encoding-guard`; `sh tools/ci-steps.sh architecture-page` | Passed |

The focused run covers separate playlist files for sessions 0 and 1, primary
playlist protection, restart after both exit orders, reversed launch order,
isolated save failure and separate window placement. Skipped local tools
reported by `just lint`: `clang-format`, `clang-tidy`, `shellcheck`, `shfmt`
and `actionlint` are not installed on the host. Pinned CI has not run for this
branch yet.

## Risks

- Session identity follows the control-socket session number. Restarting both
  processes in reversed launch order keeps session 0 on the primary files and
  session 1 on the secondary files rather than following process ancestry.
- Secondary sections duplicate placement keys under session-specific names, so
  tools reading only `[xmms]` or `[coverviewerxp]` see the primary placement.
