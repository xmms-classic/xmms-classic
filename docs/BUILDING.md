# Building XMMS Classic

XMMS Classic builds with Meson and Ninja. Build directories stay out of tree
under `build/<profile>/`; no generated build files are checked in. The quick
start is in [README.md](../README.md#building-from-source), tests in
[TESTING.md](TESTING.md), packages in [PACKAGING.md](PACKAGING.md), and
publishing in [releases.md](releases.md).

## Prerequisites

Required: a C compiler, Meson ≥ 1.3.2, Ninja, `pkg-config`, GTK 4 ≥ 4.10 with
GLib ≥ 2.0, zlib, the X11 development libraries and FFmpeg 6.1 or newer
development libraries for the default ffaudio input. Optional features use ALSA
(≥ 0.9.0), Ogg Vorbis (≥ 1.0) for the comment editor, libmikmod (≥ 3.1.5),
OpenGL/EGL and Wayland client libraries. `just doctor` reports missing
required items and optional dev packages such as `libvorbis-dev` and
`libmikmod-dev`, with Ubuntu install suggestions, without installing anything.
Run `just doctor` when an optional feature cannot compile locally. Running
the Python scenario tests additionally needs `uv`; uv and pytest are test-only
tools and not build or runtime dependencies. See
[TESTING.md](TESTING.md#python-tests-with-uv-and-pytest).

On Ubuntu 24.04:

```sh
sudo apt install build-essential meson ninja-build pkg-config gettext \
  libgtk-4-dev zlib1g-dev libsm-dev libxxf86vm-dev libasound2-dev \
  libavformat-dev libavcodec-dev libavutil-dev libswresample-dev \
  ffmpeg libvorbis-dev libmikmod-dev libgl-dev xfonts-base
```

FFmpeg is required by standard builds because ffaudio is the primary decoder
for WAV, AAC/ALAC, MPEG audio, Vorbis and the other approved formats;
`-Dffaudio=disabled` builds a minimal tree without FFmpeg linkage. Tests also
need the `ffmpeg` CLI and `ffprobe`. The build enforces the FFmpeg 6.1 API floors:
libavformat >= 60.16.100, libavcodec >= 60.31.102, libavutil >= 58.29.100
and libswresample >= 4.12.100. CI exercises FFmpeg 6.1 on Ubuntu 24.04 and
8.x on Ubuntu 26.04, and keeps an explicit FFmpeg-minimal build without those
packages. Tests generate their own short PCM fixtures at runtime; no binary
fixtures are checked in. The legacy AAC, WAV, mpg123 and Vorbis inputs are
retired; `-Dvorbis=disabled` skips the retained Vorbis comment editor. The
supported format matrix, equalizer availability by decoder, dependencies,
license terms and tested limits are published in
[ffaudio-formats.md](ffaudio-formats.md).

## Just workflows

`just` is optional but is the shared developer entry point:

```sh
just doctor
just setup                 # build/debug (profiles: debug release debugoptimized asan ubsan tsan coverage ci)
just build                 # bounded native build through the shared scheduler
just run                   # build and launch with this worktree's profile
just test test-xentry      # focused test; builds on-demand targets; no names runs smoke
just test test-pytest-cli-cases  # focused pytest scenario through the locked uv env
just smoke
just check                 # build, lint, smoke
just ci                    # guards, lint, Meson GCC/Clang, offline archive, FFmpeg checks
just deep-check            # sanitizers, coverage, warning policy, Valgrind
just lint                  # mandatory Cppcheck + available changed-code checks
just pinned [lint|build]   # run lint (default) or build in the pinned CI image with podman
just clangd                # write a gitignored .clangd for the selected profile
just setup-mcp / run-mcp   # isolated gtk-mcp build and MCP profile
just reset-mcp             # reset only this worktree's MCP profile after closing it
just dist                  # deterministic source archive + offline verification
just package deb|appimage|snap|all
```

Profiles live under `build/<profile>/` and share the worktree development
profile described in [dev-profiles.md](dev-profiles.md). `XMMS_PROFILE`
selects the profile for test/debug commands. Default builds produce the player
and runtime plugins only; test targets are non-default and built on demand by
`just test`, `just test-suite`, `just smoke` and the selection helpers.
Python scenarios use the committed uv lockfile: `tools/provision-pytest-env.sh`
creates the worktree `.venv` (or runs `--offline` once warm / `--check`), and
`tests/meson/run-test.sh` requires it and fails with an actionable message when missing. Never call a global
`pytest`; update `uv.lock` only with `uv lock` after editing
`pyproject.toml`. Direct starts of an uninstalled
`build/<profile>/xmms/xmms-classic` or its client binaries, including IDE and
debugger sessions, resolve the same worktree profile; installed, packaged
and portable binaries keep `~/.xmms`. `just clean [profile]` cleans one
profile; `just distclean` removes known profile directories under `build/`.

`just pinned` uses `podman` to run lint (`sh tools/ci-steps.sh lint`) or
`just pinned build` to configure and compile in the pinned CI image
`ghcr.io/xmms-classic/xmms-classic/ci-noble@sha256:7dc77834c54234b00e33c7ae78ce3d486748527ca25d9c6e8023c8526a96ad15`.
It matches the `release-gates.yml` C lint environment, including Cppcheck
2.13.0, and fails with an Ubuntu install hint when `podman` is missing. Run
`just pinned lint` before pushing C changes because a newer host Cppcheck can
pass where the pinned 2.13.0 gate fails. Pull the image first with
`podman pull` and `podman login ghcr.io` if your host does not already have
it.

## Direct Meson workflow

```sh
meson setup build --prefix=/usr/local -Dgtk-mcp=disabled --wrap-mode=nodownload
meson compile -C build
meson test -C build test-xentry --print-errorlogs
meson test -C build --print-errorlogs
DESTDIR="$PWD/stage" meson install -C build
```

`meson compile -C build` builds the player and runtime plugins only. A named
`meson test -C build <name>` builds that test and its declared dependencies;
before a hand-run `meson test -C build --no-rebuild`, prove freshness with
`sh tools/ensure-test-artifacts.sh build <name|--suite <suite>|--all>`.

The setup summary reports the platform, compiler, paths, required dependencies,
enabled features, omitted features and explicit disables. `meson configure
build` lists current values. Feature options are `auto`, `enabled` or
`disabled`; an explicitly requested feature that is unavailable fails setup.

| Option | Effect |
| --- | --- |
| `--prefix=PATH`, `--libdir=DIR` | Install prefix and library directory |
| `-Dvorbis=disabled`, `-Dmikmod=disabled`, `-Dopengl=disabled`, `-Dalsa=disabled` | Skip optional features such as the Vorbis comment editor |
| `-Dffaudio=enabled\|disabled` | Default-enabled FFmpeg ffaudio input plugin for WAV, AAC/ALAC, Vorbis and other approved formats; standard builds require the FFmpeg 6.1 floors, and `-Dffaudio=disabled` leaves a minimal tree without FFmpeg linkage |
| `-Daac=...` | Deprecated compatibility no-op accepted with a Meson deprecation warning; the legacy AAC input is retired and AAC/ALAC uses ffaudio |
| `-Done-plugin-dir=true` | Put all plugins in one directory |
| `-Duser-plugin-dir=false` | Ignore `~/.xmms/Plugins` |
| `-Dcdda-device=PATH`, `-Dcdda-dir=PATH` | CD audio defaults |
| `-Dipv6=true` | Enable IPv6 support |
| `-Dportable=true` | Executable-relative resource discovery for packages |
| `-Dgtk-mcp=enabled -Dgtk-mcp-prefix=DIR` | Optional gtk-mcp debug agent |

Build profiles: `debug` (default for development), `debugoptimized`, `release`,
`ci` (warnings as errors), `asan`, `ubsan`, `tsan`, and `coverage`. Controlled
warning policy is documented in [diagnostics.md](diagnostics.md).

## Upgrading an existing checkout

The Autotools cutover removed the old ignore rules. A checkout that was built
in-tree with Autotools can therefore show generated Makefiles, `config.status`,
`autom4te.cache`, `.deps`, `.libs`, `.lo`, `.la`, and built helpers as
untracked files. Meson builds never clean these away automatically.

Capture the tracked and untracked state first, preview the candidates, then
apply the cleanup:

```sh
git diff --name-status > /tmp/xmms-tracked-before.txt
git ls-files --others --exclude-standard > /tmp/xmms-untracked-before.txt
python3 tools/cleanup-legacy-autotools.py
python3 tools/cleanup-legacy-autotools.py --apply
python3 tools/cleanup-legacy-autotools.py
```

The preview lists each verified legacy output with its provenance reason and
separately lists preserved or ambiguous paths. Verification checks file
contents and types against the retired build rules, rather than deleting by
name alone. `--apply` removes only verified files and removes directories only
when the cleanup has emptied them; it does not touch tracked files, ignored
files, Meson `build/` profiles, other worktrees, Beads data, package artifacts,
or ambiguous files. Review anything left under "preserved or requires review"
manually, and leave user work alone. Gitignored backups such as `po/*.po~` are
outside the scan and should be reviewed separately if desired.

After applying, the repeated preview should report zero verified legacy
outputs, and `git status --short` should show only the tracked changes and
unrelated entries captured before cleanup. Confirm the cleaned checkout builds
from a fresh out-of-tree profile and that the smoke suite passes:

```sh
meson setup build/cleanup-check --prefix=/usr/local \
  -Dgtk-mcp=disabled --wrap-mode=nodownload
meson compile -C build/cleanup-check
meson test -C build/cleanup-check --print-errorlogs
just smoke
git status --short
```

Meson outputs stay under the gitignored `build/` directory, so the final
`git status` should not gain new source-tree files.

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
source integrity and checksums. Full verification requires `uv` and a warm uv
cache (warm it with `tools/ci-provision-pytest.sh` or provision once online);
the extracted tree's locked pytest environment is provisioned offline into a
temporary venv outside the source, and `meson-logs/testlog.json` is preserved.
`XMMS_ARCHIVE_TEST_SELECTION=pr` keeps packaging-only archive checks free of
player tests. `SOURCE_DATE_EPOCH` pins archive timestamps.

`just package <format>` builds and gates Debian packages, the AppImage or the
strict core24 Snap under `dist/`; see [PACKAGING.md](PACKAGING.md). Packaging
workflows also run in `.github/workflows/release-linux-packages.yml`; release
policy is in [releases.md](releases.md).

## Build history

The completed migration from Autotools to Meson, its cutover record, and its
rollback procedure are kept as historical records in
[BUILD-MIGRATION.md](BUILD-MIGRATION.md) and
[ADR 0011](adr/0011-meson-and-ninja.md).
