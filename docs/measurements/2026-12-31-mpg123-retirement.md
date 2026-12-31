# mpg123 retirement verification, 2026-12-31

Ticket `xmms-classic-tqz.27`. The retirement implementation and integration
merge were tested at commit `ace40845` on branch
`ticket/xmms-classic-tqz.27`, merging integration
`7c59edc1c1c06680fb6307a6dc4257d938c4727b` (including the AAC and WAV
retirements). The rollback revision with the legacy mpg123 plugin, tests and
build targets intact is `669e4b298ad1d0599a8e0f7c76f03fe2ff3a94d9`.

## Implemented change

- Standard builds now enable ffaudio by default and require FFmpeg 6.1 or
  newer; `-Dffaudio=disabled` leaves a minimal build without FFmpeg linkage.
- Removed the legacy mpg123 plugin, `Input/mpg123/`, its MPEG-specific tests,
  build targets, ABI assertions, expected inventory entries, package audit and
  smoke expectations, and FFmpeg build-check expectations. Staged installs
  assert that `libmpg123.so` is absent.
- Preserved legacy `MPG123` configuration keys through ffaudio migration and
  rollback, and kept decoder-free ID3 writing in `Input/id3-edit.c` and
  `Input/id3v2-write.c` with `test-id3-edit`.
- Updated documentation, format/equalizer matrix, packaging parity exception
  and measurements. zlib and other still-used dependencies remain required.
- The integration merge preserves the AAC and WAV retirements, removes all
  three legacy input modules from staged expectations, and keeps staged
  absence checks for both `libwav.so` and `libmpg123.so`.

## Local checks

| Check | Command | Environment | Result |
| --- | --- | --- | --- |
| Pinned C lint | `just pinned lint` | Podman pinned `ci-noble` image, Cppcheck 2.13.0 | Passed: reviewed suppressions match, all lint contract checks passed |
| Minimal FFmpeg build and contract | `rm -rf build/minimal && XMMS_CI_JOBS=6 sh tools/ffmpeg-build-check.sh minimal build/minimal` | Host GCC 15.3.0, FFmpeg 8.1.2, Meson 1.10.1 | Passed: 11 executed, 2 required, 9 documented skips; staged install omits FFmpeg plugins and retired `libmpg123.so` |
| Focused post-merge tests | `just test test-ffaudio test-input-eq-db test-config-sync test-abi-compat test-plugin-linkage test-id3-edit test-package-ffaudio test-package-commands test-ffmpeg-builds test-inventory test-build-parity test-package-recipes test-ffaudio-file-info test-ffaudio-ownership` | Host `debug` profile after the WAV merge | Passed 14/14 |
| Changed-code quality | `XMMS_QUALITY_BASE=7c59edc1 python3 tools/run-quality.py lint` | Host Cppcheck 2.21.0, Meson 1.10.1, Just 1.45.0 | Passed; Cppcheck baseline, Meson formatting and Just formatting passed |
| Encoding guard | `sh tools/ci-steps.sh encoding-guard` | Host Python 3.14.8 | Passed |
| Final preflight | `XMMS_QUALITY_BASE=7c59edc1 just preflight` | Fresh `build/preflight`, GCC 15.3.0, FFmpeg 8.1.2 | Passed: 62 selected tests (34 core, 18 audio-fast, 10 packaging), 801 required TAP cases, 0 documented optional skips, elapsed 479 s; the separate quarantined `test-scale-seams` check failed non-blockingly with a known window geometry assertion |

An earlier focused post-AAC-merge run had 11/12 pass; `test-config-sync` hit
`/config-sync/order-retry-failure` once under host load, then passed on focused
rerun and in that merge's preflight.

Skipped local tools: `clang-format`, `clang-tidy`, `shellcheck`, `shfmt` and
`actionlint` are not installed on the host; the quality run reported these as
optional skips. Pinned CI and FFmpeg 6.1 runtime runs were not executed from
this child worktree, so remote CI evidence is unknown until the batch PR runs.
Local package validation uses the existing contract tests and the pre-retirement
`.23` staged evidence, not fresh post-retirement Debian, AppImage or Snap
builds.

## Equalizer and parity evidence

The pre-retirement [MPEG equalizer migration comparison](2026-12-31-mpg123-eq-parity.md)
records matching physical-frequency responses at 32000, 44100 and 48000 Hz,
individual bands, bypass, preamp, combined Rock, all 17 migrated Winamp
presets, stereo isolation and legacy callback parity. Each decoder tracked its
own reported band frequencies (ffaudio within 0.0047 dB; mpg123 within
1.53 dB), but same-band settings differ by up to 13.91 dB at matching physical
frequencies and all migrated presets change response. Those differences are
recorded, not approved.

The [performance report](2026-12-31-ffaudio-performance.md) supplies the
proposed budgets and identifies that human sign-off is still missing. The
pre-existing [package validation](2026-12-31-ffaudio-packages.md) records the
native, DEB, AppImage and Snap stages with `libmpg123.so` still present; fresh
post-retirement package artifacts are not covered by that report.

## Unresolved blockers and rollback

- Human approval of the remaining mpg123-to-ffaudio equalizer response
  differences, including all migrated preset changes, is outstanding.
- Signed-off retirement budgets from `xmms-classic-tqz.15` are outstanding;
  the report explicitly states its proposed budgets are not signed off.
- Tracker dependencies `.15`, `.14`, `.21`, `.22` and `.23` remain in progress
  in Beads; this child did not mutate Beads.
- Fresh post-retirement Debian, AppImage and Snap staged builds, pinned CI
  runs and FFmpeg 6.1 benchmark measurements remain to be run.

Rollback is to revert the retirement commit or restore the removed tree from
`669e4b298ad1d0599a8e0f7c76f03fe2ff3a94d9`. Preserved legacy preferences and
decoder-free ID3 writers stay in place either way.
