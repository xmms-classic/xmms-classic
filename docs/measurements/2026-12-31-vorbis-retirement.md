# Vorbis retirement report

Tested branch: `ticket/xmms-classic-tqz.26`, merged with the AAC retirement
on integration tip `dd484842` after starting from integration base
`669e4b298ad1d0599a8e0f7c76f03fe2ff3a94d9`. That base is the last known good
legacy Vorbis revision and the recorded rollback revision.

## Rollback

The retirement is reversible without a configuration migration. Checkout
`669e4b298ad1d0599a8e0f7c76f03fe2ff3a94d9` (or revert the retirement commit)
to restore `Input/vorbis/vorbis.c`, the legacy build target and the
`libvorbis.so` plugin. The `[vorbis]` configuration section and every legacy
key remain in the user config, and ffaudio's one-time migration never rewrites
the legacy section. Restoring the legacy plugin therefore restores its old
preferences without restoring deleted files by hand.

## Implementation

- Removed the legacy decoder plugin build and files
  `Input/vorbis/{vorbis.c,config.c,configure.c,http.c,http.h,settings.h,vorbis.h}`.
  The build also removes stale `libvorbis.so` outputs during reconfiguration.
- Kept the Vorbis comment writer (`vcedit.c`, `comments.c`) and the editable
  File Info dialog (`fileinfo.c`, `fileinfo_probe.c`). They build as the
  `vorbis-comments-edit` static library linked into ffaudio when `-Dvorbis`
  is available. ffaudio routes local Ogg Vorbis File Info to the editable
  dialog; other formats remained read-only at that revision. The later
  workflow-parity follow-up adds the editable MP3 ID3 dialog and stream saving,
  recorded in [the workflow parity report](2026-12-31-workflow-parity.md).
- Replaced the libvorbisfile-based probe with the existing libogg/libvorbis
  header and page parser, so `libvorbisfile` is no longer a build or runtime
  dependency. `libogg` and `libvorbis` remain required for comment editing;
  the Snap stages `libogg0` and `libvorbis0a` instead of `libvorbisfile3`.
- Standard builds now default `ffaudio` to enabled and require FFmpeg because
  Vorbis playback depends on it. `-Dffaudio=disabled` remains the minimal
  build without FFmpeg development packages.
- Updated ABI and staging assertions to reject the retired `libvorbis.so` and
  to verify ffaudio keeps its input plugin exports without libvorbisfile.

## Behavior comparison

ReplayGain, anticlip and booster ratios were measured against the legacy
Vorbis plugin at `c63fa80` before retirement. The offline regression case
`/ffaudio/vorbis/replaygain-legacy-parity` now compares ffaudio with those
recorded legacy ratios instead of loading a legacy module:

| Configuration | Legacy ratio | ffaudio ratio |
| --- | ---: | ---: |
| Track gain | 1.9951 | 1.9953 |
| Track gain + anticlip | 1.6665 | 1.6667 |
| Track gain + booster | 3.4652 | 3.4655 |
| Track gain + anticlip + booster | 3.1364 | 3.1365 |

Comment writes remain covered by `test-vorbis-comments` (Unicode round trips,
field and full-comment removal, audio preservation and ReplayGain validation)
and by `test-vorbis-fileinfo-async`, which now loads ffaudio and verifies the
editable Vorbis dialog fields asynchronously.

The equalizer coverage change is intentional: the legacy Vorbis plugin had no
equalizer callback, while ffaudio provides the shared native decibel
equalizer and preamp. ReplayGain and booster apply before the visualization
tap and equalizer; the EQ preamp is a separate later stage. `test-ffaudio`
covers Vorbis equalizer bypass, enabled bands with ReplayGain, mono preamp
bypass and `/ffaudio/vorbis/equalizer-preamp-distinct`, which confirms bypass
preserves ReplayGain plus booster and a nonzero preamp scales the gained
samples once more without re-applying gain.

## Loopback HTTP startup

The earlier `2026-12-31` measurement recorded ffaudio Ogg HTTP startup at
1807.274 ms (median of five trials) against 302.402 ms for legacy Vorbis,
both behind a 300 ms delayed response. Six requests were observed for Ogg:
validation and playback each reopened the stream and FFmpeg's Ogg probe
issued two forward seeks per open. Each seek reset the response and issued a
new GET.

`Input/ffmpeg/http.c` now retains consumed response bytes until the buffer
capacity is needed and serves seeks inside the retained byte range without
reopening the connection. The Ogg validation/reopen sequence therefore stays
on the initial response. The deterministic loopback case
`/ffaudio/network/ogg-single-request` asserts one request; a local rerun of
`tools/bench-input.py run --modules ffaudio --fixtures-for ogg --modes
network-startup` on the debug profile measured a median of 303.39 ms with one
request after the fix. Stalled-response timing stayed bounded.

## Checks run

- `just test test-ffaudio-network test-ffaudio test-ffaudio-file-info
  test-vorbis-fileinfo-async test-vorbis-comments test-config-sync
  test-abi-compat test-plugin-linkage test-ffmpeg-builds`: passed (9 tests).
- `sh tests/test-preflight.sh .`, `sh tests/test-dev-just.sh .`,
  `sh tests/test-source-archive.sh .`, `sh tests/test-package-ffaudio.sh .`,
  `sh tests/test-package-gate.sh .` and `sh tests/test-package-recipes.sh .`:
  passed.
- `sh tools/ci-steps.sh encoding-guard`: passed.
- `just pinned lint`, `just preflight` and final static guards are recorded in
  the verification report on the pushed revision.

## Unresolved blockers and review gates

- Human sign-off of the retirement benchmark budgets is still missing. The
  `.15` report's proposed budgets are not approved budgets; this report does
  not claim that gate passed.
- `xmms-classic-tqz.14` (live Icecast/Shoutcast radio) and
  `xmms-classic-tqz.23` (staged Debian/AppImage/Snap validation) were still
  in progress on the integration branch. Existing `.23` package evidence
  describes the pre-retirement payload that still contained
  `libvorbis.so`; post-retirement DEB, AppImage and Snap artifacts must be
  rebuilt and checked under `.23` before release. Package recipe and smoke
  contract tests pass locally.
- The later `xmms-classic-tqz.22` sanitizer matrix now includes
  `test-vorbis-comments` and `test-vorbis-fileinfo-async` plus malformed Ogg
  probe and open-failure leak regressions; see
  [the sanitizer evidence](2026-12-31-sanitizer-failure-injection.md) and
  [the extended audio stress measurement](2026-12-31-audio-stress.md).
- The FFmpeg 6.1 runtime benchmark and pinned CI runs were not available on
  this host; local measurements used FFmpeg 8.1.2.
