# Output worker event-driven wait before/after

Measured for `xmms-classic-4q1l.2`. The before build was the clean
`62a1901f0d63c0cc1aa11cb1b243c216ddd266c4` base extraction; the after build was
the clean implementation commit
`6fb275a4c6624c1639a1b88786e92c655467be95`. Both used the `debugoptimized`
profile with `ffaudio` enabled and the same `tools/measure-playback.py`
duration, repetition, warm-up and trace parameters as the
[playback baseline](2027-01-01-playback-baseline.md). Raw per-trial files stayed
in the ignored `build/playback-measure/core-before/` and
`build/playback-measure/core-after/` trees. The committed tool summaries are
[before](2027-01-01-output-wait-before.json) and
[after](2027-01-01-output-wait-after.json).

The baseline tool's default `libvis_sink.so` writes directly on the decode
thread and creates no `Output/core` worker. The ALSA `null` device accepts
writes as fast as they arrive, so it does not produce steady-state playback
pacing. For this slice `tools/measure-playback.py` accepts `--output-plugin`
(and optional `--alsa-device`) and `tools/core-sink.c` provides a paced
discard Output plugin linked against `Output/core`: it accepts 50 ms periods
and retains 200 ms of simulated device buffer, paced from the monotonic clock,
without opening an audio device. The before build compiled the same
`core-sink.c` against the base `Output/core`; the after build linked the
branch `Output/core`. The sink is a measurement helper, not a CI timing gate.

## Environment and commands

Host: AMD Ryzen 5 3600 (6 cores, 12 logical CPUs), 31,734,200 kB RAM,
Linux 7.3.0-27-generic x86_64, glibc 2.44, GCC 15.3.0, FFmpeg 8.1.2-2ubuntu2.
The host is shared and used no CPU pinning. Recorded load averages were
`7.65, 4.51, 2.88` at the start and `3.61, 3.91, 2.79` at the end of the
after run (`4.53, 2.64, 2.02` to `2.40, 2.39, 1.98` for the before run).

```sh
just setup debugoptimized
just build debugoptimized
meson compile -C build/debugoptimized core_sink
python3 tools/measure-playback.py fixtures \
  --dir build/playback-measure/fixtures --duration 30
git archive 62a1901f0d63c0cc1aa11cb1b243c216ddd266c4 |
  tar -x -C /tmp/opencode/base-4q1l2
# configure build/debugoptimized in that tree, copy tools/core-sink.c there,
# build the player and libxmms, then compile core_sink on demand:
meson compile -C /tmp/opencode/base-4q1l2/build/debugoptimized core_sink
python3 tools/measure-playback.py run \
  --build /tmp/opencode/base-4q1l2/build/debugoptimized \
  --fixtures build/playback-measure/fixtures \
  --out build/playback-measure/core-before \
  --combined docs/measurements/2027-01-01-output-wait-before.json \
  --output-plugin \
    /tmp/opencode/base-4q1l2/build/debugoptimized/tools/libcore_sink.so \
  --workloads short-title --duration 10 --reps 5 --warmup 1 \
  --trace-duration 2 --trace-reps 3
python3 tools/measure-playback.py run \
  --profile debugoptimized \
  --fixtures build/playback-measure/fixtures \
  --out build/playback-measure/core-after \
  --combined docs/measurements/2027-01-01-output-wait-after.json \
  --output-plugin build/debugoptimized/tools/libcore_sink.so \
  --workloads short-title --duration 10 --reps 5 --warmup 1 \
  --trace-duration 2 --trace-reps 3
```

The before summary records revision `62a1901f` and `dirty: true` because the
tool ran from the feature worktree while the executed build tree was the clean
base extraction. The after summary records `6fb275a4` with `dirty: false`.
Each trial used the tool's private temporary home, TMPDIR, XDG directories,
`XMMS_USER_DIR`, control socket and Xvfb display (`1440x900x24`). Tracing ran
in separate 2-second trials.

## Steady-state output worker

Median (min-max) over five 10-second runs of the short-title workload. The
before worker thread was unnamed (`xmms-classic`); it is identified by its
1001 voluntary switches per window. The after worker is named `output-core`.
Wall time was about 10.003 s per run.

| Metric | Before | After |
| --- | ---: | ---: |
| Worker runtime ms | 8.40 (7.07-10.61) | 2.43 (2.35-3.47) |
| Worker runtime % of one core | 0.084 (0.071-0.106) | 0.024 (0.023-0.035) |
| Worker voluntary switches | 1001 (1001-1001) | 200 (200-200) |
| Worker nonvoluntary switches | 0 (0-7) | 0 (0-1) |
| Total process runtime ms | 96.69 (81.47-99.57) | 81.09 (61.85-90.72) |
| Total voluntary switches | 3368 (3366-3370) | 2567 (2565-2568) |

The before worker woke about 100 times per second through the 10 ms
`wait_writable` timeout and worker sleep cycle. The after worker woke 20 times
per second, matching the paced 50 ms device periods, with no periodic timeout
wakes. In the separate 2-second trace trials the total indexed stage count was
1098 before and 1097 after; `player.tick` and the trace workload were unchanged.
The remaining `ffaudio` producer switches were unchanged by this slice and are
covered separately by `xmms-classic-4q1l.3`.

## Focused checks

`test-output-core` now covers the indefinite `wait_writable` timeout and
worker wake on pause, unpause, deferred flush, reopen/format change and stop.
`test-alsa-volume` covers reuse of the poll descriptor array across waits,
the `-1` poll timeout, inclusion of the core wake descriptor and control wake
precedence over device readiness. The ordinary acceptance selection also ran
`test-output-coherence`, `test-output-drain`, `test-output-pacing`,
`test-alsa-mixer-probe`, `test-ffaudio-playlist`, `test-ffaudio-ownership`,
`test-audio-output`, `test-disk-writer-naming` and `test-measure-playback`.
