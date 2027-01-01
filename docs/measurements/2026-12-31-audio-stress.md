# Extended audio stress local measurement, 2026-12-31

Local measurement for `tools/nightly-audio-stress.py`
(`xmms-classic-tqz.34`, with the `xmms-classic-tqz.22` sanitizer and Vorbis
editor/probe fixes) on integration base
`23e7ffa8` (including runtime `c6f8e713`, packaging/docs `06c14479` and earlier base `6b280e7fbccfea3d27c3fe011c07ea692b23105d`) with the final fix changes applied.

## Environment and command

- Host: Linux 7.3.0-23-generic x86_64.
- Tools: FFmpeg 8.1.2-2ubuntu2, GCC 15.3.0, Meson 1.10.1, Ninja 1.13.2,
  Python 3.14.8.
- Seed: `0x240`; rounds: 3; derived seeds `0x9e377bf9` and `0x3c6ef132`.
- Matrix: 15 tests including `test-vorbis-comments` and
  `test-vorbis-fileinfo-async`; plugin targets `xmms-audio-tags`, `ffaudio`
  and the retained `vorbis-comments-edit` static library.
- Command:

```sh
python3 tools/nightly-audio-stress.py \
  --out-dir /tmp/opencode/audio-stress-final \
  --seed 0x240 --rounds 3 --sanitizers asan,ubsan
```

## Results

All ten phases passed, exit 0, total 199.9 s wall clock (about 3.3 minutes),
with 79,841 bytes of manifest and bounded logs:

| Phase | Result | Elapsed |
| --- | --- | ---: |
| ASan setup | passed | 3.8 s |
| ASan build | passed | 11.0 s |
| ASan matrix (15 tests) | passed | 101.0 s |
| ASan derived seed 1 (`test-audio-stress`) | passed | 2.4 s |
| ASan derived seed 2 (`test-audio-stress`) | passed | 2.4 s |
| UBSan setup | passed | 3.7 s |
| UBSan build | passed | 9.6 s |
| UBSan matrix (15 tests) | passed | 61.1 s |
| UBSan derived seed 1 (`test-audio-stress`) | passed | 2.4 s |
| UBSan derived seed 2 (`test-audio-stress`) | passed | 2.4 s |

The local matrix covers the Vorbis editor write and open-failure cleanup paths,
malformed Ogg granule/bitrate overflow and large sparse-file probe regression
cases, and the editable File Info dialog, plus the existing FFmpeg/ffaudio
stress, corruption, transport, output and lifecycle coverage. The ASan/LSan run
uses concrete LSan allocation symbols rather than module-wide library patterns;
`test-diagnostics` rejects `leak:lib` entries.

The nightly job window of 30 to 60 minutes is an upper-bound CI planning window,
not a measured local runtime. This local run took 3.3 minutes and did not
enforce a performance threshold; the default 2700-second budget is a safety
bound and the 60-minute job timeout is the workflow bound. No scheduled nightly
run had executed this revision at measurement time, so nightly CI evidence
remains unknown until the workflow runs. Performance benchmarks remain separate
and optional.

A review follow-up on `fix/tqz-review2` fixed a test-only ASan timing race in
`test-ffaudio-playlist` by stopping the decoder before comparing captured VIS
and PCM lengths, and repeated that lifecycle in the test. The same command with
`--out-dir /tmp/opencode/audio-stress-review2` passed all ten phases in 197.2 s,
and an ASan repeat of `test-ffaudio-playlist` passed 10/10. This was not a
30-to-60-minute nightly run; that window remains an upper-bound planning
window as described above.
