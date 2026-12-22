# Build layout, tests, and CI

This document orients newcomers to **how XMMS Classic is built and checked**,
not how to develop plugins. For day-to-day contributor commands see
[CONTRIBUTING.md](../../CONTRIBUTING.md); for release tagging see
[docs/releases.md](../releases.md).

Primary sources:

| Area | Files |
| --- | --- |
| Top-level build | [`configure.in`](../../configure.in), [`Makefile.am`](../../Makefile.am) |
| Library | [`libxmms/`](../../libxmms) |
| Player + plugins | [`xmms/`](../../xmms), [`Input/`](../../Input), [`Output/`](../../Output), … |
| Dock app | [`wmxmms/`](../../wmxmms) |
| Tests | [`tests/`](../../tests), [`tests/Makefile`](../../tests/Makefile) |
| C lint | [`tools/run-c-lint.sh`](../../tools/run-c-lint.sh), [`tools/cppcheck-suppressions.txt`](../../tools/cppcheck-suppressions.txt) |
| Comment ratio guard | [`tools/check-comment-ratio.py`](../../tools/check-comment-ratio.py), [`.beads/hooks/pre-push`](../../.beads/hooks/pre-push) |
| Build freshness | [`tools/dev-run.sh`](../../tools/dev-run.sh), [`tools/dev-build.sh`](../../tools/dev-build.sh), [`tools/dev-scheduler.sh`](../../tools/dev-scheduler.sh), [`tools/dev-bounds.sh`](../../tools/dev-bounds.sh) |
| File length guard | [`tools/check-file-length.py`](../../tools/check-file-length.py), [`tools/file-length-baseline.txt`](../../tools/file-length-baseline.txt) |
| Packaging | [`packaging/debian/`](../../packaging/debian), [`snap/snapcraft.yaml`](../../snap/snapcraft.yaml), [`tools/build-deb.sh`](../../tools/build-deb.sh), [`tools/build-snap.sh`](../../tools/build-snap.sh), [`tools/check-snap.sh`](../../tools/check-snap.sh), [`tools/build-appimage.sh`](../../tools/build-appimage.sh), [`tools/check-appimage.sh`](../../tools/check-appimage.sh) |
| CI | [`.github/workflows/ci.yml`](../../.github/workflows/ci.yml) |
| Release tools | [`VERSION`](../../VERSION), [`tools/check-release-version.sh`](../../tools/check-release-version.sh), [`tools/prepare-release.sh`](../../tools/prepare-release.sh), `extract-release-notes.sh` |

---

## 1. Top-level shape

Autotools project (autoconf/automake + libtool for plugins):

```text
configure.in / configure     feature probes (GTK4, ALSA, Vorbis, MikMod, …)
Makefile.am                  SUBDIRS order
  intl
  libxmms                    shared library + headers
  xmms-classic               main binary (links libxmms, dlopens plugins)
  Output Input Effect General Visualization
    Output/core              shared ring, worker, effect stage, conversion helper (noinst)
  wmxmms                     dockapp binary
  vis                         vis client host runtime (xmms-vis) and shared
                              vis host plugin GL/EGL helpers (vis_plugin_gl.*,
                              vis_plugin_egl.*)
  vis/plugins                 vis host plugin sources, one directory per module stem
  vis/plugins/opengl_spectrum OpenGL Spectrum vis host plugin loaded by xmms-vis
  po                         translations
tests/                       regression suite (invoked via make check)
packaging/debian/            Debian package recipes
tools/                       deb build + release helpers
.github/workflows/           CI and release automation
```

```mermaid
flowchart TB
    CFG[./configure] --> MAKE[make]
    MAKE --> LIB[libxmms.la]
    MAKE --> BIN[xmms-classic binary]
    MAKE --> PLUG["*.so plugins<br/>Input/Output/Effect/General/Vis"]
    MAKE --> CORE["Output/core<br/>(noinst)"]
    CORE -->|"output plugins only"| PLUG
    MAKE --> DOCK[wmxmms]
    LIB --> BIN
    LIB --> DOCK
    BIN -.->|dlopen at runtime| PLUG
    MAKE --> CHK[make check]
    CHK --> T["tests/*"]
    MAKE --> DIST[make dist / just dist]
    MAKE --> DEB[make deb]
    MAKE --> SNAP[make snap / check-snap]
    MAKE --> APPIMAGE[make appimage / check-appimage]
```

