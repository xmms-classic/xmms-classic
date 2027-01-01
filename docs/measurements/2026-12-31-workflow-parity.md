# Workflow parity fixes, 2026-12-31

Branch `fix/tqz-workflows`, based on integration
`6b280e7fbccfea3d27c3fe011c07ea692b23105d` and merged with integration
`06c14479` and `c6f8e713` before the final checks.

## Findings addressed

- **MP3 tag editing (Standards F5 / Spec M1).** `Input/id3-edit.c` and
  `Input/id3v2-write.c` are now linked into `libffaudio.so` and drive a new
  editable MP3 File Info dialog in `Input/ffaudio/id3-fileinfo.c`. Local
  files claimed by the `mp3` demuxer open the dialog with Artist, Title,
  Album, Track, Year, Genre and Comment fields plus Save and Remove ID3v1;
  Album Artist, Disc, Composer and technical values stay visible read-only.
  Other formats and network URLs keep the shared read-only dialog. The ID3
  writer also treats FFmpeg's `TXXX` `comment` frame as the comment field so
  saving replaces it with `COMM` instead of leaving the old comment visible.
  `/ffaudio-file-info/mp3-editor` covers save, close and reopen behavior;
  `test-id3-edit` keeps the writer round trips, unknown-frame preservation,
  ID3v1 fallback/removal and failed-write safety.
- **Stream-to-disk saving (Standards F6).** The ffaudio Streaming preference
  and migrated `save_http_stream` / `save_http_path` keys now write bytes.
  `Input/ffmpeg/http.c` opens a collision-safe file derived from the URL path
  or host under the configured directory and saves each contiguous
  audio-body byte once after chunk decoding and ICY metadata removal.
  `/ffaudio/network/save-stream` checks plain HTTP bytes and `-1` collision
  suffixes; `/ffaudio/network/radio/icy-stream-save` checks ICY stripping;
  `/ffaudio/network/plugin/save-stream` checks the ffaudio config path end to
  end. Follow-up review tests add buffered forward/backward seek, non-buffered
  range seek and ICY reconnect saving, verifying the saved cursor resumes
  after a forward gap, skips duplicate backward reads and resets for a new
  reconnected body. The event recorder keeps the original path and leaves
  selections network-free.
- **HTTP/HTTPS staged radio evidence (Spec L1).** `tools/verify-staged-radio.py
  STAGE` starts loopback HTTP and HTTPS ICY stations and launches a staged
  launcher under Xvfb with isolated settings and a null ALSA output. It
  asserts that both schemes produce requests while the player stays alive.
  `tests/test-package-ffaudio.sh` pins the helper and this report as a
  packaging contract. Normal offline tests keep using loopback fixtures only;
  `just test-radio-live` remains the explicit public-station opt-in.

## Native-stage radio evidence

Command on the new native stage built with
`--prefix=/usr --libdir=lib --buildtype=debugoptimized --wrap-mode=nodownload
-Dgtk-mcp=disabled -Dportable=true -Dffaudio=enabled`:

```text
$ python3 tools/verify-staged-radio.py /tmp/opencode/tqz-native-stage --seconds 2.5
ok - staged-radio/http: 1 request(s)
ok - staged-radio/https: 1 request(s)
```

## Checks

Checks are recorded on the pushed branch revision; local tools and the
offline stage used FFmpeg 8.1.2 on the host.

| Check | Command | Result |
| --- | --- | --- |
| Focused workflow tests | `just test test-ffaudio-network test-ffaudio-file-info test-ffaudio-configure test-id3-edit test-ffaudio test-ffaudio-ownership test-package-ffaudio test-inventory` | Passed 8/8; subsequent focused reruns after refactors also passed |
| Packaging contract | `sh tests/test-package-ffaudio.sh .` | Passed |
| Encoding guard | `sh tools/ci-steps.sh encoding-guard` | Passed |
| Static guards | `sh tools/ci-steps.sh file-length-guard`, `sh tools/ci-steps.sh comment-ratio-guard` | Passed |
| Pinned C lint | `just pinned lint` | Passed (Cppcheck 2.13.0; 24 reviewed suppressions active) |
| Final preflight | `just preflight` | Passed in 397 s on the merged revision: 62 selected tests (34 core, 18 audio-fast, 10 packaging), 812 required TAP cases, 0 optional skips; quarantined `test-scale-seams` failed non-blockingly as in the known baseline |
| Native staged radio | `python3 tools/verify-staged-radio.py /tmp/opencode/tqz-native-stage --seconds 2.5` | `ok - staged-radio/http: 1 request(s)`, `ok - staged-radio/https: 1 request(s)` |

## Remaining gaps and risks

- Fresh post-retirement Debian, AppImage and strict Snap artifacts were not
  rebuilt here; the staged HTTP/HTTPS radio check is proven on the native
  stage only. Each package still needs the same
  `python3 tools/verify-staged-radio.py STAGE` run with its extracted stage.
- Human approval of the mpg123 equalizer preset response changes and the
  signed-off retirement budgets in the performance report remain open release
  gates; this workflow fix does not approve them.
- Pinned FFmpeg 6.1 runtime runs and the opt-in public live-station check were
  not executed on this host. A later Ubuntu 24.04 container check of the
  FFmpeg 6.1.1 post-fix decoder tree is recorded in
  [the package validation report](2026-12-31-ffaudio-packages.md); the live
  station check remains opt-in and external.
