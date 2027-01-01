# Zero-dB equalizer band skip

Measurement evidence for `xmms-classic-4q1l.7`. Both runs used the integration
base `62a1901f0d63c0cc1aa11cb1b243c216ddd266c4`; the "before" run used the
unchanged ffaudio equalizer and the "after" run used the worktree with the
active-band implementation. The working tree was dirty for both runs because
the benchmark `flat` curve definition and implementation changes were present
as uncommitted edits. Host and tool versions match the
[playback baseline](2027-01-01-playback-baseline.md) and the
[ffaudio performance report](2026-12-31-ffaudio-performance.md): AMD Ryzen 5
3600 (6 cores, 12 logical CPUs), Linux 7.3.0-27-generic, GCC 15.3.0, Meson
1.10.1, FFmpeg 8.1.2, GTK 4.24.1, GLib 2.90.0. The build was the Meson
`debugoptimized` profile with ffaudio enabled (`-O2 -g`). Measurements used no
CPU pinning on a shared host; recorded 1-minute load averages were 1.96, 1.51,
1.48 to 0.92, 1.35, 1.44 at the start and end of the playback-before run, 2.26,
2.02, 1.70 to 1.91, 2.19, 1.83 for playback-after, 1.32, 1.43, 1.46 to 3.54,
2.00, 1.65 for benchmark-before, and 1.91, 2.19, 1.83 to 1.14, 1.88, 1.75 for
benchmark-after.

Raw summary and trial evidence is in
[playback before](2027-01-01-eq-zero-band-skip-playback-before.json),
[playback after](2027-01-01-eq-zero-band-skip-playback-after.json),
[benchmark before](2027-01-01-eq-zero-band-skip-bench-before.json) and
[benchmark after](2027-01-01-eq-zero-band-skip-bench-after.json). Local raw
directories and fixtures remain in the ignored `build/` tree.

## Commands

```sh
just setup debugoptimized
just build debugoptimized
python3 tools/measure-playback.py fixtures \
  --dir build/playback-measure/fixtures --duration 30
python3 tools/measure-playback.py run \
  --profile debugoptimized \
  --out build/playback-measure/eq-skip-before \
  --combined build/playback-measure/eq-skip-before.json \
  --workloads short-title,eq-flat \
  --duration 10 --reps 5 --warmup 1 \
  --trace-duration 2 --trace-reps 3
python3 tools/bench-input.py fixtures --dir build/input-bench/fixtures
python3 tools/bench-input.py run \
  --plugin-dir build/debugoptimized/plugins/Input \
  --fixtures build/input-bench/fixtures \
  --modules ffaudio --fixtures-for mp3 \
  --modes unpaced,paced --processing both \
  --eq-interfaces legacy,native --eq-curves flat,benchmark \
  --reps 5 --paced-reps 2 \
  --out build/input-bench/eq-skip-before \
  --combined build/input-bench/eq-skip-before.json
```

The same two measurement commands were repeated after the change with
`eq-skip-after` output paths. The `flat` curve was added to the input benchmark
with preamp 0 dB and all ten bands at 0 dB so the flat-active case is explicit;
`benchmark` remains the mixed curve with bands 3 and 6 at 0 dB.

## Player steady-state CPU and wakeups

Median (min-max) over five 10-second runs per workload, tracing disabled.
Runtime CPU is from per-thread `schedstat` and is shown both as total process
runtime and as the `ffaudio` thread milliseconds. Tick CPU is user plus system
`/proc` ticks. Wall time was 10.003 s for every workload and the recorded sink
reports were `late=0 ahead=0 worst_ms=0`.

| Run | Workload | Total runtime CPU s | CPU % of one core | Tick CPU s | `ffaudio` ms | `xmms-classic` ms | `ffaudio` voluntary | `xmms-classic` voluntary |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| before | short-title | 0.0878 (0.0665-0.1170) | 0.878 | 0.08 (0.06-0.09) | 48.1 (35.7-63.8) | 35.8 | 1151 | 759 |
| before | eq-flat | 0.0944 (0.0941-0.0976) | 0.944 | 0.08 (0.07-0.09) | 63.1 (62.6-66.3) | 28.6 | 1149 | 803 |
| after | short-title | 0.0967 (0.0664-0.1160) | 0.967 | 0.09 (0.05-0.10) | 52.7 (35.4-63.8) | 39.6 | 1153 | 762 |
| after | eq-flat | 0.0691 (0.0634-0.0766) | 0.691 | 0.06 (0.05-0.07) | 37.9 (34.8-41.9) | 28.6 | 1151 | 802 |

