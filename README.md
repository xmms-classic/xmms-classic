# XMMS Classic

> A preservation fork of XMMS 1.2.11 for modern Linux systems.

![License](https://img.shields.io/badge/license-GPL--2.0--or--later-blue)
![Language](https://img.shields.io/badge/language-C-555555)
![Toolkit](https://img.shields.io/badge/toolkit-GTK4-729fcf)
![Platform](https://img.shields.io/badge/platform-Linux-4c9e2f)

![Santa DJ visualization playing in XMMS Classic: a holiday DJ scene with
spectrum analyzer, equalizer and playlist editor](docs/images/santa-dj.gif)

*Santa DJ, a Christmas visualization for XMMS Classic: the holiday DJ scene
with spectrum analyzer, beside the equalizer and playlist editor windows.
Recording by Tuomo Tuunanen, licensed under
[GPL-2.0-or-later](docs/images/README.md). Full video on
[YouTube](https://www.youtube.com/watch?v=3EIToUK8PRg).*

---

## About

XMMS (X Multimedia System) is a lightweight, skinnable audio player with a
plugin architecture for input, output, effect, general, and visualization
plugins. It supports MP3, Ogg Vorbis, WAV, module formats (MOD, XM, S3M, IT and
others via libmikmod), CD audio, and HTTP/Icecast/Shoutcast streaming.

XMMS Classic builds the last upstream release, XMMS 1.2.11 from 2007, on GTK 4 and
GLib 2 in place of the original GTK1, so the classic player keeps working on
current systems. The player, playlist and equalizer windows are painted from
WinAmp 2.x skins; GTK 4 supplies the windows, the input events and the stock
dialogs. The player executable is `xmms-classic`; historical runtime names
such as the `~/.xmms/config` state directory and the classic XMMS plugin
interfaces are kept on purpose.

The player runs on GTK's X11 backend because the UI calls Xlib directly to
raise, iconify and dock its windows. On Wayland that means XWayland. XMMS
selects the backend itself, so no `GDK_BACKEND` setting is needed.

## Features

- WinAmp 2.x skins, loaded from a directory or from a `.wsz`, `.zip`, `.tar`,
  `.tar.gz`, `.tgz` or `.tar.bz2` archive
- MPEG layer 1/2/3 audio, Ogg Vorbis, WAV, tracker modules through libmikmod,
  CD audio, and HTTP, Icecast and Shoutcast streams
- A 10-band equalizer with preamp in decibels, a Winamp preset seed, auto-load
  presets, and WinAmp preset import and export
- A playlist editor with a queue manager, jump-to-file and sorting, saved as
  `.m3u`
- Windowshade mode, which collapses a window to its title bar, and 1x, 2x and 3x
  skin scaling for high-DPI displays
- Windows that snap to each other and to the screen edges
- Remote control from the command line or over a Unix socket, and `wmxmms`, a
  dock app for Window Maker
- A plugin API for all five plugin types, with headers, `xmms-config` and an
  `xmms.m4` Autoconf macro for building your own
- Interface translations for 55 locales

The [user manual](docs/manual.md#5-features) has the full list.

## Building from source

XMMS Classic uses Meson and Ninja. Build directories live out of tree under
`build/<profile>/`; `just` provides optional commands around the same Meson
build, the shared scheduler, and the test and packaging recipes. See
[docs/BUILDING.md](docs/BUILDING.md) for prerequisites, build options,
installation, and source archives; [docs/TESTING.md](docs/TESTING.md) for
tests; [docs/PACKAGING.md](docs/PACKAGING.md) for packages; and
[docs/BUILD-MIGRATION.md](docs/BUILD-MIGRATION.md) for the completed
Autotools-to-Meson migration history.

### Requirements

To build the player you need a C compiler, Meson ≥ 1.3.2, Ninja, `pkg-config`,
GTK 4 ≥ 4.10 with GLib ≥ 2.0, zlib, FFmpeg ≥ 6.1 development libraries and the
X11 development libraries. FFmpeg powers the standard ffaudio input, including
WAV, AAC/ALAC and Vorbis playback after the legacy plugin retirements; explicit
FFmpeg-minimal builds remain possible without it.

Several features are optional at build time, and Meson skips each one when its
dependency is missing unless it was explicitly requested:

- ALSA development files enable the ALSA output plugin. Install them even if
  you skip the rest, because ALSA is the preferred output on Linux.
- libvorbis ≥ 1.0 enables the Vorbis comment editor.
- libmikmod ≥ 3.1.5 enables the tracker-module input plugin.
- OpenGL enables the OpenGL spectrum analyzer.

At run time the player needs an X11 display, which on Wayland means XWayland.
Zipped skins need `unzip` (bundled by the snap and AppImage), tar skins need
`tar`, and the default bitmap fonts come from the `xfonts-base` package on
Debian-based systems. Running the Python scenario tests also needs `uv`; uv
and pytest are test-only tools and are not build or runtime dependencies.

On Debian, Ubuntu and Linux Mint this installs all of it:

```sh
sudo apt install build-essential meson ninja-build pkg-config gettext \
  libgtk-4-dev zlib1g-dev libsm-dev libxxf86vm-dev libasound2-dev \
  libavformat-dev libavcodec-dev libavutil-dev libswresample-dev ffmpeg \
  libvorbis-dev libmikmod-dev libgl-dev xfonts-base
```

`libsm-dev` turns on X11 session management and `libxxf86vm-dev` the
XF86VidMode path for fullscreen visualization. The build works without either.

### Build and run

```sh
git clone https://github.com/xmms-classic/xmms-classic.git
cd xmms-classic
just doctor
just build
just run
```

Without Just, use Meson directly:

```sh
meson setup build/debug --buildtype=debug -Dgtk-mcp=disabled
meson compile -C build/debug
./build/debug/xmms/xmms-classic
```

The player starts from the build tree and loads plugins from
`build/<profile>/plugins` as well, so nothing needs installing first. Vis host
plugins also resolve their runtime assets from the checkout automatically; on
Wayland you can enable Santa DJ Visualization under Preferences without setting
`XMMS_DATA_DIR` or copying files. Set `XMMS_DATA_DIR` only to redirect assets
or to test missing/corrupt asset fallback. The Meson setup summary lists the
enabled and omitted features.

### Install

```sh
sudo meson install -C build/debug
```

This puts `xmms-classic`, `wmxmms`, `xmms-config`, `xmms-prefs` and `xmms-vis` in
`<prefix>/bin`, the plugins under `<libdir>/xmms/` and the `libxmms` library
under `<libdir>` with its headers in `<prefix>/include/xmms`, and the man
pages, desktop entries, icons, data and translations under `<prefix>/share`.
`<libdir>` is Meson's library directory: `<prefix>/lib` or the platform
multiarch directory such as `<prefix>/lib/x86_64-linux-gnu`. The default
prefix is `/usr/local`; configure another with `meson setup --prefix=PATH`.

### Build options

| Option | Effect |
| --- | --- |
| `--prefix=PATH` | Install under `PATH` |
| `-Dffaudio=disabled` | Build the minimal tree without the FFmpeg input |
| `-Daac=...` | Deprecated compatibility no-op; AAC/ALAC uses ffaudio |
| `-Dvorbis=disabled` | Skip the Vorbis comment editor |
| `-Dmikmod=disabled` | Skip the tracker-module input plugin |
| `-Dopengl=disabled` | Skip the OpenGL spectrum analyzer |
| `-Done-plugin-dir=true` | Put all plugins in one directory instead of one per type |
| `-Duser-plugin-dir=false` | Ignore plugins in `~/.xmms/Plugins` |
| `-Dcdda-device=PATH` | Default CD-ROM device for the CD audio plugin |
| `-Dipv6=true` | Enable IPv6 support |
| `-Dportable=true` | Resolve resources relative to the installed executable |

See `meson_options.txt`, `just` or `meson configure build/debug` for the full
option set and current values.

## Debian packages

`just package deb` builds two unsigned packages in `dist/deb/`:

- `xmms-classic` contains the `xmms-classic` player, its plugins, the `wmxmms` dock app, the desktop
  entry and icons, the man pages and the translations.
- `xmms-classic-dev` contains the headers, `xmms-config` and the `xmms.m4` Autoconf
  macro for building plugins.

Run this in the directory that holds the downloaded files:

```sh
sudo apt install ./xmms-classic_*_amd64.deb ./xmms-classic-dev_*_amd64.deb
```

`apt` reads the dependencies out of the package files and resolves them
itself. It also drops the legacy `xmms` and `libxmms-dev` packages from the
0.1.0 release while installing the new pair, so the command above is the
update path from that release.

`dpkg -i` does none of that. It stops on the missing `libmikmod3`, and it
refuses a legacy install outright because the new package declares
`Conflicts: xmms`. Install `libmikmod3` and remove `xmms` first if you use
`dpkg -i`.

The build runs the test suite under Xvfb and checks both packages with
lintian. Besides the build requirements it needs `debhelper`, `dpkg-dev` and
`lintian`. It never uses `sudo`. See [docs/PACKAGING.md](docs/PACKAGING.md)
for all package formats, artifact layout, and staged smoke checks.

A GitHub Release carries the same two packages built for Ubuntu 24.04 LTS on
amd64, a self-contained amd64 AppImage built on Ubuntu 24.04, a strict core24
snap, the source archive and a `SHA256SUMS` file. See the
[releases page](https://github.com/xmms-classic/xmms-classic/releases) and the
[release process](docs/releases.md).

On Ubuntu 24.04, or through the `ubuntu:24.04` container fallback with podman or
docker, build and gate the self-contained AppImage with:

```sh
just package appimage
```

The AppImage bundles the player's GTK 4 runtime libraries, plugins, fonts,
environment data, the PulseAudio ALSA plugin, `unzip`, and relocatable path
handling; it carries no self-update metadata. When a PulseAudio-compatible
server is available, it routes the default ALSA PCM and control device through
it; otherwise it keeps the normal ALSA default.

## Usage

### Command line

```sh
xmms-classic                    # start the player
xmms-classic *.mp3              # replace the playlist with these files and play them
xmms-classic -e ~/music/*.ogg   # add these files to the running player's playlist
xmms-classic -t                 # toggle play and pause on the running player
xmms-classic -q                 # quit the running player
```

When XMMS is already running, a new `xmms-classic` process passes its files
and options to that instance over the control socket and exits.
`xmms-classic --help` lists every option and `man xmms-classic` describes
them.

The `z`, `x`, `c`, `v` and `b` keys select previous, play, pause, stop and
next. The manual has the [full key list](docs/manual.md#311-key-bindings).

### Skins

Put a skin in `~/.xmms/Skins/` and pick it in the skin browser (`Alt+S`). XMMS
also looks in `<prefix>/share/xmms/Skins` and in each directory named by the
`SKINSDIR` environment variable. The
[skin format reference](docs/architecture/skins.md) lists every file a skin can
contain.

## Bundled plugins

| Type | Plugins |
| --- | --- |
| [Input](docs/manual.md#361-input-plugins) | FFmpeg Audio Player (`ffaudio`: WAV, FLAC, MPEG audio, Ogg Vorbis/Opus, AAC/ALAC, ADTS AAC, AIFF/AIFC, WavPack, Musepack, AC-3/E-AC-3, Monkey's Audio and ASF/WMA), tone generator, CD audio (needs CD-ROM headers), tracker modules (libmikmod) |
| [Output](docs/manual.md#362-output-plugins) | ALSA (libasound), Disk Writer |
| [Effect](docs/manual.md#363-effect-plugins) | Echo, Extra Stereo, Voice Removal |
| [General](docs/manual.md#364-general-plugins) | CoverViewerXP, IRman Control, Joystick Control (needs Linux joystick headers), Song Change |
| [Visualization](docs/manual.md#365-visualization-plugins) | Blur Scope, Simple Spectrum Analyzer, OpenGL Spectrum Analyzer (OpenGL), Santa DJ Visualization (OpenGL/EGL) |

The manual describes what each plugin does.

## Development

### Tests and static analysis

```sh
just test test-xentry                   # focused affected test while iterating
just test test-pytest-cli-cases         # focused pytest scenario
just smoke                              # routine canonical 11-test smoke suite
just preflight                          # deterministic offline final-revision preflight
meson test -C build/debug               # full suite (GUI tests start Xvfb)
just lint                               # Cppcheck when C changed and optional checks
```

`just test` and `just test-suite` build selected test targets on demand before
the bounded `--no-rebuild` run; `just build` and `just run` stay
player-and-runtime-only. Python scenarios use the committed uv lockfile:
`tools/provision-pytest-env.sh` creates the worktree `.venv` (use `--offline`
once warm or `--check` to validate), and `tests/meson/run-test.sh` requires
it and fails with an actionable message when missing. Never call a global
`pytest`. `just preflight` builds
`build/preflight/` incrementally with ffaudio enabled, runs the static guards,
lint, the shared PR selection (36 core plus 18 fast-audio tests, including the
pytest CLI cases), and the 10-test offline packaging contract suite, and
verifies selected results and enabled features instead of accepting silent
optional skips. It needs the documented tools, including `uv` and a
provisioned `.venv` or warm uv cache, and never installs anything. Repeat only
affected checks while iterating, then run preflight once after the final code
change; it leaves user profiles untouched.

[docs/TESTING.md](docs/TESTING.md) documents the suites, pytest layout, case
paths, on-demand targets, inventory checks and skip policy;
[docs/test-classification.md](docs/test-classification.md) records which 235
tests are native and which 39 are pytest scenarios. Most native tests are small
GLib test programs built from a few source files; the end-to-end scenarios
start the real binary on a private Xvfb display (native or pytest) and
`tests/test-golden-parity` compares the player, playlist and equalizer windows
at 1x, 2x and 3x, shaded and unshaded, against the PNGs in `tests/baselines/`.
Vis host plugin tests run with `XMMS_DATA_DIR` unset and read checked-out
assets; only fallback tests set `XMMS_DATA_DIR` explicitly.

On Debian-based systems the suite needs these packages, and `just lint` needs
`cppcheck`:

```sh
sudo apt install xvfb xauth x11-utils xfonts-base libxtst-dev cppcheck
```

### Project layout

```
xmms/            the player: skinned windows, playlist and plugin code
libxmms/         libxmms: remote-control client API and shared helpers
Input/           input plugins, one directory per plugin
Output/          output plugins
Effect/          effect plugins
General/         general plugins
Visualization/   visualization plugins
vis/             vis client host and vis host plugins (vis/plugins/<name>)
wmxmms/          the Window Maker dock app
tests/           the regression suite run by just test / meson test
tests/pytest/    Python scenario tests using the locked uv environment
packaging/       Debian packaging and the desktop entry
tools/           deb build, release, website and lint helpers
docs/            user manual, architecture notes, release process
site/            the website at https://xmms-classic.github.io
```

The [architecture notes](docs/architecture/README.md) explain how the pieces fit
together and where to start reading.

### Documentation

- [User manual](docs/manual.md): controls, playlist editor, equalizer,
  preferences, plugins and command-line options
- [Architecture](docs/architecture/README.md): UI, audio pipeline, plugin
  system, remote control, playlist and streaming, build and tests
- [Vis host plugin developer guide](docs/vis-host-plugins.md): vis host plugin
  ABI and lifecycle, layout, audio frames, direct GL and EGL/CPU fallback
  tiers, Blender-to-glTF assets, discovery, and testing
- [Skin format reference](docs/architecture/skins.md): what a skin can contain
- [Changelog](CHANGELOG.md)
- [Release process](docs/releases.md)
- [Contributing guide](CONTRIBUTING.md) and
  [coding standards](docs/STANDARDS.md)
- [Security policy](SECURITY.md)
- [Contributors](CONTRIBUTORS.md) and [code of conduct](CODE_OF_CONDUCT.md)
- [Architecture decision records](docs/adr/)

## Contributing

Report bugs, request features, and vulnerabilities in the
[issue tracker](https://github.com/xmms-classic/xmms-classic/issues). Every issue
is public; [SECURITY.md](SECURITY.md) lists what a vulnerability report should
contain.

Before you open a pull request, run focused affected checks with
`just test <name>` (or `just smoke`) while iterating and `just preflight` on the
final revision; Python scenarios run through the locked uv environment
(`tools/provision-pytest-env.sh`, never a global pytest). Direct Meson
equivalents are `meson compile -C build/debug` and
`meson test -C build/debug --print-errorlogs`. User-visible changes belong
under `Unreleased` in [CHANGELOG.md](CHANGELOG.md), and a change to the UI or
to audio playback needs a manual test described in the request.
[CONTRIBUTING.md](CONTRIBUTING.md) covers the remaining conventions.

## Related projects

Six independent projects cover the same ground with different goals. None
is affiliated with this repository.

- [XMMS Resuscitated](https://gitlab.com/cschalle/xmms-resuscitated) rebuilds
  XMMS on GTK 4 and GStreamer and ships as a Flatpak.
- [xubamp](https://github.com/hec-ovi/xubamp) is a from-scratch Rust
  reimplementation of Winamp 2.9x for Wayland and PipeWire.
- [Popamp](https://github.com/popamp/popamp) is a Rust Winamp-style player
  with vector skins, classic `.wsz` support and sandboxed plug-ins.
- [Linamp](https://github.com/sayoojkkarun/linamp) is a Rust Winamp-style
  player for Linux with classic `.wsz` skins.
- [Ferramp](https://github.com/404-persona/ferramp) is a Rust Winamp 2
  recreation for Linux, Windows and macOS with classic skins and plug-ins.
- [Winamp for Mac](https://github.com/peiris/winamp) is a Swift and AppKit
  Winamp player for macOS with classic skins, visualizations and internet
  radio.

## Lineage and credits

XMMS was created in 1997. Upstream development ended with version 1.2.11 in
2007, and the original `xmms.org` website and bug tracker are offline.

- Peter Alm: main programming
- Håvard Kvålen: additional programming
- Thomas Nilsson: homepage and graphics
- Olle Hällnäs: support and documentation

This repository is not the original XMMS project.
[CONTRIBUTORS.md](CONTRIBUTORS.md) has the full credits.

## License

GPL-2.0-or-later. The full text is in [COPYING](COPYING), and contributions
are made under the same license. The screencast above is licensed identically;
see [docs/images/README.md](docs/images/README.md).
