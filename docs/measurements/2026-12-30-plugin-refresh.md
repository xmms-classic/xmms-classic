# Plugin refresh verification

Ticket: xmms-classic-krf.6.2 (Refresh plugin changes).

## Change

Preferences follows enabled, selected, active and failed plugin state through the
revisioned v2 plugin-state subscription after the initial plugin load. It updates
entry flags in place, refreshes visible pages without refetching plugin lists,
preserves pending uncommitted dropdown selection, and follows clean external
output selection changes. Revision gaps and reconnects resynchronize from a fresh
snapshot; legacy and unsupported cores keep polling.

The player core remains the owner of vis client lifetime. Its plugin state
publication now also runs when playback activation moves the active output and
when the active output reports a failure, so subscribed Preferences pages do not
show stale pending or failure status. The reactor enforces the negotiated
plugin-state capability for snapshots and plugin subscription interests and
rejects plugin-state snapshots over v1. Plugin-watch dispatch keeps edge-triggered
mode transitions when state snapshots overflow its bounded queue.

ADR 0007 and the architecture docs record the replacement of normal plugin-page
polling.

## Local checks

Tested revision: `78ca47272ba50d6a402af225dc7447f2a118cde2` on branch
`integration/xmms-classic-krf`. Host: Ubuntu 24.04, GCC, Meson 1.10.1, GTK 4,
isolated test-runner profiles, private displays and sockets.

| Check | Command | Result |
| --- | --- | --- |
| Focused plugin, control, preferences and wmxmms tests | `just test test-ctrlproto test-ctrlserver-registry test-prefs-plugin-watch test-prefs-general-reload test-prefplugin-poll test-vis-host-toggle test-prefplugin test-output-core test-ffaudio-playlist test-wmxmms-async test-wmxmms-dock test-inventory test-architecture-guard` | Passed; `Ok: 13, Fail: 0, Skipped: 0` |
| C lint and changed-code quality | `just lint` | Passed; Cppcheck 2.21.0 baseline passed; Meson and Justfile formatting ok |
| Architecture guard | `sh tools/ci-steps.sh architecture-guard` | Passed |
| File length and comment ratio | `sh tools/ci-steps.sh file-length-guard`; `sh tools/ci-steps.sh comment-ratio-guard` | Passed |
| Encoding guard | `sh tools/ci-steps.sh encoding-guard` | Passed |
| Whitespace | `git diff --check origin/main...HEAD` | Passed |

Skipped local tools reported by `just lint`: `clang-format`, `clang-tidy`,
`shellcheck`, `shfmt` and `actionlint` are not installed on the host. Pinned CI
has not run for this branch.

## Coverage added

- `test-ctrlserver-registry` cases cover plugin-state snapshots, events and rejection of
  plugin-state snapshots or plugin subscription interests without the negotiated
  capability; `test-ctrlproto` covers the v1 and v2 command allowlists.
- `test-prefs-plugin-watch` covers subscribed streams, revision-gap resync, burst
  state overflow retaining the subscribed mode, and legacy, old-v2 and
  unsupported fallback.
- `test-prefs-general-reload`, `test-prefplugin-poll` and `test-vis-host-toggle`
  cover notification refresh, pending selection preservation and vis client
  lifecycle changes.
- `test-prefplugin` covers clean dropdown state following external selection while
  preserving an uncommitted user edit.

## Risks

- Preferences opens one additional persistent v2 subscription connection after
  initial load when the core supports plugin-state notifications.
- The plugin-watch teardown joins its worker under the narrow architecture
  exception; the worker uses bounded 100 ms polls.
