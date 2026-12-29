# Roadmap

This roadmap tracks XMMS Classic from its origin through released milestones,
work in progress, and planned work that has not started. It reflects the Beads
tracker snapshot from 2026-12-29 (392 closed, 106 open, 5 in progress, 27
blocked). Query live status with `bd stats` and `bd list --type epic`.

## Origin and foundations (2007 to early December 2026)

XMMS Classic is a preservation fork of XMMS 1.2.11, the final upstream release
from 2007. The fork began on 2026-12-04 with the goal of running the WinAmp 2.x
skinned player on current Linux systems without keeping the GTK1 toolkit.

Foundational decisions recorded in `docs/adr/` set the direction:

- Replace GTK1 with GTK4 and GLib2 while keeping the X11 backend (XWayland on
  Wayland) because skinned panels use Xlib directly.
- Keep the classic plugin ABI and `~/.xmms` state layout, with auxiliary
  windows acting as control clients (ADR 0006) and the player core owning the
  output pipeline and visualization lifecycle (ADRs 0004 and 0007).
- Support Linux x86_64 first (ADR 0005) and treat CoverViewerXP as an in-process
  general plugin (ADR 0010).

## Completed milestones

### GTK4 port and early releases: v0.1.0 to v0.1.10 (2026-12-16 to 2026-12-21)

- Ported the player, plugins, and About/configure dialogs from GTK2/GTK1 to
  GTK4 (epics `pzb`, `6iz`, and follow-up `fuq` removing GTK2 scaffolding).
- Made CoverViewerXP enabled by default with a default window layout, and
  reworked its drawing, resizing, and menus (`1b8`, `2nz`, `dny`).
- Delivered the first eleven tagged releases, starting with `v0.1.0` on
  2026-12-16.

### Consolidation, Meson cutover, and v0.2.0 (2026-12-21 to 2026-12-27)

- Added equalizer preset groups (`3gi`), kept skinned windows aligned through
  resizing and scale changes (`oz5`), and deepened architecture seams (`gp9`).
- Added parallel worktree builds and containerized checks (`bli`), and paid
  down the 500-line file baseline (`ug0`).
- Migrated the build from Autotools to Meson and Ninja through cutover and
  parity validation (`9bj.1` through `9bj.11`, ADR 0011), including GModule
  plugin loading and a compatible plugin SDK.
- Added a dedicated FFmpeg input plugin for AAC and ALAC in M4A and audio-only
  MP4 files, plus ADTS AAC files.
- Adapted the Audacious 3.2.4 `ffaudio` core into an opt-in input plugin.
  Verified MP3 equalization, Vorbis ReplayGain, embedded artwork for
  CoverViewerXP and cancellation of HTTP and HTTPS playback.
- Released `v0.2.0` on 2026-12-27, followed by release and test harness
  hardening from its retrospective (`92ru`).

## Where we are now (post-v0.2.0, late December 2026)

Active work spans window responsiveness, native equalizer gain, and the
moving of general playback to `ffaudio`:

- **Window responsiveness (`krf`, P1 epic):** Tracing, local playback state
  updates (`krf.3`), control-socket slow-reader isolation (`krf.4` tasks), and
  parts of Preferences, control-client v2, visualization, and Santa DJ work
  have merged. Many parent items remain open while integration and remaining
  child tasks finish, including bounded Preferences exchanges, non-blocking
  saves and exit, per-instance playlists/outputs, CoverViewerXP thumbnail
  bounds, and CI architecture guards (`krf.13`).
- **Native decibel equalizer (`ad8q`, P2 epic, ADR 0019):** Design and migration
  inventory are recorded and PRs for parts of the migration have started
  merging. Shared gain helpers (`ad8q.1`), config and preset migration
  (`ad8q.2`), plugin and control-socket compatibility (`ad8q.3`), mpg123 and
  FFmpeg gain processing (`ad8q.4`), Winamp EQF interoperability (`ad8q.5`),
  UI mapping (`ad8q.6`), and final verification (`ad8q.7`) are still open or
  in progress.
- **Desktop reservations and group boundaries (`5z5s`, P1, ADR 0018):** ADR 0018
  is accepted and merged; implementation of work-area geometry, group boundary
  rules, and collision recovery has not started.
- **CI stability (`dj1`, P2):** Xvfb display-loss fix landed; remaining GUI
  launch flake follow-ups (such as `aec`) are open.

### Moving playback to ffaudio

XMMS Classic plans to use [one FFmpeg input plugin](docs/adr/0012-unified-ffaudio-input.md)
for general audio playback. `ffaudio` is still **opt-in**. The AAC, WAV,
Vorbis and `mpg123` plugins remain available. MikMod, CD audio and tone
generation will keep their own plugins.

| Status | Formats and scope |
| --- | --- |
| Verified in `ffaudio` | Mono or stereo files: supported WAV variants, native FLAC, MP3, Ogg Vorbis, AAC and ALAC in MP4/M4A, and ADTS AAC. See the [exact format limits](docs/ffaudio-migration.md#current-ffaudio-format-limits). |
| Planned additions | Ogg Opus, WMA in ASF and Monkey's Audio (APE) will use `ffaudio`. |
| Under consideration | Test AIFF, WavPack, Musepack SV7 and SV8, AC-3 and E-AC-3 against the FFmpeg builds that ship with XMMS Classic. |
| Compatibility checks | Verify MPEG audio Layers I and II and MPEG audio in WAV before retiring `mpg123`. |

Each [container and codec combination](docs/adr/0013-ffaudio-format-support.md)
needs independent tests and published limits. Upgrading FFmpeg alone does
not expand the list. Work is underway to compare startup time, seeking, CPU
and memory use, and radio latency against the existing plugins.

#### Decoder migration and release checks

- Verify live Icecast and Shoutcast playback over HTTP and HTTPS, including
  track title updates, reconnects and shutdown. The
  [transport tests](docs/adr/0015-ffaudio-network-transport.md) already cover
  cancellation.
- Check timing and metadata on malformed files, use shared tags for
  CoverViewerXP display and lyrics matching, and run stress and sanitizer
  tests. Verify codec availability and licensing in native builds, Debian
  packages, Snap and AppImage.
- Review AAC, WAV, Vorbis and then `mpg123` for retirement individually.
  Each replacement must preserve audio quality, controls, settings and tag
  editing where applicable, meet performance targets and allow rollback.
  For `mpg123`, compare equalizer response and variable-bitrate seeking too.
- Require system FFmpeg in standard builds once it replaces the primary
  decoders. Repeat playback and radio checks on the release packages and
  publish the supported formats, migration steps and rollback instructions.

## Planned, not yet started

- **Audacious design and packaging research (`9oa`, P2):** Ten open research
  tasks covering Snap runtimes, plugin discovery, skin previews, native Wayland
  options for skinned panels, shared gain processing, metadata scanning, and
  radio transport.
- **Build and platform follow-ups (`9bj.12`, `9bj.14`, P3):** Flatpak milestone,
  experimental Windows UCRT64 build, portable plugin exports, Snap runtime
  warning cleanup, release linker/signing policy, and `-Dwerror` policy.
- **Desktop and plugin features:** JESS visualization migration to a vis-host
  client (`7n2`, P2) and opt-in LRCLIB lyrics with Lyricsfile storage in
  CoverViewerXP (`a4q`, P3).
- **Smaller bugs and cleanup:** GTK GL renderer playlist resize coverage
  (`v3rs`), CoverViewerXP popover and dock-resnap test flakes (`2m7z`,
  `xpcb`), and post-About-move cleanup (`c6w`).
