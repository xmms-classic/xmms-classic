# Player heartbeat separation measurement

Measured for `xmms-classic-4q1l.4` on branch `4q1l-heartbeat`, tested source
revision `5936183c98c6d0867149782e60d586bb4c1862b0` based on
`62a1901f0d63c0cc1aa11cb1b243c216ddd266c4`. The before column is the committed
[playback baseline](2027-01-01-playback-baseline.md) at
`5b8cb128cad027a640d25ff05587d97380230544` on integration base
`92381524e66ef8e1104875b51b2010531a826de0`; the after column is
`docs/measurements/2027-01-01-playback-heartbeat.json`, measured with the same
`tools/measure-playback.py` workloads and options on the same host. The JSON
records the base revision with `dirty: true` because the report was written
in the same tree during the run; the player source corresponds to `5936183`.

The change keeps playback state, EOF, output error and pause-between-songs
checks on a 100 ms (10 Hz) `idle_func` heartbeat and preserves the 10 Hz
position-notification cadence. Displayed time, progress, countdown and
playlist time refresh at 250 ms (4 Hz) with cached rendered values, so
unchanged displays perform no string formatting or heap allocation. A separate
33 ms (~30 Hz) timer calls `input_update_vis()` only while playing and an
in-process visualizer consumer (visible built-in analyzer/scope/VU or an
enabled `VisPlugin`) is present; hidden, off and unconsumed visualizers do no
update work.

## Environment and commands

Host: AMD Ryzen 5 3600 (6 cores, 12 logical CPUs), 31,734,200 kB RAM,
Linux 7.3.0-27-generic x86_64, glibc 2.44, GCC 15.3.0, Meson 1.10.1,
Ninja 1.13.2, GTK 4.24.1, GLib 2.90.0, FFmpeg 8.1.2-2ubuntu2, Xvfb 21.1.24.
The after run recorded 1-minute load averages 2.35, 2.28, 1.86 at the start
and 1.77, 2.21, 1.95 at the end. The build was the Meson `debugoptimized`
profile with `ffaudio` enabled and `-O2 -g`. Fixtures are the same local
30-second stereo 44.1 kHz 440 Hz MP3 files with artist `Artist`; short title
`Track` and long smooth-scrolling
`Long Track Title That Scrolls Smoothly Across The Player Window Without Stopping`.

```sh
just setup debugoptimized
just build debugoptimized
python3 tools/measure-playback.py fixtures \
  --dir build/playback-measure/fixtures --duration 30
python3 tools/measure-playback.py workloads
python3 tools/measure-playback.py run \
  --profile debugoptimized \
  --out build/playback-measure/heartbeat-after \
  --combined docs/measurements/2027-01-01-playback-heartbeat.json \
  --duration 10 --reps 5 --warmup 1 \
  --trace-duration 2 --trace-reps 3
```

Each workload ran one discarded warm-up and five 10-second measured CPU
trials with tracing off, plus three separate 2-second trace trials. All
recorded sink reports were `late=0 ahead=0 worst_ms=0`. No physical audio
device, live profile, network media or perf privilege is used, and the tool
is not a CI timing gate.

## Steady-state CPU and wakeups

Median (min-max) over five 10-second runs per workload. Runtime CPU is from
per-thread `schedstat` as a percentage of one core; the `xmms-classic` column
is the main thread (tid equal to the player pid) and the `ffaudio` column is
the decoder thread. Both are runtime in milliseconds over 10 seconds. The
switch column is main-thread `xmms-classic` voluntary context switches;
unnamed helper threads that share the main thread's name are excluded rather
than summed.

| Workload | Runtime CPU % before | Runtime CPU % after | `xmms-classic` ms before | `xmms-classic` ms after | `xmms-classic` switches before | After |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| short-title | 0.652 (0.586-0.712) | 0.558 (0.450-0.637) | 27.9 (24.5-29.2) | 15.6 (13.7-17.4) | 794 (746-800) | 359 (354-359) |
| long-title | 1.568 (1.340-1.828) | 2.032 (1.877-2.722) | 118.8 (101.8-140.8) | 155.9 (147.1-203.8) | 1628 (1460-1848) | 1537 (1460-1543) |
| vis-analyzer | 1.417 (1.277-1.513) | 1.698 (1.642-1.836) | 103.0 (90.1-110.1) | 125.6 (120.7-135.3) | 1181 (1074-1217) | 1310 (1202-1361) |
| eq-flat | 0.949 (0.947-0.987) | 0.847 (0.791-0.902) | 28.5 (27.8-29.6) | 15.7 (14.2-17.3) | 811 (767-819) | 360 (359-360) |

`ffaudio` runtime and switches stayed in their prior range: for example
short-title `ffaudio` was 35.6 ms before and 37.6 ms after, with 1149
voluntary switches in both, and eq-flat was 64.1 ms before and 66.5 ms after.
No audio timing or sink stability metric regressed.

## Trace stage counts

Counts over each 2-second trace-enabled window, median (min-max) of three
runs. `player.tick` is `player.tick.begin`.

| Workload | `player.tick` before | `player.tick` after | `vis.draw` before | `vis.draw` after | `vis.transform` before | `vis.transform` after | `input.draw` before | `input.draw` after |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| short-title | 149 (96-151) | 20 (20-20) | 0 | 0 | 0 | 0 | 4 (2-4) | 4 (4-4) |
| long-title | 131 (97-145) | 20 (20-20) | 0 | 0 | 0 | 0 | 49 (23-58) | 64 (63-65) |
| vis-analyzer | 84 (29-94) | 19 (19-20) | 7 (1-17) | 41 (41-46) | 76 (28-77) | 58 (57-58) | 9 (2-20) | 43 (43-48) |
| eq-flat | 148 (133-149) | 20 (20-20) | 0 | 0 | 0 | 0 | 4 (4-4) | 4 (4-4) |

## Observations

- The heartbeat tick is now a stable 20 per 2-second trace window (10 Hz)
  across all workloads instead of 84-149. Non-scrolling main-thread
  `xmms-classic` runtime fell about 44% (27.9 to 15.6 ms short-title, 28.5 to
  15.7 ms eq-flat) and its voluntary switches fell about 55% (794 to 359, 811
  to 360).
- The analyzer transform rate fell from about 38 Hz to about 29 Hz, within
  the ~30 Hz cap. Its widget paint count rose from 7 to 41 per 2 seconds
  because the prior 100 Hz heartbeat left the internal analyzer redraw
  coalesced; this slice does not optimize visualizer capture or draw cost,
  which remain in the visualization-capture slice `xmms-classic-4q1l.6`.
- Long smooth-scrolling title paint count rose from 49 to 64 per 2 seconds
  and main-thread `xmms-classic` runtime from 118.8 to 155.9 ms because the
  independent 30 ms title-scroll timer is no longer throttled by the 100 Hz
  heartbeat. Reducing that timer and hidden/non-scrolling title repaints
  belongs to `xmms-classic-4q1l.5`; this measurement records the interaction
  for that slice.
- `vis.draw` and `input.draw` counts for the visualizer-off workloads stayed
  flat at 4 per 2 seconds, confirming that hidden or unused visualization
  adds no refresh work.

## Tests

`test-player-heartbeat` covers the 10 Hz/4 Hz/~30 Hz constants, cached
display setters, seek and remaining-time display, countdown, playback error
and EOF handling on the heartbeat, position notification cadence, and the
visualizer consumer/visibility predicate. It runs headlessly with a fake
clock.
