# Pre-migration build baseline

This is the phase 0 baseline for `docs/BUILD-MIGRATION.md` and
[ADR 0011](adr/0011-meson-and-ninja.md), recorded by
`xmms-classic-9bj.1.2`. Machine-readable results, including every repetition,
command, exit status and scheduler event, are in
[`docs/measurements/build-baseline.json`](measurements/build-baseline.json).

The baseline measures revision `41bfdef` (build scenarios, ccache and default
suite) and `4d89e4f` (minimal/release suites, worktrees and acceptance). Both
are `6cd9b7d` (the docs-only inventory commit on top of `bc17519`) plus the
measurement tooling, the generated-header timestamp refresh and a one-line test
prerequisite fix; no compiler flags or application sources changed.

## Method

`tools/bench-build.py` ran on the host without touching the current checkout:

- Native build scenarios used clean `git archive` copies of the revision. Each
  repetition configured, built cleanly, ran an unchanged build, appended one
  newline to `libxmms/xentry.c` for the source rebuild, to `Input/wav/wav.c`
  for the plugin rebuild, and to `xmms/xmms.h` for the shared-header rebuild.
  The focused test compiled `tests/test-xentry` from scratch and ran it.
- Build commands used GNU Make `-j6`, the approved native slot limit.
- `/usr/bin/time` recorded wall time, user/system CPU, peak RSS and exit status
  for each command. Wall time is also measured with a monotonic clock.
- Configuration, build, ccache and test setup ran with isolated `HOME`,
  temporary directory, runtime directory and git configuration. Runtime state
  was never reused between repetitions.
- Worktree scenarios used temporary detached Git worktrees with isolated
  per-worktree profiles but one shared scheduler state directory, driving
  `make build` through `tools/dev-build.sh` and `tools/dev-scheduler.sh`.
- Acceptance used `make build` and `make test-local TESTS=test-xentry` in a
  temporary worktree with the pinned CI container image.

Reproduce the full run with:

```sh
python3 tools/bench-build.py \
  --out /tmp/build-baseline.json \
  --work-dir /tmp/opencode/baseline \
  --native-reps 3 \
  --test-reps default=2,minimal=1,release=1 \
  --jobs 6
```

## Machine and toolchain

| Item | Value |
| --- | --- |
| Host | Ryzen-3600, Ubuntu 26.10, x86-64 |
| Kernel | 7.3.0-15-generic |
| CPU | AMD Ryzen 5 3600 6-Core Processor, 12 logical CPUs |
| Memory | 31,734,312 KiB total |
| Compiler | gcc (Ubuntu 15.3.0-4ubuntu1) 15.3.0, target x86_64-linux-gnu |
| Linker | GNU ld 2.47 |
| Make | GNU Make 4.4.1 |
| Autotools | autoconf 2.73, automake 1.18.1 |
| GTK / GLib | GTK 4.24.1 / GLib 2.90.0 |
| Container | podman 5.8.6, pinned `ci-noble` image |

The host has no libmikmod or libvorbis development packages. The configure
summary records mikmod and Vorbis as `no` for all three configurations. OpenGL,
EGL and Wayland EGL are present and enabled for default and release builds.

Approved scheduler limits were in force: one native slot with at most six jobs,
one container slot with at most four jobs and four CPUs, 600 s slot wait and
600 s build/focused-run bounds.

## Configurations

| Configuration | Configure arguments | Compiler flags after configure |
| --- | --- | --- |
| default | none | `-g -O2 -Wall -Wpointer-arith -finline-functions -Wno-error=incompatible-pointer-types -ffast-math -funroll-all-loops` |
| minimal | `--disable-opengl --disable-mikmod --disable-vorbis` | same as default; OpenGL plugins, OpenGL vis client and Wayland EGL off |
| release | `CFLAGS="-O3 -DNDEBUG"` | `-O3 -DNDEBUG -Wall -Wpointer-arith -finline-functions -Wno-error=incompatible-pointer-types -fomit-frame-pointer -ffast-math -funroll-all-loops` |

## Native build timings

Three repetitions per configuration. Values are median seconds (min–max), with
median CPU seconds and median peak RSS in KiB.