### Build freshness after merges

Git changes source files without rebuilding them, and since
xmms-classic-bli.3 the Git hooks no longer rebuild either. The bounded
runners are the freshness gate: `make run` and `make build`
([`tools/dev-run.sh`](../../tools/dev-run.sh),
[`tools/dev-build.sh`](../../tools/dev-build.sh)) rebuild before they do
anything else, within the approved wall-clock bounds, and a failed or
timed-out build stops the launch. After a merge, rebase or branch switch,
a direct `./xmms/xmms-classic` launch may therefore run stale code; run
`make run` or `make build` first.

Both runners serialize writes through the per-worktree build lock and then
hold the host-wide foreground native slot from
[`tools/dev-scheduler.sh`](../../tools/dev-scheduler.sh), so parallel
worktrees share one native build (up to six jobs) and one background
container build (up to four jobs, four-CPU quota) instead of
oversubscribing the host. A direct `make` invocation bypasses the slots;
the runners are the coordinated path.

### Runtime plugin locations

| Context | Where plugins load from |
| --- | --- |
| Installed | `PLUGIN_DIR` (e.g. `.../lib/xmms/{Input,Output,…}`) |
| Uninstalled / in-tree | `BUILD_PLUGIN_DIR/.../.libs` when `PLUGIN_DIR` is not present yet |
| User override | `~/.xmms/Plugins` (and legacy subdirs) |
| Vis host plugins (installed) | `.../lib/xmms/VisClient/lib<name>_vis.so`, flat, loaded by `xmms-vis` with `--plugin` |
| Vis host plugins (build tree) | `BUILD_PLUGIN_DIR/vis/plugins/<name>/.libs/lib<name>_vis.so` |

Vis host plugin sources live in `vis/plugins/<name>/`, named in `snake_case`
after the module stem; the vis client host runtime stays in `vis/`, beside
the shared `vis_plugin_gl.*` and `vis_plugin_egl.*` sources each GL or EGL
plugin compiles into its own module. Runtime assets install under
`$(datadir)/xmms/<name>/` and resolve through `xmms_vis_plugin_asset_path()`
(`libxmms/xmms_paths.h`): explicit `XMMS_DATA_DIR/<name>/...` first, then
checked-out `vis/plugins/<name>/assets/...` when present (including VPATH
builds via the configure-time source root), then the installed data directory.
Source assets and Blender sources stay in the plugin's `assets/` and
`blender/` subdirectories. See [vis-client-abi.md](vis-client-abi.md) for the
layout and [ADR-0009](../adr/0009-vis-host-plugin-layout.md) for the decision.

See [plugin-system.md](plugin-system.md) for search order and basename shadowing.

### Important configure knobs (high level)

