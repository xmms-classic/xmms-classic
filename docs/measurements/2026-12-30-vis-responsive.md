# Santa DJ fullscreen and rendering verification

Tickets: xmms-classic-krf.12.2 (Keep fullscreen transitions responsive) and
xmms-classic-krf.12.3 (Adapt optional rendering costs).

## Changes

Fullscreen preference reads move off the render path. Santa DJ caches its
settings, updates them on dialog toggles and config-directory monitor events,
and releases the root config watch once the Santa DJ directory exists. Keep-awake
portal and desktop inhibition calls run asynchronously with refcounted lifetime,
so late replies after rapid fullscreen toggles or window destruction cannot
leak a stale inhibition. The D-Bus callbacks live in `vis/vis_keep_awake_dbus.c`.

Rendering quality measures both callback cost and host frame-clock intervals.
Sustained over-budget frames reduce optional Santa DJ effects and defer title
texture uploads; sustained fast frames restore full quality. The switch covers
direct GL, offscreen EGL and CPU placeholder output while GL work stays on its
owner.

## Tested revisions

- Fullscreen transition work:
  `3d1bc1c042a5acc3ceb0748229a479c41abd0f29`.
- Adaptive rendering work:
  `93e7573a96f91ae7b0d07ffd45acff15487f1df9`.
- Review fixes:
  `d7d1b53a39e59cb18c880e4321632cf075726174`,
  `9883c5953c68050b60adf08513fcf65b0a01b5e9` and
  `3a985229fad6ba27acf46f0eb6bb38a0fe39a65d`.
- Final integrated tree tested:
  `528a3c33dcdb265245d3a607932dd33ba3a5a8cd`.

Environment: Ubuntu 24.04, GCC 15.3.0, Meson 1.10.1, Ninja 1.13.2, GTK 4.24.1,
GLib 2.90.0, Cppcheck 2.21.0, just 1.45.0. The debug profile used
`-Daac=enabled -Dffaudio=enabled`.

## Local checks

| Check | Command | Result |
| --- | --- | --- |
| Keep-awake portal replies, rapid fullscreen toggles, late replies and destruction | `just test test-vis-keep-awake test-vis-window-keep-awake` | Passed |
| Santa DJ cached settings and fullscreen dialogs | `just test test-vis-christmas-dialogs` | Passed |
| Deterministic pressure, recovery, deferred title and both adapters | `just test test-christmas-tree-effects test-vis-christmas-tree test-vis-christmas-tree-fallback` | Passed |
| Fallback output and legacy fallback suite | `just test test-christmas-tree-fallback test-vis-christmas-tree-isolation` | Passed |
| Final integrated focused checks | `just test test-playlist-model test-ffaudio-playlist test-vis-keep-awake test-vis-christmas-dialogs test-vis-window-keep-awake test-vis-christmas-tree test-christmas-tree-fallback test-christmas-tree-effects test-vis-christmas-tree-fallback test-vis-christmas-tree-isolation test-popup-interaction` | Passed, 11 tests, 0 failures, 0 skips |
| C quality | `just lint` | Passed; Cppcheck 2.21.0 baseline and changed Meson/just formatting ok |
| Pinned C lint | `podman run --init --rm --network=none -e LC_ALL=C.UTF-8 -v /src -w /src ghcr.io/xmms-classic/xmms-classic/ci-noble@sha256:7dc77834c54234b00e33c7ae78ce3d486748527ca25d9c6e8023c8526a96ad15 bash -ec 'sh tools/ci-steps.sh lint'` | Passed with Cppcheck 2.13.0 |
| Guards | `sh tools/ci-steps.sh file-length-guard`; `sh tools/ci-steps.sh comment-ratio-guard`; `sh tools/ci-steps.sh encoding-guard`; `sh tools/ci-steps.sh architecture-guard` | Passed |

## Skips and limits

`just lint` reports `clang-format`, `clang-tidy`, `shellcheck`, `shfmt` and
`actionlint` as not installed on the host; their coverage is missing locally.
No pinned CI run has been recorded for this tree. The mock portal tests cover
delayed replies and destruction; a real desktop portal outside the mock service
is not exercised locally.
