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

Install a C toolchain, Meson ≥ 1.3.2, Ninja, `pkg-config`, GTK4/GLib2
development packages, zlib, and the FFmpeg development libraries required by
ffaudio. ALSA, OpenGL, the Vorbis comment editor, and MikMod development
packages enable their respective features. Running the Python scenarios also
needs `uv`; uv and pytest are test-only tools, not build or runtime
dependencies. See the [README](README.md#requirements) for details.

```sh
just build
just test test-xentry        # focused native test while iterating
just test test-pytest-cli-cases  # focused Python scenario
just smoke                   # routine local smoke suite
just preflight               # final-revision check before a player PR
```

Without Just, configure and build a Meson profile directly:

```sh
meson setup build/debug --buildtype=debug -Dgtk-mcp=disabled
meson compile -C build/debug
meson test -C build/debug test-xentry --print-errorlogs
meson test -C build/debug --print-errorlogs
```

`just test` / `meson test` runs the regression tests; focused `just test <name>`
builds the selected test's non-default targets on demand before running the
bounded `--no-rebuild` command. Default builds contain only the player and
runtime plugins, so use `sh tools/ensure-test-artifacts.sh build/debug <name>`
(or a Just recipe) before a hand-run `meson test --no-rebuild`. GUI tests start
their own Xvfb display; the file-browser tests need an X11 display and are
skipped with an explanation when Xvfb is unavailable.

Python scenarios live in `tests/pytest/` and run through the locked uv
environment (`pyproject.toml`, `uv.lock`). Provision it with
`tools/provision-pytest-env.sh` (first run may download; later
`tools/provision-pytest-env.sh --offline` runs use the warm cache, and
`--check` validates). `just test <name>` requires the provisioned `.venv` and
fails with the provision command when it is missing; never call a global
`pytest` or edit `uv.lock` by hand (use
`uv lock` after changing dependencies). See
[docs/TESTING.md](docs/TESTING.md) for the pytest layout, fixtures, case paths,
inventory entry and failure diagnostics, and
[docs/test-classification.md](docs/test-classification.md) for which tests are
native or pytest scenarios and how to replace a native test.

Build-tree vis host plugin tests run with `XMMS_DATA_DIR` unset and resolve
assets from `vis/plugins/<name>/assets/`; set `XMMS_DATA_DIR` explicitly only
for missing/corrupt fallback checks.

Git hooks in `.beads/hooks` do not rebuild the tree. After a checkout, merge
or rebase, `just run` and `just build` are the bounded freshness gates; a
direct `build/debug/xmms/xmms-classic` launch may use stale objects. If the
hooks stop running after moving or renaming the checkout, run
`git config core.hooksPath .beads/hooks`.

On Ubuntu 24.04 or a compatible Debian build environment, build the runtime
and development packages with:

```sh
just package deb
```

This creates `dist/deb/*.deb`, runs the package test suite, and checks the
packaged MP3 plugin linkage. It never installs dependencies or elevates
privileges; required build dependencies must already be installed.

If a change affects UI or audio behavior, also describe the manual runtime
testing performed in the pull request.

On a host with `snapcraft` (and podman or docker when the host Ubuntu release
differs from the core24 build base), pack and gate the strict snap with:

```sh
just package snap
```

The recipe lives in `snap/snapcraft.yaml` and builds with Meson. On Ubuntu
24.04 (or inside an `ubuntu:24.04` container via podman or docker elsewhere),
build and gate the self-contained amd64 AppImage with:

```sh
just package appimage
```

Releasing and publishing are covered in
[docs/releases.md](docs/releases.md).

## Text encodings

Save new text as UTF-8 with LF line endings and no byte order mark. Preserve
each existing `.po` catalog's `Content-Type` charset when translating. Use a
gettext editor or select that encoding explicitly.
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
just lint
```

The gate targets the Cppcheck packaged with Ubuntu 24.04 (2.13.0). It analyzes
maintained C sources and headers. It enables defect-oriented warning,
performance, and portability checks rather than style-only diagnostics. A
newer host Cppcheck can pass where the pinned gate fails, so run
`just pinned lint` with Podman before pushing C changes and follow the pinned
configuration steps in [docs/BUILDING.md](docs/BUILDING.md) when the image is
not local.

Fix new findings whenever practical. If a finding is confirmed as existing,
intentional, or a false positive, add only a narrow
`diagnostic-id:path:line` entry to the suppression baseline at
`tools/cppcheck-suppressions.txt`, explain it in the pull request, and rerun
`just lint` and `just pinned lint`. Do not add project-wide diagnostic
suppressions or refresh the baseline merely to silence the gate. The runner
rejects suppressions for missing files or lines, and the pinned profile rejects
stale entries that no longer match an active diagnostic. Baseline changes must
receive the same review as source changes.

Changes that only touch documentation, agent instructions, or OpenCode
tooling skip the player configure, build, test, offline archive verification,
and release-gate steps. The fast-path set is `docs/**`, `site/**`, `*.md`,
`.agents/**`, `.opencode/**`, and `tools/opencode/**`; workflow YAML,
`.beads/hooks`, and release or build tooling keep the full suite. Docs changes
need proofreading and the encoding guard; agent-tooling changes also run their
standalone tests. `just checks-for-diff` reports the scope and matching local
checks.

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

The static wiring contract runs through the Meson test suite (`just test`). Model-backed review stays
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

## Build files

The build is defined by Meson: the top-level `meson.build` and
`meson_options.txt`, with component-owned `meson.build` files beside the
sources they build. There are no checked-in generated Makefiles or Autotools
inputs. Existing checkouts with leftover in-tree Autotools outputs can use the
one-time preview and cleanup procedure in
[docs/BUILDING.md](docs/BUILDING.md#upgrading-an-existing-checkout).

When modifying build metadata:

- update the owning `meson.build` or `meson_options.txt` file;
- keep the test registration and `tests/expected-inventory.json` in sync;
- update `docs/BUILDING.md`, `docs/TESTING.md`, and other active docs for any
  workflow or option change; and
- verify a clean direct `meson setup`/`meson compile`/`meson test`/`meson
  install` cycle and the Just workflows (`just check`, `just ci`).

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
