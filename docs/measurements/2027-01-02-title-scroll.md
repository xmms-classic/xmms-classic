# Title-scroll visibility and cadence before/after

Measured for `xmms-classic-4q1l.5`. The before build was the clean
integration tip `10353046af9ce45215b09921c7ffaf0c730531c1`; the after build was
the clean implementation commit `f91c96179cd175b535b9a0d34657b86f67a33ce1`.
Both used the `debugoptimized` profile with `ffaudio` enabled (`-O2 -g`) and
the [playback baseline](2027-01-01-playback-baseline.md) long-title workload
parameters: smooth-scrolling long title, visualizer off and equalizer off. Raw
per-trial files stayed in ignored `build/playback-measure/` paths. The
committed tool summaries are [before](2027-01-02-title-scroll-before.json) and
[after](2027-01-02-title-scroll-after.json).

Title scrolling now owns a separate timer in `xmms/textbox_scroll.c`. It runs
only while the title is scrollable, scrolling is enabled and allowed, the
widget is visible and the owning skinned window is mapped. Hidden or unmapped
windows, windowshade (which hides the main title), fit-to-width text, disabled
autoscroll and active drags remove the timer. Smooth scrolling uses 60 ms
two-pixel steps instead of 30 ms one-pixel steps; non-smooth scrolling remains
5 px every 200 ms. Drag motion redraws only when the offset changes, and title
filtering and truncation are unchanged.

## Environment and commands

Host: AMD Ryzen 5 3600 (6 cores, 12 logical CPUs), 31,734,200 kB RAM,
Linux 7.3.0-27-generic x86_64, glibc 2.44, GCC 15.3.0. The host is shared and
used no CPU pinning. Recorded 1-minute load averages were `3.92, 3.06, 2.82`
to `2.62, 2.85, 2.77` for the before run and `1.98, 3.33, 3.12` to
`1.87, 3.06, 3.04` for the after run. The fixture is the local 30-second
stereo 44.1 kHz 440 Hz MP3 (481,225 bytes, SHA-256 `f3dfd03c...`) with title
`Long Track Title That Scrolls Smoothly Across The Player Window Without
Stopping`.

```sh
just setup debugoptimized
just build debugoptimized
python3 tools/measure-playback.py fixtures \
  --dir build/playback-measure/fixtures --duration 30
python3 tools/measure-playback.py run \
  --profile debugoptimized --workloads long-title \
  --out build/playback-measure/title-scroll-before \
  --combined docs/measurements/2027-01-02-title-scroll-before.json \
  --duration 10 --reps 5 --warmup 1 \
  --trace-duration 2 --trace-reps 3
# build the implementation commit, then repeat with title-scroll-after paths.
```

Each workload ran one discarded warm-up and five 10-second measured CPU trials
with tracing off, plus three separate 2-second trace trials. All recorded sink
reports were `late=0 ahead=0 worst_ms=0`; no physical audio device, live
profile, network media or perf privilege is used, and the tool is not a CI
timing gate.

## Steady-state CPU and wakeups

Median (min-max) over five 10-second runs. Runtime CPU is total process runtime
from per-thread `schedstat` as a percentage of one core; `xmms-classic` is the
main thread (tid equal to the player pid): its runtime and voluntary context
switches, excluding same-name helper threads.

| Metric | Before | After |
| --- | ---: | ---: |
| Total runtime CPU % of one core | 2.017 (1.959-2.745) | 1.350 (1.279-1.398) |
| Total process runtime ms | 201.8 (195.9-274.6) | 135.1 (127.9-139.9) |
| `xmms-classic` main runtime ms | 156.0 (150.7-206.3) | 92.3 (87.3-93.5) |
| `xmms-classic` main voluntary switches | 1546 (1507-1549) | 1003 (1003-1010) |
| Total voluntary switches | 2914 (2875-2917) | 2371 (2371-2378) |
| `ffaudio` runtime ms | 43.4 (42.1-62.8) | 39.6 (36.4-43.2) |

`ffaudio` voluntary switches stayed at 1149 in both runs, so the audio path
was unchanged. Wall time was 10.003 s per trial.

## Trace stage counts

Counts over each 2-second trace-enabled window, median (min-max) of three
runs. `player.tick` is `player.tick.begin`.

| Stage | Before | After |
| --- | ---: | ---: |
| `player.tick` | 20 (20-20) | 20 (20-20) |
| `vis.draw` / `vis.transform` | 0 / 0 | 0 / 0 |
| `input.draw` | 65 (65-66) | 36 (34-36) |
| `input.paint` | 65 (65-66) | 36 (34-36) |

The heartbeat stayed at 10 Hz, while main-thread runtime fell about 41%,
`input.draw` and `input.paint` fell about 45%, and main-thread `xmms-classic`
voluntary switches fell about 35%. The remaining title redraws are the visible
smooth scroll at 60 ms cadence. Hidden, unmapped, shaded, fit-to-width, disabled and
dragging title states are covered by the timer lifecycle test rather than the
visible long-title workload.

## Focused checks

`tests/test-title-scroll.c` covers cadence constants, fit-to-width and
visibility gating (owner map/unmap and widget show/hide), disabled scrolling,
manual drag pause and redraw suppression, smooth and non-smooth step sizes,
and timer removal on free. The acceptance tests `test-title-scroll`,
`test-skin-paint`, `test-vis-redraw`, `test-text-filter` and
`test-keyboard-shortcuts` passed in the provisioned locked pytest environment,
as did `test-skinnedwin-chrome`.
