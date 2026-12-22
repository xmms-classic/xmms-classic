# ADR 0008: Snap Store distribution is a strict core24 build

Status: accepted
Date: 2026-12-15
Decides: `xmms-classic` publishes to the Snap Store as a strict-confined,
amd64-only core24 snap built from source inside snapcraft, with staged
portable paths, a launcher exporting runtime data paths, and an edge-first
manual publishing workflow
Relates to: `docs/releases.md`, `.github/workflows/release-linux-packages.yml`,
`.github/workflows/snap-publish.yml`, bd xmms-classic-kp0

## Context

The `xmms-classic` name is registered on the Snap Store, and the sibling
`exoshelf` project has already settled the publishing shape: the release
workflow builds and gates the `.snap` and attaches it to the GitHub Release,
while a manually dispatched `Snap Store publish` workflow uploads it with a
snap-scoped `SNAPCRAFT_STORE_CREDENTIALS` secret and confirms the chosen
channel serves the release version. The default channel is `latest/edge`.

XMMS Classic differs from the Electron app in two ways that shape the recipe.
The player is a native Autotools C project, so snapcraft can build it from
source against core24's GTK 4 toolchain instead of wrapping a prebuilt
archive. Under strict confinement `/usr` is the base snap's read-only tree,
not `$SNAP/usr`, so the recipe opts into the portable resource mode that
resolves plugins, assets, translations, and helpers relative to the running
executable instead of a hard-coded snap mount path.

## Decisions

### D1. Strict confinement on core24, amd64 only

The snap is hand-authored at `snap/snapcraft.yaml` with `base: core24`,
`confinement: strict`, `grade: stable`, and `platforms: amd64`. Nothing in
XMMS needs classic confinement, setuid helpers, or a browser sandbox, so
strict avoids the manual classic-confinement store review. The interface set
is `audio-playback`, `desktop`, `gsettings`, `home`, `network`,
`network-bind`, `opengl`, `optical-drive`, `removable-media`, `wayland`, and
`x11`. The snap does not request `personal-files`, so it stays on the store's
automatic review path.

### D2. Build from source with staged portable paths

Snapcraft's Autotools part configures the checked-in `configure` with
`--prefix=/usr --libdir=/usr/lib --enable-portable`, then stages the install
directly into `$CRAFT_PART_INSTALL` with `make install DESTDIR=...`. The
installed files land at `$SNAP/usr/...` without a nested prefix copy. The
portable build resolves the compiled plugin, data, locale, and helper paths
relative to the running executable and adds the relative `$ORIGIN/../lib`
rpath, so the payload works under the snap revision mount and in an
extracted check stage. The recipe strips headers, static archives, libtool
files, `xmms-config`, and the unversioned development library from the
runtime payload.

Runtime shared libraries, the Yaru GTK theme, desktop GSettings schemas, and
the fixed X bitmap fonts come from `stage-packages` resolved against Ubuntu
24.04. A separate pinned package part stages the modern Breeze cursor theme
for KDE Plasma desktops such as Kubuntu, and the launcher mirrors the host
read-only GTK 4 settings and dconf database into the snap config directory so
GTK follows the desktop cursor theme and size. `mkfontdir` and the package's
`fonts.alias` generate the metadata
`bitmapfont.c` expects, and `fonts-dejavu-core` provides a GTK font even on
hosts without system fonts. `unzip` is staged beside the player so the strict
snap can extract `.wsz` and `.zip` skins without relying on host tools. The
launcher exports `GSK_RENDERER=cairo` to avoid
the confined Vulkan popup flicker, plus `XMMS_FONT_PATH`, cursor/data/schema
paths, `GIO_MODULE_DIR`, and `FONTCONFIG_FILE` before execing
`$SNAP/usr/bin/xmms-classic`; the auxiliary
`xmms-prefs` and `xmms-vis` binaries are found next to the core executable.
It also sets `XMMS_USER_DIR` to `$SNAP_USER_COMMON/.xmms` so settings survive
snap revisions and refreshes. The application's user-state path helper honours
that override for config, playlists, skins, presets, and plugin config. The
snap keeps its state separate from the host `~/.xmms` used by the Debian and
AppImage builds because accessing hidden host directories requires the
privileged `personal-files` interface and manual store review.

