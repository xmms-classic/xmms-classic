# Testing XMMS Classic

Tests are registered in [`tests/meson.build`](../tests/meson.build) with the
expected inventory in [`tests/expected-inventory.json`](../tests/expected-inventory.json).
Suites are `unit`, `integration`, `plugins`, `audio`, `ui`, `pixel`, `smoke`,
`packaging`, and `portability`; a test can belong to several suites. Build
prerequisites and options are in [BUILDING.md](BUILDING.md); package builds and
smoke checks are in [PACKAGING.md](PACKAGING.md).

## Commands

```sh
just test                           # build debug and run the canonical smoke suite
just test test-xentry test-eq-state # focused tests
just test-suite unit                # one canonical suite
just test-audio-output             # output timing/failure simulation without a sound server
just smoke
just check                          # build, focused tests, lint, smoke
just ci                             # full required gates as GitHub Actions
meson test -C build/debug --print-errorlogs
meson test -C build/debug --suite plugins
```

Focused Just tests build the selected profile (`XMMS_PROFILE`, default
`debug`) through the shared scheduler and run `meson test --no-rebuild`.
`meson test` also works directly after `meson setup`/`meson compile`; GUI tests
start their own Xvfb display through `tests/meson/run-test.sh` and do not need
an outer `xvfb-run`. Tests that need X11 or Xvfb report an explicit skip when
the display helper is unavailable.

## Generated audio fixtures

Audio tests build short PCM fixtures in memory with `AudioFixturePcm` from
[`tests/audio-fixture.h`](../tests/audio-fixture.h), then encode one clean file
per case through the local `ffmpeg` CLI. The helper supports exact frame
counts, sample rates, mono or stereo channel tones, silence and impulses. It
derives named deterministic edits one at a time from a clean file and declares
an expectation for each edit: equivalent decoded audio for harmless trailing
bytes, metadata fallback for broken optional tags, and graceful rejection or
bounded recovery for damaged required data. Every edit verifies the intended
container structure and logs the recipe, tool version, mutation, seed and
rerun command.

`tests/test-audio-fixtures` exercises the helper directly. `test-aac`,
`test-ffaudio`, `test-ffaudio-file-info` and the M4A trailing-data regression
use the same generated files, including a 311 ms clip drained through a 500 ms
output buffer. The ffaudio FLAC cases generate exact 16-bit mono/stereo files
and a 24-bit rounding fixture from source PCM. Longer clips remain only where
a real seek target is needed, and the 30-second bounded-read probe stays a
separate workload. No binary fixtures are stored in the repository.

`tests/meson/run-test.sh` gives each test process a private `TMPDIR` and
removes it on success, failure or termination. The fixture helper also removes
its case directory and root when a test finishes, so files stay limited to one
case or a small playlist batch. FFmpeg-enabled CI jobs install the `ffmpeg`
CLI and the libav development packages; a missing required encoder fails the
test instead of skipping. Decode-only formats report unsupported generation
explicitly. Locally, install `ffmpeg` when running FFmpeg, AAC or ffaudio
tests.

## FFmpeg build checks

`tools/ffmpeg-build-check.sh` runs the offline FFmpeg checks shared by CI and
`just ci`. The `enabled` mode configures with `-Daac=enabled
-Dffaudio=enabled`, builds, and runs the local-only probe, cancellation,
decoder, generated-fixture, AAC, ffaudio, tags, artwork, ABI and plugin
linkage tests. `tools/check-ffmpeg-results.py` requires every named test and
its required TAP cases to pass with no skips. The `minimal` mode disables AAC,
ffaudio and the other optional plugins, verifies the build and staged install
contain no FFmpeg plugin, provider or helper artifacts, and accepts only the
documented optional skips while the ABI and linkage checks still pass.

CI runs the enabled check with FFmpeg 6.1 on Ubuntu 24.04 and with FFmpeg
8.x on Ubuntu 26.04, plus the minimal check on Ubuntu 24.04. The configured
pkg-config floors are the exact FFmpeg 6.1 library versions: libavformat
60.16.100, libavcodec 60.31.102, libavutil 58.29.100 and libswresample
4.12.100. The pinned CI image verifies the same floors and offline enabled
and minimal Meson setups. `tools/ffmpeg-build-check.sh versions 6.1` (or
`8`) checks the installed series and floors directly.

## Test inventory and skips

`tests/test-inventory.sh` compares Meson's registered tests and suites and the
executed `testlog.json` with the expected inventory. Optional feature tests
(for example ALSA or OpenGL plugins) carry documented skip policies and reasons;
undocumented skips fail inventory verification. `just ci` runs the same
verification as CI for a complete executed result set.

The test runner keeps runtime state isolated: each GUI test gets a private
Xvfb display, tests use temporary HOME/TMPDIR/XDG_RUNTIME_DIR paths, and
build-tree tests resolve vis host plugin assets from the checkout with
`XMMS_DATA_DIR` unset. Set `XMMS_DATA_DIR` only for missing/corrupt fallback
tests.

## Guards and quality checks

- `tests/test-encodings.py` and `tools/check-encodings.py` check text encodings
  and the committed catalogs against `po/POTFILES.in`/`po/Makevars`.
- `tools/check-comment-ratio.py` and `tools/check-file-length.py` enforce the
  repository comment and file-length rules; their contract tests run in the
  suites and in `just ci`.
- `just lint` runs mandatory Cppcheck plus changed-code formatting and analysis
  checks; optional tools that are missing are skipped with hints.
- `just format`, `just format-check`, and `just clang-tidy` operate on changed
  lines against `origin/main` (or `--base`/`XMMS_QUALITY_BASE`).

## Diagnostics and coverage

```sh
just asan
just ubsan
just tsan            # skips cleanly if unsupported
just valgrind        # skips cleanly if unavailable
just coverage
just deep-check
just warning-policy
```

These use isolated profiles under `build/<profile>/`; details, suppression
files and report locations are in [diagnostics.md](diagnostics.md).

## Real audio hardware and live radio

`just test-audio-hardware` is a separate opt-in release-validation command for
real ALSA and PipeWire-backed ALSA audio using packaged builds. It plays
audible clips and is never part of `just test`, `just ci` or GitHub Actions.
`just test-radio-live URL` adds explicit live station metadata and cancellation
checks. See [audio-hardware-validation.md](audio-hardware-validation.md) for
commands, backend availability recording, sanitized release evidence and the
CI safety rules.

## Offline source archive

`just dist` verifies the distributed source archive from a clean extraction:
offline Meson setup, compile, required tests, staged install, build cleanup,
source integrity and checksums. See [BUILDING.md](BUILDING.md) for source
archive details.
