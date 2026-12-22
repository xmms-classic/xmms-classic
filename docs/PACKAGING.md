# Packaging

The maintained Linux package formats are Debian packages, the portable amd64
AppImage, and the strict core24 Snap. This page describes the shared packaging
commands, tool checks, artifact layout, and staged-package smoke checks. Format
recipes remain in their own changes; the existing `make deb`, `make appimage`,
`make check-appimage`, `make snap`, `make check-snap`, and `just dist` targets
stay available during the migration.

## Commands

| Command | Purpose |
| --- | --- |
| `just package <format>` | Shared entry point for `deb`, `appimage`, `snap`, or `all`. It creates the ignored `dist/` layout, checks the format's required tools, then runs the format recipe. A format whose recipe has not landed reports that it is reserved and exits nonzero. |
| `just package-check <format>` | Report missing tools for one format or `all`, with Ubuntu install suggestions. It never installs or modifies anything. |
| `just package-clean [format]` | Remove generated artifacts for one format or `all` (the default). It deletes only known artifact, checksum, and report names and preserves unrelated files. |

`tools/package.sh` implements these commands; `XMMS_PACKAGE_ROOT` overrides the
project root for isolated tests.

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

The legacy `deb-artifacts/`, `appimage-artifacts/`, and `snap-artifacts/`
directories used by the existing `make` targets remain ignored and unchanged.

## Tool checks

| Format | Required commands |
| --- | --- |
| `deb` | `dpkg-architecture`, `dpkg-buildpackage`, `dpkg-deb`, `ldd`, `lintian`, `readelf`, `tar` |
| `appimage` | `file`, `ldd`, `make`, `pkg-config`, `sha256sum`, `tar`, `unzip`; `curl` or `wget` unless `APPIMAGETOOL` is set; `podman` or `docker` outside Ubuntu 24.04 unless `XMMS_APPIMAGE_IN_CONTAINER=1` |
| `snap` | `snapcraft`, `unsquashfs` |

Missing tools are reported together with apt or Snap install commands, and the
command exits nonzero without installing anything.

## Staged-package smoke checks

`tools/package-smoke.sh` shares the checks used by package verification against
a staged or extracted package root:

```sh
tools/package-smoke.sh --version "$VERSION" STAGE
tools/package-smoke.sh --checks playback,discovery,helpers STAGE
tools/package-smoke.sh removal --keep PATH STAGE -- COMMAND [ARG...]
```

The script auto-detects `STAGE/AppRun`, `STAGE/bin/xmms-launcher`, or
`STAGE/usr/bin/xmms-classic` unless `--launcher` names another launcher. It runs
with isolated `HOME`, `TMPDIR`, `XDG_RUNTIME_DIR`, and `XMMS_USER_DIR`, and
points `XMMS_PLUGIN_DIR`, `XMMS_DATA_DIR`, and `XMMS_LOCALE_DIR` at the staged
paths when present.

- `playback` generates a small WAV fixture and starts the staged launcher with
  it, under `DISPLAY` or `xvfb-run`, for a bounded window. The launcher must
  stay alive for that window. Set `XMMS_SMOKE_PLAYBACK_SECS` to change the
  default two-second window.
- `discovery` checks the staged `libxmms.so.1`, plugin categories, CoverViewerXP
  data, and translation catalog layout.
- `helpers` checks `xmms-classic --version`, `wmxmms --version`, the
  `xmms-prefs` and `xmms-vis` help exits, and `xmms-config --version` when that
  development helper is present.
- `removal` snapshots the staged files, runs `COMMAND` with
  `XMMS_SMOKE_STAGE` set to the stage root, and verifies the snapshot files are
  gone while the path passed to `--keep` survives.

The smoke helper prints `ok -`/`not ok -` lines and exits nonzero on failures.