Strict confinement cannot open the host's ALSA devices. The recipe stages
`libpulse0` and copies the PulseAudio ALSA PCM and control plugin modules from
the build environment, appends `pcm.!default`/`ctl.!default` `type pulse`
overrides to the staged `alsa.conf`, and points the launcher at the plugin
directory. It also exports `PULSE_SERVER` for the host
`/run/user/<uid>/pulse/native` socket allowed by `audio-playback`, so the
default ALSA output reaches the desktop's PulseAudio-compatible server.

### D3. The release workflow builds and gates; publishing is manual and edge-first

`just package snap` runs `tools/build-snap.sh` into `dist/snap`, and
`tools/check-snap.sh` defaults to that directory. The existing `make snap` and
`make check-snap` targets keep using `snap-artifacts`. `tools/build-snap.sh`
packs in host destructive mode on Ubuntu 24.04 and uses a matching container
fallback elsewhere. `tools/check-snap.sh` verifies the packed squashfs,
metadata, portable path settings, and payload entries, then runs the shared
staged-package smoke checks against the extracted snap. The release workflow's
`build-snap` job packs the snap on ubuntu-24.04, runs the same gate, and
attaches `xmms-classic_<version>_amd64.snap` to the draft GitHub Release with
its own `SNAP-SHA256SUMS`.

The Snap Store publish workflow stays separate, matching exoshelf: a
maintainer dispatches it after the release is public, with `tag` and
`channel` inputs. It verifies the release asset against `SHA256SUMS`,
uploads it through `canonical/action-publish`, and polls the store info API
until the channel serves the release version. `SNAPCRAFT_STORE_CREDENTIALS`
must be scoped with `snapcraft export-login --snaps xmms-classic --acls
package_access,package_push,package_update,package_release`. Promotion to
`beta`, `candidate`, or `stable` is a deliberate choice; the workflow
announces any non-edge channel.

### D4. Store metadata is seeded by the recipe, listing is dashboard state

The recipe carries the snap name, title, summary, description, license,
contact, source links, desktop entry, and icon. Store dashboard fields such
as screenshots and category once saved are store state and are maintained
there, not in git.

## Rejected alternatives

1. **Classic confinement.** It would require a manual store review and grant
   more authority than XMMS needs, with no sandbox or setuid requirement to
   justify it.
2. **Reuse the Debian package payload.** The Debian binaries are built for
   `/usr` and load plugins from the host path; wrapping them would require
   moving files or patching paths anyway, and would couple the snap to the
   Debian build environment instead of snapcraft's core24 build.
3. **A desktop extension such as gnome-46-2404.** XMMS only uses GTK 4
   windows and stock dialogs; the staged libraries and explicit environment
   exports keep the recipe self-contained and small in moving parts.
4. **Automatic upload from the tag release workflow.** Store uploads can fail
   on store-side state (credentials, scope, listing, channel), and a failed
   upload must not turn a successful release red. Manual dispatch is the
   deliberate publishing act.

## Consequences

- Every release tag produces one strict snap plus the Debian packages, and
  the edge publish is one manual workflow dispatch after the release.
- Users install from edge with `sudo snap install --channel=edge xmms-classic`;
  stable arrives after deliberate promotion.
- The first publish needs the store credential secret for `xmms-classic`
  (the exoshelf credential is scoped to `exoshelf` only) and `make snap`
  needs snapcraft plus, on hosts newer than 24.04, podman or docker for the
  core24 container fallback.
- The snap stores its state in `$SNAP_USER_COMMON/.xmms` and does not use
  `personal-files`, because privileged interfaces require manual Snap Store
  review. Host `~/.xmms` remains shared only by the Debian and AppImage builds.
- Sideload validation and removal remain user-run because installing a snap
  needs sudo:

  ```sh
  sudo snap install --dangerous dist/snap/xmms-classic_<version>_amd64.snap
  sudo snap remove xmms-classic
  ```

  The matching `snap-artifacts/` output from `make snap` works the same way.
  The local gate verifies the extracted payload and cleans up its temporary
  stage.
