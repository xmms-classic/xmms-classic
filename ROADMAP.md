# XMMS Classic roadmap

XMMS Classic keeps the Winamp 2.x skins, plugins and saved settings of
XMMS 1.2.11 working on modern Linux. The current priorities are
[responsive controls](#keep-playback-and-controls-responsive),
[window placement](#keep-docked-windows-within-reach) and
[broader audio support](#expand-playback-through-ffaudio).

## Release status

**[v0.2.0](https://github.com/xmms-classic/xmms-classic/releases/tag/v0.2.0)**
is the latest release (26 December 2026). It includes Debian, AppImage and
Snap packages, embedded cover art support and the opt-in FFmpeg input plugin
`ffaudio`. See the [changelog](CHANGELOG.md) for the full release history.

**On `main`, awaiting release:**

- **Equalizer.** The preamp and ten bands now use −12 to +12 dB throughout
  the player, `mpg123` and `ffaudio`. The default skin shows the corrected
  scale. Importing and exporting Winamp EQF files preserves all 64 gain
  levels. FFmpeg filters the two stereo channels independently. Older
  plugins and remote controls keep their historical units.
- **Preferences and cover art.** The player saves preference changes in
  the background and offers a retry on failure. CoverViewerXP loads
  artwork and lyrics without blocking the player.
- **Window layout.** Enlarging the windows with `Ctrl+D` uses the default
  layout. Switching back restores your previous arrangement.

> **Before switching back to v0.2.0:** Stop the player and
> [restore the `.pre-db-v1.bak` copies](docs/architecture/equalizer-migration.md#limitations-and-rollback)
> that `main` creates when it converts your equalizer settings and presets.
> Older versions read the new gains in the wrong units.

## Current priorities

### Keep playback and controls responsive

- Keep scrolling, searching and dragging responsive while importing large
  playlists, resizing cover art or switching a visualization to fullscreen.
- Let multiple players share preferences without losing edits. Give each
  instance its own saved playlist and keep volume and pause controls on
  the output that is actually playing.
- Finish pending saves and stop visualizers without freezing the player.
  Test these interactions together during playback, measuring input delays,
  dropped frames and audio interruptions.

### Keep docked windows within reach

Apply the [window placement rules](docs/adr/0018-desktop-reservations-and-group-boundaries.md)
to taskbars, docks and launchers on every monitor edge. Dragging the player
should move its visible group together. Dragging a companion window should
still detach it. Holding `Shift` at the start of a drag should let you
move past the usual limits.

### Expand playback through `ffaudio`

`ffaudio` is enabled by default in standard builds after the legacy WAV
input retirement in `xmms-classic-tqz.25`. The AAC, Vorbis and `mpg123`
plugins remain available until their separate reviews. MikMod, CD audio and
tone generation keep their own plugins.

| Status in `ffaudio` | Audio formats |
| --- | --- |
| [Verified local playback](docs/ffaudio-migration.md#current-ffaudio-format-limits) (mono or stereo) | Selected WAV variants, native FLAC, MP3, Ogg Vorbis, AAC and ALAC in MP4/M4A, and ADTS AAC. |
| Planned additions | Ogg Opus, WMA in ASF and Monkey's Audio (APE). |
| Under evaluation | AIFF, WavPack, Musepack SV7 and SV8, AC-3 and E-AC-3. |
| Compatibility checks before retiring `mpg123` | MPEG audio Layers I and II, and MPEG audio in WAV. |

Each [container and codec combination](docs/adr/0013-ffaudio-format-support.md)
needs its own playback tests. Reading tags or artwork alone does not
establish playback support.

#### Retirement checks for remaining plugins

Each [decoder replacement](docs/adr/0012-unified-ffaudio-input.md) needs a
separate review and a way to switch back. WAV is retired with rollback
revision `669e4b29`. The remaining checks include:

1. Compare sound quality, seeking, controls, saved settings and tag editing
   with each existing plugin. For MP3, compare the equalizers at the same
   frequencies and sample rates. The two decoders still use different filters.
2. Complete the [decoder benchmarks](docs/ffaudio-benchmarks.md) and agree
   on limits for startup, seeking, CPU, memory and radio latency.
3. Verify Icecast and Shoutcast over HTTP and HTTPS, including title
   changes, reconnects and stopping a stalled stream.
4. Test malformed files and interrupted playback. Check codec availability,
   licensing and playback in native builds, Debian packages, Snap and AppImage.

Standard builds now require system FFmpeg because ffaudio provides primary
playback; explicit FFmpeg-minimal builds remain covered.

## Other planned work

- **Visualizations:** bring the JESS visualization to the
  [visualization host](docs/vis-host-plugins.md).
- **Lyrics:** offer opt-in LRCLIB searches in CoverViewerXP. Save new
  lyrics in Lyricsfile format and keep existing `.lrc` files editable.
- **Reliability:** address intermittent launch and layout test failures
  and verify playlist resizing with GTK's OpenGL renderer.
- **Distribution:** add Flatpak packaging, investigate Snap runtime
  warnings and define how maintainers sign releases.

## Open questions

- Can the skinned windows move from XWayland to native Wayland while
  preserving docking and placement?
- Would shared audio processing improve consistency across decoders while
  preserving external plugins and visualization timing?
- How should the player discover plugins, preview skins and refresh
  metadata for large libraries and radio streams?
- What would portable plugin exports and an experimental Windows build
  require? [Linux x86-64](docs/adr/0005-supported-platform-linux-x86_64.md)
  remains the supported platform.
