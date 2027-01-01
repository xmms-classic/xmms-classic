# Packaging

The maintained Linux package formats are Debian packages, the portable amd64
AppImage, and the strict core24 Snap. This page describes the shared packaging
commands, tool checks, artifact layout, and staged-package smoke checks. The
Debian, AppImage, and Snap recipes all build from the Meson source tree and are
wired into the shared Just commands. Build prerequisites and options are in
[BUILDING.md](BUILDING.md), tests in [TESTING.md](TESTING.md), and the release
and publishing process in [releases.md](releases.md). Installed packages carry
no `uv`, `pytest`, worktree environment or test fixtures; those are test-only
tools, not runtime dependencies.

## Commands

| Command | Purpose |
| --- | --- |
| `just package <format>` | Shared entry point for `deb`, `appimage`, `snap`, or `all`. It creates the ignored `dist/` layout, checks the format's required tools, then runs the format recipe. The `deb` recipe creates a source archive, builds the runtime and development packages, verifies their installed contents and SDK, and writes `dist/deb/*.deb`. All format recipes write their artifacts, checksums, and reports under this layout. |
| `just package-check <format>` | Report missing tools for one format or `all`, with Ubuntu install suggestions. It never installs or modifies anything. |
| `just package-clean [format]` | Remove generated artifacts for one format or `all` (the default). It deletes only known artifact, checksum, and report names and preserves unrelated files. |

`tools/package.sh` implements these commands; `XMMS_PACKAGE_ROOT` overrides the
project root for isolated tests.

## Debian packages

`tools/build-deb.sh` builds the `xmms-classic` runtime package and the
`xmms-classic-dev` development package from a source archive. On Ubuntu 24.04
amd64 it builds directly. On other hosts it runs in the digest-pinned
`ci-noble` Ubuntu 24.04 amd64 image through `podman` or `docker`; override the
image with `XMMS_DEB_IMAGE`, and set `XMMS_DEB_IN_CONTAINER=1` when the caller
is already inside that environment. If a pinned image predates Meson, Ninja or
the FFmpeg development packages, the local recipe derives and caches a local
image with those build dependencies before the offline container run.

