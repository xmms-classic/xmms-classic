# Player playback CPU and wakeup baseline

Measured for `xmms-classic-4q1l.1` at clean revision
`5b8cb128cad027a640d25ff05587d97380230544` on integration base
`92381524e66ef8e1104875b51b2010531a826de0`. The opt-in tool is
`tools/measure-playback.py`; raw per-trial files stayed in the ignored
`build/playback-measure/baseline/` tree and the committed summary is
[2027-01-01-playback-baseline.json](2027-01-01-playback-baseline.json).

The baseline covers four steady-state local MP3 workloads: short and long
smooth-scrolling titles with the visualizer and equalizer off, the default
analyzer with a short title, and a flat active equalizer with a short title.
It records per-thread CPU and context switches from `/proc`, wall time and
player trace counts. No physical audio device, live profile, network media or
perf privilege is used, and the tool is not part of any CI timing gate.

## Environment and commands

Host: AMD Ryzen 5 3600 (6 cores, 12 logical CPUs), 31,734,200 kB RAM,
Linux 7.3.0-27-generic x86_64, glibc 2.44, GCC 15.3.0, Meson 1.10.1,
Ninja 1.13.2, GTK 4.24.1, GLib 2.90.0, FFmpeg 8.1.2-2ubuntu2, Xvfb 21.1.24,
libasound2t64 1.2.16.1-1ubuntu0.1. Recorded 1-minute load averages were 1.53,
1.32, 0.95 at the start and 0.91, 1.06, 0.94 at the end. The host is shared
and measurements used no CPU pinning.

The build was the Meson `debugoptimized` profile with `ffaudio` enabled and
`-O2 -g`; the recorded sample compile command is `cc -O2 -g -std=gnu17
-Wall -Wpointer-arith ... -fPIC -pthread`. The full command is in the JSON
environment. Fixtures are local 30-second stereo 44.1 kHz 440 Hz MP3 files
at 128 kbps with artist `Artist`; short title `Track` (481,150 bytes,
SHA-256 `a5e23340...`) and long title `Long Track Title That Scrolls Smoothly
Across The Player Window Without Stopping` (481,225 bytes, SHA-256
`f3dfd03c...`).

```sh
just setup debugoptimized
just build debugoptimized
python3 tools/measure-playback.py fixtures \
  --dir build/playback-measure/fixtures --duration 30
python3 tools/measure-playback.py workloads
python3 tools/measure-playback.py run \
  --profile debugoptimized \
  --out build/playback-measure/baseline \
  --combined docs/measurements/2027-01-01-playback-baseline.json \
  --duration 10 --reps 5 --warmup 1 \
  --trace-duration 2 --trace-reps 3
```

`--build DIR` selects an explicit build directory instead of
`build/<profile>`; `--workloads`, `--duration`, `--reps`, `--warmup`,
`--trace-duration`, `--trace-reps`, `--out` and `--combined` configure the
experiment. `--keep-temp` retains private trial directories for debugging.
The tool copies `tools/libvis_sink.so` into each private profile and uses it
as a real-time discard output; the stereo sink extension keeps mono behavior
unchanged. Each trial starts a fresh player with private temporary `HOME`,
`TMPDIR`, XDG directories, `XMMS_USER_DIR`, control socket and a private Xvfb
display (`1440x900x24`), `XMMS_TEST_ISOLATION=1`, `GDK_BACKEND=x11`,
`GSK_RENDERER=cairo`, a private config with CoverViewerXP defaults disabled,
and no abstract socket. Equalizer off means inactive; flat active uses the
`db-v1` gain format with preamp and all ten bands at 0.0 dB. The visualizer
is either the default analyzer (`vis_type=0`) or off (`vis_type=2`).

Each workload ran one discarded warm-up and five 10-second measured CPU
trials with tracing off. A periodic 0.2-second sampler reads per-thread
`/proc/<pid>/task/<tid>/stat` user/system ticks, `schedstat` runtime
nanoseconds and `status` voluntary/nonvoluntary context switches. Separate
2-second trace trials (three per workload) enable `XMMS_TRACE` and count
`player.tick` (`player.tick.begin`), `vis.draw`, `vis.transform`,
`input.draw` and `input.paint` lines written inside their playback window.
Tracing is separated from CPU trials because per-chunk
`vis.audio-arrival`/`vis.capture` stages emit events on every audio chunk
and would otherwise be charged to the measured CPU. All recorded sink
reports were `late=0 ahead=0 worst_ms=0`.

## Steady-state CPU and wakeups

Median (min-max) over five 10-second runs per workload. Runtime CPU is from
per-thread `schedstat`; tick CPU is user plus system `/proc` ticks at 100 Hz.
The standard deviation is for runtime CPU percentage of one core.

