# Visualization capture gating and direct selection before/after

Measured for `xmms-classic-4q1l.6`. The before build was the clean
integration tip `b51601b6165045092df225cb4705d11d2bd8409a` (after `.4` heartbeat,
`.5` title scroll and `.7` equalizer); the after build was the clean
implementation commit `e1dc43627d1310f9dc9422ba7378bf53c5f2b2cb`. Both used the
`debugoptimized` profile with `ffaudio` enabled (`-O2 -g`) and the
[playback baseline](2027-01-01-playback-baseline.md) workloads and options.
Raw per-trial files stayed in ignored `build/playback-measure/vis-before/` and
`build/playback-measure/vis-after/`. The committed tool summaries are
[before](2027-01-02-vis-capture-before.json) and
[after](2027-01-02-vis-capture-after.json).

Decoder PCM capture now checks a consumer predicate covering the built-in
visualizer type and visibility, enabled `VisPlugin`s, active legacy
`CMD_VIS_FRAME` polling and active v2 `CMD_VIS_STREAM` clients. With no
consumer, `input_add_vis_pcm()` returns before conversion, zeroing and ring
insertion. Native `FMT_S16_NE` chunks are written directly from the
interleaved decoder buffer into the planar ring slot, zeroing only a short
tail. Frame selection uses a binary search over the timestamp-ordered ring
instead of scanning all ring capacity per tick. Audible-time selection, seek
and clear, the two-second request-format TTL, title revisions, legacy polling
and the dedicated vis stream are unchanged.

## Environment and commands

Host: AMD Ryzen 5 3600 (6 cores, 12 logical CPUs), 31,734,200 kB RAM,
Linux 7.3.0-27-generic x86_64, glibc 2.44, GCC 15.3.0, Meson 1.10.1,
Ninja 1.13.2, GTK 4.24.1, GLib 2.90.0, FFmpeg 8.1.2-2ubuntu2. The host is
shared and used no CPU pinning. Recorded 1-minute load averages were
`6.82, 3.78, 3.27` to `0.64, 1.58, 2.42` for the before run and
`0.75, 1.59, 2.42` to `0.99, 1.06, 1.93` for the after run. Fixtures are the
same 30-second stereo 44.1 kHz 440 Hz MP3 files with short title `Track` and
long smooth-scrolling
`Long Track Title That Scrolls Smoothly Across The Player Window Without Stopping`.

```sh
just setup debugoptimized
just build debugoptimized
python3 tools/measure-playback.py fixtures \
  --dir build/playback-measure/fixtures --duration 30
python3 tools/measure-playback.py run \
  --profile debugoptimized \
  --fixtures build/playback-measure/fixtures \
  --out build/playback-measure/vis-after \
  --combined docs/measurements/2027-01-02-vis-capture-after.json \
  --duration 10 --reps 5 --warmup 1 \
  --trace-duration 2 --trace-reps 3
```

The before run used a temporary detached worktree at `b51601b6` as the driver
and a clean extraction build at `/tmp/opencode/vis-before` with the same
fixture directory and options. Each workload ran one discarded warm-up and
five 10-second CPU trials with tracing off, plus three separate 2-second trace
trials. All recorded sink reports were `late=0 ahead=0 worst_ms=0`. No
physical audio device, live profile, network media or perf privilege is used,
and the tool is not a CI timing gate.

## Steady-state CPU and wakeups

Median (min-max) over five 10-second runs per workload. Runtime CPU is from
per-thread `schedstat` as a percentage of one core; the `xmms-classic` column
is the main thread (tid equal to the player pid) and the `ffaudio` column is
the decoder thread. Both are runtime in milliseconds over 10 seconds. The
switch column is the process voluntary context-switch total.

