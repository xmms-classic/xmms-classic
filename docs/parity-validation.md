# Phase 9 compatibility and performance validation

This report records `xmms-classic-9bj.10.1` against the phase 0 baseline
([build-baseline.json](measurements/build-baseline.json) and
[autotools-phase0.md](inventory/autotools-phase0.md); the current Meson
baseline is in [build-baseline.md](build-baseline.md)) on the same host
(`Ryzen-3600`, Ubuntu 26.10 x86-64, GCC 15.3.0, GTK 4.24.1, GLib 2.90.0,
Meson 1.10.1, Ninja 1.13.2, Just 1.45.0). The measured revision is
`af3d928`; the tree only adds comparison tools and records this evidence.
The host still lacks libmikmod and libvorbis development packages and has
no Clang, matching the phase 0 native environment for those inputs.
GTK-MCP 0.3.1 is installed under `$HOME/.local`, and rootless Podman can
use the pinned image.

Machine-readable results are in
[measurements/parity-validation.json](measurements/parity-validation.json),
and every approved install difference is listed in
[inventory/manifests/parity-exceptions.json](inventory/manifests/parity-exceptions.json).

## Method

The staged install comparison uses the three phase 0 configurations with
the same prefixes and library directories:

| Configuration | Meson setup options besides `-Dgtk-mcp=disabled --wrap-mode=nodownload` |
| --- | --- |
| default | `--buildtype=debugoptimized --prefix=/usr/local --libdir=lib` |
| minimal | same plus `-Dopengl=disabled -Dmikmod=disabled -Dvorbis=disabled` |
| release | `--buildtype=release --prefix=/usr --libdir=/usr/lib/x86_64-linux-gnu` |

Each build was compiled and installed into an empty `DESTDIR`, then
compared with the stored phase 0 manifest:

```sh
meson setup build/parity-CONFIG . --wrap-mode=nodownload -Dgtk-mcp=disabled \
  --buildtype=... --prefix=... --libdir=...
meson compile -C build/parity-CONFIG -j6
DESTDIR="$PWD/stage-CONFIG" meson install -C build/parity-CONFIG --no-rebuild
python3 tools/check-build-parity.py manifest --config all \
  --stage-default "$PWD/stage-default" \
  --stage-minimal "$PWD/stage-minimal" \
  --stage-release "$PWD/stage-release"
```

Meson's Ubuntu default library directory is
`<prefix>/lib/x86_64-linux-gnu`, while Autotools defaults to
`<prefix>/lib`. The default and minimal rows pass `--libdir=lib`
explicitly to compare equivalent layouts; the release row passes the
Debian multiarch path explicitly. This is a distro default difference,
not a missing install file, and matches the phase 0 release layout.

Timings were captured with `tools/bench-meson.py`, which extracts a clean
copy for each repetition, runs uncached native scenarios with
`CCACHE_DISABLE=1` and `CC=gcc`, measures isolated cold and warm ccache
builds, and drives three concurrent `just build debug` worktrees through
the shared scheduler with `XMMS_CCACHE=0`. The comparison against phase 0
uses `tools/check-build-parity.py benchmarks`, with the provisional
reduction targets from [BUILD-MIGRATION.md](BUILD-MIGRATION.md): 30% for
configuration, 70% for no-change builds, and 30% for single-source and
single-plugin rebuilds. A 15% elapsed-time margin defines a material
regression for clean builds, focused tests and shared-header rebuilds;
peak RSS budgets are 256 MiB for clean builds, 192 MiB for incremental
builds, and 128 MiB for focused test builds and runs.

```sh
python3 tools/bench-meson.py --revision HEAD \
  --out /tmp/meson-parity.json --native-reps 3 --jobs 6
python3 tools/check-build-parity.py benchmarks --current /tmp/meson-parity.json
just bench-build
just ci
```

## Staged install comparison

The stored files are
[install-default.txt](inventory/manifests/install-default.txt),
[install-minimal.txt](inventory/manifests/install-minimal.txt), and
[install-release.txt](inventory/manifests/install-release.txt). All three
match after the approved differences below. No unlisted path is added or
removed.

| Configuration | Stored phase 0 files | Meson staged files | Approved additions | Approved removals |
| --- | ---: | ---: | ---: | ---: |
| default | 119 | 130 | 31 | 20 |
| minimal | 111 | 125 | 31 | 17 |
| release | 119 | 130 | 31 | 20 |

