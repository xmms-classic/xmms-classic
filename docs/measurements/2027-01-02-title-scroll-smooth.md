# Smooth title-scroll cadence restoration before/after

Measured for `xmms-classic-4i44`. The before build was the clean integration
tip `77c27277cac25259875ab7d8b708006e26791018`; the after build was the clean
implementation commit `73818f47753c5133048eb57edbbe08b11ba356fd`. Both used
the `debugoptimized` profile with `ffaudio` enabled (`-O2 -g`) and the
[playback baseline](2027-01-01-playback-baseline.md) long-title workload
parameters: smooth-scrolling long title, visualizer off and equalizer off.
Raw per-trial files stayed in ignored `build/playback-measure/` paths. The
committed tool summaries are
[before](2027-01-02-title-scroll-smooth-before.json) and
[after](2027-01-02-title-scroll-smooth-after.json).

`xmms/textbox.h` now uses a 30 ms timeout and 1 px step for smooth scrolling.
Non-smooth scrolling keeps 5 px every 200 ms. The visibility, map, shade,
fit-to-width, disabled and drag timer gating in `xmms/textbox_scroll.c` is
unchanged, so hidden and non-scrolling titles still add no timer wakeups or
redraws. Title filtering and truncation are unchanged.

## Environment and commands

Host: AMD Ryzen 5 3600 (6 cores, 12 logical CPUs), 31,734,200 kB RAM,
Linux 7.3.0-27-generic x86_64, glibc 2.44, GCC 15.3.0. The host is shared and
used no CPU pinning. Recorded 1-, 5- and 15-minute load averages were
`4.44, 1.96, 0.97` to `1.53, 1.61, 0.93` for the before run and
`1.62, 1.63, 1.02` to `0.81, 1.35, 0.98` for the after run. The fixture is the
local 30-second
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
  --out build/playback-measure/title-scroll-smooth-before \
  --combined docs/measurements/2027-01-02-title-scroll-smooth-before.json \
  --duration 10 --reps 5 --warmup 1 \
  --trace-duration 2 --trace-reps 3
# build the implementation commit, then repeat with the -after paths.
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
| Total runtime CPU % of one core | 1.139 (0.985-1.185) | 1.712 (1.352-1.751) |
| Total process runtime ms | 114.0 (98.5-118.5) | 171.2 (135.2-175.1) |
| `xmms-classic` main runtime ms | 79.2 (66.2-82.7) | 135.8 (102.7-140.0) |
| `xmms-classic` main voluntary switches | 950 (840-1002) | 1551 (1200-1566) |
| Total voluntary switches | 2318 (2208-2371) | 2919 (2568-2934) |
| `ffaudio` runtime ms | 31.5 (29.2-32.6) | 31.7 (29.5-32.4) |

`ffaudio` voluntary switches stayed at 1149 (1149-1150) before and 1149 in
every after run, so the audio path was unchanged. Wall time was 10.003 s per
trial.

## Trace stage counts

Counts over each 2-second trace-enabled window, median (min-max) of three
runs. `player.tick` is `player.tick.begin`.

| Stage | Before | After |
| --- | ---: | ---: |
| `player.tick` | 20 (20-20) | 20 (17-20) |
| `vis.draw` / `vis.transform` | 0 / 0 | 0 / 0 |
| `input.draw` | 37 (37-37) | 67 (46-68) |
| `input.paint` | 37 (37-37) | 67 (46-68) |

The heartbeat stayed at 10 Hz. `input.draw` and `input.paint` rose from about
18 Hz to about 33 Hz as smooth scrolling returned to 1 px every 30 ms; the
third after trace trial recorded 46 draws and 17 ticks in its window.
Main-thread runtime and voluntary switches rose with the doubled redraw
cadence. Main-thread runtime exceeded the pre-gating long-title baseline
(135.8 ms versus 118.8 ms), while voluntary switches stayed slightly below it
(1551 versus 1628) in
[2027-01-01-playback-baseline.json](2027-01-01-playback-baseline.json).
Hidden, unmapped, shaded, fit-to-width, disabled and dragging title states are
covered by the timer lifecycle test rather than the visible long-title
workload.

## Focused checks

`tests/test-title-scroll.c` covers cadence constants (30 ms and 1 px smooth,
200 ms and 5 px non-smooth), fit-to-width and visibility gating (owner
map/unmap and widget show/hide), disabled scrolling, manual drag pause and
redraw suppression, smooth and non-smooth step sizes, and timer removal on
free.
