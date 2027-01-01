# ffaudio decoder and equalizer performance

Measured at clean revision `c63fa80fa74ec6ec1e7746e5c4fadb70048c6e9f`
(`test(tools): benchmark decoder and equalizer paths`) on the integration
base `b6da7ed8ccb1e5b3e28312018ef2a4a70fe5b3f3`. The committed driver produced
the current, equalizer, stereo-fix and footprint runs; the historical
`ffaudio-bench-legacy.json` file was not modified and still holds its 96 raw
trials (16 warm-ups and 80 measured trials) from `4d2bfddd`.

The measurements cover startup, seeks, decode throughput, paced CPU, peak
RSS, loopback HTTP radio startup and stalls, package footprint, equalizer
migration paths, and the stereo equalizer channel-isolation fix. Raw trial
evidence is in the JSON files linked below; local per-trial logs, saved PCM
and temporary homes stay in the ignored `build/input-bench/` tree.

## Environment and commands

Host: AMD Ryzen 5 3600 (6 cores, 12 logical CPUs), 31,734,256 kB RAM,
Linux 7.3.0-23-generic x86_64, glibc 2.44, GCC 15.3.0, Meson 1.10.1,
Ninja 1.13.2, GTK 4.24.1, GLib 2.90.0, FFmpeg 8.1.2 (libavformat
62.12.102, libavcodec 62.28.102, libavutil 60.26.102, libswresample
6.3.102), libogg 1.3.6, libvorbis 1.3.7. Packages were
`libgtk-4-1 4.24.1+ds-1`, `libglib2.0-0t64 2.90.0-12.90.0-1`,
`libavformat62 7:8.1.2-2ubuntu2`, `libavcodec62 7:8.1.2-2ubuntu2`,
`libavutil60 7:8.1.2-2ubuntu2`, `libswresample6 7:8.1.2-2ubuntu2`,
`ffmpeg 7:8.1.2-2ubuntu2`, `libvorbisfile3 1.3.7-3build2`,
`libvorbis0a 1.3.7-3build2`, `libogg0 1.3.6-2`,
`libasound2t64 1.2.16.1-1ubuntu0.1` and `libmikmod3 3.3.13-1build1`.

The build was the Meson `debugoptimized` profile with AAC, ffaudio and Vorbis
enabled (`-Daac=enabled -Dffaudio=enabled -Dvorbis=enabled`; `-Daac` is now a
deprecated compatibility no-op). The sample
ffaudio compile command was
`cc -O2 -g -std=gnu17 -Wall -Wpointer-arith ... -fPIC -pthread`; the full
command is in each JSON environment. Measurements used the
`tests/input-harness.c` virtual S16 sink: unpaced mode has a 64 KiB always-free
buffer, paced mode has a 64 KiB buffer with a real-time byte clock. Each trial
is a fresh process with an empty `HOME` and XDG directories, wrapped in GNU
`time` (`%e %U %S %M %P %x`, 0.01 s CPU resolution), with fixtures warm in the
page cache and no CPU pinning. The host is a shared desktop; recorded
1-minute load averages were 2.67 to 1.34 during the main run, 3.44 to 2.21
during the equalizer run, and 2.20 to 1.91 during the stereo-fix runs. Raw
JSON keeps every trial's command, timestamps, module and fixture SHA-256,
GNU time fields, monotonic timings and PCM validation fields. Statistics are
median (min-max); raw trials also contain p95 and standard deviation.

```sh
python3 tools/bench-input.py fixtures --dir build/input-bench/fixtures

python3 tools/bench-input.py run \
  --plugin-dir build/debugoptimized/plugins/Input \
  --fixtures build/input-bench/fixtures \
  --out build/input-bench/current \
  --modes unpaced,paced,seek,network-startup,network-stall \
  --processing none --reps 7 --paced-reps 3 --seek-reps 5 --network-reps 5 \
  --save-pcm --combined docs/measurements/ffaudio-bench-current.json

python3 tools/bench-input.py run \
  --plugin-dir build/debugoptimized/plugins/Input \
  --fixtures build/input-bench/fixtures \
  --modules mpg123,ffaudio --fixtures-for mp3 \
  --out build/input-bench/eq --modes unpaced,paced,seek \
  --processing both --eq-interfaces legacy,native \
  --eq-curves benchmark,rock,endpoints \
  --reps 5 --paced-reps 3 --seek-reps 3 \
  --combined docs/measurements/ffaudio-bench-eq.json

python3 tools/bench-input.py footprint \
  --plugin-dir build/debugoptimized/plugins/Input \
  --modules wav,mpg123,aac,vorbis,ffaudio \
  --tree build/input-bench/stage \
  --out docs/measurements/ffaudio-bench-footprint.json
```