| Flag / probe | Effect |
| --- | --- |
| GTK4 / GLib2 | Required UI toolkit |
| ALSA | `Output/alsa` (default preference on modern Linux) |
| Vorbis / MikMod / OpenGL | Optional Input / Vis plugins |
| IPv6 | Optional code path |
| `--enable-gtk-mcp` | [gtk-mcp](https://github.com/alex-oleshkevich/gtk-mcp) debug agent (default off) |

Exact flags live in `./configure --help` and [README](../../README.md).

### gtk-mcp debug agent

`--enable-gtk-mcp` links the optional
[gtk-mcp](https://github.com/alex-oleshkevich/gtk-mcp) agent into the player,
so a coding agent can inspect and drive a running instance: read the widget
tree, check layout and CSS, click and type, and capture widget PNGs. The flag
is off by default; leave it off in release builds, because the agent can read
and change the running UI.

`configure` first looks for a `gtk-mcp-agent` pkg-config module, then for
`gtk-mcp-agent.h` and `libgtk_mcp_agent_capi` in the normal search paths.
`--with-gtk-mcp-prefix=DIR` names a prefix that has them under `include/` and
`lib/`. The upstream installer provides the broker and the shared library but
not the header, so copy that from a checkout:

```sh
curl -fsSL https://raw.githubusercontent.com/alex-oleshkevich/gtk-mcp/main/install.sh | sh

# from a gtk-mcp checkout:
install -m 644 crates/gtk-mcp-agent-capi/include/gtk-mcp-agent.h ~/.local/include/

./configure --enable-gtk-mcp --with-gtk-mcp-prefix="$HOME/.local"
make
LD_LIBRARY_PATH="$HOME/.local/lib" ./xmms/xmms-classic &
gtk-mcp apps
```

The link step does not add an rpath, so the loader must find
`libgtk_mcp_agent_capi.so`: use `LD_LIBRARY_PATH` for a `$HOME/.local`
install, or install the library where the loader looks.

With the optional Just developer commands, `just setup-mcp` configures the
isolated `build/mcp` directory and detects gtk-mcp from pkg-config,
`XMMS_GTK_MCP_PREFIX`, `$HOME/.local`, or normal search paths;
`just run-mcp` builds it through the scheduler and adds the detected library
directory to `LD_LIBRARY_PATH`. Normal Meson profiles pass
`-Dgtk-mcp=disabled` and reject a profile build directory with `HAVE_GTK_MCP`
enabled, so MCP stays out of ordinary development and release builds.

---

## 2. What each major directory produces

| Tree | Artifact | Notes |
| --- | --- | --- |
| `libxmms/` | `libxmms.so` + headers | Remote API + config/title helpers |
| `xmms/` | `xmms-classic` executable | Core UI + glue; **does not** statically link codecs |
| `Input/*`, `Output/*`, … | `lib*.so` via libtool | One plugin per subdirectory |
| `Output/core/` | `liboutputcore.la` (noinst) | Ring buffer, worker loop, timing, effect stage, and conversion helper, linked into output adapters |
| `vis/` | `xmms-vis` executable | Vis client host runtime |
| `vis/plugins/<name>/` | `VisClient/lib<name>_vis.so` | One vis host plugin per `snake_case` source directory named for its module stem; runtime assets install under `$(datadir)/xmms/<name>/` |
| `wmxmms/` | `wmxmms` executable | Socket client only |
| `po/` | `.mo` translations | gettext |
| `tests/` | test binaries + shell tests | Not installed |

Plugins export `get_*plugin_info` (see plugin-system). The main binary only
needs them at **run** time.

---

## 3. Test suite layout

Tests are orchestrated by [`tests/Makefile`](../../tests/Makefile) (`make check`
from the build tree). They are mostly **small C programs** using GLib’s
`g_test_*`, plus a few **shell** checks. Several compile a **slice** of
production `.c` files directly (not only the final binary)—useful when the
full UI would be too heavy.

```mermaid
flowchart LR
    MC[make check] --> UNIT[C g_test binaries]
    MC --> SH[shell scripts]
    UNIT --> LIBT["libxmms pieces<br/>xentry, …"]
    UNIT --> CORET["xmms pieces<br/>pluginenum, util, outputplugin, …"]
    UNIT --> OUTT["Output/core<br/>ring, pacing, convert"]
    UNIT --> PLT["plugin pieces<br/>alsa pcm/volume, mpg123, …"]
    SH --> REL[release metadata]
    SH --> PKG[packaging recipes]
    SH --> LINK[plugin linkage smoke]
```

### C / g_test style (representative)

| Test | Focus |
| --- | --- |
| `test-xentry` | `libxmms` entry word-motion / UTF-8 |
| `test-xmms-paths` | packaged path overrides and vis host plugin asset resolution (override, source tree, installed fallback) |
| `test-filebrowser` | file browser helpers in `xmms/util_filebrowser.c` |
| `test-font-load` | font fallback helpers |
| `test-popup-position` | menu/popup coordinate helpers (needs X11) |
| `test-pluginenum` | plugin scan/classify with **fixture** `.so` under `tests/test-plugins` |
| `test-outputplugin` | ALSA path discovery helpers in `outputplugin.c` |
| `test-output-core` / `test-output-pacing` / `test-output-drain` / `test-output-convert` | `Output/core` ring, prebuffer, worker pacing, drain, and format conversion |
| `test-alsa-pcm-state` / `test-alsa-volume` | ALSA output internals |
| `test-mpg123-file-duration` / `test-mpg123-stream-position` | mpg123 duration/position logic |

Fixture plugins (`fixture-input-plugin.c`, `fixture-output-plugin.c`) are tiny
shared objects built into `tests/test-plugins/.../.libs` so `pluginenum` can be
tested without the full codec stack.

### Shell tests

| Script | Focus |
| --- | --- |
| `test-intl-generated-sources.sh` | i18n/generated source consistency |
| `test-package-commands.sh` | Shared package commands, tool diagnostics, artifact cleanup, and staged smoke fixture |
| `test-package-recipes.sh` | Debian packaging expectations |
| `test-project-agent-wiring.sh` | Pinned local reviewer package, role parity, tool restrictions, and dual-review gate contract |
| `test-plugin-linkage.sh` | Built plugins link sanely |
| `test-release-tools.sh` | `VERSION` consistency, `check-release-version`, `prepare-release`, and changelog extraction |

### Running tests

```sh
./configure
make -j"$(nproc)"
make check                          # needs display for some GTK tests
xvfb-run --auto-servernum make check
```

Tests launch build-tree binaries with `XMMS_DATA_DIR` unset, so in-tree vis
host plugin asset discovery is tested by default; set `XMMS_DATA_DIR`
explicitly only for missing/corrupt fallback or alternate-data-root cases.

`just dist` (or `make dist-verify`) builds `xmms-$VERSION.tar.gz`, extracts it
without Git metadata, configures offline, compiles, runs the required tests,
verifies a staged install and uninstall, and checks `distclean` cleanup and
source integrity. Set `SOURCE_DATE_EPOCH` for reproducible archive timestamps.

### Golden-image parity baselines

`tests/test-golden-parity` gates pixel parity for the three skinned windows
(main, playlist, equalizer) at skin scales 1x/2x/3x, shaded and unshaded:
18 PNGs under `tests/baselines/`, named `<window>-<scale>-<shade>.png`.
Each capture comes from a real XMMS instance on a private Xvfb with a
default-only configuration (epic `xmms-classic-pzb` decision D5: no custom
fonts, `mainwin_use_xfont` off), read straight out of the X window with
`XGetImage`, so no resampling or colour management can touch the pixels.

The test compares every capture byte for byte against its baseline in one
test case, `/golden-parity/current-build`, which runs against `xmms/xmms-classic`
from the build tree. If that binary is absent, the test skips with a
message instead of failing; when it runs, any pixel drift fails loudly,
naming every window/scale/shade that differs and how many pixels. The
unshaded main window's idle info text is excluded because it prints the
package version.

Regenerate the baselines only when an intentional rendering change has
landed:

```sh
make -C tests test-golden-parity
tests/test-golden-parity --capture xmms/xmms-classic tests/baselines
git add tests/baselines   # review the PNG diff before committing
```

`--capture <xmms-classic-binary> <output-dir>` writes all 18 PNGs and exits
non-zero if any window cannot be captured. Re-running it against the same
build must produce byte-identical files; the comparison depends on it.
The captures are specific to the machine that takes them: playlist rows
render the default `misc-fixed` bitmap font — loaded in-process by our
own bitmap-font loader on the GTK4 build rather than through X core
fonts (see [ADR-0002](../adr/0002-playlist-text-own-bitmap-font.md)) —
and the volume sliders follow whatever `read_volume()` reports at
startup (hardware mixer where one exists, software volume otherwise),
so regenerate and review baselines on the machine that runs the gate.

Building re-merges the translation catalogs: after almost any source change,
and always on `make dist`, `po/*.po` and `po/*.gmo` show as modified. Those
files are tracked; never include the churn in a commit.
`git checkout HEAD -- po/` restores them, and running
`touch po/*.po po/*.gmo` afterwards keeps the next build from re-merging them
again. The release process
([docs/releases.md](../releases.md#environment-caveats)) carries the same
caveat where it matters most.

### C static analysis

`make lint` invokes Cppcheck through `tools/run-c-lint.sh`. The runner owns the
maintained source-directory list, defect-oriented analyzer profile, library
models, relative paths, and fail-closed exit status. Generated compatibility
sources under `intl/` are deliberately outside this first C lint boundary.

Existing diagnostics are recorded narrowly as `diagnostic-id:path:line` in
`tools/cppcheck-suppressions.txt`. Unsuppressed diagnostics make Cppcheck and
`make lint` exit non-zero. The baseline is review data, not generated build
output: maintainers update individual entries only after triage, explain the
change in the pull request, and reject broad project-wide suppressions. Ubuntu
24.04's packaged Cppcheck is the authoritative CI version.

Project-local Pi review configuration lives under `.pi/`. The pinned subagent
package is installed only after project trust into ignored `.pi/npm/` contents;
its two reviewer roles run locally and interactively, never in CI. The checked-in
settings, agents, prompt, and static contract test are source-distributed so the
review contract can be inspected before trust approval.

`tests/test-c-lint.sh` verifies missing-tool errors, analyzer arguments, source
scope, the accepted baseline, and rejection of a representative uninitialized
variable. The test runs through `make check`; `tests/test-package-recipes.sh`
also guards the distributed target and CI wiring.

The optional Just workflow adds `just lint`, `just format`, `just format-check`
and `just clang-tidy`, implemented by `tools/run-quality.py`. Cppcheck stays
mandatory; clang-format, clang-tidy, ShellCheck, shfmt and `meson format` check
changed lines against `origin/main` (or `--base`/`XMMS_QUALITY_BASE`) while
`.clang-format` matches the repository tabs and eight-column tab width.
actionlint checks all workflow files and `just --fmt --check` checks the
Justfile. Tool minimum and tested versions, skips and the clang-tidy compilation
database requirement are documented in [dev-profiles.md](../dev-profiles.md).
`tests/test-quality-tools.sh` covers the changed-line filters, version pins,
skips and diagnostics with stub tools.

### Comment ratio guard

Pushes are gated on the same comment policy PR #19 enforced when it stripped
the sources: no tracked `.c`/`.h` file may carry 5% or more comments. The
user-managed section of `.beads/hooks/pre-push` scans each pushed tip tree
with [`tools/check-comment-ratio.py`](../../tools/check-comment-ratio.py)
and rejects the push when a file crosses the line. License headers and
`/* XPM */` markers do not count toward the ratio, `intl/` is out of scope,
and comment markers inside string literals are never counted. Audit any
tree manually with `python3 tools/check-comment-ratio.py [--tree COMMIT]`.

The guard fails open: a missing python3 or a checker error warns and allows
the push, while an explicit ratio verdict blocks it. Emergencies bypass it
with `git push --no-verify`, which leaves the push itself unguarded, so fix
the file in a follow-up. `tests/test-comment-guard.sh` keeps the checker,
the hook wiring, and the beads-section boundary honest through `make check`.

`.github/workflows/ci.yml` says the same thing about the same trees on the
server side: every pull request and every push to main runs the checker
against the tree under test and then the contract tests, with no build
dependencies required. The local pre-push hook and CI therefore enforce one
rule with one tool, and a contributor who bypasses the hook locally still
meets the gate before merge.

### File length guard

The same user-managed pre-push section (`PUSH GUARDRAILS v2`) also caps file
size, enforcing the 500-line convention from AGENTS.md: no tracked
`.c`/`.h` file (intl/ excluded) may exceed 500 lines. The files that
were already over the limit when the guard landed are grandfathered in
[`tools/file-length-baseline.txt`](../../tools/file-length-baseline.txt);
the recorded count is a growth cap, so a legacy file may shrink freely but
may not grow past its admitted size. A baseline entry whose file has
dropped to the limit or left the tree is stale and fails the guard, so the
baseline only shrinks. Audit any tree with
`python3 tools/check-file-length.py --baseline tools/file-length-baseline.txt [--tree COMMIT]`.

`.github/workflows/ci.yml` runs the same check and its contract tests
(`tests/test-file-length-guard.sh`) on every pull request and push to main.
Fail-open and `--no-verify` semantics match the comment ratio guard.

---

## 4. Packaging

```mermaid
flowchart LR
    SRC[source tree] --> DIST[make dist tarball]
    SRC --> DEB[make deb / tools/build-deb.sh]
    DEB --> ART["deb-artifacts/*.deb"]
    ART --> LINT[lintian / package tests]
```

| Path | Role |
| --- | --- |
| `packaging/debian/` | `control`, `rules`, `.install` files for `xmms-classic` and `xmms-classic-dev` |
| `tools/package.sh` | Shared `package`, `package-check`, and `package-clean` backend for `just package`, `just package-check`, and `just package-clean`; creates ignored `dist/{deb,appimage,snap,checksums,reports}/` and checks tools per format |
| `tools/package-smoke.sh` | Shared staged-package smoke checks for playback, discovery, helpers, and removal; used by package verification and fixture tests |
| `docs/PACKAGING.md` | Packaging commands, artifact layout, prerequisites, and smoke check interface |
| `tools/source-archive.sh` | Builds and verifies the source archive offline, invoked via `just dist` and `make dist-verify` |
| `tools/build-deb.sh` | Builds and verifies the runtime and development DEBs from a source archive, invoked via `make deb` and `just package deb` |
| `tools/build-appimage.sh` | Builds the self-contained Ubuntu 24.04 amd64 AppImage from the source archive, invoked via `make appimage` |
| `tools/check-appimage.sh` | Gates the AppImage payload, relocatable path overrides, conditional PulseAudio ALSA routing, staged `unzip`, and `AppRun --version`, invoked via `make check-appimage` |
| `libxmms/xmms_paths.h` | Runtime `XMMS_PLUGIN_DIR`, `XMMS_DATA_DIR`, and `XMMS_LOCALE_DIR` overrides used by packaged builds such as the AppImage, plus build-tree vis host plugin asset resolution |
| `packaging/xmms.desktop` | Player desktop entry metadata |
| `packaging/santa-dj-visualization.desktop` | Hidden launcher entry grouping the Santa DJ visualizer window with its icon |
| `packaging/icons/hicolor/` | Themed launcher icons for the player and Santa DJ visualizer, generated from the master PNGs by `tools/generate-app-icon.py` |
| `site/` + `tools/build-site.sh` | The website at <https://xmms-classic.github.io>: the page, plus the icon and the window captures copied in from their canonical files |
| `.github/workflows/release-linux-packages.yml` | Manual Ubuntu 24.04 LTS package, AppImage, and snap builds with draft Release assembly |
| `.github/workflows/pages.yml` | Assembles the website and publishes it to `xmms-classic/xmms-classic.github.io` |

The shared packaging commands provide `just package deb|appimage|snap|all`,
check tools per format without installing anything, collect outputs under
ignored `dist/` subdirectories with separate `checksums/` and `reports/`
directories, and restrict `just package-clean` to generated outputs. All three
format recipes are wired into `dist/deb`, `dist/appimage`, and `dist/snap`;
existing `make deb`, `make appimage`, `make check-appimage`, `make snap`, and
`make check-snap` targets remain available. The Debian recipe keeps the Ubuntu
24.04 amd64 multiarch paths, installs both packages in an isolated root, runs
the shared staged smoke checks and an SDK fixture build, and verifies removal.
See [PACKAGING.md](../PACKAGING.md) for the layout and the shared
`tools/package-smoke.sh` checks.

Debian packages are a **distribution** concern; runtime architecture does not
change when installed from deb vs `make install`. The AppImage build configures
the same source archive with `--prefix=/usr`, strips development and static
files, bundles runtime library closure plus GTK 4 data, fonts, plugins,
gdk-pixbuf loaders, GLib schemas, and ALSA configuration, leaves glibc and the
host graphics/Wayland driver stack to the system, and exports the `XMMS_*` path
overrides from `AppRun`.

---

## 5. Package automation (GitHub Actions)

[`.github/workflows/release-linux-packages.yml`](../../.github/workflows/release-linux-packages.yml)
is manually dispatched on a matching annotated version tag. It validates that
tag before running a digest-pinned Ubuntu 24.04 LTS Noble amd64 package build,
an Ubuntu 24.04 AppImage build, and an Ubuntu 24.04 strict core24 snap build:

```mermaid
flowchart TB
    M["workflow_dispatch + SemVer tag"] --> TAG[Validate annotated tag on main]
    TAG --> UBUNTU[Build / install-test Ubuntu 24.04 DEBs]
    TAG --> APPIMAGE[Build and gate Ubuntu 24.04 AppImage]
    TAG --> SNAP[Pack and gate core24 snap]
    UBUNTU --> UBUNTUART[Upload DEB + source artifact]
    APPIMAGE --> APPART[Upload AppImage artifact]
    SNAP --> SNAPART[Upload snap artifact]
    UBUNTUART --> FANIN[Download and re-verify checksums]
    APPART --> FANIN
    SNAPART --> FANIN
    FANIN --> ASSEMBLE[Assemble packages, source, AppImage, snap, notes, and metadata]
    ASSEMBLE --> DRAFT[Create or resume draft GitHub Release]
```

Build and validation jobs use read-only repository permissions and immutable
pins for the container image and GitHub actions. `make deb` remains the only
package build entry point, so local and hosted builds share recipes and tests.
Only the final fan-in job receives `actions: read` and `contents: write`; it
cannot alter a published Release and never publishes a draft automatically.
See [releases.md](../releases.md) for review and publication policy.

The website is not a package.
[`.github/workflows/pages.yml`](../../.github/workflows/pages.yml) runs
`tools/build-site.sh` on every pull request that touches `site/`, and on a
merge to `main` that touches `site/` it commits the assembled site to
`xmms-classic/xmms-classic.github.io`, where GitHub Pages serves it. The job
has read-only repository permissions; the push uses the write-only
`PAGES_DEPLOY_KEY` deploy key. It commits on top of the published history and
never force-pushes. To preview a change, run
`tools/build-site.sh /tmp/xmms-site` and serve that directory.

The deploy key was added with `gh repo deploy-key add`, so GitHub removes it if
the personal access token behind that command is deauthorized. When the
workflow fails with a permission error, generate a new `ssh-ed25519` key, add
it as a write key to `xmms-classic/xmms-classic.github.io`, and replace the
secret with `gh secret set PAGES_DEPLOY_KEY --repo xmms-classic/xmms-classic`.

---

## 6. How this relates to runtime architecture

| Build concern | Runtime doc |
| --- | --- |
| `libxmms` linked by `xmms` + `wmxmms` | [external-control.md](external-control.md) |
| Plugins as `.so` | [plugin-system.md](plugin-system.md) |
| `xmms-classic` binary contents | [ui-interaction.md](ui-interaction.md), [processing-pipeline.md](processing-pipeline.md) |
| Tests for pluginenum / ALSA / mpg123 | Guard rails for those subsystems—not a second architecture |

When you change glue code (`pluginenum`, `outputplugin`, playlist info,
control socket), look for a **targeted test** under `tests/` before relying
only on manual UI clicks.

---

## 7. Newcomer checklist

1. `./configure && make -j && xvfb-run make check`
2. Run `xmms-classic` from the build tree (plugins via `BUILD_PLUGIN_DIR`) or install  
3. Read [ui-interaction.md](ui-interaction.md) then
   [processing-pipeline.md](processing-pipeline.md)  
4. For packaging work, start with `packaging/debian/` + `make deb`  
5. For release automation, start with `tools/*` + `docs/releases.md`  

---

## Related reading

- [CONTRIBUTING.md](../../CONTRIBUTING.md) — PR expectations  
- [docs/releases.md](../releases.md) — release process  
- [Plugin system](plugin-system.md) — what the build’s `.so` files mean at runtime  
- [External control](external-control.md) — `libxmms` / `wmxmms` consumers  
