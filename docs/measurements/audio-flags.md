# Audio optimization flag comparison

This measurement backs the [performance evidence](../BUILD-MIGRATION.md)
requirement to compare the historical Autotools flags against standard
optimization levels. Machine-readable results are in
[`audio-flags.json`](audio-flags.json).

## Method

`tools/compare-audio-flags.py` compiles a deterministic fixture with the
real audio path (`xmms/fft.c`, `xmms/vis_frame.c`, and the Christmas DJ
`audio_analysis.c`). The fixture feeds 480 deterministic PCM frames through
the FFT/frame math and the audio analysis, hashes every analysis update,
and samples 15 frames for bounded numeric comparison. Each configuration
also builds and runs the existing `test-christmas-tree-audio` and
`test-vis-frame` correctness tests. It records the binary size and the
minimum time of 10 timed fixture repetitions.

```sh
python3 tools/compare-audio-flags.py \
  --benchmark-iterations 10 \
  --out docs/measurements/audio-flags.json
```

Host and toolchain: Ubuntu 26.10 x86-64, GCC 15.3.0
(`gcc (Ubuntu 15.3.0-4ubuntu1) 15.3.0`) and Clang 22.1.8
(`Ubuntu clang version 22.1.8 (1ubuntu1)`, supplied on PATH for the local
verification), GLib 2.90.0. The script records missing compilers as skips;
neither compiler was skipped for this run.

Configurations:

| Name | Flags |
| --- | --- |
| `standard-debugoptimized` | `-O2 -g` (Meson `debugoptimized`/`debug` level) |
| `standard-release` | `-O3` (Meson `release` level) |
| `fast-math` | `-O2 -g -ffast-math` |
| `inline-unroll` | `-O2 -g -finline-functions -funroll-all-loops` |
| `historical-debug` | `-O2 -g -finline-functions -ffast-math -funroll-all-loops` |
| `historical-release` | `-O3 -DNDEBUG -finline-functions -fomit-frame-pointer -ffast-math -funroll-all-loops` |

Those are the historical `configure.in` flags from `docs/build-baseline.md`.
Autotools was not changed.

## Results

All configurations compiled, ran, and passed both correctness tests.
`max diff` is the largest absolute difference across all sampled float
values versus that compiler's `standard-debugoptimized` reference; the
allowed tolerance is `1e-4`.

| Compiler | Configuration | Bit-exact | Max diff | ns/update | Binary bytes |
| --- | --- | --- | ---: | ---: | ---: |
| GCC 15.3.0 | standard-debugoptimized | yes | 0 | 12,004 | 62,120 |
| GCC 15.3.0 | standard-release | yes | 0 | 12,200 | 30,288 |
| GCC 15.3.0 | fast-math | no | 6.0e-08 | 11,617 | 61,616 |
| GCC 15.3.0 | inline-unroll | yes | 0 | 12,010 | 73,448 |
| GCC 15.3.0 | historical-debug | no | 6.0e-08 | 11,454 | 71,440 |
| GCC 15.3.0 | historical-release | no | 6.0e-08 | 11,467 | 40,104 |
| Clang 22.1.8 | standard-debugoptimized | yes | 0 | 10,010 | 52,712 |
| Clang 22.1.8 | standard-release | yes | 0 | 10,094 | 26,296 |
| Clang 22.1.8 | fast-math | no | 1.2e-07 | 9,150 | 51,616 |
| Clang 22.1.8 | inline-unroll | yes | 0 | 10,006 | 52,712 |
| Clang 22.1.8 | historical-debug | no | 1.2e-07 | 9,096 | 51,616 |
| Clang 22.1.8 | historical-release | no | 1.2e-07 | 9,471 | 27,808 |

The two standard optimization levels produce the same fixture hash and
are bit-exact across GCC and Clang (`hash=576e63faf4e7e617`, max diff 0).
`-finline-functions -funroll-all-loops` also stays bit-exact, while every
configuration with `-ffast-math` changes the floating-point hash and
differs by at most `1.2e-7` in the sampled values. The existing audio
correctness tests pass in every case, so the difference is bounded numeric
rounding rather than broken behavior.

Timing is a single-host minimum over ten repetitions, not a full
cross-process benchmark. Relative to the standard level, the historical
flags measured roughly 4-8% faster with GCC and 1-11% faster with Clang,
with noticeable run-to-run host variance; Clang's release timing in
particular was noisier than its debug timing. The flags also change binary
size: GCC's `inline-unroll` debug binary is about 18% larger, while the
release configurations are smaller than their debug counterparts because
of `-DNDEBUG`/`-O3`.

## Decision

Normal Meson builds stay on standard optimization levels. The measurements
show no correctness failure, but the performance gain from
`-ffast-math` is modest and comes with non-bit-exact floating-point
results, while loop unrolling has little timing benefit and can enlarge
code. The aggressive historical flags are therefore not justified as a
Meson default; if an optimization milestone revisits them, rerun this
comparison with multiple process-level repetitions and require both audio
correctness and a measured benefit.
