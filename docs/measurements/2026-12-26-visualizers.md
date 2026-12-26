# Visualizer baseline, 2026-12-26

For xmms-classic-krf.1.3, the longest gap between Santa DJ dispatches was
876 ms on direct GL. The first render callback took 640 ms. Shader compile
and link calls account for only 17 ms of that callback. The trace does not
identify the remaining driver or scene costs. Later callbacks took 11.3 ms
at the median, yet the median interval between their returns was 39 ms.
The client replaced 123 pending replies before GTK consumed them.
Offscreen EGL replaced seven. Its median texture update interval was 16.8 ms.
The Blur Scope callback stayed below 0.4 ms throughout the classic run.
No measured span exceeded one second.

## Reproduce

Run `just build` and `sh tools/measure-vis.sh`. To regenerate the tables
from the committed JSONL, run
`python3 tools/summarize-vis-trace.py docs/measurements/vis-2026-12-26`.

One run per mode on Linux 7.3.0-23-generic, Ryzen 5 3600, GTK 4.24.1,
Meson 1.10.1 debug profile. Each run has a fresh Xvfb 1024x768x24,
private home, XDG directories, config and filesystem socket. The harness
forces software GL and Cairo GSK. It disables GDK GL for EGL and checks
Santa DJ's selected mode. A discard output plugin paces mono tones with
60 ms of lead. Next changes 440 Hz to 880 Hz. Earlier attempts to start
playback on the initial command line sometimes produced no PCM. The
recorded harness sends playback commands after the core's first draw.

The classic run enables Blur Scope alongside the main analyzer. Hosted
runs keep the analyzer active. Both hosted runs received two title updates,
resized from 960x720 to 640x480, entered 1024x768 fullscreen and returned
to 640x480. XTest sends F11. With no window manager, the observer supplies
the X11 fullscreen property and size. GTK reported both state transitions.
The harness deliberately waits 100 ms before changing the property.

## Reading the tables

Durations use monotonic microseconds converted to ms and nearest ranks.
Audio arrival starts at the converted PCM handoff. Capture includes the
snapshot lock and copy. Dispatch includes empty ticks. Draw intervals
include the roughly 440 ms startup gap before playback. Socket serve
measures core frame preparation. Socket wait includes connect and reply.
Pending lock measures the GTK consumer's wait for the single pending slot.
Correlation identifies a run. The unchanged v1 protocol has no frame ID,
so samples cannot establish individual audio-to-pixel latency.

GL durations measure CPU calls. Shader and ticker uploads overlap render
work. EGL readback includes synchronization. First render and later
intervals are separate. Later intervals include title and size changes.
Tracing writes synchronously and can perturb playback. With tracing off,
the fallback test checks for absent output. The disabled-tracing overhead
report [2026-12-26-disabled-overhead.md](2026-12-26-disabled-overhead.md)
quantifies it against the uninstrumented tree.

The observer samples the top-left 250x100 pixels about every 8 ms and
records only changes. The harness isolates the classic observation: it
picks the mapped 256x128 Blur scope window, moves it away from the player
window and records the target as vis.target, so the classic pixels cover
the scope alone. Sampling can miss frames. Xvfb
cannot establish physical refresh,
compositor presentation, or the 99% on-time target at 60, 90, 120 or 144 Hz
with budgets of 16.67, 11.11, 8.33 and 6.94 ms. Native Wayland, hardware GL,
audio devices and run-to-run variance remain unmeasured.

### classic

Pending frames replaced: 0. Failed polls: 0.

| ms | n | p50 | p95 | p99 | max | >1 s |
|---|---:|---:|---:|---:|---:|---:|
| audio-arrival interval | 181 | 12.079 | 12.135 | 12.925 | 12.947 | 0 |
| capture | 182 | 0.000 | 0.001 | 0.001 | 0.009 | 0 |
| classic-callback | 195 | 0.001 | 0.002 | 0.003 | 0.003 | 0 |
| dispatch interval | 194 | 10.059 | 10.099 | 11.599 | 11.619 | 0 |
| draw interval | 102 | 20.115 | 20.763 | 35.537 | 405.460 | 0 |
| pixels interval | 95 | 16.499 | 16.715 | 24.866 | 24.866 | 0 |
| plugin-callback | 169 | 0.220 | 0.253 | 0.281 | 0.376 | 0 |

### direct

Pending frames replaced: 123. Failed polls: 0.

