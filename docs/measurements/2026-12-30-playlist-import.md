# Playlist directory import verification

Ticket: xmms-classic-krf.9.2 (Import without nested dispatch).

## Change

Directory imports now run their filesystem traversal as bulk-priority work on
the shared worker pool. The traversal no longer pumps the main context
recursively. It returns one sorted file list; the main context receives it in
ordered batches of at most 64 entries on `G_PRIORITY_LOW` sources. Each batch
inserts entries under `PL_LOCK`, regenerates the shuffle list, marks the saved
playlist dirty and notifies the model once.

Imports are processed in call order, and `playlist_clear()` cancels all active
and pending imports. Choosing Play on an empty playlist with a pending import
defers playback until the first non-empty batch arrives. Synchronous
`playlist_ins_dir(..., FALSE)` keeps its return count and ordering for remote
URL strings and direct callers. `XmmsWork` accepts a bulk priority that queues
behind default tasks and delivers at `G_PRIORITY_LOW`.

## Local checks

Tested tree: branch `feat/krf-9-2-import-bulk` on top of integration
`5eec5b81`. Environment: Ubuntu 24.04, GCC 15.3.0, Meson 1.10.1, Ninja 1.13.2,
GTK 4.24.1, GLib 2.90.0, FFmpeg 8.x, Cppcheck 2.21.0, just 1.45.0. The debug
profile was configured with `-Daac=enabled -Dffaudio=enabled`.

| Check | Command | Result |
| --- | --- | --- |
| Playlist import batches, cancellation, edits/search, fixed position, failures, sync path, bulk worker queue | `just test test-playlist-model` | Passed; includes `/playlist-model/import-batches-ordered`, `import-cancel-on-clear`, `import-edits-and-search`, `import-fixed-position`, `import-failures-and-sync`, `work-bulk-queue-priority` |
| Playback while importing and playback completion across imported entries | `just test test-ffaudio-playlist` | Passed; includes `/ffaudio-playlist/import-during-playback` |
| Related playlist model targets | `just test test-playlist-font-scale test-playlist-identity` | Passed |
| Work-module consumers | `just test test-plugin-dialog test-file-info-async` | Passed |
| C quality | `just lint` | Passed; Cppcheck 2.21.0 baseline and changed Meson/just formatting ok |
| Guards | `sh tools/ci-steps.sh file-length-guard`; `sh tools/ci-steps.sh comment-ratio-guard`; `sh tools/ci-steps.sh encoding-guard`; `sh tools/ci-steps.sh architecture-guard` | Passed |

Generated temporary directory trees cover ordering across nested directories,
symlink loops, ignored files, bounded batch sizes, cancellation after partial
delivery and before first delivery, edits and snapshots during import,
fixed-position insertion, missing and empty paths, and synchronous ordering.
The ffaudio test copies a generated track into a temporary tree and verifies
playback advances from pre-existing entries into the first imported entry
while later import batches arrive.

Skipped local tools reported by `just lint`: `clang-format`, `clang-tidy`,
`shellcheck`, `shfmt` and `actionlint` are not installed on the host. Pinned CI
has not run for this branch.
