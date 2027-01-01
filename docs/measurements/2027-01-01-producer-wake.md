# ffaudio producer notification wake before/after

Measured for `xmms-classic-4q1l.3`. The before build was the clean integration
base `7cb881c175f0a74db15a1e33204ce93d14d8ce5a` extraction, which includes the
event-driven output pump from `xmms-classic-4q1l.2`; the after build was the
clean implementation commit `140515f5ea71aa10cdc4d6f8d986cca809bc1901`. Both
used the `debugoptimized` profile with `ffaudio` enabled and the same
`tools/measure-playback.py` duration, repetition, warm-up and trace parameters
as the [playback baseline](2027-01-01-playback-baseline.md). Raw per-trial
files stayed in the ignored `build/playback-measure/producer-before/` and
`build/playback-measure/producer-after/` trees. The committed tool summaries
are [before](2027-01-01-producer-wake-before.json) and
[after](2027-01-01-producer-wake-after.json).

Both runs used the paced `core_sink` output helper from the preceding slice:
it accepts 50 ms periods and retains 200 ms of simulated device buffer, paced
from the monotonic clock, without opening an audio device. The before build
used the base revision's `core_sink`, which has no producer notification
extension, so ffaudio stayed on the 10 ms timed condition-wait fallback. The
after build's `core_sink` exports `get_oplugin_notify_v1` and forwards the
callback to `Output/core`, so the ffaudio producer waits for ring-space
notifications and transport events. The sink is a measurement helper, not a CI
timing gate.

## Environment and commands

Host: AMD Ryzen 5 3600 (6 cores, 12 logical CPUs), 31,734,200 kB RAM,
Linux 7.3.0-27-generic x86_64, glibc 2.44, GCC 15.3.0, FFmpeg 8.1.2-2ubuntu2.
The host is shared and used no CPU pinning. Recorded load averages were
`6.74, 4.31, 3.36` at the start and `2.99, 3.69, 3.22` at the end of the
before run (`2.99, 3.69, 3.22` to `2.45, 3.34, 3.13` for the after run).

```sh
just setup debugoptimized
just build debugoptimized
meson compile -C build/debugoptimized core_sink
python3 tools/measure-playback.py fixtures \
  --dir build/playback-measure/fixtures --duration 30
git worktree add --detach /tmp/opencode/producer-driver 7cb881c1
git archive 7cb881c1 | tar -x -C /tmp/opencode/base-4q1l3
meson setup /tmp/opencode/base-4q1l3/build/debugoptimized \
  /tmp/opencode/base-4q1l3 -Dbuildtype=debugoptimized -Dgtk-mcp=disabled
ninja -C /tmp/opencode/base-4q1l3/build/debugoptimized
meson compile -C /tmp/opencode/base-4q1l3/build/debugoptimized core_sink
python3 /tmp/opencode/producer-driver/tools/measure-playback.py run \
  --build /tmp/opencode/base-4q1l3/build/debugoptimized \
  --fixtures "$PWD/build/playback-measure/fixtures" \
  --out "$PWD/build/playback-measure/producer-before" \
  --combined /tmp/opencode/producer-before.json \
  --output-plugin \
    /tmp/opencode/base-4q1l3/build/debugoptimized/tools/libcore_sink.so \
  --workloads short-title --duration 10 --reps 5 --warmup 1 \
  --trace-duration 2 --trace-reps 3
python3 tools/measure-playback.py run \
  --profile debugoptimized \
  --fixtures build/playback-measure/fixtures \
  --out build/playback-measure/producer-after \
  --combined /tmp/opencode/producer-after.json \
  --output-plugin build/debugoptimized/tools/libcore_sink.so \
  --workloads short-title --duration 10 --reps 5 --warmup 1 \
  --trace-duration 2 --trace-reps 3
git worktree remove /tmp/opencode/producer-driver
```

The before summary records clean revision `7cb881c1`; the after summary
records clean revision `140515f5`. Each trial used the tool's private
temporary home, TMPDIR, XDG directories, `XMMS_USER_DIR`, control socket and
Xvfb display (`1440x900x24`). Tracing ran in separate 2-second trials.

## Steady-state ffaudio producer

Median (min-max) over five 10-second runs of the short-title workload. Wall
time was about 10.003 s per run.

| Metric | Before | After |
| --- | ---: | ---: |
| `ffaudio` runtime ms | 33.36 (31.79-36.18) | 23.86 (22.04-27.23) |
| `ffaudio` runtime % of one core | 0.334 (0.318-0.362) | 0.239 (0.220-0.272) |
| `ffaudio` voluntary switches | 993 (991-994) | 202 (200-204) |
| `ffaudio` nonvoluntary switches | 9 (2-14) | 7 (2-12) |
| `output-core` runtime ms | 2.51 (2.41-2.79) | 3.27 (2.77-4.08) |
| `output-core` voluntary switches | 200 (200-200) | 200 (200-200) |
| Total process runtime ms | 83.85 (82.84-101.39) | 83.42 (70.11-95.89) |
| Total voluntary switches | 2566 (2565-2567) | 1773 (1772-1776) |
| Total nonvoluntary switches | 23 (11-53) | 13 (8-40) |

The before producer woke about 100 times per second through the 10 ms timed
condition wait while blocked on ring space. The after producer woke 20 times
per second, matching the paced 50 ms output periods and the `output-core`
worker. In the separate 2-second trace trials the total indexed stage count was
1097 (1097-1100) before and 1100 (1097-1100) after; `player.tick` was 199
before and 200 after, and `vis.draw`, `vis.transform`, `input.draw` and
`input.paint` were unchanged.

## Focused checks

`test-output-core` covers notification callbacks on ring progress, pause,
flush, prebuffer, failure and stop events, including a callback that queries
core state without deadlocking. `test-audio-output` adds a fixture output
plugin that exports `get_oplugin_notify_v1` and covers a producer that blocks
without polling, pause/resume/stop, seek/flush and output failure; the existing
harness output plugin keeps exercising the legacy timed fallback. The ordinary
acceptance selection also ran `test-ffaudio-playlist`, `test-ffaudio-ownership`,
`test-output-coherence`, `test-output-pacing`, `test-alsa-volume`,
`test-output-drain`, `test-outputplugin`, `test-abi-compat`,
`test-installed-headers`, `test-measure-playback` and visualization tests.
