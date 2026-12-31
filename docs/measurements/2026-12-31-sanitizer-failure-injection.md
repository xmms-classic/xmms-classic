# Sanitizer failure injection and stop-target evidence, 2026-12-31

Local evidence for `xmms-classic-tqz.22` on integration base
`136c2321c039caead9600d120b96a6dcbf83a09b` with the ticket changes applied.
The branch commit records the final tested tree.

## Environment

- Host: Linux 7.3.0-23-generic x86_64.
- Tools: FFmpeg 8.1.2-2ubuntu2, GCC 15.3.0, Meson 1.10.1, Ninja 1.13.2,
  Python 3.14.8.
- Seed: `0x240`; rounds: 3; derived seeds `0x9e377bf9` and `0x3c6ef132`.
- Valgrind was not installed on the host; leak runs used ASan/LSan.
- Command:

```sh
python3 tools/nightly-audio-stress.py \
  --out-dir /tmp/opencode/tqz22-audio-stress \
  --seed 0x240 --rounds 3 --sanitizers asan,ubsan \
  --budget-seconds 1200 --per-command-seconds 900
```

## Local sanitizer matrix

All ten phases passed, exit 0, 103.6 s wall clock. Both sanitizer matrices
ran 13 tests: probe, decoder, fixtures, tags, AAC, format policy, format
variations, network/radio, audio output, playlist lifecycle, ownership,
audio stress and the new audio-sanitizer test.

| Phase | Result | Elapsed |
| --- | --- | ---: |
| ASan setup | passed | 3.8 s |
| ASan build | passed | 8.6 s |
| ASan matrix (13 tests) | passed | 41.3 s |
| ASan derived seed 1 (`test-audio-stress`) | passed | 2.6 s |
| ASan derived seed 2 (`test-audio-stress`) | passed | 2.5 s |
| UBSan setup | passed | 3.8 s |
| UBSan build | passed | 8.3 s |
| UBSan matrix (13 tests) | passed | 28.0 s |
| UBSan derived seed 1 (`test-audio-stress`) | passed | 2.4 s |
| UBSan derived seed 2 (`test-audio-stress`) | passed | 2.4 s |

After merging integration tip `582ca4a796a3040446f619908690978f62ddb192`
(WMA format work), the same command passed again in 110.2 s: ASan matrix
45.4 s and UBSan matrix 30.1 s, with the same two derived seeds per
sanitizer.

The matrix passed repeated seek, pause, drain, switching, stalled loopback
network, plugin unload and shutdown. `test-audio-sanitizer` sweeps
`av_max_alloc` limits across local AVIO buffer allocation, custom AVIO input
opening and decoder packet/frame/codec/resampler conversion, then repeats
plugin pause, seek, drain, switching, unload and shutdown. The deterministic
send `EAGAIN` stress already present in `test-audio-stress` remained
reproducible and passed; no extra send stress was added.

Leak findings led to two small shared fixes: the legacy WAV plugin now uses
a static description buffer and frees `TitleInput.file_path`, and the ffaudio
stream-title lock is a static `GMutex` instead of a lazily allocated lock.
Test fixture path and playlist filename leaks were also fixed. Reviewed LSan
suppressions are limited to the documented process-lifetime
`xmms_cfg_get_default_filename` cache and GTK/fontconfig/EGL process caches
created by headless `gtk_init()` tests.

## Stop targets

ASan `test-audio-output` measured local stop latency from 0 ms to 9 ms across
WAV/ffaudio/AAC prompt cancellation and drain, below the 250 ms local target.
ASan `test-ffaudio-network` measured loopback network stop and unload latency
from 0 ms to 18 ms (one pause-stalled-read stop measured 9 ms), below the 1 s
network target. The same assertions run in
both sanitizer matrices. These are loopback observations; live radio remains
opt-in through `just test-radio-live`.

Selection and metadata assertions verify zero loopback connections and return
within 250 ms, and stalled-header playback returns from `play_file` before
network I/O completes, verifying no GTK-thread network I/O.

## Comparison and unknown evidence

These results are local checks only. Pinned CI evidence for this revision was
not collected, no scheduled nightly run had executed the expanded matrix, and
long-run nightly behavior remains unknown until the workflow runs. FFmpeg 6.1
compatibility and live radio were not exercised locally.
