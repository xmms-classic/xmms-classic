# Skinned window paint on change

Ticket: xmms-classic-krf.9.4 (Paint on change).

## Change

Widget dirty marks now request a frame-clock tick on the owning skinned
window. The tick draws dirty widgets and stops when the list is clean.
Hidden or unmapped windows keep dirty state and repaint completely when they
map again. The 10 ms idle timer no longer draws the main, playlist or
equalizer windows; it still polls playback EOF, input errors and volume.

## Local checks

Tested revision: `d016d5c1969cb4bd3786d14a2916eecad97154d6`, branch
`feature/krf-9-4`, after merging
`origin/integration/xmms-classic-krf` at `ddabb31`. Host environment:
Ubuntu 24.04, GCC 15.3.0, Meson 1.10.1, Ninja 1.13.2, GTK 4.24.1. GUI tests
used the isolated Xvfb display, temporary HOME/TMPDIR and control socket
provided by `tests/meson/run-test.sh`.

| Check | Command | Result |
| --- | --- | --- |
| Dirty notification, vis redraw and new classic/legacy frequency case | `just test --verbose test-vis-redraw` | Passed |
| Playlist wheel, scale and font checks | `just test --verbose test-playlist-wheel` | Passed |
| Hidden playback remap pixel parity and hidden draw/paint trace checks | `just test --verbose test-skin-paint` | Passed; trace reported `draws=0 paints=0 ticks>0` and pixel diffs were 0 for main, playlist and equalizer |
| EOF, error and volume path with idle drawing removed | `meson test -C build/ffaudio --no-rebuild test-ffaudio-playlist` | Passed in an isolated ffaudio-enabled debug build (18 cases including `/ffaudio-playlist/eof-during-idle-flood`) |
| Skinned window chrome/layout and shared dock regression | `just test --verbose test-skinnedwin-chrome test-skinnedwin-layout test-dock-move` | Passed |
| Test inventory registration | `just test --verbose test-inventory` | Passed |
| C lint and changed-code quality | `just lint` | Passed Cppcheck 2.21.0 and meson/just format checks |
| Text and guard checks | `sh tools/ci-steps.sh encoding-guard`, `comment-ratio-guard`, `file-length-guard` | Passed |

The default debug profile disables ffaudio, so `test-ffaudio-playlist` skips
there; the isolated `build/ffaudio` profile configured with
`-Daac=enabled -Dffaudio=enabled` ran the test. Optional lint tools
`clang-format`, `clang-tidy`, `shellcheck`, `shfmt` and `actionlint` are not
installed on the host and were skipped by `just lint`. Pinned CI has not run
for this branch yet.
