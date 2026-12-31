# ffaudio package validation, 2026-12-31

Ticket `xmms-classic-tqz.23`. This records the actual native, Debian,
AppImage and strict core24 Snap builds made after enabling FFmpeg/ffaudio in
the package recipes and merging integration
`c01a42b7ed5b8f19fb5647765de30a6c3c0b00ff` (including tqz.9 CI/staging and
tqz.6 Ogg Opus). The tested merge tree is
`4d3a4fc39b1810ce161b29fb4083a57870b5c5ae`; the final commit changes only
this evidence documentation.

## Environment and commands

Host: Ubuntu 26.10 x86-64, GCC 15.3.0, Meson 1.10.1, Ninja 1.13.2, Podman
5.8.6, snapcraft 9.3.0, FFmpeg 8.1.2-2ubuntu2, Python 3.14.8, dpkg 1.23.7.
Package builds ran in Ubuntu 24.04 containers:

- DEB: `xmms-classic-deb:24.04-ffmpeg`, derived from the pinned `ci-noble`
  image plus Meson, Ninja, ffmpeg and `libavcodec-dev`, `libavformat-dev`,
  `libavutil-dev`, `libswresample-dev` from Ubuntu noble.
- AppImage: `xmms-classic-appimage:24.04`, rebuilt from the recipe Dockerfile
  with those same FFmpeg packages.
- Snap: `xmms-classic-snapcraft:24.04` with snapcraft 9.3.0.

Commands and results:

| Check | Command | Result |
| --- | --- | --- |
| Native stage | `meson setup build/package-native --prefix=/usr --libdir=lib --buildtype=debugoptimized --wrap-mode=nodownload -Dgtk-mcp=disabled -Dportable=true -Daac=enabled -Dffaudio=enabled`; `meson compile -C build/package-native -j4`; `DESTDIR=/tmp/opencode/native-packaged-stage meson install -C build/package-native --no-rebuild` | passed |
| Native audit and smoke | `python3 tools/package-audit.py --format native --version 0.2.0 --stage /tmp/opencode/native-packaged-stage --report ...`; `env -u DISPLAY XMMS_SMOKE_PLAYBACK_SECS=2 sh tools/package-smoke.sh --version 0.2.0 --checks ffaudio,eq,legacy-plugin,discovery,helpers /tmp/opencode/native-packaged-stage` | passed; all five checks `ok -` |
| DEB build | `TMPDIR=/tmp/opencode DEB_BUILD_OPTIONS=nocheck just package deb` | built and passed `lintian --fail-on error`, isolated install, SDK fixture and package smoke; see gap below |
| DEB audit | `podman run --rm --network=none -v "$PWD:/project:ro" -v /tmp/opencode/deb-stage:/stage:ro xmms-classic-deb:24.04-ffmpeg python3 /project/tools/package-audit.py --format deb --version 0.2.0 --stage /stage --artifact /project/dist/deb/xmms-classic_0.2.0-1~ubuntu24.04_amd64.deb --report ...` | passed; 14/14 demuxers, 25/25 decoders |
| AppImage build | `TMPDIR=/tmp/opencode just package appimage` | passed build, checker, relocated maps, package smoke and audit |
| Snap build | `podman run --rm -v "$PWD":/project -w /project -v /tmp/opencode/snapcraft-cache:/root/.cache/snapcraft:Z xmms-classic-snapcraft:24.04 sh -ec 'sed -i "s/archive.ubuntu.com/us.archive.ubuntu.com/g" /etc/apt/sources.list.d/ubuntu.sources; snapcraft pack --destructive-mode --output /project/dist/snap'` | passed pack; `tools/check-snap.sh` and audit passed; see gap below |
| Snap audit | `python3 tools/package-audit.py --format snap --version 0.2.0 --artifact dist/snap/xmms-classic_0.2.0_amd64.snap --report dist/reports/snap-report.json` | passed; 14/14 demuxers, 25/25 decoders |

## Artifact footprint

All sizes and hashes are from the built files and the audit reports written to
`dist/reports/` (ignored by Git).

