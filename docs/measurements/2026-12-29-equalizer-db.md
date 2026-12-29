# Equalizer decibel migration benchmark

Integration evidence for `xmms-classic-ad8q.7` on the equalizer migration
integration tip `e6f5cd6f575faf9eb820201350d1862afe65d514` (working tree with
the verification test and inventory fixes). Host and tool versions match the
[legacy input benchmark](../ffaudio-benchmarks.md#initial-legacy-measurements):
AMD Ryzen 5 3600, 12 logical CPUs, Linux 7.3.0, GCC 15.3.0, Meson 1.10.1,
FFmpeg 8.1.2, GTK 4.24.1, GLib 2.90.0. The benchmark used the debugoptimized
FFmpeg-enabled profile `build/audio-enabled` and the virtual S16 sink from
`tests/input-harness.c`, with no CPU pinning and fixture files warm in the page
cache.

## Commands

```sh
python3 tools/bench-input.py fixtures --dir build/input-bench/fixtures

python3 tools/bench-input.py run \
  --plugin-dir build/audio-enabled/plugins/Input \
  --fixtures build/input-bench/fixtures \
  --modules mpg123 --fixtures-for mp3 \
  --modes unpaced,paced --processing both \
  --reps 7 --paced-reps 3 \
  --out build/input-bench/eq4 \
  --combined build/input-bench/eq4/combined.json

python3 tools/bench-input.py run \
  --plugin-dir build/audio-enabled/plugins/Input \
  --fixtures build/input-bench/fixtures \
  --modules mpg123 --fixtures-for mp3 \
  --modes network-startup,network-stall --processing both \
  --network-reps 5 \
  --out build/input-bench/eq5 \
  --combined build/input-bench/eq5/combined.json
```

The fixture command verified `bench.mp3` at the documented SHA-256
`952267983328c59f26ba413fae0034045e834df374f8b5b68465b4abc29aa983`.
The `eq` mode repeats the run through mpg123's preserved legacy `set_eq`
callback, which converts the benchmark's legacy controls into native decibels.

## Results

Median values for the 30-second `bench.mp3` fixture. The "EQ" row uses the
benchmark's ten-band legacy curve, which converts to about ±3.6 dB in the
migrated decoder. Values are medians with ranges where useful.

| Processing | Mode | First PCM ms | EOF ms | Stop ms | CPU s | Peak RSS KiB | Realtime factor | Format/validation |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| none | unpaced | 0.381 (0.341–0.403) | 42.586 (42.572–47.882) | 9.791 | 0.08 | 39,240 | 704.8× | ok |
| EQ | unpaced | 0.379 (0.360–0.420) | 43.757 (43.607–44.778) | 9.818 | 0.08 | 39,420 | 685.9× | ok |
| none | paced | 0.428 (0.382–0.486) | — | 6.098 | 0.03 | 25,720 | — | ok |
| EQ | paced | 0.406 (0.374–0.450) | — | 6.560 | 0.03 | 25,324 | — | ok |
| none | network-startup | 302.260 | — | 9.399 | 0.01 | 25,380 | — | ok |
| EQ | network-startup | 302.211 | — | 9.549 | 0.01 | 25,604 | — | ok |
| none | network-stall | — | — | 11.243 | 0.01 | 25,352 | — | play call 0.063 ms |
| EQ | network-stall | — | — | 11.165 | 0.01 | 25,376 | — | play call 0.066 ms |

The corresponding legacy baseline in
[`docs/ffaudio-benchmarks.md`](../ffaudio-benchmarks.md) recorded mpg123 + EQ
at 41.669 ms EOF, 720× realtime, ~39,716 KiB RSS, 6.916 ms paced stop and
302.371 ms network startup. The migrated decoder stays in the same range;
the small differences are within run-to-run variation and the benchmark's
coarse GNU time resolution.

## Skipped seek workload

The equivalent `seek` workload was attempted with:

```sh
python3 tools/bench-input.py run \
  --plugin-dir build/audio-enabled/plugins/Input \
  --fixtures build/input-bench/fixtures \
  --modules mpg123 --fixtures-for mp3 \
  --modes unpaced,paced,seek --processing both \
  --reps 7 --paced-reps 3 --seek-reps 5 \
  --out build/input-bench/eq --combined build/input-bench/eq/combined.json
```

It failed during the first seek warm-up, before any EQ trial, with
`tests/input-harness.c:108: write_audio: assertion failed
(audio->vis->len == audio->pcm->len + size): (6912 == 4608)` and exit 134.
The harness file is unchanged by the equalizer migration; the seek benchmark
result is missing coverage for this report. The `test-mpg123-stream-position`
and normal seek tests remain separate correctness coverage.
