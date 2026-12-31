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
defers playback until the first non-empty batch arrives. A natural EOF without
repeat while an import is active continues into the first newly imported entry
when the next batch arrives only when playlist advance is enabled; with
`cfg.no_playlist_advance` set, EOF stops without arming deferred playback.
Explicit Stop or a new Play/Next/Previous action cancels deferred playback.
Directory-only URL strings use the background importer; mixed URL strings keep
the synchronous `playlist_ins_dir(..., FALSE)` order for their following
entries, and direct callers retain its return count. `XmmsWork` accepts a bulk
priority that queues behind default tasks and delivers at `G_PRIORITY_LOW`.

## Local checks

Tested feature revision:
`5b9cb9cbe5ec4811c2306a57a8c45dfbd63c06b9` on
`5eec5b8174703db9e4f43505f5b3e1c878238518`; review-fix revisions
`a728276b86ed61d196d1f3db0ce935cca1a31e7a`,
`09af2b5486a3764572e25e39eea1cc3eb69fa920`,
`b5278ddd43695a1d9189ad93367c3e970cb9bd0c` and
`528a3c33dcdb265245d3a607932dd33ba3a5a8cd`. Final integrated tree tested:
`528a3c33dcdb265245d3a607932dd33ba3a5a8cd`. Environment: Ubuntu 24.04, GCC
15.3.0, Meson 1.10.1, Ninja 1.13.2, GTK 4.24.1, GLib 2.90.0, FFmpeg 8.x,
Cppcheck 2.21.0, just 1.45.0. The debug profile was configured with
`-Daac=enabled -Dffaudio=enabled`.

| Check | Command | Result |
| --- | --- | --- |
| Playlist import batches, cancellation, edits/search, fixed position anchors, deferred playback, failures, sync path, bulk worker queue | `just test test-playlist-model` | Passed; includes `/playlist-model/import-batches-ordered`, `import-cancel-on-clear`, `import-edits-and-search`, `import-fixed-position`, `import-fixed-anchor-edits`, `import-fixed-anchor-removed`, `import-eof-arms-deferred-play`, `import-eof-no-advance-stops`, `import-stop-cancels-deferred`, `import-live-search`, `import-failures-and-sync`, `work-bulk-queue-priority` |
| Playback while importing and playback completion across imported entries, including EOF before the first batch | `just test test-ffaudio-playlist` | Passed; includes `/ffaudio-playlist/import-during-playback`, `/ffaudio-playlist/import-eof-before-batch` and `/ffaudio-playlist/import-eof-no-advance` |
| Related playlist model targets | `just test test-playlist-font-scale test-playlist-identity` | Passed |
| Work-module consumers | `just test test-plugin-dialog test-file-info-async` | Passed |
| Final integrated focused checks | `just test test-playlist-model test-ffaudio-playlist test-vis-keep-awake test-vis-christmas-dialogs test-vis-window-keep-awake test-vis-christmas-tree test-christmas-tree-fallback test-christmas-tree-effects test-vis-christmas-tree-fallback test-vis-christmas-tree-isolation test-popup-interaction` | Passed, 11 tests, 0 failures, 0 skips |
| C quality | `just lint` | Passed; Cppcheck 2.21.0 baseline and changed Meson/just formatting ok |
| Pinned C lint | `podman run --init --rm --network=none -e LC_ALL=C.UTF-8 -v /src -w /src ghcr.io/xmms-classic/xmms-classic/ci-noble@sha256:7dc77834c54234b00e33c7ae78ce3d486748527ca25d9c6e8023c8526a96ad15 bash -ec 'sh tools/ci-steps.sh lint'` | Passed with Cppcheck 2.13.0 |
| AddressSanitizer loop | `build/asan/tests/test-playlist-model` repeated 20 times with leak detection disabled after fixing the work-priority state lifetime | Passed, no use-after-return or undefined behavior |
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