The approved manifest differences are the nine explicit exception IDs in
`parity-exceptions.json`:

- `libtool-metadata-removed` removes 19 `.la` files in default and release
  and 16 in minimal. Packaging already strips `.la` files and Meson does
  not generate Libtool records.
- `static-archive-removed` removes `libxmms.a`. The supported SDK is the
  shared library with the installed headers, `xmms-config`,
  `xmms.m4` and `xmms-classic.pc`; Autotools keeps building the static
  archive during the dual-build period.
- `xentry-header-synchronized` adds `include/xmms/xentry.h`. Both build
  definitions install all ten declared public headers; the phase 0
  manifest predates synchronizing `libxmms/Makefile.in`.
- `pkg-config-metadata-added` adds `xmms-classic.pc` in the configured
  libdir. This is the SDK addition required by the migration plan and is
  installed by both builds.
- `mpg123-plugin-retired` removes `Input/libmpg123.so` after ticket
  `xmms-classic-tqz.27`; the rollback revision
  `669e4b298ad1d0599a8e0f7c76f03fe2ff3a94d9` still contains it.
- `wav-plugin-retired` removes `Input/libwav.so` after ticket
  `xmms-classic-tqz.25`; the same rollback revision still contains it.
- `vorbis-plugin-retired` removes `Input/libvorbis.so` after ticket
  `xmms-classic-tqz.26`; the same rollback revision still contains it.
- `desktop-icon-assets-installed` adds the two desktop entries and 26
  hicolor PNG renditions. Meson installs `packaging/` resources directly;
  Autotools leaves those files to the Debian recipe, so the captured
  phase 0 release manifest stops before packaging adds them.
- `project-notices-installed` adds `share/doc/xmms-classic/COPYING` and
  `share/doc/xmms-classic/copyright` so every staged install carries the
  project and Audacious license notices.

The three retirement entries are integrated on the current branch, not
recorded as release approval: human sign-off for the proposed benchmark
budgets, the changed mpg123 preset equalizer response and post-retirement
Debian/AppImage/Snap package validation remains open.

## Performance against phase 0

Medians of three native repetitions; all target ratios are met.

| Scenario | default phase 0 -> Meson | minimal phase 0 -> Meson | release phase 0 -> Meson |
| --- | ---: | ---: | ---: |
| configure | 20.500 -> 3.219 s (0.16x) | 18.896 -> 3.069 s (0.16x) | 19.097 -> 3.119 s (0.16x) |
| clean build | 36.254 -> 30.233 s (0.83x) | 29.978 -> 28.070 s (0.94x) | 32.879 -> 27.573 s (0.84x) |
| no-change build | 1.366 -> 0.314 s (0.23x) | 1.266 -> 0.264 s (0.21x) | 1.316 -> 0.264 s (0.20x) |
| single source rebuild | 4.923 -> 0.816 s (0.17x) | 4.621 -> 0.815 s (0.18x) | 4.472 -> 0.765 s (0.17x) |
| single plugin rebuild | 2.218 -> 0.815 s (0.37x) | 2.017 -> 0.815 s (0.40x) | 2.017 -> 0.765 s (0.38x) |
| shared header rebuild | 8.384 -> 9.185 s (1.10x) | 8.232 -> 9.033 s (1.10x) | 7.278 -> 8.380 s (1.15x) |
| focused test build | 0.715 -> 0.415 s (0.58x) | 0.715 -> 0.414 s (0.58x) | 0.765 -> 0.414 s (0.54x) |
| focused test run | 0.032 -> 0.032 s (1.00x) | 0.032 -> 0.032 s (1.00x) | 0.032 -> 0.032 s (1.00x) |

The shared-header rebuild is 10-15% slower than phase 0 because the
single Meson graph compiles the test binaries alongside the applications,
so a shared header rebuild touches more translation units. The provisional
targets cover configuration, no-change, single-source and single-plugin
rebuilds, and those are all met. This is the one approved benchmark
exception (`shared-header-graph`), capped at 1.25x.

Peak RSS is below the phase 0 cold-build 160 MiB: the largest clean build
was 146,756 KiB, incremental rebuilds stayed at 116-133 MiB, and focused
test binaries stayed below 50 MiB. The full peak-memory values are in the
JSON evidence.