`xmms-classic` values are the main thread (tid equal to the player pid),
excluding same-name helper threads. Before the change, flat active equalizer
raised the `ffaudio` thread from 48.1 to 63.1 ms per 10 seconds while the UI
thread stayed near 29 ms. After the
change, flat active `ffaudio` runtime is 37.9 ms and total CPU is 0.691% of one
core, within the short-title EQ-off run variation. Wakeup counts are unchanged
because this slice only removes per-sample filter work; it does not alter the
producer wait path. Trace `player.tick` medians were 140 before and 122-135
after, and `input.draw`/`input.paint` stayed at 4-6 per 2-second window.

## Input benchmark

30-second `bench.mp3` fixture, median over five unpaced and two paced measured
trials after warm-up. Unpaced CPU is GNU time user plus system seconds at 0.01 s
resolution; realtime factor is the 30 s duration divided by median EOF time.

| Run | Curve | Interface | Unpaced first PCM ms | Unpaced EOF ms | Unpaced CPU s | Realtime | Paced CPU s | Peak RSS KiB |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| before | none | - | 0.826 (0.673-0.861) | 44.649 (41.365-52.828) | 0.14 | 672× | 0.075 | 58,176 / 44,740 |
| before | flat | legacy | 0.765 (0.483-1.896) | 128.553 (114.618-138.108) | 0.24 | 233× | 0.05 | 58,352 / 44,816 |
| before | flat | native | 0.578 (0.450-0.708) | 112.181 (111.215-117.435) | 0.19 | 267× | 0.055 | 58,104 / 44,672 |
| before | benchmark | legacy | 0.604 (0.478-0.660) | 112.210 (110.966-113.478) | 0.20 | 267× | 0.06 | 58,264 / 44,772 |
| before | benchmark | native | 0.589 (0.462-0.775) | 112.710 (110.723-113.960) | 0.19 | 266× | 0.06 | 58,180 / 44,454 |
| after | none | - | 0.570 (0.539-0.766) | 40.969 (39.782-43.124) | 0.12 | 732× | 0.05 | 58,256 / 44,758 |
| after | flat | legacy | 0.617 (0.555-0.637) | 40.920 (39.960-42.995) | 0.12 | 733× | 0.05 | 58,340 / 44,920 |
| after | flat | native | 0.612 (0.575-0.714) | 39.904 (39.804-41.069) | 0.12 | 752× | 0.05 | 58,032 / 44,870 |
| after | benchmark | legacy | 0.615 (0.581-0.660) | 96.936 (96.028-97.775) | 0.18 | 310× | 0.05 | 58,412 / 44,686 |
| after | benchmark | native | 0.584 (0.469-0.633) | 96.749 (95.740-101.607) | 0.18 | 310× | 0.055 | 58,416 / 44,304 |

Flat active unpaced decode drops from 112-129 ms to 39.9-40.9 ms and equals
the EQ-off 41.0 ms result; flat native is even slightly faster than the no-EQ
run within host variation. The mixed `benchmark` curve drops from 112 ms to
97 ms because its two zero-dB bands are now skipped while its eight nonzero
bands keep the full filter chain. Paced CPU remains at the benchmark's coarse
0.05 s resolution and stop times stay in the same 0.09-0.15 ms range.

## Bit-exact output evidence

All measured unpaced `ffaudio` MP3 outputs kept the same SHA-256 before and
after across legacy and native interfaces: no-EQ and `flat` produced
`f3cba51cfae8f9c32e716b30779aea291dcd1159c5b47ddcbad7fe6ad15fe45b`, and
`benchmark` produced
`6c6b24b2c68234647093225c247a5d2ce82da97c8459d1a77e35a4ce4525d96d`.
The focused `test-ffaudio` suite covers a direct full-cascade reference for
mixed zero and nonzero curves, preamp-only flat curves, poisoned inactive-band
history, mixed-curve legacy/native parity and stereo channel isolation.

## Tool tests and limitations

`tools/bench-input.py --help` lists `flat` with the other named curves, and
`tests/test-nightly-workflow.sh` mocks the benchmark driver contract without
timing assertions. This report is local shared-host evidence and is not a CI
timing gate; no pinned-image or remote CI measurement was run from this child
worktree.