| ms | n | p50 | p95 | p99 | max | >1 s |
|---|---:|---:|---:|---:|---:|---:|
| audio-arrival interval | 428 | 11.680 | 13.045 | 14.691 | 17.121 | 0 |
| capture | 429 | 0.000 | 0.001 | 0.001 | 0.007 | 0 |
| classic-callback | 465 | 0.002 | 0.003 | 0.004 | 0.030 | 0 |
| client-gtk.end | 1 | 54.725 | 54.725 | 54.725 | 54.725 | 0 |
| client-window.end | 1 | 72.942 | 72.942 | 72.942 | 72.942 | 0 |
| client.dispatch interval | 99 | 39.374 | 47.203 | 876.266 | 876.266 | 0 |
| client.plugin-init.end | 1 | 17.958 | 17.958 | 17.958 | 17.958 | 0 |
| client.socket-wait | 224 | 0.799 | 8.946 | 12.402 | 23.694 | 0 |
| dispatch interval | 464 | 10.064 | 11.800 | 15.070 | 35.882 | 0 |
| draw interval | 238 | 20.155 | 22.899 | 36.884 | 440.083 | 0 |
| gl.first | 1 | 639.577 | 639.577 | 639.577 | 639.577 | 0 |
| gl.frame | 99 | 11.280 | 12.650 | 22.478 | 22.478 | 0 |
| gl.frame interval | 98 | 39.024 | 46.205 | 52.122 | 52.122 | 0 |
| gl.shader | 2 | 3.587 | 13.808 | 13.808 | 13.808 | 0 |
| gl.ticker-upload | 2 | 0.105 | 0.602 | 0.602 | 0.602 | 0 |
| pending-lock | 100 | 0.000 | 0.001 | 0.001 | 0.001 | 0 |
| pixels interval | 96 | 37.260 | 46.944 | 75.370 | 75.370 | 0 |
| socket-serve | 223 | 0.029 | 0.037 | 0.053 | 0.189 | 0 |

### egl

Pending frames replaced: 7. Failed polls: 0.

| ms | n | p50 | p95 | p99 | max | >1 s |
|---|---:|---:|---:|---:|---:|---:|
| audio-arrival interval | 389 | 11.585 | 12.936 | 14.825 | 15.721 | 0 |
| capture | 390 | 0.000 | 0.001 | 0.002 | 0.008 | 0 |
| classic-callback | 419 | 0.002 | 0.003 | 0.006 | 0.011 | 0 |
| client-gtk.end | 1 | 5.760 | 5.760 | 5.760 | 5.760 | 0 |
| client-window.end | 1 | 63.007 | 63.007 | 63.007 | 63.007 | 0 |
| client.dispatch interval | 203 | 16.673 | 33.333 | 33.441 | 122.687 | 0 |
| client.plugin-init.end | 1 | 114.147 | 114.147 | 114.147 | 114.147 | 0 |
| client.socket-wait | 212 | 0.543 | 8.353 | 11.477 | 12.883 | 0 |
| dispatch interval | 418 | 10.067 | 11.972 | 20.012 | 31.953 | 0 |
| draw interval | 217 | 20.145 | 22.925 | 30.280 | 438.958 | 0 |
| egl.draw | 203 | 0.503 | 0.690 | 0.989 | 12.245 | 0 |
| egl.draw.first | 1 | 108.404 | 108.404 | 108.404 | 108.404 | 0 |
| egl.read | 203 | 2.918 | 4.793 | 8.961 | 13.592 | 0 |
| egl.read.first | 1 | 4.751 | 4.751 | 4.751 | 4.751 | 0 |
| gl.shader | 2 | 12.508 | 72.994 | 72.994 | 72.994 | 0 |
| gl.ticker-upload | 2 | 3.592 | 7.986 | 7.986 | 7.986 | 0 |
| pending-lock | 227 | 0.000 | 0.001 | 0.001 | 0.001 | 0 |
| pixels interval | 180 | 16.928 | 33.628 | 36.046 | 42.583 | 0 |
| socket-serve | 212 | 0.027 | 0.034 | 0.046 | 0.072 | 0 |
| texture | 203 | 0.257 | 0.552 | 1.312 | 1.644 | 0 |
| texture interval | 202 | 16.762 | 33.154 | 33.602 | 34.212 | 0 |
| texture.first | 1 | 1.571 | 1.571 | 1.571 | 1.571 | 0 |

## Verification

The classic run above was re-recorded with the isolated Blur scope harness
at `510ca28c7c553af09f43da1d1b56a41bcc8e6fbd` on `integration/xmms-classic-krf`.
`just build` and `XMMS_MEASURE_OUT=build/scope-recheck sh tools/measure-vis.sh`
exited 0, and the committed classic.jsonl regenerates the classic table.
The direct and EGL runs and tables are from the original record below.

Local revision `32b2a9335b05a223427d433aa25e28a944deb8bb` on
`feat/krf-13-visualizer-trace`. `just build` and
`XMMS_MEASURE_OUT=build/evidence sh tools/measure-vis.sh` exited 0.
`just test test-vis-frame test-vis-redraw test-vis-christmas-tree test-vis-christmas-tree-fallback test-trace test-visclient test-vis-host-lifecycle`
passed all seven tests. `just checks-for-diff` selected player checks.
`just lint` passed Cppcheck 2.21.0 and Meson formatting. The encoding guard
checks the report and raw traces alongside the source.

Local lint skipped clang-format, clang-tidy, shellcheck, shfmt and actionlint
because they were unavailable. Their formatting, static analysis and workflow
checks remain unverified. Pinned CI revision, image digest, run and job results
are unknown until the integration workflow runs.
