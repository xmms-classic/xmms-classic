# Extended audio stress local measurement, 2026-12-31

Local measurement for `tools/nightly-audio-stress.py`
(`xmms-classic-tqz.34`) on the integration base
`10f567f7874b9947d35836bb4b84f0d823bcd3e5` with the ticket changes applied.

## Environment and command

- Host: Linux 7.3.0-23-generic x86_64.
- Tools: FFmpeg 8.1.2-2ubuntu2, GCC 15.3.0, Meson 1.10.1, Ninja 1.13.2,
  Python 3.14.8.
- Seed: `0x240`; rounds: 3; derived seeds `0x9e377bf9` and `0x3c6ef132`.
- Command:

```sh
python3 tools/nightly-audio-stress.py \
  --out-dir /tmp/opencode/audio-stress-full \
  --sanitizers asan,ubsan --rounds 3 \
  --budget-seconds 1200 --per-command-seconds 900
```

## Results

All ten phases passed, exit 0, total 58.9 s wall clock:

| Phase | Result | Elapsed |
| --- | --- | ---: |
| ASan setup | passed | 5.4 s |
| ASan build | passed | 8.4 s |
| ASan matrix (7 tests) | passed | 11.0 s |
| ASan derived seed 1 (`test-audio-stress`) | passed | 2.5 s |
| ASan derived seed 2 (`test-audio-stress`) | passed | 2.5 s |
| UBSan setup | passed | 5.4 s |
| UBSan build | passed | 8.5 s |
| UBSan matrix (7 tests) | passed | 10.0 s |
| UBSan derived seed 1 (`test-audio-stress`) | passed | 2.5 s |
| UBSan derived seed 2 (`test-audio-stress`) | passed | 2.5 s |

The nightly target window is 30 to 60 minutes. This local run did not enforce a
performance threshold; the default 2700-second budget is a safety bound, and
the 60-minute job timeout is the workflow bound. No scheduled nightly run had
executed this revision at measurement time, so nightly CI evidence remains
unknown until the workflow runs. Performance benchmarks remain separate and
optional.