| Artifact | SHA-256 | Compressed / package size | Installed size from audit | Staged shared libraries | FFmpeg |
| --- | --- | --- | --- | ---: | --- |
| `xmms-classic_0.2.0-1~ubuntu24.04_amd64.deb` | `bb1716606a354d2063de7836b22213266f4e6ffa2c08f86dcc9270392a045bf2` | 4,069,470 bytes | 9,558,190 bytes (`Installed-Size: 9568` KiB) | 24 | `7:6.1.1-3ubuntu5` |
| `xmms-classic-dev_0.2.0-1~ubuntu24.04_amd64.deb` | `acac3c33f298f82b44dda76249e68bcd2a081205bd1426820751c9994a5aa7b6` | 53,148 bytes | not audited (development files) | n/a | n/a |
| `xmms-classic_0.2.0_amd64.AppImage` | `034bafc0f345012ab9f83a90d3f642ea4e5c28442db9843ee38a9753a24493ac` | 89,647,608 bytes | 238,912,817 bytes | 206 | `7:6.1.1-3ubuntu5` |
| `xmms-classic_0.2.0_amd64.snap` | `02dca2077de684b613f9f2f40af72c73a08fad973e0cfd5d135e95c244fb5c74` | 200,548,352 bytes (compressed Snap) | 674,721,123 bytes | 635 | `7:6.1.1-3ubuntu5` |
| Native staged install | n/a | n/a | 18,028,685 bytes | 23 | `7:8.1.2-2ubuntu2` (host shared libraries) |

Debian runtime `Depends` recorded by `dpkg-deb -f`:

```text
libasound2t64 (>= 1.0.16), libavcodec60 (>= 7:6.0), libavformat60 (>= 7:6.0),
libavutil58 (>= 7:6.0), libc6 (>= 2.38), libcairo2 (>= 1.4.10), libegl1,
libepoxy0 (>= 1.0), libgdk-pixbuf-2.0-0 (>= 2.22.0), libgl1,
libglib2.0-0t64 (>= 2.79.0), libgtk-4-1 (>= 4.12.0), libice6 (>= 1:1.0.0),
libmikmod3 (>= 3.3.3), libogg0 (>= 1.0rc3), libpango-1.0-0 (>= 1.14.0),
libpangocairo-1.0-0 (>= 1.14.0), libsm6, libswresample4 (>= 7:6.0),
libvorbis0a (>= 1.1.2), libvorbisfile3 (>= 1.1.2), libwayland-client0
(>= 1.0.2), libx11-6, libxext6, libxxf86vm1, zlib1g (>= 1:1.2.3.3),
xfonts-base; Recommends: unzip.
```

The AppImage and Snap bundle the Ubuntu 24.04 shared-library closure from the
builder image. Key staged package versions were inspected from the builder
image and the Snap's packaged Debian changelogs:

| Package | Version |
| --- | --- |
| `ffmpeg` (`libavformat60`, `libavcodec60`, `libavutil58`, `libswresample4`) | `7:6.1.1-3ubuntu5` |
| `libgtk-4-1` | `4.14.5+ds-0ubuntu0.10` |
| `libglib2.0-0t64` | `2.80.0-6ubuntu3.10` |
| `libasound2t64` | `1.2.11-1ubuntu0.6` |
| `libasound2-plugins` | `1.2.7.1-1ubuntu5` |
| `libpulse0` | `1:16.1+dfsg1-2ubuntu10.1` |
| `libvorbisfile3` | `1.3.7-1build3` |
| `libmikmod3` | `3.3.11.1-7build1` |
| `libepoxy0` | `1.5.10-1build1` |
| `libx11-6` | `2:1.8.7-1ubuntu0.1` |
| `libsm6` | `2:1.2.3-1build3` |

## Codec availability and format matrix

The audit loads the actual staged `libavformat` and `libavcodec` and calls
`av_find_input_format` and `avcodec_find_decoder_by_name`. Every build passed
14/14 expected demuxers (`wav`, `flac`, `mp3`, `ogg`, `mov`, `aac`, `aiff`,
`wv`, `mpc`, `mpc8`, `ac3`, `eac3`, `ape`, `asf`) and 25/25 expected decoders
(`pcm_u8`, `pcm_s16le`, `pcm_s24le`, `pcm_s32le`, `pcm_f32le`, `pcm_f64le`,
`pcm_alaw`, `pcm_mulaw`, `mp1`, `mp2`, `mp3`, `mp3float`, `flac`, `vorbis`,
`opus`, `aac`, `alac`, `wavpack`, `mpc7`, `mpc8`, `ac3`, `eac3`, `ape`,
`wmav1`, `wmav2`). FFmpeg's embedded build configuration showed `--enable-gpl`
and no `--enable-nonfree`; its runtime version was `6.1.1-3ubuntu5` for all
Ubuntu 24.04 artifacts and `8.1.2-2ubuntu2` for native.