| Workload | Runtime CPU s | Runtime CPU % of one core | Tick CPU s | Voluntary switches | Nonvoluntary switches | % stdev |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| short-title | 0.0653 (0.0586-0.0712) | 0.652 (0.586-0.712) | 0.06 (0.05-0.06) | 2163 (2116-2168) | 11 (9-20) | 0.044 |
| long-title | 0.1569 (0.1340-0.1829) | 1.568 (1.340-1.828) | 0.15 (0.12-0.17) | 2999 (2848-3217) | 38 (25-42) | 0.195 |
| vis-analyzer | 0.1418 (0.1277-0.1514) | 1.417 (1.277-1.513) | 0.14 (0.10-0.14) | 2552 (2450-2587) | 29 (16-92) | 0.087 |
| eq-flat | 0.0949 (0.0947-0.0987) | 0.949 (0.947-0.987) | 0.08 (0.08-0.09) | 2179 (2135-2187) | 17 (16-20) | 0.016 |

Wall time was 10.003 s (10.003-10.004) for every workload. The main
`xmms-classic` thread (tid equal to the player pid) and `ffaudio` carried the
measurable steady-state activity; unnamed helper threads that share the
`xmms-classic` name add a few milliseconds and context switches, and `gmain`,
`llvmpipe-*`, pool, pango and persistence threads recorded zero CPU ticks and
zero context switches at the sampling window boundary. The per-thread table
reports the main thread separately from same-name helper threads; process
totals include all threads.

## Per-thread runtime and wakeups

Median (min-max) milliseconds of `schedstat` runtime over the same 10-second
window for the main `xmms-classic` thread and `ffaudio`.

| Workload | `ffaudio` ms | `xmms-classic` main ms | `ffaudio` voluntary switches | `xmms-classic` main voluntary switches | `xmms-classic` main nonvoluntary |
| --- | ---: | ---: | ---: | ---: | ---: |
| short-title | 35.6 (31.7-38.9) | 27.9 (24.5-29.2) | 1149 | 794 | 5 |
| long-title | 34.9 (29.9-40.0) | 118.8 (101.8-140.8) | 1150 | 1628 | 32 |
| vis-analyzer | 36.4 (34.9-38.7) | 103.0 (90.1-110.1) | 1151 | 1181 | 15 |
| eq-flat | 64.1 (63.5-66.2) | 28.5 (27.8-29.6) | 1149 | 811 | 5 |

## Trace stage counts

Counts over each 2-second trace-enabled window, median (min-max) of three
runs. `player.tick` is `player.tick.begin`. Trace totals include all stages,
including the per-chunk visualization capture stages.

| Workload | `player.tick` | `vis.draw` | `vis.transform` | `input.draw` | `input.paint` | Total stages |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| short-title | 149 (96-151) | 0 | 0 | 4 (2-4) | 4 (2-4) | 921 (750-925) |
| long-title | 131 (97-145) | 0 | 0 | 49 (23-58) | 49 (23-58) | 996 (820-1067) |
| vis-analyzer | 84 (29-94) | 7 (1-17) | 76 (28-77) | 9 (2-20) | 9 (2-20) | 986 (639-1063) |
| eq-flat | 148 (133-149) | 0 | 0 | 4 (4-4) | 4 (4-4) | 914 (869-919) |

Timer and draw counts vary with GTK timer coalescing and shared-host
scheduling. The heartbeat averaged about 42-74 ticks per second in these
windows rather than a fixed 100 Hz, so comparisons should use the same tool
and repeated windows rather than single runs.

## Baseline observations

- Short-title playback with visualization and equalizer off costs about
  0.65% of one core and 2163 voluntary switches per 10 seconds across all
  threads (1149 on `ffaudio`, 794 on the main `xmms-classic` thread and the
  rest on unnamed helper threads).
- Long smooth-scrolling titles raise main-thread `xmms-classic` runtime from
  27.9 to 118.8 ms per 10 seconds, add about 834 main-thread voluntary
  switches, and raise `input.draw`/`input.paint` counts from 2/s to about
  24/s.
- The default analyzer raises main-thread `xmms-classic` runtime to 103.0 ms
  per 10 seconds and produces about 38 `vis.transform` events per second;
  `vis.draw` occurs less often because drawing is coalesced.
- Flat active equalizer raises total CPU from 0.652% to 0.949% of one core
  and raises only `ffaudio` runtime from 35.6 to 64.1 ms per 10 seconds
  (+28.5 ms), consistent with processing ten zero-dB bands; the main
  `xmms-classic` thread stays near 28 ms (27.9 to 28.5 ms).
- Trace-enabled runs emitted about 460-500 stage lines per second including
  the per-chunk visualization capture stages. They stay separate from CPU
  measurements so tracer work is not counted as playback CPU. Optimization
  slices should rerun the same command and compare both the CPU JSON and the
  trace counts.

## Tool tests

`tests/test-measure-playback.py` is a standalone contract test for workload
definitions, `/proc` snapshot and delta parsing, trace stage counting,
summary statistics, redaction, profile rendering and CLI wiring. It starts no
player or display and is not a timing gate.

```sh
just test test-measure-playback
```