| Workload | Runtime CPU % before | Runtime CPU % after | `xmms-classic` ms before | `xmms-classic` ms after | `ffaudio` ms before | `ffaudio` ms after | Switches before | After |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| short-title | 0.526 (0.520-0.547) | 0.497 (0.483-0.507) | 14.7 (14.5-15.2) | 15.1 (14.1-15.5) | 34.9 (33.8-36.9) | 31.3 (30.8-32.3) | 1727 (1726-1743) | 1727 (1722-1732) |
| long-title | 1.143 (0.945-1.252) | 1.180 (1.110-1.213) | 73.7 (56.7-90.0) | 82.1 (76.2-86.4) | 34.6 (31.5-37.3) | 31.7 (29.4-32.5) | 2279 (2149-2341) | 2366 (2279-2373) |
| vis-analyzer | 1.607 (1.183-1.657) | 1.517 (1.269-1.687) | 119.0 (78.8-123.4) | 110.8 (88.0-128.0) | 37.7 (34.9-39.5) | 37.2 (35.7-37.8) | 2687 (2404-2726) | 2658 (2503-2871) |
| eq-flat | 0.541 (0.528-0.555) | 0.495 (0.485-0.508) | 15.3 (14.8-15.5) | 15.0 (14.7-15.6) | 35.6 (35.2-37.0) | 31.0 (30.6-32.1) | 1728 (1727-1729) | 1728 (1722-1735) |

## Trace stage counts

Counts over each 2-second trace-enabled window, median (min-max) of three
runs. `player.tick` is `player.tick.begin`; `vis.capture` and
`vis.audio-arrival` are the per-chunk capture stages. The visualizer-off
workloads now emit no capture or arrival stages, and their total trace stage
count drops from about 512-606 to 52-148 per 2 seconds. Visualizer analyzer
still emits capture stages because it is an active consumer.

| Workload | `player.tick` before/after | `vis.draw` before/after | `vis.transform` before/after | `vis.capture` before/after | Total stages before/after |
| --- | ---: | ---: | ---: | ---: | ---: |
| short-title | 20 / 20 | 0 / 0 | 0 / 0 | 231 / 0 | 513 / 52 |
| long-title | 20 / 20 | 0 / 0 | 0 / 0 | 230 / 0 | 606 / 148 |
| vis-analyzer | 14 / 19 | 31 / 42 | 43 / 57 | 230 / 230 | 792 / 900 |
| eq-flat | 20 / 20 | 0 / 0 | 0 / 0 | 230 / 0 | 512 / 52 |

## Observations

- Capture gating removes every per-chunk visualization copy when the
  visualizer is off and no Vis plugin, frame poll or vis stream consumes
  frames: `vis.capture`/`vis.audio-arrival` fall from about 230 to 0 per
  2-second trace window and total stages fall by roughly 80-90%. The
  short-title/eq-flat `ffaudio` runtime falls from about 35-36 ms to about
  31 ms per 10 seconds, while `xmms-classic` stays flat, as expected because
  the capture copy ran on the decoder thread.
- The analyzer remains an active consumer and still captures about 230
  chunks per 2 seconds on the direct native S16 path. Its `xmms-classic`
  runtime median is slightly lower and total stages are within run-to-run
  timer variance; the `.4` measurement already noted that analyzer widget
  draw counts rose when the heartbeat/refresh split landed, and this slice
  does not change that 30 Hz draw cadence.
- The host was busy during the before run (starting load average 6.82 versus
  0.75 after), so CPU differences outside the removed copy path are noisy.
  The deterministic evidence is the disappearance of capture stages and the
  drop in decoder-thread runtime; sink reports stayed `late=0 ahead=0
  worst_ms=0`.

## Focused checks

`test-vis-frame` covers the consumer predicate (in-process, stream and
request-format activation), direct interleaved push with trailing zeroing,
duplicate/out-of-order ring selection edges, and the existing ring, format
cache, title revision and seek/clear cases. `test-ffaudio-playlist` includes
`vis-capture-gating-native-s16`, which drives `input_add_vis_pcm()` with no
consumer, an in-process consumer, a pending frame request and a stream
consumer, for both native S16 and converted formats. `test-player-heartbeat`
covers the in-process consumer predicate and tick gating;
`test-visclient`, `test-vis-redraw`, `test-ctrlserver-vis` and the remaining
`test-ffaudio-playlist` cases cover legacy polling, streams, shared
transforms and pause/decode-ahead behavior.