| Scenario | default | minimal | release |
| --- | --- | --- | --- |
| `./configure` | 20.500 (20.200–20.500) | 18.896 (18.797–18.896) | 19.097 (19.096–19.147) |
| clean `make -j6` | 36.254 (34.486–36.960) | 29.978 (29.872–30.074) | 32.879 (31.770–32.977) |
| no-change `make -j6` | 1.366 (1.316–1.366) | 1.266 (1.266–1.266) | 1.316 (1.316–1.316) |
| one source file (`libxmms/xentry.c`) | 4.923 (4.674–5.123) | 4.621 (4.572–4.733) | 4.472 (4.471–4.520) |
| one plugin (`Input/wav/wav.c`) | 2.218 (2.218–2.495) | 2.017 (1.967–2.017) | 2.017 (2.017–2.067) |
| shared header (`xmms/xmms.h`) | 8.384 (7.930–8.942) | 8.232 (8.232–8.232) | 7.278 (7.227–7.732) |
| focused test build | 0.715 (0.665–0.765) | 0.715 (0.715–0.715) | 0.765 (0.765–0.765) |
| focused test run | 0.032 (0.032–0.032) | 0.032 (0.032–0.032) | 0.032 (0.032–0.032) |

| Scenario | default CPU s / RSS KiB | minimal CPU s / RSS KiB | release CPU s / RSS KiB |
| --- | --- | --- | --- |
| `./configure` | 19.30 / 40,944 | 17.63 / 41,152 | 17.89 / 39,584 |
| clean build | 129.22 / 160,792 | 112.13 / 160,732 | 116.27 / 150,880 |
| no-change build | 1.36 / 11,192 | 1.24 / 11,160 | 1.30 / 11,348 |
| one source file | 5.37 / 110,416 | 5.05 / 110,484 | 4.91 / 100,748 |
| one plugin | 2.25 / 116,976 | 2.05 / 117,208 | 2.07 / 106,880 |
| shared header | 39.39 / 130,612 | 39.28 / 130,744 | 33.90 / 117,084 |
| focused test build | 0.69 / 94,364 | 0.67 / 94,232 | 0.72 / 100,124 |
| focused test run | 0.01 / 24,736 | 0.01 / 24,620 | 0.00 / 24,692 |

## Compiler cache

The host did not ship `ccache`; the baseline used Ubuntu 24.04's `ccache`
4.13.6 binary, supplied on `PATH` and recorded in the JSON metadata. The default
and configuration scenarios above used no compiler cache.

| Scenario | Wall s | CPU s | Peak RSS KiB | Cache result |
| --- | ---: | ---: | ---: | --- |
| cold cache clean build | 45.404 | 171.29 | 161,276 | 253 misses, 253 cache writes, 14,584 KiB cache |
| `make clean` | 1.416 | 1.40 | 10,964 | n/a |
| warm cache clean build | 13.889 | 37.32 | 50,144 | 253 direct hits, 253 storage hits, 0 misses |

The warm cache still spends time preprocessing and relinking; the cache holds
15,736 KiB of disk (`du -sk` after warm rebuild).

## Test suites

The full suite ran as `dbus-run-session -- xvfb-run --auto-servernum make check`
after a clean configure and build. Default has two repetitions; minimal and
release have one each.

| Configuration | Repetitions | Full suite median/single s | CPU s | Peak RSS KiB | Skips |
| --- | ---: | ---: | ---: | ---: | ---: |
| default | 2 | 242.598 (241.500, 243.697) | 128.57 | 378,960 | 5 each |
| minimal | 1 | 211.491 | 100.04 | 292,092 | 12 |
| release | 1 | 265.432 | 151.64 | 377,984 | 5 |

Focused test totals in the same trees were 0.715 s build / 0.032 s run for
default and minimal, and 0.765 s build / 0.032 s run for release.

### Observed skips

These skips occur in default and release:

- `test-dev-scheduler.sh` container assertions skip because rootless Podman
  storage lives under `HOME/.local/share/containers`, while the benchmark
  suite runs with a private `HOME`. The pinned CI container has no Podman and
  takes the same skip path.
- `test-eq-preset-incomplete`: `malloc does not honour M_PERTURB` on this host.
- `test-output-pacing`: no output device could be opened in the headless
  environment.
- `test-christmas-tree-gltf` decimal-comma case: no decimal-comma locale is
  installed.

Minimal adds seven skips because OpenGL is disabled, matching the existing
test conditions: `test-vis-opengl`, `test-christmas-tree-fallback`,
`test-vis-christmas-tree`, `test-vis-christmas-tree-fallback`,
`test-vis-christmas-dialogs`, `test-vis-app-icon` and `test-opengl-resize`.

Two unexpected differences were resolved before recording the final run:

