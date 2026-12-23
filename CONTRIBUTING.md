# Developing XMMS Classic

Bug reports, feature requests, and vulnerability reports go to the
[issue tracker](https://github.com/xmms-classic/xmms-classic/issues), and pull
requests are welcome. Security reports are public like any other issue;
[SECURITY.md](SECURITY.md) lists what a vulnerability report should contain.

This guide is the reference for building, testing and changing XMMS Classic.

Changes should keep the classic XMMS experience intact while improving
compatibility, reliability, security, or maintainability on current systems.

## Before you start

- Keep changes focused; avoid mixing formatting, refactoring, and behavior
  changes.
- If you maintain a fork, establish an issue and review process appropriate for
  it.

## Build and test

Install a C toolchain, `pkg-config`, GTK4/GLib2 development packages, and zlib.
ALSA, OpenGL, Vorbis, and MikMod development packages enable their respective
plugins. See the [README](README.md#requirements) for details.

```sh
./configure
make -j"$(nproc)"
make check
```

`make check` runs the regression tests. The file-browser tests require an X11
display; in a headless environment, run them through Xvfb:

```sh
xvfb-run --auto-servernum make check
```

Build-tree vis host plugin tests run with `XMMS_DATA_DIR` unset and resolve
assets from `vis/plugins/<name>/assets/`; set `XMMS_DATA_DIR` explicitly only
for missing/corrupt fallback checks.

Git hooks in `.beads/hooks` rebuild the in-tree build after `git merge`,
`git pull`, rebases and branch switches, so `./xmms/xmms-classic` uses the current
sources instead of objects and plugins from before the merge. If the rebuild
fails, fix the errors before launching the player. Set
`XMMS_SKIP_BUILD_HOOK=1` when you do not want that rebuild. If the hooks stop
running after moving or renaming the checkout, run
`git config core.hooksPath .beads/hooks`.

On Ubuntu 24.04 or a compatible Debian build environment, build the runtime
and development packages with:

```sh
make deb
```

This creates `deb-artifacts/*.deb`, runs the package test suite, and checks the
packaged MP3 plugin linkage. It never installs dependencies or elevates
privileges; required build dependencies must already be installed.

If a change affects UI or audio behavior, also describe the manual runtime
testing performed in the pull request.

On a host with `snapcraft` (and podman or docker when the host Ubuntu release
differs from the core24 build base), pack and gate the strict snap with:

```sh
make snap
make check-snap
```

The recipe lives in `snap/snapcraft.yaml`. On Ubuntu 24.04 (or inside an
`ubuntu:24.04` container via podman or docker elsewhere), build and gate the
self-contained amd64 AppImage with:

```sh
make appimage
make check-appimage
```

Releasing and publishing are covered in
[docs/releases.md](docs/releases.md).

## Text encodings

Save new text as UTF-8 with LF line endings and no byte order mark. Keep `intl/locale.alias`
in Latin-1 and preserve each existing `.po` catalog's `Content-Type` charset
when translating. Use a gettext editor or select that encoding explicitly.
After editing a catalog, regenerate its `.gmo` with `msgfmt --check`, for
example `msgfmt --check -o po/lv.gmo po/lv.po`.

Install GNU gettext (`sudo apt install gettext`) and run
`python3 tools/check-encodings.py` from the repository root. CI rejects
invalid bytes, unexpected control characters and catalog text that fails
to round-trip through its declared charset. The script lists the 19 legacy
catalogs and permits UTF-8 migration. It also runs `xgettext` on the source
list and compares each compiled catalog with the committed `.gmo` after
converting both to sorted UTF-8 text.

Warnings about possible misdecoded UTF-8 call for human review. They do
not block a merge because the same character sequences can be intentional.

## C static analysis

Install Cppcheck, then run the regression gate:

```sh
sudo apt-get install cppcheck
make lint
```

The gate targets the Cppcheck packaged with Ubuntu 24.04. It analyzes
maintained C sources and headers while excluding generated `intl/`
sources. It enables defect-oriented warning, performance, and portability
checks rather than style-only diagnostics.

Fix new findings whenever practical. If a finding is confirmed as existing,
intentional, or a false positive, add only a narrow
`diagnostic-id:path:line` entry to the suppression baseline at
`tools/cppcheck-suppressions.txt`, explain it in the pull request, and rerun
`make lint`. Do not add project-wide diagnostic suppressions or refresh the
baseline merely to silence the gate. Baseline changes must receive the same review
as source changes.

Changes that only touch documentation and other non-build metadata skip the
full configure, build, test, offline archive verification, and Debian
package steps; proofread the diff instead. The skip set covers `docs/**`,
top-level prose (`README.md`, `CHANGELOG.md`, `CONTRIBUTING.md`,
`CONTRIBUTORS.md`, `CODE_OF_CONDUCT.md`, `SECURITY.md`, `COPYING`,
`ABOUT-NLS`), editor/VCS
metadata (`.gitignore`, `.gitattributes`, `.editorconfig`), and GitHub
issue/PR templates under `.github/`; workflow YAML is not part of this set.
Any other path keeps the full suite.

## Local dual-agent review

Maintainers using Pi can run the project-local dual-blind review gate before a
pull request. Start Pi from a trusted checkout; Pi installs the exact package
version declared in `.pi/settings.json` into the ignored `.pi/npm/` cache.
Review the package source before approving a new version.

After `audit-code` passes, invoke:

```text
/dual-review
```

Pi asks for explicit approval before running the repository-controlled
`xmms-reviewer-a` and `xmms-reviewer-b` roles. The prompt starts both isolated
reviewers in parallel with identical briefs and passes only when both report
zero must-fix findings and scores of at least 94. Do not enable unconfirmed
project agents or commit package caches, credentials, sessions, or reports.

The static wiring contract runs through `make check`. Model-backed review stays
local and interactive; model credentials never leave the machine.

## Project conventions

- Follow the style of the surrounding C code; do not reformat unrelated lines.
- Add a regression test for bug fixes when practical.
- Treat compiler and Cppcheck warnings as defects. Do not silence a diagnostic
  without explaining why it is safe.
- Add user-visible changes to the `Unreleased` section of
  [`CHANGELOG.md`](CHANGELOG.md).
- Update documentation in the same pull request as the behavior it describes.
- After editing the application artwork in `xmms/app-icon.png`, run
  `tools/generate-app-icon.py` (requires Pillow) and commit the regenerated
  icons together with it.
- Use focused commit messages such as `fix: restore playback after ALSA seek`.

## Third-party plugin sources

`Input/ffaudio/third_party/audacious/ffaudio-core.c` and
`Input/ffaudio/third_party/audacious/ffaudio-stdinc.h` are unmodified copies
from the Audacious Plugins 3.2.4 release
([`src/ffaudio/` at revision 89f8f50](https://github.com/audacious-media-player/audacious-plugins/tree/89f8f505de72c0797879720e9c810459a923c0c4/src/ffaudio),
[release archive](https://distfiles.audacious-media-player.org/audacious-plugins-3.2.4.tar.bz2)).

- `ffaudio-core.c`: Copyright © 2009 William Pitcock and Matti Hämäläinen;
  Copyright © 2011 John Lindgren. GPL-2.0-or-later.
- `ffaudio-stdinc.h`: Copyright © 2009 William Pitcock. GPL-2.0-or-later.

The Audacious VFS adapter (`ffaudio-io.c`, GPL-2.0-only OR GPL-3.0-only), the
upstream `Makefile` and `TODO`, and Debian `ffaudio.diff` are not imported.
Archive and file checksums, exclusions and later changes are recorded in
[`docs/ffaudio-migration.md`](docs/ffaudio-migration.md).

## Autotools files

This repository ships generated Autotools files so users can build directly
from a checkout without bootstrapping old macro dependencies. The build system
predates current Autoconf and Automake releases and cannot yet be regenerated
unchanged by a modern `autoreconf`.

When modifying build metadata:

- update the authoritative `.am` or `.in` source;
- update its shipped generated counterpart in the same pull request; and
- verify both a clean `./configure && make` build and `just dist`.

Do not run `autoreconf --force --install` and commit its broad generated diff
unless the pull request is specifically migrating the Autotools stack.

## Releases

Merges to `main` are not automatically published. Maintainers collect changes,
build manually tested candidates from short-lived `release/*` branches, and
publish official releases from annotated version tags. See the
[release process](docs/releases.md) for the complete checklist.

## Pull requests

A pull request should explain:

- what problem it solves;
- why the chosen approach fits this preservation-focused fork;
- how it was tested; and
- any compatibility or packaging impact.

By contributing, you agree that your contribution is provided under the
project's [GPL-2.0-or-later license](COPYING).