The published production policy matrix is
[ffaudio-formats.md](../ffaudio-formats.md): WAV (PCM u8/s16/s24/s32/f32/f64,
A-law, μ-law, MP2, MP3 with EQ), FLAC, MPEG Layer I/II/III and MP3 in WAV, Ogg
Vorbis, Ogg Opus (including chained streams and header gain with ReplayGain/EQ
preamp), MP4 AAC/ALAC, ADTS AAC, AIFF/AIFC, WavPack, Musepack SV7/SV8, AC-3,
E-AC-3, Monkey's Audio APE 3.80–3.99, and ASF/WMA v1/v2. Ogg FLAC remains
rejected.

## Licenses, source obligations and updates

| Component | License observed or recorded | Source obligation | Update path |
| --- | --- | --- | --- |
| XMMS Classic | GPL-2.0-or-later | Ship `COPYING` and corresponding source for the built revision and modifications | New package release / AppImage GitHub Release / Snap Store revision |
| Imported Audacious ffaudio core and header | GPL-2.0-or-later (Audacious Plugins 3.2.4 revision 89f8f50; credits preserved in `CONTRIBUTING.md` and `packaging/debian/copyright`) | Keep credits and upstream source link; files are unmodified | Rebuilt with XMMS source |
| FFmpeg shared libraries | GPL-2.0-or-later for the Ubuntu/Debian binary (`--enable-gpl`, no `--enable-nonfree`; source metadata notes LGPL-2.1+ upstream parts) | Ship the distro copyright notice and offer/point to the exact Ubuntu source package for `7:6.1.1-3ubuntu5`; no private fork | DEB: distro security updates through `Depends`; AppImage: rebuild from Ubuntu 24.04 archive when releasing; Snap: new store revision staging Ubuntu 24.04 packages |
| Other bundled runtime libraries | Their Ubuntu package licenses (for example GTK/GLib/PulseAudio/ALSA LGPL-2.1-or-later, Vorbis BSD-3-Clause, GCC runtime GPL-3.0-or-later with GCC exception) | Keep any bundled copyright notices and use distro packages without local forks | Rebuild from the distro archive or install distro updates for the DEB |

The Snap payload includes the staged `/usr/share/doc/libavcodec60/copyright`
(and copies for the other FFmpeg runtime packages), which states the default
Ubuntu/Debian FFmpeg binaries are GPL v2+ and that non-free libraries are not
used. The AppImage/DEB audit reports carry the same FFmpeg license decision and
source obligation in machine-readable form.

## Equalizer migration and offline playback

For all four stages, `tools/package-audit.py` and `package-smoke.sh` checked:

- `Input/libffaudio.so` exports `get_iplugin_info` and
  `get_iplugin_eq_db_v1`; `Input/libmpg123.so` retains both exports;
  `Input/libwav.so` retains `get_iplugin_info`.
- `Input/libffaudio.so` has direct `NEEDED` entries for `libavformat`,
  `libavcodec`, `libavutil` and `libswresample`, and resolves all shared
  libraries in the packaged environment.
- Offline WAV playback stayed alive in the staged player with
  `equalizer_active=FALSE` (bypassed) and with `equalizer_active=TRUE` plus a
  nonzero preamp/bands in `equalizer_gain_format=db-v1`.
- The preserved legacy `docs/inventory/legacy-plugin/libtonegen.zip` fixture
  extracts `libtonegen.so` exporting `get_iplugin_info`; the staged player
  launched with `tone://440` and kept it loaded beside the current modules.

The package smoke checker passed these checks in the native stage, the
isolated Debian install, the relocated AppImage and the extracted strict Snap.
The AppImage checker also verified through `/proc` maps that the relocated
binary loads `libffaudio.so` and FFmpeg shared libraries from the AppDir, not
from the host.

