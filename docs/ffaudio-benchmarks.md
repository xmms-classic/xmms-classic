# Decoder input benchmarks

`tools/bench-input.py` is the repeatable driver for the
[ffaudio migration measurement protocol](ffaudio-migration.md#measurement-protocol).
It reuses `tests/input-harness.c` but stays outside correctness CI and the
test inventory: it needs no audio hardware and is not a pass/fail gate.

Each trial runs one input plugin in a fresh process with an empty `HOME` and
XDG directories, wrapped in GNU `time`. The driver records raw trials and a
summary with median, p95, minimum, maximum and standard deviation.

## Usage

```sh
just build

python3 tools/bench-input.py fixtures --dir build/input-bench/fixtures
python3 tools/bench-input.py run \
  --plugin-dir build/debug/plugins/Input \
  --fixtures build/input-bench/fixtures \
  --out build/input-bench/legacy \
  --modes unpaced,paced,seek,network-startup,network-stall \
  --processing both --reps 7 --paced-reps 3 --seek-reps 5 --network-reps 5 \
  --save-pcm --combined docs/measurements/ffaudio-bench-legacy.json

python3 tools/bench-input.py run \
  --plugin-dir build/debugoptimized/plugins/Input \
  --fixtures build/input-bench/fixtures \
  --modules mpg123,ffaudio --fixtures-for mp3 \
  --modes unpaced,paced,seek --processing both \
  --eq-interfaces legacy,native --eq-curves benchmark,rock,endpoints \
  --reps 5 --paced-reps 3 --seek-reps 3 \
  --out build/input-bench/eq \
  --combined docs/measurements/ffaudio-bench-eq.json

python3 tools/bench-input.py footprint \
  --plugin-dir build/debug/plugins/Input \
  --modules wav,mpg123,aac,vorbis,ffaudio \
  --tree /path/to/staged/tree --snap /path/to/xmms-classic.snap
```

`--plugin-dir` scans a plugin directory (for example
`build/debug/plugins/Input`); repeat it or
pass `--module NAME=PATH`. `--processing eq` repeats with the plugin's
`set_eq` callback when it exists (`--processing both` runs both). The retired
AAC, WAV, mpg123 and Vorbis plugins had no migrated ffaudio EQ of their own,
so their equalizer coverage uses ffaudio only and the legacy mpg123 comparison
lives in the parity report. The FFmpeg `ffaudio` plugin applies its ten-band
EQ through that callback.
After the decibel migration the callback still takes legacy units and converts
internally, so historical trial units remain comparable. `--eq-interfaces
legacy,native` selects the legacy callback and the optional
`get_iplugin_eq_db_v1` native decibel path; `--eq-curves` selects named
curves whose interface, units, requested gains and effective dB are recorded
in `eq_curves` and each raw trial (`benchmark`, `rock`, `endpoints` and
`flat` are defined in the driver). `--eq-before-play` is emitted automatically for
ffaudio so its stored equalizer is active before the first decoded chunk.

`footprint` measures module bytes, the `ldd` dependency closure, the owning
DPKG packages and their installed sizes, an optional staged tree, and an
optional compressed `.snap` artifact. Package bytes are summed on the same
host/package basis for comparison. All JSON, terminal and failure outputs,
including persisted helper `.log` files and intermediate helper result files,
replace the repository root, `$HOME`, plugin directories (including parent
directories of explicit `--module NAME=PATH` paths), fixture directories,
staged tree and Snap parent directories, and output paths with `<checkout>`,
`<home>`, `<plugin-dir>`, `<fixtures>`, `<tree-dir>`, `<snap-dir>` and `<out>`
so personal and checkout paths are not recorded in tracked evidence. Captured
helper, FFmpeg and helper-build subprocess diagnostics are redacted before they
are written or printed. Module and artifact basenames are kept.

## Fixtures and provenance

Fixtures use the documented FFmpeg lavfi command:

```sh
ffmpeg -nostdin -loglevel error -y -f lavfi \
  -i sine=frequency=997:sample_rate=44100:duration=30 -ac 2 bench.<ext>
```

They are generated locally, with no third-party content. The manifest
records hashes, commands, FFmpeg version and a generated-content license
note.

| Fixture | Bytes | SHA-256 | Documented hash |
| --- | ---: | --- | --- |
| `bench.wav` | 5,292,078 | `71383cb18fdc318cfb8f285e280462416fe829a55bebc4a17fcb8abd0c4aba1a` | match |
| `bench.mp3` | 480,906 | `952267983328c59f26ba413fae0034045e834df374f8b5b68465b4abc29aa983` | match |
| `bench.m4a` | 486,466 | `638f849722dcf286674119fb7984175674195ff7479cad3655bed98b15c3c9ea` | match |
| `bench.ogg` | 89,840 | `38a71a305f303929f70355bf5f38f65f6066e51d0b8b8c5f0927b7fa91d78adb` | exception |
| `bench-stereo.wav` | 882,078 | `939442b3a9970a534088c33ea85421eba6b7d3473c84a1c29863220c61ce4517` | match |

`bench-stereo.wav` uses a 5-second 997 Hz sine panned to the left channel:

```sh
ffmpeg -nostdin -loglevel error -y -f lavfi \
  -i sine=frequency=997:sample_rate=44100:duration=5 \
  -filter_complex '[0:a]pan=stereo|c0=c0|c1=0*c0[a]' -map '[a]' -ac 2 \
  bench-stereo.wav
```

The Ogg Vorbis exception: libogg randomizes the stream serial unless
`-fflags +bitexact` is passed. The documented OGG hash came from one
unpinned encoding, so re-encoding cannot reproduce it. The driver pins the
serial with `-fflags +bitexact` and records the mismatch and reason in the
manifest; the decoded audio is the same.

A reference PCM decode is generated by FFmpeg for each fixture. Lossless
WAV and AAC-in-M4A compare byte-exact to it; lossy MP3 differs as expected
between mpg123 and FFmpeg. WAV and AAC also pass exact post-seek reference
checks. MP3 seeks land at 10.013 s and match the workload position, with
decoder-specific sample differences from FFmpeg documented in the raw
trials. The current driver reports changed bytes in `reference_exact`, so
same-length lossy differences such as legacy Vorbis are not marked exact.

## Current integrated measurements

The 2026-12-31 run at revision `c63fa80` covers the integrated legacy and
ffaudio modules, Vorbis, loopback HTTP for legacy and ffaudio, package
footprint, equalizer legacy/native paths and the stereo channel-isolation fix.
See [the current report](measurements/2026-12-31-ffaudio-performance.md) and
the raw JSON files `ffaudio-bench-current.json`, `ffaudio-bench-eq.json`,
`ffaudio-bench-stereo-before.json`, `ffaudio-bench-stereo-fixed.json` and
`ffaudio-bench-footprint.json`. The legacy file below is retained unchanged.
The [Vorbis retirement report](measurements/2026-12-31-vorbis-retirement.md)
records the Ogg HTTP startup fix, parity checks and rollback revision; the
legacy Vorbis module was removed and the remaining budget sign-off stays
open.
Ticket `xmms-classic-tqz.27` retires the legacy mpg123 module; its benchmark
workloads remain reproducible against rollback revision
`669e4b298ad1d0599a8e0f7c76f03fe2ff3a94d9` and the driver keeps the `mpg123`
fixture mapping for that purpose. The reports' proposed retirement budgets
are still not signed off, and the mpg123 equalizer migration comparison is in
[`2026-12-31-mpg123-eq-parity.md`](measurements/2026-12-31-mpg123-eq-parity.md).

## Initial legacy measurements

Measured at revision `4d2bfddd` (clean tree) on an AMD Ryzen 5 3600,
Ubuntu 26.10, GCC 15.3.0, GTK 4.24.1, GLib 2.90.0, FFmpeg 8.1.2
(libavformat 62.12.102, libavcodec 62.28.102, libavutil 60.26.102,
libswresample 6.3.102). The benchmark build used the historical default optimization flags:
`-g -O2 -Wall -Wpointer-arith -finline-functions
-Wno-error=incompatible-pointer-types -ffast-math -funroll-all-loops`.
The output sink was the input-harness virtual S16 sink: unpaced has a 64 KiB
always-free buffer; paced has a 64 KiB buffer with a real-time byte clock.
Fixtures were in the page cache; each process used empty HOME/XDG state and
was not CPU-pinned. CPU and peak RSS are GNU time values for the whole
process (including GTK/library startup), so they exceed decode-only figures
in `ffaudio-migration.md`.

Each cell is median (min–max) unless noted; raw trial JSON has p95 and
standard deviation. One warm-up process preceded the measured trials.

### Decode-to-sink throughput (unpaced, 30 s fixtures)

| Input | First PCM ms | EOF ms | CPU s | Peak RSS KiB | Frames | Realtime factor | PCM vs FFmpeg |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| WAV | 0.117 (0.103–0.128) | 7.545 (7.515–8.566) | 0.05 | 38,788 | 1,323,000 | 3976× | exact |
| mpg123 | 0.376 (0.353–0.409) | 42.281 (39.765–43.792) | 0.08 | 39,692 | 1,323,648 | 710× | lossy difference |
| mpg123 + EQ | 0.371 (0.316–0.500) | 41.669 (40.461–44.416) | 0.08 | 39,716 | 1,323,648 | 720× | lossy difference |
| AAC in M4A | 1.592 (1.448–1.877) | 21.236 (20.965–23.082) | 0.08 | 59,560 | 1,323,008 | 1413× | exact |

### Paced playback (2 s real-time window, effects disabled/enabled)

| Input | CPU s | CPU/wall | Peak RSS KiB | Stop ms | PCM frames |
| --- | ---: | ---: | ---: | ---: | ---: |
| WAV | 0.04 | 0.019 | 24,952 | 5.016 (1.291–7.743) | 103,936 |
| mpg123 | 0.05 | 0.024 | 25,076 | 5.297 (4.213–6.768) | 104,256 |
| mpg123 + EQ | 0.04 | 0.019 | 25,184 | 6.916 (2.853–7.683) | 104,256 |
| AAC in M4A | 0.06 | 0.029 | 45,888 | 0.108 (0.089–0.187) | 104,525 |

GNU time resolution is 0.01 s on this host, so paced CPU medians are coarse;
raw trials retain every process value.

### Seek to 10 s

| Input | `seek` call ms | Request to first PCM ms | First position ms | Stop ms | Post-seek PCM |
| --- | ---: | ---: | ---: | ---: | --- |
| WAV | 10.069 (10.065–10.216) | 0.009 (0.008–0.013) | 10,011 | 5.033 | exact reference |
| mpg123 | 10.079 (10.078–10.084) | 0.182 (0.176–0.187) | 10,013 | 0.160 | lossy difference |
| mpg123 + EQ | 10.075 (10.069–11.950) | 0.143 (0.129–2.631) | 10,013 | 0.121 | lossy difference |
| AAC in M4A | 0.011 (0.010–0.012) | 0.072 (0.066–0.075) | 10,007 | 0.048 | exact reference |

The legacy WAV and mpg123 `seek` calls poll with a 10 ms sleep, so the call
returns after the first post-seek PCM has already been emitted; the request
timestamp is measured before calling `seek`.

### Loopback HTTP radio

A local Python HTTP server delayed response headers by a fixed 300 ms for
startup trials and held a connection open without headers for stalled
trials. Only mpg123 has a built legacy HTTP radio plugin in this worktree.

| Case | First PCM ms | `play_file` call ms | Stop ms | CPU s | Peak RSS KiB |
| --- | ---: | ---: | ---: | ---: | ---: |
| startup, effects off | 303.736 (302.193–306.662) | 0.078 (0.041–0.176) | 8.372 (6.597–9.788) | 0.02 | 25,752 |
| startup, EQ | 302.371 (302.213–303.753) | 0.063 (0.052–0.084) | 9.381 (8.064–9.556) | 0.02 | 25,552 |
| stalled, effects off | — | 0.044 (0.039–0.072) | 11.298 (11.089–12.094) | 0.02 | 25,196 |
| stalled, EQ | — | 0.052 (0.042–0.062) | 11.626 (11.326–12.189) | 0.02 | 25,348 |

`play_file` returns before network I/O completes on the worker thread in all
trials. The provisional local stop target of 250 ms, the one-second network
stop target (including stalled connections), and the 250 ms worker-dispatch
target all pass for these legacy plugins. These are observations against
provisional targets, not approved retirement budgets.

### Package footprint

The dependency closure includes the built `libxmms.so` base, matching how
the modules load into the player. Sizes are from the host's installed
packages; `dependency package installed bytes` sums full DPKG package
installed sizes and therefore includes shared base packages. The AAC module
adds the FFmpeg closure (65 extra packages beyond the WAV/mpg123 base).

| Module | Module bytes | Closure entries | Dependency file bytes | Dependency package installed bytes | Packages |
| --- | ---: | ---: | ---: | ---: | ---: |
| WAV | 50,456 | 112 | 66,561,976 | 80,770,048 | 100 |
| mpg123 | 672,616 | 114 | 67,890,712 | 80,770,048 | 100 |
| AAC | 208,104 | 185 | 186,160,352 | 207,624,192 | 167 |

Compressed Snap bytes were not measured in this run because no Snap
artifact was built in this worktree. The footprint command accepts `--snap`
and `--tree` so package comparisons can be added from matching staged
artifacts.

## Raw trials and summary format

The historical run is
[`docs/measurements/ffaudio-bench-legacy.json`](measurements/ffaudio-bench-legacy.json)
(schema `xmms-bench-input-v1`). It contains `environment`, `fixtures`,
`footprint`, `groups` (summary statistics), `pcm_comparisons`,
`budget_checks` and `trials` (all 96 raw trial objects: 16 warm-ups and 80
measured). Current runs use schema `xmms-bench-input-v2`, adding `eq_curves`,
per-trial `eq` metadata, `eq_pcm_comparisons`, channel peak/RMS and
reference-difference statistics while retaining the raw trial layout. The
footprint command writes schema `xmms-bench-footprint-v1`.

Each trial object records the exact command, module and fixture SHA-256,
start and finish timestamps, exit code, GNU time fields (`wall_seconds`,
`user_seconds`, `system_seconds`, `cpu_seconds`, `max_rss_kb`,
`cpu_percent`) and the helper result (monotonic timings, PCM frame count,
SHA-256, peak/RMS, format/duration checks, reference comparison fields and
seek validation). The local run directory `build/input-bench/legacy/` also
keeps one JSON file per trial under `raw/`, `summary.json`,
`environment.json`, `combined.json`, logs, and saved decoded PCM under
`pcm/` when `--save-pcm` is used; build output is not committed.

## Gaps and follow-ups

- The Vorbis baseline was measured locally in the 2026-12-31 run once the
  development headers were present. Pinned CI and FFmpeg 6.1 runtime coverage
  remain separate evidence.
- Loopback tests cover plain HTTP startup and stalled connections for mpg123
  and ffaudio, not ICY metadata, redirects, disconnects, HTTPS, or multiple
  simultaneous sources. The 1807 ms ffaudio Ogg HTTP startup regression was
  traced to repeated probe requests and fixed by reusing buffered response
  data for seeks; the retirement report records one request and about 303 ms
  under the same 300 ms delay, versus 302 ms for legacy Vorbis.
- Input processing is measured for mpg123 and ffaudio through the legacy
  callback and native dB path for the named curves. The stereo channel-isolation
  fix is measured separately on a left-only fixture. ReplayGain and downmix
  workloads remain separate.
- Compressed Snap bytes are recorded in
  [ffaudio package validation](measurements/2026-12-31-ffaudio-packages.md)
  (200,548,352 bytes for the strict core24 artifact); staged-tree size is in
  `ffaudio-bench-footprint.json`. The footprint command keeps `--snap` for a
  local matching artifact.
- Retirement budget approval remains a human review gate. The current report
  proposes budgets from measured variance; they are not signed off, and the
  driver does not enforce them.
