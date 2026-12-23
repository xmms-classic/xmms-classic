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

## Offline source archive

`just dist` verifies the distributed source archive from a clean extraction:
offline Meson setup, compile, required tests, staged install, build cleanup,
source integrity and checksums. See [BUILDING.md](BUILDING.md) for source
archive details.
