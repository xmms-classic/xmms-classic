# Jump to File search on 100,000 entries, 2026-12-26

Ticket xmms-classic-krf.9.1. The code was tested at integration revision
`86f818ee185fea6e78799e800c45a7ca54780649` (implementation commit
`8fdf1bec07856343bd4ebaf03532dcd809bc9040` with the review fixes on
`integration/xmms-classic-krf-stalls`). This note adds only the measurement
record.

Jump to File copies the playlist under its lock, searches and sorts the
stable snapshot on one worker thread, and replaces stale queries. The
dialog exposes results through a lazy `GtkListView` model, so a 100,000-row
answer does not create 100,000 widgets. Keystrokes submit the latest query
and return. Selection follows the playlist entry id when matches change,
and Jump or Queue resolves that id to its current playlist position.

## Measurement

The `test-jtf-search-ui` case generates a 100,000-entry playlist with three
needle entries at positions 100 to 102 and prefix decoys, launches the debug
player on its own Xvfb display and trace file, opens Jump to file, and types
`needle` through XTest. It waits until the trace reports the three-match
result, adds five matching entries through the remote control socket and
waits for the refreshed eight-match result, then presses Down once and Return.

The trace separates the two durations. `jtf.input` spans the edit callback
that submits a query. `jtf.search` runs from query submission to result
application. The run recorded seven input callbacks with a maximum of 15
microseconds. The three-match completion took 93,052 microseconds, and the
refreshed eight-match completion after the five added entries took 58,814
microseconds. Sorted matches are `xmms-wheel-needle-a.mp3` at position 101,
`xmms-wheel-needle-m.mp3` at 102, and `xmms-wheel-needle-z.mp3` at 100, so
Down and Return select position 102 rather than playlist-order second 101.
The test confirms the current playlist position is 102 after activation.

## Environment and checks

Host: AMD Ryzen 5 3600, Linux 7.3.0-23-generic, GCC 15.3.0, Meson 1.10.1,
GTK 4.24.1, GLib 2.90.0, debug profile on Xvfb 1280x1024x24 without a
window manager. The tests use private HOME, XDG directories, TMPDIR and
Xvfb displays.

```text
just test test-playlist-model test-playlist-identity test-jtf-search \
  test-playlist-wheel test-jtf-search-ui
5/5 passed (test-playlist-wheel 11.96 s, test-jtf-search-ui 20.22 s)
python3 tools/check-test-inventory.py --meson-build-dir build/debug
153 expected tests match Meson build build/debug
just lint
Cppcheck 2.21.0 baseline passed; Meson and Just formatting passed
sh tools/ci-steps.sh encoding-guard
6 tests passed
```

Local lint skipped clang-format, clang-tidy, shellcheck, shfmt and
actionlint because those tools are not installed. Pinned CI results are
unknown until the integration PR runs.
