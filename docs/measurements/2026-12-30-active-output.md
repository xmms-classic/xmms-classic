# Active output controls verification

Ticket: xmms-classic-krf.8.2 (Keep active output controls correct).

## Change

The selected output plugin is distinct from the active playback plugin. Selection
changes stay pending until the next playback starts; volume, pause, seek and
output timing continue to route through the active plugin. Opening the active
output reports failure without changing selection or redirecting playback to
Disk Writer, and the audio failure dialog offers an explicit retry action.

The control protocol reports active and failed output flags, Preferences shows
pending selection and failure status, and plugin-state publication runs when
playback activation changes the active plugin or when the active output reports
failure. Runtime device failure messages describe failure to open or continue
using the device rather than only initialization. Output-core state shared with
the GTK thread uses atomics, and the unused recovery API was removed.

## Local checks

Tested revision: `78ca47272ba50d6a402af225dc7447f2a118cde2` on branch
`integration/xmms-classic-krf`. Host: Ubuntu 24.04, GCC, Meson 1.10.1, GTK 4,
FFmpeg 8.1.2 locally generated fixtures, isolated test-runner profiles, private
displays and sockets; the debug profile was configured with `-Dffaudio=enabled`.

| Check | Command | Result |
| --- | --- | --- |
| Focused output, prefs, control, preferences and wmxmms tests | `just test test-ctrlproto test-ctrlserver-registry test-prefs-plugin-watch test-prefs-general-reload test-prefplugin-poll test-vis-host-toggle test-prefplugin test-output-core test-ffaudio-playlist test-wmxmms-async test-wmxmms-dock test-inventory test-architecture-guard` | Passed; `Ok: 13, Fail: 0, Skipped: 0` |
| C lint and changed-code quality | `just lint` | Passed; Cppcheck 2.21.0 baseline passed; Meson and Justfile formatting ok |
| Architecture guard | `sh tools/ci-steps.sh architecture-guard` | Passed |
| File length and comment ratio | `sh tools/ci-steps.sh file-length-guard`; `sh tools/ci-steps.sh comment-ratio-guard` | Passed |
| Encoding guard | `sh tools/ci-steps.sh encoding-guard` | Passed |
| Whitespace | `git diff --check origin/main...HEAD` | Passed |

Skipped local tools reported by `just lint`: `clang-format`, `clang-tidy`,
`shellcheck`, `shfmt` and `actionlint` are not installed on the host. Pinned CI
has not run for this branch.

## Coverage added

- `test-ffaudio-playlist` covers pending output selection, active-plugin routing
  for volume, pause, seek and timing, open failure reporting without rerouting,
  explicit recovery, and plugin-state publication on activation and failure.
- `test-output-core` covers format-change reopen failure stopping writes and
  preserving failed state without the removed recovery API.
- `test-prefplugin` covers pending and failed output status rendering and clean
  dropdown refresh when another client changes output selection.
- `test-prefplugin` status cases cover visible pending and failure status text.

## Risks

- A failed active output remains reported until the next successful playback
  activation or selection change; the dialog retry starts a fresh playback.
- Mid-playback output write failures now stop the core and report failure through
  the same recovery path, with wording that covers continuation failures.
