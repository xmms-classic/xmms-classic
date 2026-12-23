# Building XMMS Classic

XMMS Classic builds with Meson and Ninja. Build directories stay out of tree
under `build/<profile>/`; no generated build files are checked in. The quick
start is in [README.md](../README.md#building-from-source), tests in
[TESTING.md](TESTING.md), packages in [PACKAGING.md](PACKAGING.md), and
publishing in [releases.md](releases.md).

## Prerequisites

Required: a C compiler, Meson ≥ 1.3.2, Ninja, `pkg-config`, GTK 4 ≥ 4.10 with
GLib ≥ 2.0, zlib, and the X11 development libraries. Optional plugins use ALSA
(≥ 0.9.0), Ogg Vorbis (≥ 1.0), libmikmod (≥ 3.1.5), OpenGL/EGL and Wayland
client libraries. `just doctor` reports missing items and suggests Ubuntu
packages without installing anything.

On Ubuntu 24.04:

```sh
sudo apt install build-essential meson ninja-build pkg-config gettext \
  libgtk-4-dev zlib1g-dev libsm-dev libxxf86vm-dev libasound2-dev \
  libvorbis-dev libmikmod-dev libgl-dev xfonts-base
```

## Just workflows

`just` is optional but is the shared developer entry point:

```sh
just doctor
just setup                 # build/debug (profiles: debug release debugoptimized asan ubsan tsan coverage ci)
just build                 # bounded native build through the shared scheduler
just run                   # build and launch with this worktree's profile
just test test-xentry      # focused test; no names runs the smoke suite
just smoke
just check                 # build, focused tests, lint, smoke
just ci                    # guards, lint, Meson GCC/Clang, offline source archive
just deep-check            # sanitizers, coverage, warning policy, Valgrind
just lint                  # mandatory Cppcheck + available changed-code checks
just clangd                # write a gitignored .clangd for the selected profile
just setup-mcp / run-mcp   # isolated gtk-mcp build
just dist                  # deterministic source archive + offline verification
just package deb|appimage|snap|all
```

Profiles live under `build/<profile>/` and share the worktree development
profile described in [dev-profiles.md](dev-profiles.md). `XMMS_PROFILE`
selects the profile for test/debug commands. `just clean [profile]` cleans one
profile; `just distclean` removes known profile directories under `build/`.

## Direct Meson workflow

```sh
meson setup build --prefix=/usr/local -Dgtk-mcp=disabled --wrap-mode=nodownload
meson compile -C build
meson test -C build --print-errorlogs
DESTDIR="$PWD/stage" meson install -C build
```

The setup summary reports the platform, compiler, paths, required dependencies,
enabled features, omitted features and explicit disables. `meson configure
build` lists current values. Feature options are `auto`, `enabled` or
`disabled`; an explicitly requested feature that is unavailable fails setup.

| Option | Effect |
| --- | --- |
| `--prefix=PATH`, `--libdir=DIR` | Install prefix and library directory |
| `-Dvorbis=disabled`, `-Dmikmod=disabled`, `-Dopengl=disabled`, `-Dalsa=disabled` | Skip optional plugins |
| `-Done-plugin-dir=true` | Put all plugins in one directory |
| `-Duser-plugin-dir=false` | Ignore `~/.xmms/Plugins` |
| `-Dcdda-device=PATH`, `-Dcdda-dir=PATH` | CD audio defaults |
| `-Dipv6=true` | Enable IPv6 support |
| `-Dportable=true` | Executable-relative resource discovery for packages |
| `-Dgtk-mcp=enabled -Dgtk-mcp-prefix=DIR` | Optional gtk-mcp debug agent |

Build profiles: `debug` (default for development), `debugoptimized`, `release`,
`ci` (warnings as errors), `asan`, `ubsan`, `tsan`, and `coverage`. Controlled
warning policy is documented in [diagnostics.md](diagnostics.md).

## Installation

`meson install` installs `xmms-classic`, `wmxmms`, `xmms-config`,
`xmms-prefs` and `xmms-vis` under `<prefix>/bin`; plugins under
`<libdir>/xmms/{Input,Output,Effect,General,Visualization,VisClient}`;
`libxmms` under `<libdir>` with headers under `<prefix>/include/xmms`;
pkg-config metadata, `xmms.m4`, manuals, desktop entries, icons, data and
translations under `<prefix>/share`. `<libdir>` is Meson's default library
directory, usually `<prefix>/lib`, or the platform multiarch directory such
as `<prefix>/lib/x86_64-linux-gnu` on Debian and Ubuntu. Use
`DESTDIR=... meson install -C build --no-rebuild` for staged installs. The
SDK metadata (`xmms-config`, `xmms-classic.pc`, `xmms.m4`) is preserved for
external plugins.

## Source archives and packages

`just dist` (or `tools/source-archive.sh dist`) builds a deterministic
`xmms-$VERSION.tar.gz` from the source tree and verifies it offline without
Git metadata: Meson setup, compile, full tests, staged install, build cleanup,
source integrity and checksums. `SOURCE_DATE_EPOCH` pins archive timestamps.

`just package <format>` builds and gates Debian packages, the AppImage or the
strict core24 Snap under `dist/`; see [PACKAGING.md](PACKAGING.md). Packaging
workflows also run in `.github/workflows/release-linux-packages.yml`; release
policy is in [releases.md](releases.md).

## Build history

The completed migration from Autotools to Meson, its cutover record, and its
rollback procedure are kept as historical records in
[BUILD-MIGRATION.md](BUILD-MIGRATION.md) and
[ADR 0011](adr/0011-meson-and-ninja.md).
