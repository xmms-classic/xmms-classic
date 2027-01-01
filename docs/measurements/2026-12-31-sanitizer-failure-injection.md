# Sanitizer failure injection and stop-target evidence, 2026-12-31

Local evidence for `xmms-classic-tqz.22` and the Vorbis editor/probe and
nightly stress fixes on integration base
`23e7ffa8` (including runtime `c6f8e713`, packaging/docs `06c14479` and earlier base `6b280e7fbccfea3d27c3fe011c07ea692b23105d`) with the final fix changes applied.

## Environment

- Host: Linux 7.3.0-23-generic x86_64.
- Tools: FFmpeg 8.1.2-2ubuntu2, GCC 15.3.0, Meson 1.10.1, Ninja 1.13.2,
  Python 3.14.8.
- Seed: `0x240`; rounds: 3; derived seeds `0x9e377bf9` and `0x3c6ef132`.
- Valgrind was not installed on the host; leak runs used ASan/LSan.
- Command:

```sh
python3 tools/nightly-audio-stress.py \
  --out-dir /tmp/opencode/audio-stress-final \
  --seed 0x240 --rounds 3 --sanitizers asan,ubsan
```

## Local sanitizer matrix

All ten phases passed, exit 0, 199.9 s wall clock. Both sanitizer matrices
ran 15 tests: probe, decoder, fixtures, tags, AAC, format policy, format
variations, network/radio, audio output, playlist lifecycle, ownership,
audio stress, the audio-sanitizer test, `test-vorbis-comments` and
`test-vorbis-fileinfo-async`. The build also includes the retained
`vorbis-comments-edit` target; the removed `wav` and `vorbis` plugin targets
are no longer requested.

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

The matrix passed repeated seek, pause, drain, switching, stalled loopback
network, plugin unload and shutdown. `test-audio-sanitizer` sweeps
`av_max_alloc` limits across local AVIO buffer allocation, custom AVIO input
opening and decoder packet/frame/codec/resampler conversion, then repeats
plugin pause, seek, drain, switching, unload and shutdown. The deterministic
send `EAGAIN` stress in `test-audio-stress` remained reproducible and passed.

A follow-up review found that the sanitizer's custom memory input forced AVIO
context allocation failure only inside the test helper. `test-audio-sanitizer`
now linker-wraps `avio_alloc_context` and `av_free` for the test executable so
production `ff_local_open` and loopback `ff_input_open_url` complete buffer
allocation and then fail context allocation. The test asserts `ENOMEM`, null
outputs, the freed AVIO buffer, loopback server idle cleanup and repeated
failure rounds under ASan/LSan and UBSan; no production hook or public ABI
change was needed.

Leak findings fixed in the Vorbis editor/probe path: `vcedit_clear` now frees
`mainbuf`, `bookbuf` and the initialized `vorbis_info` on normal and partial
open failures, `_commentheader_out` clears its `oggpack` buffer, File Info frees
the retained dialog filename, and test fixtures free reference byte arrays,
paths and replaced title strings. The reviewed LSan entries now name concrete
fontconfig, pango, GTK layout/init and Mesa EGL allocation symbols plus the
documented process-lifetime config filename cache; module-wide library
patterns were removed so project allocations stay visible.

## Review follow-up (fix/tqz-review2)

A later review run found an intermittent ASan scheduling failure in
`test-ffaudio-playlist` at `test_vis_feed_pause_and_decode_ahead`: the test
compared `vis->len` with `pcm->len` after waiting only for `writes >= 1` while
the decoder could still emit the next block. The test now stops the decoder
before comparing the captured lengths and repeats the pause/resume lifecycle
three times; it does not weaken the length assertions. The documented command
was rerun with `--out-dir /tmp/opencode/audio-stress-review2` on the current
tree: all ten phases passed, exit 0, 197.2 s (ASan matrix 99.8 s, UBSan matrix
61.1 s). A separate ASan repeat run,
`meson test -C build/asan test-ffaudio-playlist --no-rebuild --repeat 10`,
passed 10/10. The 30 to 60 minute nightly window remains a CI planning upper
bound only; no long nightly run was simulated or enforced as a threshold.

## Stop and cleanup completion

Local and network stop, cancellation and cleanup cases assert completed output,
flush and closed-worker state without wall-clock thresholds; both sanitizer
matrices passed those assertions. Earlier loopback observations before the
wall-clock thresholds were removed measured 0-9 ms output stop latency and
0-18 ms loopback network stop latency. These are loopback observations; live
radio remains opt-in through `just test-radio-live`.

Selection and metadata assertions verify zero loopback connections, and
stalled-header playback returns from `play_file` before network I/O completes,
verifying no GTK-thread network I/O.

## Comparison and unknown evidence

These results are local checks only. Pinned CI evidence for this revision was
not collected, no scheduled nightly run had executed the expanded matrix, and
long-run nightly behavior remains unknown until the workflow runs. FFmpeg 6.1
compatibility and live radio were not exercised locally. The local matrix took
199.9 s; the 30 to 60 minute nightly window is the CI planning upper bound, not
a measured runtime.
