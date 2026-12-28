# Shared visualization format verification

Ticket: xmms-classic-krf.11.2 (Share frequency calculations).

## Change

In-process classic visualizers now compute requested formats from the PCM
buffer, channel count and length passed to `vis_send_data()`, using the
selected frame serial snapshotted once per call. Decoder pushes no longer
replace an explicit frame selection, so the in-process path and legacy
`CMD_VIS_FRAME` fetches share one transform per requested format and frame.
Format primitives are grouped in `VisFormatRequest`.

## Local checks

Tested revision: `6067e835bd5bb238f97e76204da5fb710f50c6b0`, branch
`fix/krf-review-vis`, based on `1a72384` (`integration/xmms-classic-krf`),
with the tests and code changes below applied. Host environment: Ubuntu
26.10, GCC 15.3.0, Meson 1.10.1, Ninja 1.13.2, GTK 4.24.1, Cppcheck 2.21.0,
just 1.45.0. Tests used the debug Meson profile and the isolated test runner
profiles, displays and sockets provided by `tests/meson/run-test.sh`.

| Check | Command | Result |
| --- | --- | --- |
| Shared cache, primitive formats, legacy preparation and redraw data coupling | `just test test-vis-frame test-ctrlserver-vis test-vis-redraw test-visclient test-inventory` | Passed; `Ok: 5, Fail: 0, Skipped: 0` |
| C lint and changed-code quality | `just lint` | Passed; Cppcheck 2.21.0 baseline and changed-code Meson/just formatting ok |
| Guard checks | `sh tools/ci-steps.sh file-length-guard`; `sh tools/ci-steps.sh comment-ratio-guard`; `sh tools/ci-steps.sh encoding-guard` | Passed |

Skipped local tools reported by `just lint`: `clang-format`, `clang-tidy`,
`shellcheck`, `shfmt` and `actionlint` are not installed on the host. Those
checks are not covered locally. Pinned CI has not run for this branch yet.

## Risks

- In-process dispatch snapshots the selected serial once and computes from the
  supplied PCM argument; callers passing PCM that does not belong to the
  selected frame can still fill the cache under that selected serial. The
  production input path supplies them together.
- Legacy `vis_frame_compute()` callers such as the OpenGL visualization plugin
  still read the selected frame snapshot by design; decoder pushes no longer
  mutate an explicit selection between input ticks.