## FFmpeg 6.1 post-fix runtime verification

The historical root-container run below recorded the pre-fix
`check_opus_skip` failure (`pcm.position_ms == 7`) on noble FFmpeg 6.1.1.
Commit `548eddc9` fixed the WebM Opus pre-skip origin in
`Input/ffmpeg/decoder.c`. On the current review tree, a fresh out-of-tree build
in the existing Ubuntu 24.04 package image was run with:

```sh
podman run --rm -v "$PWD:/src:ro" -v /tmp/opencode/f1-build:/build \
  -w /src localhost/xmms-classic-deb:24.04-ffmpeg bash -ec '
  meson setup /build /src --wrap-mode=nodownload --prefix=/usr --libdir=lib \
    -Dgtk-mcp=disabled --buildtype=debugoptimized -Daac=enabled \
    -Dffaudio=enabled
  meson compile -C /build -j6
  meson test -C /build test-ffmpeg-decoder test-ffaudio test-ffaudio-network \
    test-ffaudio-playlist test-ffaudio-file-info test-ffaudio-configure \
    --print-errorlogs'
```

Environment: `localhost/xmms-classic-deb:24.04-ffmpeg` image ID
`d11129b99719`, Ubuntu 24.04, GCC 13.3.0, Meson 1.3.2, Ninja 1.11.1,
FFmpeg and `libav*-dev`/`libswresample-dev` `7:6.1.1-3ubuntu5`, GLib 2.80.0,
GTK 4.14.5. Result: five of six focused tests passed, including
`test-ffmpeg-decoder` (both WebM and Ogg Opus pre-skip cases),
`test-ffaudio`, `test-ffaudio-playlist`, `test-ffaudio-file-info` and
`test-ffaudio-configure`. `test-ffaudio-network` passed its non-TLS cases
(including the four new save seek/reconnect cases) and then failed
`/ffaudio/network/tls/verify` because that package image has no
`glib-networking` TLS backend (`GDummyTlsBackend`); this is an image
prerequisite gap, not the decoder or saving behavior. This post-fix check
verifies the runtime fix only; it does not replace the package test-suite
follow-up.

## Gaps, skips and risks

- `just package snap` first failed inside the Snapcraft container with
  `Network request error` fetching the breeze cursor source from
  `archive.ubuntu.com`. The pack above used the same `snapcraft:24.04` image
  and recipe with the official `us.archive.ubuntu.com` mirror for apt and a
  pre-fetched, checksum-verified copy of
  `breeze-cursor-theme_6.7.5-0ubuntu1_all.deb` in the Snapcraft file cache.
  The final Snap passed `check-snap.sh` and the audit; CI with direct archive
  access still needs to rehearse `just package snap` unchanged.
- The DEB was built with `DEB_BUILD_OPTIONS=nocheck`. The historical full
  Debian package test suite reproduced failures inside the root noble
  container: `test-plugin-config-saves*` expects `chmod 0500` to reject writes
  while running as root, and `test-ffmpeg-decoder` failed `check_opus_skip`
  with `pcm.position_ms == 7` instead of `0` on noble FFmpeg 6.1.1. Two other
  focused failures (`test-config-sync`, `test-ffaudio-network`) were observed
  in the same root-container run but their printed diagnostics were truncated;
  their cause remains unknown. The Opus pre-skip failure was fixed afterward
  in `548eddc9` and verified on the current tree as recorded above; the root
  permission assumptions and the other two historical failures were not
  reproduced or fixed here. The release package job runs in the same root
  container without `DEB_BUILD_OPTIONS=nocheck`, so it remains a follow-up
  risk before tagging a release. Package smoke and the enabled host preflight
  cover the shipping behavior.
- Snapcraft's linter reported unused staged libraries and a large payload:
  the compressed Snap is 200,548,352 bytes and installed size 674,719,387
  bytes, mostly from the FFmpeg dependency closure. Pruning unused staged
  runtime libraries is a footprint follow-up, not a correctness failure.
- Real audio hardware/PipeWire validation (`just test-audio-hardware`) and
  live station validation were not run; they remain explicit opt-in checks.
