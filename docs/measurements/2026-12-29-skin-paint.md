# Skinned window paint on change

Ticket: xmms-classic-krf.9.4 (Paint on change).

## Change

Widget dirty marks now request a frame-clock tick on the owning skinned
window. The tick draws dirty widgets and stops when the list is clean.
Hidden or unmapped windows for all roles keep dirty state, stop tick callbacks
and repaint completely when they map again. The obsolete role-keyed
`draw_requires_visible` chrome rule was removed, so the chrome table, API and
tests agree with the role-independent hidden-window rule. Widget owners and
dirty callbacks are attached when widgets register with their window list
instead of being assigned during drawing. The 10 ms idle timer no longer draws
the main, playlist or equalizer windows; it still polls playback EOF, input
errors and volume.

The hidden playback test synchronizes on completed idle ticks in the trace
instead of fixed sleeps: two ticks after hiding establish the trace offset, and
one tick after playback ends covers the EOF update.

## Local checks

Tested revision: `db4fb67`, branch `fix/krf-review-paint`, based on
`integration/xmms-classic-krf` at `1a72384`. Host environment: Ubuntu 24.04,
GCC 15.3.0, Meson 1.10.1, Ninja 1.13.2, GTK 4.24.1. GUI tests used the
isolated Xvfb display, temporary HOME/TMPDIR and control socket provided by
`tests/meson/run-test.sh`.

| Check | Command | Result |
| --- | --- | --- |
| Focused skinned window, vis, playlist, dock and inventory tests | `just test test-skin-paint test-vis-redraw test-playlist-wheel test-skinnedwin-chrome test-skinnedwin-layout test-dock-move test-inventory` | Passed: 7 ok, 0 failed, 0 skipped |
| Hidden playback remap pixel parity and hidden draw/paint trace checks | `just test test-skin-paint` repeated 3 times | Passed each run after the initial combined run; trace reported `draws=0 paints=0 ticks>0` and pixel diffs were 0 for main, playlist and equalizer |
| EOF, error and volume path with idle drawing removed | `just test test-ffaudio-playlist` | Skipped: ffaudio is disabled in the default debug profile; no isolated ffaudio profile was configured in this worktree |
| C lint and changed-code quality | `just lint` | Passed Cppcheck 2.21.0 and meson/just format checks |
| Text and guard checks | `sh tools/ci-steps.sh file-length-guard`, `comment-ratio-guard`, `encoding-guard` | Passed |

Optional lint tools `clang-format`, `clang-tidy`, `shellcheck`, `shfmt` and
`actionlint` are not installed on the host and were skipped by `just lint`.
Pinned CI has not run for this branch yet.