Stereo-fix modules were built from commits `265d7ae0` (before) and
`974abb5d` (fixed), whose only difference is
`Input/ffaudio/equalizer.c`, `equalizer.h` and the channel-isolation test.
Both were measured with the legacy callback and the `benchmark` curve on the
5-second left-only stereo fixture:

```sh
python3 tools/bench-input.py run \
  --module ffaudio=/tmp/opencode/stereo-before/src/build/Input/libffaudio.so \
  --fixtures build/input-bench/fixtures --fixtures-for stereo \
  --modes unpaced,paced --processing eq --eq-interfaces legacy \
  --eq-curves benchmark --reps 5 --paced-reps 2 --allow-pcm-mismatch \
  --out build/input-bench/stereo-before \
  --combined docs/measurements/ffaudio-bench-stereo-before.json
```

The fixed run used the same command without `--allow-pcm-mismatch` and with
the `974abb5d` module. Module SHA-256 values in the raw trials are
`73ab9d2e...` (before) and `ac018f05...` (fixed).

## Fixtures and PCM validation

Fixtures are locally generated with FFmpeg lavfi; no third-party content is
stored. The four original hashes and the Ogg hash exception are documented in
[ffaudio-benchmarks.md](../ffaudio-benchmarks.md#fixtures-and-provenance).
The new left-only stereo fixture is `bench-stereo.wav`, 882,078 bytes,
SHA-256 `939442b3a9970a534088c33ea85421eba6b7d3473c84a1c29863220c61ce4517`,
generated from a 5-second 997 Hz sine panned to `c0=c0|c1=0*c0`; its FFmpeg
reference is 220,500 stereo frames with right peak zero.

All unpaced and seek trials reported S16, 44100 Hz, two channels and the
expected duration; paced trials produced the expected real-time slice. The
unprocessed PCM comparison is:

| Fixture | Decoders | PCM result |
| --- | --- | --- |
| WAV | `wav` / `ffaudio` | Byte-identical; both match the FFmpeg reference (`9a3d026d...`). |
| AAC in M4A | `aac` / `ffaudio` | Byte-identical (`1ad28411...`); 1,323,000 frames, max sample difference 0 from the 1,323,008-frame CLI reference (32-byte container-duration trim difference). |
| MP3 | `mpg123` / `ffaudio` | Different lossy decoders as expected; `ffaudio` matches the FFmpeg reference exactly (`f3cba51c...`), `mpg123` has 1,323,648 frames and max sample difference 2,748 (`f1f7e8ab...`). |
| Ogg Vorbis | `vorbis` / `ffaudio` | `ffaudio` matches the FFmpeg reference exactly (`acc10e7e...`); legacy `vorbis` differs by at most 1 S16 LSB in 602 bytes (`e41cf300...`), with the same frame count. |

The benchmark report now counts changed bytes when deciding `reference_exact`;
this corrected the earlier report's false "exact" result for a same-length
Vorbis mismatch. WAV and AAC seek outputs match the reference at the 10 s
target (AAC seek at 10,007 ms, WAV at 10,011 ms). MP3 and Vorbis seek to their
decoder-aligned positions (mpg123 10,013 ms, ffaudio mp3 10,005 ms, ffaudio
ogg 10,011 ms, legacy Vorbis 10,020 ms).

## Decode-to-sink throughput (unpaced, 30 s fixture)

Median (min-max) per group over seven measured trials after one warm-up.

| Module | Fixture | First PCM ms | EOF ms | CPU s | Peak RSS KiB | Frames | Realtime factor |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| WAV | wav | 0.132 (0.120-0.153) | 7.549 (7.512-7.616) | 0.07 | 38,512 | 1,323,000 | 3974× |
| mpg123 | mp3 | 0.393 (0.359-0.478) | 44.726 (42.587-45.815) | 0.11 | 38,984 | 1,323,648 | 671× |
| AAC | m4a | 4.956 (4.837-5.026) | 25.300 (24.252-25.900) | 0.11 | 59,800 | 1,323,000 | 1186× |
| Vorbis | ogg | 0.712 (0.686-0.757) | 32.394 (31.330-34.578) | 0.10 | 39,384 | 1,323,000 | 926× |
| ffaudio | wav | 1.260 (1.155-1.422) | 8.933 (8.750-9.900) | 0.09 | 59,380 | 1,323,000 | 3358× |
| ffaudio | mp3 | 0.596 (0.465-0.658) | 40.930 (39.802-42.279) | 0.12 | 58,544 | 1,323,000 | 733× |
| ffaudio | m4a | 4.891 (4.822-5.567) | 24.536 (24.302-25.736) | 0.11 | 59,936 | 1,323,000 | 1223× |
| ffaudio | ogg | 1.640 (1.509-1.881) | 19.690 (19.606-20.671) | 0.10 | 59,628 | 1,323,000 | 1524× |

The legacy Vorbis baseline is now measured locally (previously unavailable
because the development package was missing). On this workload ffaudio is
slower for WAV: its unpaced EOF median is 8.933 ms versus 7.549 ms (about 18%
slower; first PCM 1.260 ms versus 0.132 ms). It decodes MP3 about 8% faster
(40.930 versus 44.726 ms), AAC about 3% faster (24.536 versus 25.300 ms), and
Vorbis about 39% faster (19.690 versus 32.394 ms, though its first PCM is
slower at 1.640 versus 0.712 ms). Its warm process footprint is about 20 MiB
larger because the FFmpeg libraries are loaded.

## Paced playback (2 s window)

| Module | Fixture | CPU s | CPU/wall | Peak RSS KiB | Stop ms | Frames |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| WAV | wav | 0.03 | 0.0145 | 24,480 | 2.247 (1.656-3.017) | 103,936 |
| mpg123 | mp3 | 0.04 | 0.0193 | 24,976 | 6.854 (1.688-7.949) | 104,256 |
| AAC | m4a | 0.06 | 0.0290 | 46,512 | 0.079 (0.078-0.109) | 104,524 |
| Vorbis | ogg | 0.03 | 0.0145 | 24,648 | 10.232 (8.877-10.562) | 104,000 |
| ffaudio | wav | 0.05 | 0.0242 | 45,908 | 0.104 (0.097-0.118) | 104,294 |
| ffaudio | mp3 | 0.05 | 0.0242 | 45,092 | 0.107 (0.099-0.110) | 104,540 |
| ffaudio | m4a | 0.06 | 0.0290 | 46,748 | 0.082 (0.077-0.109) | 104,423 |
| ffaudio | ogg | 0.05 | 0.0242 | 45,136 | 0.216 (0.209-0.237) | 104,396 |

GNU time's 0.01 s resolution makes paced CPU coarse; raw trials retain each
process value. All paced and local stops are far below the provisional
250 ms local target. The legacy mpg123/Vorbis/WAV stop spread comes from their
polling stop paths.

## Seek to 10 s

| Module | Fixture | `seek` call ms | Request to first PCM ms | First position ms | Stop ms | Seek validation |
| --- | --- | ---: | ---: | ---: | ---: | --- |
| WAV | wav | 10.065 (10.058-10.080) | 0.013 (0.007-0.021) | 10,011 | 4.645 (4.624-4.934) | exact reference |
| mpg123 | mp3 | 10.066 (10.063-10.071) | 0.137 (0.136-0.141) | 10,013 | 0.112 (0.084-0.143) | lossy difference |
| AAC | m4a | 0.011 (0.010-0.014) | 0.073 (0.067-0.093) | 10,007 | 0.060 (0.046-0.061) | exact reference |
| Vorbis | ogg | 20.064 (20.063-20.070) | 0.103 (0.102-0.129) | 10,020 | 0.078 (0.065-0.092) | exact reference |
| ffaudio | wav | 0.023 (0.022-0.027) | 0.074 (0.071-0.077) | 10,011 | 0.034 (0.031-0.039) | exact reference |
| ffaudio | mp3 | 0.000 (0.001 max) | 0.301 (0.290-0.333) | 10,005 | 0.046 (0.041-0.051) | lossy difference |
| ffaudio | m4a | 0.011 (0.010-0.014) | 0.084 (0.074-0.089) | 10,007 | 0.053 (0.044-0.059) | exact reference |
| ffaudio | ogg | 0.011 (0.008-0.012) | 0.482 (0.478-0.683) | 10,011 | 0.043 (0.041-0.105) | exact reference |

Legacy WAV and mpg123 `seek` calls poll with a 10 ms sleep; the request
timestamp is taken before calling `seek`. The earlier equalizer migration
report left the seek workload as missing coverage because the benchmark's
visualizer consistency assertion fired when preroll writes were discarded
during seek. The benchmark now disables the visualizer check for its
discarding sink, and the equalizer seek workload below completes.

## Loopback HTTP radio

A local Python HTTP server delayed response headers by 300 ms for startup
trials and held connections open without headers for stalled trials.

| Module | Fixture | Case | First PCM ms | `play_file` call ms | Stop ms | CPU s | Peak RSS KiB |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: |
| mpg123 | mp3 | startup | 302.215 (302.109-302.280) | 0.051 (0.043-0.065) | 9.107 (8.347-9.372) | 0.02 | 24,796 |
| mpg123 | mp3 | stalled | — | 0.046 (0.044-0.053) | 11.238 (11.186-11.266) | 0.01 | 24,748 |
| Vorbis | ogg | startup | 302.402 (302.339-302.419) | 0.056 (0.053-0.058) | 8.671 (8.466-8.822) | 0.02 | 25,108 |
| Vorbis | ogg | stalled | — | 0.058 (0.049-0.066) | 11.166 (11.046-11.304) | 0.02 | 24,440 |
| ffaudio | mp3 | startup | 303.053 (302.206-303.144) | 0.076 (0.066-0.086) | 0.179 (0.124-0.197) | 0.03 | 44,864 |
| ffaudio | mp3 | stalled | — | 0.081 (0.056-0.089) | 11.023 (11.017-11.125) | 0.03 | 39,692 |
| ffaudio | ogg | startup | **1807.274 (1806.753-1807.817)** | 0.080 (0.069-0.105) | 0.103 (0.098-0.298) | 0.04 | 45,368 |
| ffaudio | ogg | stalled | — | 0.083 (0.078-0.106) | 11.117 (11.043-11.171) | 0.03 | 39,836 |

`play_file` returns immediately on the worker path for every network trial,
including stalled connections. ffaudio stops near 11 ms during a stalled
response. The ffaudio Ogg startup median is about 1.81 s under the 300 ms
fixed response delay, versus 302 ms for legacy Vorbis, because this pre-fix
run repeatedly reopened the stream for Ogg probe seeks. The regression was
diagnosed and fixed in `xmms-classic-tqz.26` by retaining consumed response
data for seeks; the [Vorbis retirement
report](2026-12-31-vorbis-retirement.md#loopback-http-startup) records one
request and about 303 ms under the same delay. The historical 1.81 s result
remains in this table; the startup measurements use five trials after one
warm-up.

## Package footprint

Host package bytes and staged-tree size are on the same basis for each module.
The dependency closure includes `libxmms.so` as it loads into the player.

| Module | Module bytes | Closure entries | Dependency file bytes | Dependency installed package bytes | Packages | Staged tree bytes |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| WAV | 48,152 | 112 | 66,561,976 | 80,770,048 | 100 | 18,993,497 |
| mpg123 | 615,656 | 113 | 67,053,744 | 80,770,048 | 100 | 18,993,497 |
| Vorbis | 275,184 | 117 | 68,340,472 | 81,103,872 | 103 | 18,993,497 |
| AAC | 277,456 | 185 | 186,349,720 | 207,628,288 | 167 | 18,993,497 |
| ffaudio | 672,536 | 185 | 186,349,720 | 207,628,288 | 167 | 18,993,497 |

The staged tree is 134 files. ffaudio adds no dependency closure beyond the
FFmpeg closure already required by AAC on this host. This benchmark run did
not build a compressed Snap locally because a core24 destructive-mode pack
needs root or a container build and non-interactive `sudo` is unavailable
here. The merged package validation
([ffaudio package validation](2026-12-31-ffaudio-packages.md)) records the
matching strict core24 Snap on Ubuntu 24.04 with FFmpeg 6.1:
`xmms-classic_0.2.0_amd64.snap`, SHA-256 `02dca207...`, **200,548,352 bytes
compressed**, 674,721,123 bytes installed, and a noted payload-pruning
follow-up. `tools/bench-input.py footprint --snap <artifact>` records the
compressed size for a local matching artifact.

## Equalizer migration comparison

Historical trials are preserved in `ffaudio-bench-legacy.json`. The current
`eq` run records the interface, units, requested gains, effective dB and
decoder-reported band frequencies of every curve in both raw trials
(`trials[].eq`) and summary (`eq_curves`, `groups[].eq`). All curves use
preamp 0 dB. The legacy callback is `InputPlugin.set_eq(on, preamp, bands)` in
legacy XMMS units (`1 unit = 0.6020599913279624 dB`, clamped to −12..+12 dB).
The native path uses the module's `get_iplugin_eq_db_v1` extension
`set_eq_db(on, preamp_db, bands_db)` in decibels. For ffaudio the legacy
callback converts to dB then calls the shared store; for mpg123 the legacy
callback converts to dB then calls `mpg123_set_eq_db`. The benchmark applies
ffaudio EQ before `play_file` (it stores configuration without needing the
playback instance) and mpg123 EQ after `play_file` (its equalizer state is
allocated by `play_file`); this is recorded as `apply_timing` and avoids the
first-chunk race seen when ffaudio EQ was applied after playback had started.

| Curve | Interface | Requested preamp / bands | Effective dB | Description |
| --- | --- | --- | --- | --- |
| `benchmark` | legacy | 0; 6, 4, 2, 0, -2, -2, 0, 2, 4, 6 legacy units | 0; 3.61236, 2.40824, 1.20412, 0, -1.20412, -1.20412, 0, 1.20412, 2.40824, 3.61236 dB | Historical benchmark curve; converted at 0.6020599913279624 dB/unit. |
| `benchmark` | native | 0; 3.6123600006103516, 2.4082400798797607, 1.2041200399398804, 0, -1.2041200399398804, -1.2041200399398804, 0, 1.2041200399398804, 2.4082400798797607, 3.6123600006103516 dB | Same as legacy | Final native dB path for the same curve. |
| `rock` | legacy | 0; 13.287712379549449, 7.97262742772967, -9.301398665684614, -13.287712379549449, -5.31508495181978, 6.643856189774724, 14.616483617504395, 18.602797331369228, 18.602797331369228, 18.602797331369228 legacy units | 0; 8.0, 4.8000002, -5.5999999, -8.0, -3.2000000, 4.0, 8.8000002, 11.1999998, 11.1999998, 11.1999998 dB | Winamp Rock seed curve from verified Winamp preset bytes, converted to legacy units. |
| `rock` | native | 0; 8.0, 4.8, -5.6, -8.0, -3.2, 4.0, 8.8, 11.2, 11.2, 11.2 dB | Same as legacy | Final native dB path for the Rock curve. |
| `endpoints` | legacy | 0; 20, -20, 20, -20, 20, -20, 20, -20, 20, -20 legacy units | 0; 12, -12, 12, -12, 12, -12, 12, -12, 12, -12 dB | Saturated legacy endpoints; clamping loses up to 0.0412 dB. |
| `endpoints` | native | 0; 12, -12, 12, -12, 12, -12, 12, -12, 12, -12 dB | Same as legacy | Native ±12 dB endpoints. |

Decoder band frequencies reported by the current native extension at 44100 Hz:
ffaudio `31.25, 62.5, 125, 250, 500, 1000, 2000, 4000, 8000, 16000 Hz`;
mpg123 `19.140625, 153.125, 306.25, 612.5, 995.3125, 2985.9375,
6010.15625, 11982.03125, 14010.9375, 16001.5625 Hz` (fixed spectral bins
interpolated by the decoder, not measured center frequencies). The legacy
runs record no band-frequency query because the callback is the legacy
interface. In [`ffaudio-bench-eq.json`](ffaudio-bench-eq.json),
`eq_pcm_comparisons` contains both cross-decoder entries (ffaudio versus
mpg123; all non-identical, with paced and seek comparisons marked variable
where repetitions differ) and same-module legacy-versus-native entries
(18 comparisons, 10 identical). Each comparison records every trial hash and
marks a comparison `variable` when any side produces more than one hash
across repetitions. All six unpaced same-module outputs are identical.
ffaudio's three seek comparisons are identical across repetitions, while its
three paced comparisons are variable. mpg123's three seek comparisons and its
paced `benchmark` and `rock` comparisons are variable (the native interface
produces multiple hashes for paced `benchmark` and `rock`); its paced
`endpoints` comparison has one matching hash across both interfaces and all
repetitions. The unpaced equivalence is the equalizer-curve parity result;
seek and paced variable or differing outputs remain explicitly recorded in
`eq_pcm_comparisons` and the raw trials.

### Equalizer performance (30 s MP3, five unpaced / three paced / three seek trials)

| Module | Interface | Curve | Unpaced first ms | Unpaced EOF ms | Unpaced CPU s | Realtime | Paced CPU/wall | Paced RSS KiB | Seek-to-first ms |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| mpg123 | legacy | benchmark | 0.391 | 43.794 | 0.11 | 685× | 0.0145 | 24,784 | 0.162 |
| mpg123 | native | benchmark | 0.429 | 43.712 | 0.11 | 687× | 0.0145 | 24,708 | 0.138 |
| ffaudio | legacy | benchmark | 0.601 | 112.553 | 0.20 | 267× | 0.029 | 45,004 | 0.346 |
| ffaudio | native | benchmark | 0.681 | 112.840 | 0.20 | 266× | 0.029 | 45,256 | 0.309 |
| mpg123 | legacy | rock | 0.389 | 43.692 | 0.11 | 687× | 0.0145 | 25,072 | 0.138 |
| mpg123 | native | rock | 0.427 | 43.709 | 0.11 | 687× | 0.0145 | 24,660 | 0.138 |
| ffaudio | legacy | rock | 0.672 | 112.948 | 0.19 | 266× | 0.0242 | 44,652 | 0.330 |
| ffaudio | native | rock | 0.600 | 113.766 | 0.20 | 264× | 0.029 | 45,076 | 0.305 |
| mpg123 | legacy | endpoints | 0.397 | 43.734 | 0.11 | 686× | 0.0145 | 25,160 | 0.139 |
| mpg123 | native | endpoints | 0.423 | 43.747 | 0.10 | 686× | 0.0145 | 24,972 | 0.148 |
| ffaudio | legacy | endpoints | 0.640 | 113.892 | 0.19 | 263× | 0.029 | 44,924 | 0.306 |
| ffaudio | native | endpoints | 0.609 | 112.630 | 0.20 | 266× | 0.0242 | 45,104 | 0.302 |

The same module without EQ measured 42.654 ms (mpg123) and 39.862 ms
(ffaudio) unpaced EOF. mpg123 EQ overhead is within run variance; ffaudio
EQ nearly triples unpaced decode time and raises unpaced CPU from 0.12 to
0.20 s, while staying above 260× realtime and keeping paced CPU/wall at
2.4-2.9%. Legacy callback and native extension performance differ by less
than run variance for every curve. All 154 measured EQ trials passed format
and validation checks, and every seek trial reached its target position
(mpg123 10,013 ms, ffaudio 10,005 ms).

## Stereo channel-isolation fix

Measured separately from the unit migration using the two modules that differ
only by `974abb5d` (per-channel filter histories), with the legacy callback
and the `benchmark` curve on the 5-second left-only stereo WAV fixture.

| Module | Mode | Left peak | Right peak | Right RMS | Unpaced EOF ms | CPU s | RSS KiB |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| before `974abb5d` | unpaced | 4051 | 546 | 308.25 | 15.182 | 0.05 | 46,684 |
| fixed `974abb5d` | unpaced | 3853 | 0 | 0 | 14.851 | 0.05 | 47,080 |
| before `974abb5d` | paced | 4051 | 546 | 308.26 | — | 0.05 | 45,878 |
| fixed `974abb5d` | paced | 3853 | 0 | 0 | — | 0.055 | 45,898 |

The fix removes all right-channel leakage from the silent side (peak 546 and
RMS 308.25 before; exactly zero after) with no material CPU or RSS change.
The fixed stereo output is the two-channel reference with the boosted left
channel transformed; the right channel matches the zero reference exactly.

## Proposed retirement budgets and sign-off

These are proposals supported by the measurements above, not approved
budgets. The historical provisional gates remain: local stop ≤250 ms,
network stop including stalled connections ≤1000 ms, and `play_file` thread
return ≤250 ms.

| Metric | Proposed retirement budget | Current evidence |
| --- | --- | --- |
| Local stop | ≤250 ms median (provisional target) | All modules ≤10.3 ms median; ffaudio ≤0.22 ms. |
| Network stop including stalled | ≤1000 ms median | All ≤11.4 ms median. |
| `play_file` network thread return | ≤250 ms median | All ≤0.11 ms median. |
| Warm-cache local first PCM | ≤10 ms median for approved local fixtures | Max 4.96 ms (aac m4a); ffaudio m4a 4.89 ms. |
| Unpaced throughput (effects off) | ≥100× realtime; ffaudio EOF ≤1.25× legacy median for the same format | ffaudio 733-3358× (mp3 733, m4a 1223, ogg 1524, wav 3358); ratios 0.61-1.18× legacy. |
| Paced CPU/wall | ≤0.05 (5% of wall) | Max 0.029 (AAC/ffaudio m4a). |
| ffaudio unpaced RSS | ≤65,536 KiB warm process | Max 59,936 KiB. |
| ffaudio paced RSS | ≤49,152 KiB warm process | Max 46,748 KiB. |
| ffaudio EQ throughput | ≥100× realtime unpaced; paced CPU/wall ≤0.05 | 263-267×; 0.024-0.029. |
| Equalizer legacy/native PCM | Byte-identical unpaced outputs for equivalent curves | All six unpaced same-module comparisons identical; seek and paced comparisons are variable or differ as listed in `eq_pcm_comparisons`. |
| Package footprint | No dependency closure beyond the FFmpeg closure already used by AAC; module ≤700,000 bytes; compressed Snap review follows package evidence | 672,536 bytes; 185 entries, 167 packages, 207,628,288 installed package bytes, same as AAC. Package evidence: compressed Snap 200,548,352 bytes with staged-library pruning follow-up. |
| Loopback radio startup | Delay + ≤150 ms for single-request streams; define a separate Ogg HTTP decision | MP3/legacy ~302-303 ms; pre-fix ffaudio Ogg 1807 ms **failed this proposal** and is fixed in `xmms-classic-tqz.26` (~303 ms, one request); human sign-off remains open. |
| Stereo channel isolation | Silent channel peak and RMS exactly zero after EQ | Fixed module 0/0; before 546/308.25. |

Human retirement review still needs to approve or revise these budgets; this
measurement ticket does not sign them off. The pre-fix ffaudio Ogg HTTP startup
latency was diagnosed and fixed in `xmms-classic-tqz.26` as recorded in
[the Vorbis retirement report](2026-12-31-vorbis-retirement.md#loopback-http-startup);
the fixed rerun still needs human budget review. Package manifest validation
and the compressed Snap footprint are recorded by `xmms-classic-tqz.23` in
[ffaudio package validation](2026-12-31-ffaudio-packages.md); those artifacts
predate the legacy plugin retirements, so post-retirement package validation,
the staged-library pruning follow-up and any package budget sign-off remain
open. Pinned CI and FFmpeg 6.1 runtime benchmark measurements are not covered
by this local report. Functional FFmpeg 6.1.1 decoder and focused ffaudio
verification on the post-fix tree is recorded separately in
[the package validation report](2026-12-31-ffaudio-packages.md); FFmpeg 6.1
benchmark numbers remain outstanding.