- Warm container runs were regenerating `config.h` and rebuilding everything
  because `tools/dev-container.sh` and the CI touch lists did not refresh
  `xmms/i18n.h.in`, letting `autoheader` change `config.h.in` on the first
  build. The touch lists now include `xmms/i18n.h.in`.
- `test-vis-christmas-dialogs` required the Santa DJ plugin file even though
  the check target already skips that test when the plugin is not built.
  Removing the unnecessary prerequisite lets minimal configurations build the
  test inventory and report the intended skips.

## Worktrees and scheduler

All values are seconds, CPU seconds and peak RSS KiB from `/usr/bin/time`.
Queue wait is the `waited=` value from the shared scheduler's `events.log`;
worktrees serialized behind the single native slot.

| Worktrees | Build | Worktree elapsed | Queue wait | CPU s | Peak RSS KiB |
| --- | --- | ---: | ---: | ---: | ---: |
| 1 | cold | 35.040 | 0 | 127.88 | 160,728 |
| 1 | warm after source change | 4.923 | 0 | 5.35 | 110,980 |
| 3 | cold | 34.198 / 68.157 / 101.980 | 0 / 34 / 68 | 125.23 / 125.74 / 127.40 | 160,760 / 160,192 / 160,612 |
| 3 | warm after source change | 4.738 / 9.556 / 14.156 | 0 / 4 / 9 | 5.20 / 5.42 / 5.63 | 110,352 / 110,696 / 110,684 |

## Acceptance: fresh and warm worktrees

The acceptance worktree was configured once, then exercised through the
documented developer commands. The focused container cache was empty for the
fresh run and reused for the warm run after appending a newline to
`libxmms/xentry.c`.

| Step | Wall s | CPU s | Peak RSS KiB | Exit |
| --- | ---: | ---: | ---: | ---: |
| fresh `make build` | 33.636 | 123.11 | 161,028 | 0 |
| fresh `make test-local TESTS=test-xentry` | 52.460 | 1.05 | 49,280 | 0 |
| warm `make build` after source change | 4.872 | 5.34 | 110,508 | 0 |
| warm `make build` with no change | 1.466 | 1.45 | 11,196 | 0 |
| warm `make test-local TESTS=test-xentry` | 17.594 | 0.69 | 48,740 | 0 |

Fresh worktree output:

```text
$ ./configure
$ make build
dev-build: build is up to date (log: /tmp/opencode/baseline/da/xmms-classic/worktree-profiles/e969186c54284e6a/logs/20261221T043015Z-build.log)
$ make test-local TESTS=test-xentry
image present: ghcr.io/xmms-classic/xmms-classic/ci-noble@sha256:7dc77834c54234b00e33c7ae78ce3d486748527ca25d9c6e8023c8526a96ad15
ok   test-xentry
```

Warm worktree output after the source change:

```text
$ make build
dev-build: build is up to date (log: /tmp/opencode/baseline/da/xmms-classic/worktree-profiles/e969186c54284e6a/logs/20261221T043141Z-build.log)
$ make build
dev-build: build is up to date (log: /tmp/opencode/baseline/da/xmms-classic/worktree-profiles/e969186c54284e6a/logs/20261221T043146Z-build.log)
$ make test-local TESTS=test-xentry
image present: ghcr.io/xmms-classic/xmms-classic/ci-noble@sha256:7dc77834c54234b00e33c7ae78ce3d486748527ca25d9c6e8023c8526a96ad15
ok   test-xentry
```

## Baseline findings for later phases

The historical `-ffast-math -funroll-all-loops` and inlining flags from this
baseline were compared against standard optimization levels with GCC and
Clang audio fixtures in [measurements/audio-flags.md](measurements/audio-flags.md);
normal Meson builds keep standard levels.

- Default no-change builds are cheap at 1.37 s; clean build dominates at 36 s
  and shared-header rebuilds at 8.4 s.
- Peak memory is about 161 MiB for a cold parallel build and about 111 MiB for
  incremental rebuilds; focused test binaries stay below 100 MiB.
- The full suite is 242 s on default, dominated by test execution rather than
  compilation; minimal is 31 s faster and release is 23 s slower.
- The scheduler serializes three cold worktrees at roughly 34 s intervals
  (101.98 s to finish all three); warm rebuilds queue for at most 9 s.
- Acceptance `make test-local` is still configure-dominated on warm runs even
  with the compilation cache; this is the main developer-loop target for the
  Meson/Ninja migration.
