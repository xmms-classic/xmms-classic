# Bounded thumbnail and resize cost verification

Ticket: xmms-classic-krf.10.2 (Bound thumbnail and resize cost).

## Change

The cover manager and the CoverViewerXP index strip share one bounded
thumbnail source cache. Each source image is decoded once through
`cvr_pixbuf_from_file_bounded()` at the bounded edge and scaled for the
requested strip or manager cell. Both the scaled thumbnail cache and the
source cache use bounded LRU entries.

The cover manager now requests its 48-pixel rows through the shared cache
instead of decoding and scaling every image during a rebuild. Failure
entries stay in the bounded thumbnail cache and expire with it. Resize and
remap paths keep retained backing surfaces and retain thumbnails across
selection churn.

## Local checks

Tested revision: `b39b192c9dd65183e3c65292982e8df2b7bb13a9`, branch
`integration/xmms-classic-krf`, with `origin/main` at
`258fcb6359ec1eb9decf806dda5fc38bef7c2dd6`. Host environment: Ubuntu 24.04,
GCC, Meson 1.10.1, GTK 4, isolated test-runner profiles, displays and
sockets.

| Check | Command | Result |
| --- | --- | --- |
| Required cover and manager checks | `just test test-coverviewerxp test-coverviewerxp-resize test-cvr-menu-popover test-cvr-manager test-inventory` | Passed; `Ok: 5, Fail: 0, Skipped: 0` |
| Broader interaction, control and input checks | `just test test-visclient test-ctrlserver-vis test-ctrlsocket test-menu-flyout test-popup-interaction test-keyboard-shortcuts test-window-drag` | Passed; `Ok: 7, Fail: 0, Skipped: 0` |
| C lint and changed-code quality | `just lint` | Passed; Cppcheck 2.21.0 baseline passed; Meson and Justfile formatting checks passed |
| Changed-file guards | `sh tools/ci-steps.sh file-length-guard`, `sh tools/ci-steps.sh comment-ratio-guard`, `sh tools/ci-steps.sh encoding-guard` | Passed |

Skipped local tools reported by `just lint`: `clang-format`, `clang-tidy`,
`shellcheck`, `shfmt` and `actionlint` are not installed on the host. Pinned
CI has not run for this revision.

## Coverage added

- `test-coverviewerxp`: large-image bounded decode, shared manager and strip
  source cache, bounded failure cache, rapid selection and remap, retained
  partial paint, and resize churn retaining thumbnails.
- `test-cvr-manager`: opens the real cover manager window with two generated
  cover files, verifies 48-pixel thumbnail textures, and verifies that a
  later index-strip request reuses the cached source decode.
- `test-cvr-menu-popover`: existing manager menu action wiring still passes.
