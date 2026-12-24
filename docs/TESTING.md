# Testing XMMS Classic

Tests are registered in [`tests/meson.build`](../tests/meson.build) with the
expected inventory in [`tests/expected-inventory.json`](../tests/expected-inventory.json).
Suites are `unit`, `integration`, `plugins`, `audio`, `ui`, `pixel`, `smoke`,
`packaging`, and `portability`; a test can belong to several suites. The named
`audio-fast`, `audio-standard`, `audio-full`, `audio-corrupt`, and
`audio-output` selections are described below. Build prerequisites and options
are in [BUILDING.md](BUILDING.md); package builds and smoke checks are in
[PACKAGING.md](PACKAGING.md).

## Commands

```sh
just test                           # build debug and run the canonical smoke suite
just test test-xentry test-eq-state # focused tests
just test-suite unit                # one canonical suite
just test-suite audio-fast          # the same fast selection as PR CI
just test-audio                     # standard deterministic local audio tests
just test-audio-full                # all offline audio tests, including bounded read
just test-audio-corrupt             # generated damage and malformed metadata
just test-audio-output              # output timing/failure simulation without a sound server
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

## Audio selections

The audio recipes build the selected profile and then use
`meson test --no-rebuild --suite`. Every `audio-fast` test also has
`audio-standard` and `audio-full`, and every standard test also has
`audio-full`. This keeps local and PR commands on the same Meson test paths.

* PR fast (`audio-fast`, 14 tests). Playback and probing:
  `test-input-plugin`, `test-ffmpeg-probe`, `test-ffmpeg-decoder`,
  `test-codec-file-info`, and `test-ffaudio-file-info`. Generated fixtures and
  representative damage are `test-audio-fixtures`, `test-aac`, `test-ffaudio`,
  and `test-audio-tags`.
  Simulated output: `test-audio-output`. Metadata and linkage:
  `test-audio-artwork`, `test-abi-compat`, and `test-plugin-linkage`.
  Playlist-model baseline: `test-playlist-model`. The AAC cases include the
  #240 M4A trailing-data regression and the #241 stuck-output EOF and drain
  regressions; ffaudio has the corresponding trailing-data and stuck-output
  cases. PR CI runs this suite in the Meson job and in the enabled FFmpeg job,
  where `check-ffmpeg-results.py --require-suite audio-fast` rejects skips.
* Local standard (`audio-standard`, 24 tests). The fast tests plus
  `test-output-core`, `test-output-drain`, `test-output-convert`,
  `test-alsa-volume`, `test-alsa-mixer-probe`, `test-audio-library`,
  `test-mpg123-file-duration`, `test-mpg123-fileinfo`,
  `test-mpg123-stream-position`, and `test-disk-writer-naming`.
* Local full (`audio-full`, 26 tests). The standard tests plus
  `test-ffaudio-bounded` and `test-ffmpeg-builds`. The bounded 30-second
  generated clip and its read-byte limits are outside PR fast.
* Damage (`audio-corrupt`, 4 tests). `test-audio-fixtures`, `test-aac`,
  `test-ffaudio`, and `test-audio-tags`.
* Simulated output (`audio-output`, 5 tests). `test-audio-output`,
  `test-aac`, `test-ffaudio`, `test-output-core`, and `test-output-drain`.

Meson suites select whole test executables, not individual GLib cases. New
media-variation executables from xmms-classic-tqz.29 can reuse
`audio_fast_suites`, `audio_standard_suites`, or `audio_full_suites` in
`tests/meson.build` and add `audio-corrupt` for damaged inputs. Keep larger
permutations in separate full-only executables rather than adding them to a
fast executable.

The fast selection uses only generated local inputs and simulated output. It
excludes live radio, personal music directories, real audio hardware, and
performance thresholds. `test-output-pacing` opens a real ALSA device and has
wall-clock thresholds, so it belongs to none of these new selections.
`test-audio-library` uses its generated temporary fixtures; the explicit-root
`just test-audio-library` command remains separate. Full is the offline local
suite, not the extended stress suite planned in xmms-classic-tqz.34.

### Warm-build measurements

One warm, no-rebuild sample on 2026-12-24 used GCC 15.3.0, Meson 1.10.1,
FFmpeg 8.1.2, a debugoptimized build with AAC and ffaudio enabled, and Meson's
default parallel test execution. These are wall-clock observations rather than
enforced limits.

| Selection | Tests | Measured | Target |
| --- | ---: | ---: | ---: |
| PR fast | 14 | 8.18 s | 30 s |
| Local standard | 24 | 8.26 s | 1 min |
| Local full | 26 | 8.27 s | 10 min |
| Damage | 4 | 7.89 s | none |
| Simulated output | 5 | 7.87 s | none |

The default `build/debug` profile disables opt-in ffaudio. Its runs skip
`test-ffaudio` and `test-ffaudio-file-info` wherever selected, and full also
skips `test-ffaudio-bounded`. Use
`sh tools/ffmpeg-build-check.sh enabled build/audio-enabled` for the strict
enabled fast run, then `meson test -C build/audio-enabled --no-rebuild --suite
audio-full` for the full offline selection.

### Playlist recovery gap

`test-playlist-model` covers playlist loading, saving, sorting, and queue
helpers. It does not exercise host playback auto-advance. Existing coverage
therefore does not include good → unusual → good, good → rejected → good, or
all-invalid playlist termination. PR fast includes only the playlist-model
baseline, not playlist-recovery coverage. xmms-classic-tqz.29
must add the real host transition tests and label them for fast, standard, and
full selection, plus corrupt selection where applicable. This remains an
integration follow-up.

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
a real seek target is needed. The 30-second bounded-read probe is the separate
`test-ffaudio-bounded` executable in `audio-full`, outside PR fast. No binary
fixtures are stored in the repository.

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
-Dffaudio=enabled`, builds, and runs `audio-fast`, including the local-only
probe, cancellation, decoder, generated fixtures, AAC, ffaudio, tags, artwork,
ABI, plugin linkage, simulated output, and playlist-model baseline.
`tools/check-ffmpeg-results.py --require-suite audio-fast` derives the required
tests from the inventory and requires their TAP cases to pass with no skips.
The `minimal` mode disables AAC, ffaudio and the other optional plugins,
verifies the build and staged install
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