`packaging/debian/rules` configures with Meson (`--buildtype=plain`,
`--wrap-mode=nodownload`, `-Dgtk-mcp=disabled`, `-Dffaudio=enabled`; standard
builds require FFmpeg by default) so Debian's compiler flags and multiarch
library paths apply. The package links the distribution FFmpeg shared libraries from
`libavformat`, `libavcodec`, `libavutil` and `libswresample` (declared in
`Build-Depends`, recorded in the runtime `Depends` through `dpkg-shlibdeps`);
the player and CoverViewerXP still do not link FFmpeg directly. Debian builds
declare and check `glib-networking` so the full `dh_auto_test` run has the GIO
TLS backend required by the loopback HTTPS tests instead of failing with
`GDummyTlsBackend`. `dh_auto_test` runs `meson test -C build`; when checks are
enabled (without `DEB_BUILD_OPTIONS=nocheck`), the full suite includes the
pytest scenarios and needs `uv` with a provisioned or warm environment, as in
[TESTING.md](TESTING.md#python-tests-with-uv-and-pytest). The package build keeps the Debian multiarch library paths
(`/usr/lib/x86_64-linux-gnu` on amd64), runs `lintian`, and checks the package
payload with `dpkg-deb -c`. It
installs both packages into an isolated `dpkg` root, runs
`tools/package-smoke.sh` checks for playback, discovery, helpers, `cvr-default`,
`ffaudio`, `eq` and `legacy-plugin` headless under `xvfb-run` with a
file-backed ALSA output and null slave, builds a small external plugin against
the installed headers,
`xmms-config`, `xmms-classic.pc`, and `libxmms`, then verifies removal while
preserving an unrelated file.

## Artifact layout

Generated package outputs live under ignored `dist/` subdirectories:

```text
dist/
  deb/
  appimage/
  snap/
  checksums/
  reports/
```

Format directories hold the built packages: `xmms-classic_*.deb` and
`xmms-classic-dev_*.deb`, `xmms-classic_*.AppImage`, and
`xmms-classic_*.snap`. Checksums live in `dist/checksums/` using `SHA256SUMS`,
`*-SHA256SUMS`, or `*.sha256`; reports live in `dist/reports/` using
`*-smoke.log` or `*-report.txt`/`*-report.json`. Cleanup removes those managed
patterns only, so a local note or another unrelated file in `dist/` survives
`just package-clean`.

`just package appimage` creates a clean source archive, builds the portable
AppImage with `-Dportable=true -Dffaudio=enabled` into
`dist/appimage/`, writes `dist/checksums/appimage-SHA256SUMS`, runs
`tools/check-appimage.sh` against the artifact, and saves the checker output in
`dist/reports/appimage-report.txt`. The build image installs the Ubuntu 24.04
FFmpeg development libraries and the AppImage bundles the resulting
distribution shared libraries (`libavformat.so.60`, `libavcodec.so.60`,
`libavutil.so.58` and `libswresample.so.4`) plus their runtime dependencies.
It stages the project copyright and the distro copyright notices for the
bundled packages under `usr/share/doc/`.
AppRun keeps explicit `XMMS_PLUGIN_DIR`, `XMMS_DATA_DIR`, and `XMMS_LOCALE_DIR`
overrides and relocates the ALSA configuration when the image path contains
spaces. The build runs on Ubuntu 24.04 or inside an Ubuntu 24.04 podman or
docker container elsewhere.

`just package snap` builds the strict core24 Snap into `dist/snap/` with
`tools/build-snap.sh`, writes `dist/checksums/snap-SHA256SUMS`, runs
`tools/check-snap.sh` against the artifact, and saves the checker output in
`dist/reports/snap-report.txt`. `tools/check-snap.sh` defaults to
`dist/snap/`. The Snap recipe configures a staged `/usr` portable Meson build
(`--libdir=lib -Dportable=true -Dffaudio=enabled`), stages the
Ubuntu 24.04 `libavformat60`, `libavcodec60`, `libavutil58` and
`libswresample4` shared-library packages plus `libogg0` and `libvorbis0a`
for the Vorbis comment editor (not `libvorbisfile3`), stages the project and
staged-package copyright notices under `usr/share/doc/`, and installs directly
into `$CRAFT_PART_INSTALL`, with no compiled snap mount prefix. The checker verifies
the squashfs metadata, strict confinement, plugins, staged FFmpeg libraries,
assets, helpers, portable paths, playback, equalizer and legacy-plugin smoke
checks, and staged removal; it cleans its temporary extraction. Installing and
removing the snap itself requires root and remains a user-run sideload check.

## Real audio hardware validation

The opt-in `just test-audio-hardware` command validates packaged release
artifacts on real audio hardware. It exercises the packaged DEB, AppImage and
Snap launchers against direct ALSA and PipeWire-backed ALSA devices, records
device/backend versions and unavailable checks, and writes a sanitized report
under `dist/reports/`. Live station metadata and cancellation checks stay
separately opt-in with an explicit URL via `just test-radio-live`. The command
is never part of CI and never plays sound automatically. See
[audio-hardware-validation.md](audio-hardware-validation.md).

## Tool checks

| Format | Required commands |
| --- | --- |
| `deb` | `cc`, `dpkg`, `dpkg-architecture`, `dpkg-buildpackage`, `dpkg-deb`, `dpkg-query`, `ldd`, `lintian`, `meson`, `ninja`, `pkg-config`, `python3`, `readelf`, `tar`, `timeout`, `unzip`, `xvfb-run`; `podman` or `docker` outside Ubuntu 24.04 amd64 unless `XMMS_DEB_IN_CONTAINER=1` |
| `appimage` | `file`, `ldd`, `meson`, `ninja`, `pkg-config`, `python3`, `readelf`, `sha256sum`, `tar`, `unzip`; `curl` or `wget` unless `APPIMAGETOOL` is set; `podman` or `docker` outside Ubuntu 24.04 unless `XMMS_APPIMAGE_IN_CONTAINER=1`; `xvfb-run` unless `DISPLAY` is set |
| `snap` | `snapcraft`, `python3`, `readelf`, `sha256sum`, `unsquashfs`, `unzip`, `xvfb-run` |

Missing tools are reported together with apt or Snap install commands, and the
command exits nonzero without installing anything.

## Registry authentication

Containerized DEB and snap builds run their recipes inside `podman` or `docker`
images that are pulled or built on demand. The containerized DEB build (and
`just pinned`) pull the digest-pinned `ci-noble` image from GHCR, and that
package is private, so a host that builds DEBs through the container must log
in before the first pull:

```sh
gh auth token | podman login ghcr.io -u <github-user> --password-stdin
```

Replace `<github-user>` with your GitHub username (`gh api user --jq .login`
prints it). `just package-check deb` reports the authentication state. A locally
present image needs no login, stored credentials are reported with the login
user, and a missing pull credential prints the login command above instead of
leaving the build to fail with an obscure `unauthorized` error.
Containerized snap builds need no GHCR login. The snap fallback image is built
locally from the public `ubuntu:24.04` base, as is the AppImage builder image.

## Staged-package smoke checks

`tools/package-smoke.sh` shares the checks used by package verification against
a staged or extracted package root:

```sh
tools/package-smoke.sh --version "$VERSION" STAGE
tools/package-smoke.sh --checks playback,discovery,helpers,skin,cvr-default,ffaudio,eq,legacy-plugin STAGE
tools/package-smoke.sh removal --keep PATH STAGE -- COMMAND [ARG...]
```

The script auto-detects `STAGE/AppRun`, `STAGE/bin/xmms-launcher`, or
`STAGE/usr/bin/xmms-classic` unless `--launcher` names another launcher. It runs
with isolated `HOME`, `TMPDIR`, `XDG_RUNTIME_DIR`, and `XMMS_USER_DIR`, and
points `XMMS_PLUGIN_DIR`, `XMMS_DATA_DIR`, and `XMMS_LOCALE_DIR` at the staged
paths when present. GUI checks prefer `xvfb-run -a` over an ambient display.

- `playback` generates a small non-silent WAV fixture and starts the staged
  launcher with it on a fresh `xvfb-run -a` display and a file-backed ALSA
  default output with a null slave, for a bounded window. It never uses the
  caller's display or sound card. The launcher must stay alive for that window
  and write non-empty decoded PCM to the capture file. Set
  `XMMS_SMOKE_PLAYBACK_SECS` to change the default two-second window.
- `discovery` checks the staged `libxmms.so.1`, plugin categories (including
  `Input/libffaudio.so` and `General/libcoverviewerxp.so`), CoverViewerXP data (`empty_cover.jpg`,
  `lyrics_yes.png`, and `lyrics_no.png`), and translation catalog layout.
- `cvr-default` launches the staged package with an isolated user directory on
  a headless display and checks that a fresh launch enables CoverViewerXP and
  saves `window_width=275` and `window_height=232` skin units, an existing
  config without the migration marker enables it once, and a later launch
  after disabling it keeps it disabled. It asserts saved `enabled_gplugins`
  and `coverviewerxp_default_applied=TRUE` in the config file and checks that
  a CoverViewerXP X11 window title exists when `xwininfo` is installed. It
  does not check window positions or seams.
- `ffaudio` checks the staged `Input/libffaudio.so` retains both
  `get_iplugin_info` and `get_iplugin_eq_db_v1` exports, the retired
  `Input/libaac.so`, `Input/libwav.so`, `Input/libmpg123.so` and
  `Input/libvorbis.so` plugins are absent, `libffaudio.so` links all four
  FFmpeg shared libraries, and its dynamic dependencies resolve in the stage
  environment.
- `eq` runs the staged launcher offline against a generated WAV fixture with
  `equalizer_active=FALSE` (bypassed) and `equalizer_active=TRUE` with a
  nonzero preamp and bands (`equalizer_gain_format=db-v1`). Each mode gets a
  separate `XMMS_USER_DIR`, `XDG_CONFIG_HOME`, and Snap profile tree and its
  own PCM capture; playback must stay alive, write decoded PCM, and produce
  different bypassed and enabled output.
- `legacy-plugin` extracts the preserved `docs/inventory/legacy-plugin/`
  `libtonegen.so` into a temporary plugin tree, verifies its
  `get_iplugin_info` export, and launches the staged player with `tone://440`
  against a file-backed ALSA output so the legacy input plugin must initialize
  and write decoded tone PCM beside the current modules.
- `helpers` checks `xmms-classic --version`, `wmxmms --version`, the
  `xmms-prefs` and `xmms-vis` help exits, and `xmms-config --version` when that
  development helper is present.
- `skin` writes a minimal `.wsz` archive, configures the staged launcher to
  load it, and checks that the staged unzip extracted the archive and the skin
  loader read its bitmap. The staged `unzip` is checked directly when present.
  Set `XMMS_SMOKE_SKIN_SECS` to change the default two-second skin window.
- `removal` snapshots the staged files, runs `COMMAND` with
  `XMMS_SMOKE_STAGE` set to the stage root, and verifies the snapshot files are
  gone while the path passed to `--keep` survives.

The Debian package build uses the playback, discovery, helper, default
CoverViewerXP (`cvr-default`), `ffaudio`, `eq`, `legacy-plugin`, and removal
checks against its isolated installation. The AppImage checker extracts the
artifact into a relocated path with spaces, runs these smoke checks, and
verifies through `/proc` maps that the relocated `AppRun`, the portable binary
and the FFmpeg shared libraries load from the AppImage rather than the host.
The Snap checker extracts the packed squashfs, rewrites its staged caches and
drops staged glibc only in the throwaway extraction, runs the smoke checks
(including `cvr-default`, `eq`, and `legacy-plugin` when `xvfb-run` is
available) under `xvfb-run` with the host display unset, and verifies staged
removal. The smoke helper prints `ok -`/`not ok -` lines and exits nonzero on
failures. The Snap launcher defaults `ALSA_CONFIG_PATH`, `XMMS_USER_DIR`, and
`XDG_CONFIG_HOME` to its confined paths but preserves caller overrides, so the
staged smoke checks keep their isolated profile and PCM capture instead of
sharing Snap state. `tools/verify-staged-radio.py` likewise requires loopback
stations to return decoded non-empty PCM through its file-backed ALSA output,
not only request count and process survival.

## ffaudio package audit

`tools/package-audit.py` inspects the actual built or staged payload and writes
a JSON report to `dist/reports/<format>-report.json` from `just package`.
It records the staged `Input/libffaudio.so` exports and checks that the
retired `Input/libaac.so`, `Input/libwav.so`, `Input/libmpg123.so` and
`Input/libvorbis.so` are absent, along with the four direct FFmpeg
shared-library dependencies, the embedded Ubuntu package note versions,
installed size and artifact size, runtime package `Depends` for DEBs,
compressed Snap size, actual demuxer and decoder availability loaded through
the staged `libavformat`/`libavcodec` (not inferred from the source policy),
and the license, source and update obligations for the project, the imported
Audacious ffaudio core, GPL-2.0-or-later FFmpeg shared libraries and the
bundled runtime packages. The audit resolves license files from the staged or
extracted root by default; `--copyright-root` explicitly overrides that for
special audits. It requires the staged `usr/share/doc/xmms-classic/copyright`
notice and a staged copyright file for each bundled package with staged
metadata, and requires every linked FFmpeg SONAME (`libavcodec`,
`libavformat`, `libavutil`, `libswresample`) to resolve to an inspected
library. Additional FFmpeg libraries resolved transitively through those
direct dependencies are inspected too.
Unresolved or unavailable dependencies stay in the JSON report and fail the
audit, as do incomplete discovery, license gaps, missing staged notices,
a missing or unparseable embedded FFmpeg configure configuration in
any resolved FFmpeg library, or an FFmpeg build with `--enable-nonfree`
anywhere in that full configure configuration regardless of option order. It
never reports a pass with a null codec matrix: an unresolved codec probe fails
the audit, or with `--allow-unavailable-codec-probe` records a top-level
`partial` status with the reason and exits nonzero; incomplete dependency or
configuration evidence still fails rather than becoming partial or passed. `just package deb` runs the DEB audit in the
matching Ubuntu 24.04 amd64 environment (and fails with an actionable message
when that environment is unavailable) rather than allowing an unavailable
host probe.

Package updates follow the artifact channel: DEBs update through the
Ubuntu/Debian repository and FFmpeg receives distro security updates as a
shared library dependency; the AppImage is replaced from a new GitHub Release
and rebuilt against Ubuntu 24.04 FFmpeg packages; the strict snap refreshes
through the Snap Store channel with a new revision staging Ubuntu 24.04
libraries. The source obligations stay GPL-2.0-or-later for XMMS Classic,
GPL-2.0-or-later for the unmodified Audacious `ffaudio-core.c`/header, and
GPL-2.0-or-later for the Ubuntu/Debian FFmpeg libraries (upstream LGPL-2.1+
parts included). `tests/test-package-ffaudio.sh` pins the recipe surfaces,
smoke checks and audit behavior with a synthetic stage; the measured package
evidence lives in `docs/measurements/2026-12-31-ffaudio-packages.md`.

## Pre-tag rehearsal and recipe contracts

The release workflow is not the first place the package recipes run. The
"Package rehearsal" workflow
([`.github/workflows/package-rehearsal.yml`](../.github/workflows/package-rehearsal.yml))
builds and checks the DEBs, the AppImage, and the snap with the same
`tools/build-*.sh` and `tools/check-*.sh` commands whenever a pull request
changes a packaging surface and on every push to a `release/*` branch. It is
non-publishing: no tag, no release, no uploads. `gh workflow run
package-rehearsal.yml --ref <ref>` runs the same rehearsal as a dry run on
any ref.

`tests/test-package-gate.sh` pins the recipe contracts in the `packaging`
test suite: required build dependencies (`libxtst-dev`, `build-essential`)
on every recipe surface, the snap `override-build` working directory,
source-date handling in the DEB path, and the rehearsal's non-publishing
wiring. Run it with:

```sh
just test test-package-gate
```

The release process treats a green package rehearsal as a gate before
tagging; see [releases.md](releases.md).

## User configuration directories

Player settings live in `config` inside the XMMS user directory:

- `.deb` packages and the AppImage use `~/.xmms/config` (`$HOME/.xmms/config`).
- The Snap sets `XMMS_USER_DIR` to `$SNAP_USER_COMMON/.xmms`, so settings live
  at `~/snap/xmms-classic/common/.xmms/config` for a normally installed snap
  and survive snap refreshes. `XMMS_USER_DIR` also overrides the directory for
  custom runs.

All three formats apply the same default CoverViewerXP policy in the core:
fresh configs enable `libcoverviewerxp.so` and open it in the Default window
layout; existing configs without `coverviewerxp_default_applied=TRUE` in
`[coverviewerxp]` enable it once on the next launch. Closing the plugin or
disabling it under General Plugins saves a state that later launches respect;
package scripts do not rewrite user configs.
