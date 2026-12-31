# Changelog

All notable changes to XMMS Classic are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).
XMMS Classic follows its own
[Semantic Versioning](https://semver.org/spec/v2.0.0.html) line beginning at
0.1.0; before 1.0, PATCH releases carry fixes and MINOR releases carry
features or breaking changes. Upstream XMMS 1.2.11 is the preservation
baseline, not part of this version sequence.

Unpublished fork drafts from before the 0.1.0 line are archived in
[`docs/history/unpublished-fork-drafts.md`](docs/history/unpublished-fork-drafts.md).
The detailed upstream history (1997–2007) is preserved under
[`docs/history/`](docs/history/README.md). This file is the canonical changelog
for XMMS Classic.

---

## [Unreleased]

### Changed
- The legacy AAC, WAV, mpg123 and Vorbis input plugins are retired. Standard
  builds now require FFmpeg and enable `ffaudio` for WAV, AAC/ALAC/ADTS, MPEG
  audio (Layers I-III), FLAC, Ogg Vorbis/Opus, AIFF/AIFC, WavPack, Musepack
  SV7/SV8, AC-3/E-AC-3, Monkey's Audio (APE) and ASF/WMA v1/v2 playback. The
  approved format matrix and per-decoder equalizer availability replace the
  legacy allowlists; A-law and μ-law decoding follows the G.711 sign
  convention and 12-bit WAV input matches the legacy left-aligned expansion.
  The Vorbis comment editor remains in the ffaudio File Info dialog, while the
  legacy mpg123 File Info dialog and the legacy decoders are removed. Legacy
  settings and rollback revisions are recorded in
  [the WAV retirement report](docs/measurements/2026-12-31-ffaudio-wav-retirement.md),
  [the Vorbis retirement report](docs/measurements/2026-12-31-vorbis-retirement.md)
  and [the migration evidence](docs/ffaudio-migration.md#aac-retirement-evidence);
  approval of the proposed benchmark budgets, changed MPEG preset responses and
  post-retirement package validation remains open.
- Equalizer preamp and band gain now use native decibels (−12 to +12 dB, with
  zero at unity) instead of legacy XMMS units, and the default skin markings and
  slider feedback show dB and frequency labels. Existing `config`, `eq.preset`
  and `eq.auto_preset` files are converted once with a `.pre-db-v1.bak` backup;
  unmarked files remain legacy units and `db-v1` files do not downgrade
  automatically. Fresh preset stores seed 17 verified Winamp curves, and
  Winamp EQF import/export validates every record with exact byte round trips.
  See [the equalizer manual](docs/manual.md#33-equalizer) and
  [the migration record](docs/architecture/equalizer-migration.md).
- The control socket and `InputPlugin.set_eq` stay in legacy units, while the
  installed `xmms/plugin.h` declares the optional `get_iplugin_eq_db_v1` native
  extension used by ffaudio. A conflicting edit keeps
  the saved curve, damaged preset stores recover valid entries, and explicit
  standalone preset exports run off the GTK thread.

## [0.2.0] - 2026-12-26

### Added
- Opt-in real audio hardware and radio release validation through
  `just test-audio-hardware` and `just test-radio-live URL`. The procedure
  exercises packaged DEB, AppImage and Snap builds against direct ALSA and
  PipeWire-backed ALSA devices, checks short and ordinary clips, playlist
  advance after drain, pause, seek and stop, records device/backend versions
  and unavailable checks, and writes a sanitized JSON report. Live station
  metadata and cancellation checks require an explicit URL, and automated CI
  never plays sound or opens public streams. See
  [`docs/audio-hardware-validation.md`](docs/audio-hardware-validation.md).
- Shared read-only local audio tags for playback, File Info and
  CoverViewerXP through the optional `libxmms-audio-tags.so` provider. The
  host and CoverViewerXP do not link FFmpeg; CoverViewerXP reads Ogg Opus,
  M4A AAC/ALAC, ADTS AAC, WMA in ASF and Monkey's Audio tags lazily while
  preserving native ID3, FLAC and Ogg Vorbis parsing and filename fallback.
- Bounded embedded artwork for CoverViewerXP through the same optional
  provider, with a 4 MiB byte limit and a 16 megapixel limit. It reads
  attached pictures such as Ogg Opus `METADATA_BLOCK_PICTURE` and MP4/M4A
  `covr`, while native ID3 APIC, FLAC PICTURE, Ogg
  `METADATA_BLOCK_PICTURE` and external cover discovery keep precedence.
- Opt-in unified `ffaudio` input plugin skeleton (`-Dffaudio=enabled`),
  starting with local WAV playback through the shared FFmpeg helper. Legacy
  input plugins remain unchanged.
- A repeatable decoder benchmark driver (`tools/bench-input.py`) built on
  the input test harness and kept outside correctness CI. It generates
  deterministic FFmpeg fixtures with hashes and licenses, records raw trials
  and environment data, measures unpaced throughput, paced CPU and RSS,
  seeks, loopback HTTP radio startup and stalled-connection stop latency,
  validates PCM against references, and measures dependency/package
  footprints. Initial legacy measurements are in
  [`docs/ffaudio-benchmarks.md`](docs/ffaudio-benchmarks.md).
- Optional `just` developer commands for Meson build profiles: `doctor`,
  `setup`, `build`, `run`, `clean`, and `distclean`. Builds use the shared
  scheduler bounds, cleanup stays within known profile directories, and
  ccache is used from a shared cache when available.
- Extended `just` developer commands: focused tests, canonical suites, smoke,
  bounded `bench-build`, GDB/LLDB debugger launches, relative `.clangd`
  database exposure, and isolated `build/mcp` gtk-mcp setup and launch
  recipes. Normal profiles keep gtk-mcp disabled.
- Changed-code quality checks with `just lint`, `just format`,
  `just format-check`, and `just clang-tidy`. The mandatory Cppcheck baseline
  stays whole-tree; clang-format, clang-tidy, ShellCheck, shfmt and Meson
  formatting check changed lines with pinned tool versions, actionlint checks
  workflows, and `just --fmt --check` checks the Justfile.
- Isolated diagnostic profiles with `just asan`, `just ubsan`, `just tsan`,
  `just valgrind`, and `just coverage`. Sanitizer and Valgrind runs use the
  bounded smoke suite and narrow suppressions; coverage writes aggregate and
  per-component HTML, XML, and JSON line and branch reports under
  `build/coverage/reports/`. Normal profiles keep diagnostic flags off.
- A canonical `VERSION` file for the application SemVer, read by Meson and
  the Snap/AppImage metadata and checked against the changelog by
  `just release-check`. `just release-prepare <version>` updates the release
  metadata and writes release notes without committing, tagging, or
  publishing; `libxmms` ABI versions stay independent.
- `just dist` builds the source archive with optional `SOURCE_DATE_EPOCH` and
  verifies it offline without Git metadata: extract, configure with Meson,
  compile, run required tests, verify a staged install, then check build
  cleanup and source integrity. Release gates use this archive verification.
- Shared package entry points `just package <format>` and
  `just package-check <format>` for `deb`, `appimage`, `snap`, and `all`,
  ignored `dist/` artifact directories with separate checksum and report
  directories, constrained `just package-clean`, and the shared staged-package
  smoke helper `tools/package-smoke.sh`.
- `just package appimage` builds the portable AppImage with executable-relative
  resource discovery, checksums it under `dist/checksums/`, and runs relocated
  library-path, startup, skin, plugin, helper, and bounded playback checks with
  the report saved under `dist/reports/`. AppRun preserves user resource
  overrides and relocates ALSA configuration when the image path contains
  spaces.
- `just package snap` builds the strict core24 Snap with staged `/usr`
  portable paths into `dist/snap/`, checksums it under `dist/checksums/`, and
  runs confinement, payload, portable-path, playback, discovery, helper, and
  staged-removal checks with the report saved under `dist/reports/`.
- `just package deb` builds the runtime and development DEBs through
  `tools/build-deb.sh`, preserving Ubuntu 24.04 amd64 multiarch paths. The
  helper runs in the pinned Ubuntu 24.04 CI image outside that environment,
  installs both packages into an isolated `dpkg` root, smoke tests playback,
  discovery, and helpers headless under Xvfb with a null ALSA default output,
  builds an SDK fixture against the installed development files, and verifies
  removal.
- Draft releases from "Linux packages and release" now carry an SPDX SBOM
  (`SPDX-SBOM.json`) over the assembled assets, a release-level `SHA256SUMS`
  that covers it, and a GitHub build provenance attestation for every asset.
  "Snap Store publish" refuses a draft release and promotes only a snap
  verified against the published `SHA256SUMS`. Both workflows stay on manual
  dispatch.

### Changed
- CoverViewerXP is now enabled by default on fresh installs and enabled once
  on existing configurations by a core one-time migration guarded by
  `coverviewerxp_default_applied=TRUE`. This works the same for `.deb` and
  AppImage (`~/.xmms/config`) and for snap refreshes
  (`$SNAP_USER_COMMON/.xmms/config`). Closing the window or disabling the
  General plugin stays in effect on later launches. Fresh
  profiles open in a four-window Default window layout, with the main player
  above the equalizer on the left, CoverViewerXP (`275x232` skin units) to
  their right, and a `550x232` playlist editor below both. Adjacent windows
  touch with no gap or overlap and the block is centered on the workarea.
  Upgrades that auto-enable CoverViewerXP place only that window once and
  leave main, equalizer, and playlist untouched. Saved CoverViewerXP
  positions also follow `saved_window_scale` position rescaling. Online
  lyrics retrieval stays opt-in and off by default. See
  [the CoverViewerXP manual section](docs/manual.md#3644-coverviewerxp).
- CoverViewerXP's right-click menu is a standard four-item GTK4 menu instead
  of a stack of flat buttons: Manage covers…, Edit lyrics…, a checkable
  Fullscreen, and Settings…, anchored at the pointer position. Transport
  controls, display toggles, "Minimize XMMS", and "Hide CoverViewerXP" are
  removed from the menu. Escape outside fullscreen and the close button
  both disable the plugin reversibly, so the hide-until-restart path is
  gone, and fullscreen is a session-only mode that is never saved to
  `config`. The window is always drawn with the active XMMS skin; the
  "Disable skin" option and its `skinned=` config key are removed, and
  leftover `skinned=` or `fullscreen=` keys in existing configs are
  ignored. The Settings dialog applies every change immediately with a
  single Close button, uses the glossary labels "Show cover index strip"
  and "Hide when no cover is available", and opens from the context menu.
  Slideshow defaults to off, so clicking the cover advances images by hand.
  Dead code from the plugin audit is removed, including the unskinned
  rendering mode with its hit-test bug, write-only plugin state, and the
  production frame painter that only tests called. See
  [the CoverViewerXP manual section](docs/manual.md#3644-coverviewerxp).
- XMMS Classic now builds with Meson and Ninja only. The Autotools inputs,
  generated Makefiles, Libtool machinery and `.libs` build-tree lookups,
  vendored `intl/` tree, obsolete helper scripts, and Autotools CI and
  release-workflow steps are retired. `xmms.m4`, `xmms-config`,
  `xmms-classic.pc`, the installed SDK headers and `libxmms` ABI are
  preserved. The cutover record and revert path are in
  [`docs/BUILD-MIGRATION.md`](docs/BUILD-MIGRATION.md).

### Fixed
- CoverViewerXP grip resizing now applies stepped window sizes directly
  during pointer motion instead of an idle callback, stopping the repeated
  `gdk_frame_timings_throttling_hint` GDK warnings. Pointer leave, gesture
  cancel, or button release outside the window also ends an active resize
  cleanly instead of leaving later pointer motion stuck resizing the window.
  Manual width and height step sizes remain unchanged.
- CoverViewerXP's right-click menu items now run their actions on click, and
  the menu opens tall enough to show all four entries without a scrollbar.

## [0.1.10] - 2026-12-21

### Fixed
- The AppImage now applies its PulseAudio ALSA defaults after loading host
  ALSA settings, so playback opens on PipeWire desktops instead of showing
  "Couldn't open audio".

## [0.1.9] - 2026-12-21

### Added
- Equalizer presets can be organized into named groups. The Load menu shows
  ungrouped presets and one submenu per group, and the Manage dialog supports
  creating, renaming, dissolving, and moving presets between groups, including
  drag and drop. Group support is stored in the preset file without changing
  how older XMMS versions read it; existing Winamp presets are placed in a
  Winamp group once.
- Equalizer Manage now supports renaming, deleting with confirmation, and
  importing and exporting presets. Save as can target the preset library with
  a group, an auto preset, or the track and directory preset files used by
  automatic loading.

### Changed
- The equalizer preset menu is flat and lists library presets directly, with
  the active preset checked based on the current curve. Auto-load settings
  moved to a new Equalizer page in the preferences window, replacing the
  separate Configure Equalizer window.

### Fixed
- CDDB titles now preserve degree signs, and the English and Latvian
  translation catalogs plus source text encoding handling no longer garble
  non-ASCII characters.

## [0.1.8] - 2026-12-19

### Added
- The equalizer now loads the classic Winamp presets by default (converted to
  the XMMS format by Dave King in 2006) when no `eq.preset` file exists.
  Presets saved or imported by the user continue to take precedence.

### Fixed
- Context menus, the preferences window and other scrolled windows no longer
  log repeated "GtkGizmo (slider) reported min" GTK warnings. The stock theme
  styles scrollbar sliders with a negative margin that GTK 4.22's size
  negotiation turns into a negative minimum; every XMMS Classic GTK process
  resets that margin at startup.
- The snap now stages the Breeze cursor theme and mirrors the desktop's GTK
  and GSettings cursor configuration, so Kubuntu and other KDE Plasma desktops
  keep their host pointer theme and size inside XMMS Classic windows.

## [0.1.7] - 2026-12-18

### Fixed
- The documented global keyboard shortcuts and main-window menu
  accelerators now work when the playlist or equalizer window has focus,
  and modifier chords such as `Ctrl+W` and `Alt+W` are no longer captured as
  equalizer band keys.

## [0.1.6] - 2026-12-18

### Added
- The XMMS Classic launcher entry now offers Show All Windows and Show
  Skinned Windows context-menu actions, backed by `--show-all-windows` and
  `--show-skinned-windows`.
- Santa DJ Visualization now has a "Keep screen awake" option, on by default,
  in its new Fullscreen settings section; it prevents the desktop screen saver
  or blanking while the visualization is fullscreen. Turning it off is saved
  and takes effect immediately.
- Vis host visualizations now toggle fullscreen with `Alt+Enter` as well as
  `F11`, and Santa DJ's About dialog documents the `F11`, `Alt+Enter`, and
  `Escape` shortcuts.

### Fixed
- The About dialog now lists CoverViewerXP under the legacy XMMS 1.2.11
  credits.
- The snap keeps visualization windows on GL while the player and dialogs stay
  on Cairo, restoring Santa DJ frame rate at large window sizes.

## [0.1.5] - 2026-12-18

### Added
- CoverViewerXP is available as a disabled-by-default General plugin that shows
  local album art and `.lrc` lyrics in a classic skinned window with docking,
  snapping, fullscreen mode, cover management, and lyrics editing. The legacy
  network scrapers and script helpers are not included.

### Fixed
- Main, visualization, equalizer preset, and playlist menus now share the
  playlist flyouts, so submenus stay open beside their parent rows, menus stay
  open until selection or explicit dismissal, shortcuts and toggle states are
  shown, and tall menus scroll.
- The control socket keeps serving getter requests while mutations wait for
  the main thread.

## [0.1.4] - 2026-12-18

### Fixed
- The AppImage now routes the default ALSA PCM and control device through a
  PulseAudio-compatible server when one is available, bundling the PulseAudio
  ALSA plugin modules and preserving the normal ALSA default otherwise. It also
  bundles `unzip` so zipped `.wsz` skins load without a host package.
- The snap now stages `unzip` so zipped `.wsz` and `.zip` skins load inside
  strict confinement instead of falling back to the default skin.
- The Santa DJ visualization no longer renders overlapping drink caps on its
  model, and its optional tobacco pipe now animates puffs of smoke and an
  ember when enabled in the plugin's configuration.

## [0.1.3] - 2026-12-17

### Added
- Playlist context menus now support full keyboard navigation, focus
  restoration, accessible menu roles and states, screen-edge-aware cascading
  flyouts, and pointer-leave dismissal shared with standard popover menus.
- The About window now runs in the Wayland-first `xmms-prefs` client via
  `--about`, avoiding XWayland lag in the X11-pinned player core.

### Changed
- `xmms_remote_show_about_box()` now opens the About window instead of being
  a no-op, and duplicate About windows are suppressed per session.

### Fixed
- Playlist context menus stay open after releasing the right mouse button, and
  cascading submenus open beside their trigger row at every level.
- Build-tree runs now resolve vis host plugin assets automatically from
  `vis/plugins/<name>/assets/` when `XMMS_DATA_DIR` is unset, so Christmas
  Tree works from Preferences without manual asset copies or environment
  setup. Explicit `XMMS_DATA_DIR` still overrides lookup, and installed
  assets keep using `$(datadir)/xmms/<name>/`.

## [0.1.2] - 2026-12-16

### Changed
- The strict snap now stores user state in `$SNAP_USER_COMMON/.xmms` instead
  of requesting `personal-files` access to the host `~/.xmms` directory. This
  keeps the snap on the automatic Snap Store review path while settings still
  survive snap updates and refreshes; host `~/.xmms` remains separate from the
  Debian and AppImage builds.

## [0.1.1] - 2026-12-16

### Added
- Added Snap Store and GitHub Releases download links plus a collapsible FAQ to
  the project website.

### Changed
- Renamed the Debian packages to `xmms-classic` and `xmms-classic-dev` and
  dropped the `1:` epoch, so the artifacts are `xmms-classic_*_amd64.deb` and
  `xmms-classic-dev_*_amd64.deb`. Both declare `Conflicts`, `Replaces` and
  `Breaks` against the legacy `xmms` and `libxmms-dev` packages, so `apt`
  replaces them when installing the new pair. The README documents the update
  path.
- The strict snap now keeps user state in the host `~/.xmms` directory through
  the `xmms-config` `personal-files` plug, with a persistent
  `$SNAP_USER_COMMON/.xmms` fallback until the plug is connected. Settings
  survive snap reinstalls and are shared with the Debian and AppImage builds.

### Fixed
- Fixed Options menu flickering and black rendering in the strict snap by
  forcing the Cairo renderer. The snap also requests the `gsettings` plug and
  stages GSettings schemas, the dconf backend, and the Yaru GTK theme so
  desktop dark-mode settings are inherited.

## [0.1.0] - 2026-12-15

First release of XMMS Classic, starting the project's own SemVer line at
0.1.0. It gathers the fork work since the upstream XMMS 1.2.11 baseline:
the GTK 4 port, Wayland-first control clients, restored classic skinning and
plugin architecture, audio and HiDPI fixes, and reproducible Linux packaging.

### Added
- Ported the entire tree from GTK2 to **GTK 4**: the three skinned windows,
  stock dialogs, `libxmms` widgets, plugin dialogs, `wmxmms`, and the test
  suite, while preserving the classic WinAmp 2.x skin and plugin interfaces.
- Expanded the control socket protocol to enumerate loaded plugins, read and
  write plugin configuration, enable and disable plugins, select the output
  plugin, fetch single visualization frames with the requester's channel
  wants, and register a client identity.
- Added `xmms-prefs`, a Wayland-first control client for preferences, and
  `xmms-vis`, a Wayland-first visualization client host using the thin ABI in
  `<xmms/visclient.h>`. The OpenGL Spectrum analyzer is available as a client
  visualizer, renders through EGL without GLX or Xlib calls, and prefers the
  `GtkGLArea` GPU path when the host supports it.
- Playlist load and save, Add/Play files, and Add/Play directory now use the
  standard GTK file choosers with multi-select, audio filters, M3U/PLS
  filters, and overwrite confirmation.
- Added 1x, 2x, and 3x skin scaling plus automatic baseline selection from
  display resolution and `Xft.dpi`. The DoubleSize control is now a relative
  one-step enlargement above the baseline; fresh installs start at the
  display-appropriate scale with a centered, docked layout.
- Restored mouse-wheel support in the playlist, main window, and equalizer,
  and made scaled hold-activated playlist menus track the pointer correctly.
- Added the new application icon (silver headphones on a black tile), full
  16–512 px hicolor renditions, and explicit `StartupWMClass=xmms` desktop
  association.
- Added the project website at <https://xmms-classic.github.io>, CI quality
  gates, structured issue forms, pull-request templates, Dependabot updates,
  and contributor, conduct, and security policies.
- Added `--enable-gtk-mcp` development builds with the gtk-mcp debug agent,
  off by default and unavailable in release builds.
- Added a strict-confinement core24 snap recipe, local `make snap` /
  `make check-snap` tooling, a release build job, and a manual edge-first
  `Snap Store publish` workflow (ADR 0008).
- Added a self-contained amd64 AppImage built on Ubuntu 24.04, bundling GTK 4
  runtime libraries, plugins, bitmap and DejaVu fonts, gdk-pixbuf loaders,
  GLib schemas, and ALSA configuration. Local `make appimage` /
  `make check-appimage` targets build and gate it from the source archive with
  no self-update metadata. Runtime path overrides (`XMMS_PLUGIN_DIR`,
  `XMMS_DATA_DIR`, `XMMS_LOCALE_DIR`) relocate a packaged build.

### Changed
- The player executable is now `xmms-classic` instead of `xmms` in build trees,
  installs, the desktop entry, the Debian package, the AppImage, and the snap.
  Historical runtime identifiers such as `~/.xmms`, plugin directories, and the
  `libxmms` library remain unchanged.
- The main-window menu now comes from one declaration table feeding the menu,
  actions, keyboard shortcuts, and saved startup state. `Ctrl+E` switches the
  timer, `J` and `Ctrl+J` open the jump dialogs, and Easy Move has no shortcut.
- Jump-to-file and the queue manager share Return, Escape, arrow, and Delete
  key behavior. GTK keyboard shortcuts work again after the GTK 4 port.
- Disk Writer names its output from the in-process playlist directly instead
  of round-tripping through the control socket.
- The player selects the X11 backend itself at startup, so a bare launch works
  from a Wayland session through XWayland with no environment prefix;
  `wmxmms` pins the same backend.
- Playlist text follows the skin scale and `playlist_font_scale`, defaults to
  native bitmap fonts with Unicode fontsets, repairs double-encoded titles,
  and folds typographic punctuation to ASCII counterparts at bitmap sizes.
- ID3v2 text frames decode to UTF-8 regardless of process locale, and MP3
  playlist durations are calculated from MPEG frame headers when no Xing
  header is present.
- Unified plugin discovery so development builds find in-tree plugins while
  installed builds use the configured plugin directory, with ALSA selected as
  the default output on modern Linux.
- Official Linux packages now target Ubuntu 24.04 LTS (noble) amd64 only, with
  one `xmms`/`libxmms-dev` deb pair (`1~ubuntu24.04`), the source archive, and
  the AppImage alongside the unchanged strict core24 snap.
- Release automation now validates matching annotated tags on `main`, runs
  read-only package, snap, and AppImage build jobs, and assembles or repairs a
  draft GitHub Release with verified checksums and metadata. Publication stays
  manual.
- Documented mutable-until-published release tags and versions, pre-1.0 SemVer
  policy, release terminology, and the first-release changelog archive.

### Fixed
- Fixed the Preferences and visualizer clients in the strict snap by giving
  every control-socket endpoint a shared address helper that binds and
  connects through an abstract `snap.<instance>.**` unix socket when the
  launcher exports `XMMS_SOCKET_ABSTRACT=1`; the default `$TMPDIR` filesystem
  socket is unchanged outside snaps. The snap now also plugs `network-bind`
  because snapd's seccomp filter denies `listen()` and `accept()` for unix
  sockets unless that interface is connected, and the player core reports a
  failed `listen()` instead of leaving a silently deaf control socket.
- Fixed audio playback in the strict core24 snap by staging the ALSA
  PulseAudio plugin, overriding the default ALSA PCM and control device to use
  it, and pointing the launcher at the host PulseAudio socket exposed by
  `audio-playback`.
- Restored clean checkout builds from the shipped Autotools files, including
  the missing `mkinstalldirs` helper, gettext compatibility, GCC 15 callback
  conversions, and source-distribution verification.
- Fixed MP3 seeking and duration edge cases, MP3 plugin vector-math linkage,
  ALSA volume/balance fallback on PipeWire-backed devices, and ALSA seek
  playback dropout.
- Fixed popup menus opening at the screen corner, playlist-row text scaling,
  HiDPI docked-window shape/gap drift, duplicated visualization draws, and
  first-launch font and window placement.
- Fixed release package tests from source tarballs: guard and ensure-build
  tests handle non-git trees, generated config headers are ignored, golden
  parity masks the version text, newer test sources ship in the tarball, the
  workflow installs `x11-utils`, Cppcheck suppression lines stay tracked, and
  snapcraft builds retry with sudo when build packages need root.

### Removed
- Removed the Linux Mint 22.3 release package target and Fedora RPM packaging
  recipes. Native release packages are DEB-only for Ubuntu 24.04 LTS amd64,
  alongside the self-contained AppImage and strict core24 snap.
- Removed the legacy `xmms/xmms.desktop` and `xmms/xmms.wmconfig` metadata.

## Original upstream — XMMS 1.2.11 (2007)

The last upstream XMMS release, on which this fork is based. See the archived
[upstream changelog and release notes](docs/history/README.md) for the full
history.

### Original authors
Created by **Peter Alm**, **Håvard Kvålen**, **Thomas Nilsson**, and
**Olle Hällnäs**, with contributions from many others listed in
[`CONTRIBUTORS.md`](CONTRIBUTORS.md).