Cold and warm ccache builds measured 42.605 s and 3.520 s, with 457
initial misses and 538 direct hits on the warm rebuild. The warm cache
holds 26,552 KiB. Meson compiles the test graph too, so it records more
compile calls than the phase 0 `make` clean build; the warm clean build
still fell from 13.889 s to 3.520 s.

Three concurrent worktrees serialized behind the single native slot. Cold
builds finished at 23.315 s, 46.733 s and 70.220 s with queue waits of 0 s,
23 s and 47 s; the last finish was 70.220 s against 101.980 s in phase 0.
Warm rebuilds finished at 0.904 s, 1.707 s and 2.549 s against a 14.156 s
last finish in phase 0.

`just bench-build` re-ran the current Autotools default scenario for host
comparison: configure 19.147 s, clean 33.725 s, no-change 1.316 s,
single-source 5.021 s, single-plugin 2.016 s, shared-header 7.778 s,
focused test build 0.715 s and focused test run 0.032 s. All are within
the phase 0 spread or close to it, so the host is comparable to baseline.

## Compatibility checks

ABI: `test-abi-compat` passes in both the Autotools and Meson suites. The
staged and build-tree `libxmms.so.1.3.1` keeps SONAME `libxmms.so.1` and
the `libxmms.so`/`libxmms.so.1` links. Classic and VisClient modules keep
their unversioned SONAMEs and single entry points, and the player does not
link FFmpeg directly. The phase 0 legacy fixture hash is unchanged:
`libtonegen.zip` contains `libtonegen.so` with SHA-256
`8e362552b4d7a48ab3c13a29602804c19e20617e0720ff442664daa28e3b5c06`.

Tests and skips: `just ci` passed. Steps 1-12 passed: the three guards,
Autotools configure/build/test/lint, offline source archive verification
(build, required tests, staged install, uninstall and distclean checks),
and the Meson GCC setup, build, incremental rebuild and full test suite.
The Meson suite reported 114/114 passed and 0 failed. Steps 13-15 (Meson
Clang setup/build/test) were skipped because Clang is not installed;
nothing was installed automatically. The expected inventory matched all
114 tests, up from 97 prerequisites in the phase 0 inventory; the 17
additional entries cover post-baseline features and migration contract
tests such as AAC/codec file info, diagnostics, verification gates, dual
CI and build parity.

Explicit test-case skips in the Autotools run were limited to the same
two host-specific cases as phase 0: `malloc does not honour M_PERTURB`
in `test-eq-preset-incomplete` and the missing decimal-comma locale in
`test-christmas-tree-gltf`. The phase 0 benchmark also skipped
`test-output-pacing` and the scheduler container assertions because its
private `HOME` hid the Podman storage; here those ran and passed with
the host's Podman image and output setup available. The new
`test-build-parity` contract ran and passed in both suites.

Pixels: both suites ran `test-golden-parity` and `test-pixel-baselines`;
all 18 committed PNG baselines match their `SHA256SUMS` manifest and the
golden comparison passed byte for byte.

Audio: the audio correctness tests (`test-vis-frame`,
`test-christmas-tree-audio`, the Christmas DJ audio/effect tests, and the
input/output codec tests) passed in both suites. Standard optimization
levels stay bit-exact per the recorded audio flag comparison.

User profiles and settings: the preferences, equalizer preset isolation,
path isolation and worktree profile tests passed in both suites. No
runtime settings or playlist format changed in this task.

GTK-MCP: the optional Meson build was configured with `just setup-mcp`
and contains `#define HAVE_GTK_MCP 1` using the `$HOME/.local` prefix;
`just run-mcp --version` built and launched the isolated player and
printed `xmms-classic 0.1.10` with exit status 0. Normal profiles keep
`-Dgtk-mcp=disabled`, matching the phase 0 default-off behavior.

## Approved exceptions

Manifest: the nine exception IDs in `parity-exceptions.json` cover all
staged path differences; any new unlisted addition or removal fails the
comparison. The retirement entries record integrated branch changes and do
not approve the open retirement gates listed above.

Benchmark: `shared-header-graph` allows up to 1.25x the phase 0 median
for the shared-header rebuild because Meson compiles tests in the same
graph. All other regression margins and provisional targets pass without
exceptions.
