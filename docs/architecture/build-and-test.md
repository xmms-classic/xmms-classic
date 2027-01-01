# Build layout, tests, and CI

This document orients newcomers to **how XMMS Classic is built and checked**,
not how to develop plugins. For day-to-day contributor commands see
[CONTRIBUTING.md](../../CONTRIBUTING.md) and
[dev-profiles.md](../dev-profiles.md); for release tagging see
[releases.md](../releases.md).

Primary sources:

| Area | Files |
| --- | --- |
| Top-level build | [`meson.build`](../../meson.build), [`meson_options.txt`](../../meson_options.txt), [`Justfile`](../../Justfile) |
| Library | [`libxmms/`](../../libxmms), [`libxmms/meson.build`](../../libxmms/meson.build) |
| Player + plugins | [`xmms/`](../../xmms), [`Input/`](../../Input), [`Output/`](../../Output), [`Effect/`](../../Effect), [`General/`](../../General), [`Visualization/`](../../Visualization) |
| Vis host | [`vis/`](../../vis), [`vis/plugins/`](../../vis/plugins) |
| Dock app | [`wmxmms/`](../../wmxmms) |
| Tests | [`tests/`](../../tests), [`tests/meson.build`](../../tests/meson.build), [`tests/expected-inventory.json`](../../tests/expected-inventory.json), [`docs/test-classification.md`](../test-classification.md) |
| Python test environment | [`pyproject.toml`](../../pyproject.toml), [`uv.lock`](../../uv.lock), [`tests/pytest/`](../../tests/pytest), [`tools/provision-pytest-env.sh`](../../tools/provision-pytest-env.sh) |
| C lint | [`tools/run-c-lint.sh`](../../tools/run-c-lint.sh), [`tools/cppcheck-suppressions.txt`](../../tools/cppcheck-suppressions.txt) |
| Comment ratio guard | [`tools/check-comment-ratio.py`](../../tools/check-comment-ratio.py), [`.beads/hooks/pre-push`](../../.beads/hooks/pre-push) |
| File length guard | [`tools/check-file-length.py`](../../tools/check-file-length.py), [`tools/file-length-baseline.txt`](../../tools/file-length-baseline.txt) |
| Architecture guard | [`tools/check-architecture.py`](../../tools/check-architecture.py), [`tools/architecture-exceptions.tsv`](../../tools/architecture-exceptions.tsv) |
| Plugin config writer guard | [`tools/check-plugin-config-writes.py`](../../tools/check-plugin-config-writes.py), [`tools/plugin-config-write-exceptions.tsv`](../../tools/plugin-config-write-exceptions.tsv) |
| Developer scheduler | [`tools/dev-just.sh`](../../tools/dev-just.sh), [`tools/dev-meson.sh`](../../tools/dev-meson.sh), [`tools/dev-scheduler.sh`](../../tools/dev-scheduler.sh), [`tools/dev-bounds.sh`](../../tools/dev-bounds.sh) |
| Packaging | [`packaging/debian/`](../../packaging/debian), [`snap/snapcraft.yaml`](../../snap/snapcraft.yaml), [`tools/package.sh`](../../tools/package.sh) |
| CI | [`.github/workflows/ci.yml`](../../.github/workflows/ci.yml), [`.github/workflows/release-gates.yml`](../../.github/workflows/release-gates.yml) |
| Release tools | [`VERSION`](../../VERSION), [`tools/check-release-version.sh`](../../tools/check-release-version.sh), [`tools/prepare-release.sh`](../../tools/prepare-release.sh), [`tools/extract-release-notes.sh`](../../tools/extract-release-notes.sh) |

---

## 1. Top-level shape

One Meson project with component-owned definitions and a single Ninja graph:

```text
meson.build / meson_options.txt   feature probes, paths, install metadata
  libxmms/                        shared library + public headers
  xmms/                           player executable (links libxmms, loads plugins)
  Output/ Input/ Effect/ General/ Visualization/
    Output/core/                  shared ring, worker, effect stage, conversion helper
  wmxmms/                         dockapp binary
  prefs/                          xmms-prefs control client
  vis/                            xmms-vis host runtime + shared GL/EGL helpers
  vis/plugins/                    vis host plugin sources, one directory per module stem
  po/                             translations (i18n.gettext)
  tests/                          regression suite and expected inventory
  packaging/                      desktop entries, icons, Debian package recipes
  snap/                           strict core24 Snap recipe
  tools/                          build, lint, test, package and release helpers
  docs/                           architecture, procedures, ADRs and migration history
  .github/workflows/              CI and release automation
```

```mermaid
flowchart TB
    CFG[meson setup build/debug] --> NINJA[meson compile / ninja]
    NINJA --> LIB[libxmms.so.1]
    NINJA --> BIN[xmms-classic binary]
    NINJA --> PLUG["*.so plugins<br/>Input/Output/Effect/General/VisClient"]
    NINJA --> CORE["Output/core<br/>(static helper)"]
    CORE -->|"output plugins only"| PLUG
    NINJA --> DOCK[wmxmms]
    NINJA --> HELP[xmms-prefs and xmms-vis]
    LIB --> BIN
    LIB --> DOCK
    LIB --> HELP
    BIN -.->|loads at runtime| PLUG
    NINJA --> CHK[meson test / just test]
    CHK --> T["tests/*"]
    NINJA --> DIST[just dist]
    NINJA --> PKG[just package deb/appimage/snap]
```

### Build freshness after merges

Git changes source files without rebuilding them, and the Git hooks no longer
rebuild either. `just run` and `just build` are the bounded freshness gates:
they use the per-worktree build lock and the shared native slot from
[`tools/dev-scheduler.sh`](../../tools/dev-scheduler.sh), so parallel worktrees
share one native build (up to six jobs) instead of oversubscribing the host.
A direct `build/debug/xmms/xmms-classic` launch may run stale code after a
checkout or merge; run `just run` or `just build` first. `just build` and
`meson compile` produce the player and runtime plugins only: every test-only
target is non-default and every test declares its build and staging
dependencies. Use `just test` or `just test-suite` (which freshen the selected
artifacts before `--no-rebuild`) or `tools/ensure-test-artifacts.sh` for a
direct `meson test --no-rebuild`. Direct uninstalled launches and debugger
sessions resolve the same worktree development profile as `just run` before
reading settings or sending commands; installed and packaged binaries keep the
normal user profile.

### Runtime plugin locations

| Context | Where plugins load from |
| --- | --- |
| Installed | `PLUGIN_DIR` (e.g. `.../lib/xmms/{Input,Output,...}`) |
| Uninstalled / in-tree | `build/<profile>/plugins/{Input,Output,Effect,General,Visualization,VisClient}` |
| User override | `~/.xmms/Plugins` (and legacy subdirs) |
| Vis host plugins (installed) | `.../lib/xmms/VisClient/lib<name>_vis.so`, flat, loaded by `xmms-vis` with `--plugin` |
| Vis host plugins (build tree) | `build/<profile>/plugins/VisClient/lib<name>_vis.so` |

Vis host plugin sources live in `vis/plugins/<name>/`, named in `snake_case`
after the module stem; the vis client host runtime stays in `vis/`, beside the
shared `vis_plugin_gl.*` and `vis_plugin_egl.*` sources each GL or EGL plugin
compiles into its own module. Runtime assets install under
`$(datadir)/xmms/<name>/` and resolve through `xmms_vis_plugin_asset_path()`
(`libxmms/xmms_paths.h`): explicit `XMMS_DATA_DIR/<name>/...` first, then
checked-out `vis/plugins/<name>/assets/...` when present, then the installed
data directory. Source assets and Blender sources stay in the plugin's
`assets/` and `blender/` subdirectories. See
[vis-client-abi.md](vis-client-abi.md) and
[ADR-0009](../adr/0009-vis-host-plugin-layout.md).

See [plugin-system.md](plugin-system.md) for search order and basename
shadowing.

### Important Meson options (high level)

| Option / probe | Effect |
| --- | --- |
| GTK4 / GLib2 | Required UI toolkit |
| ALSA (`-Dalsa=...`) | `Output/alsa` (default preference on modern Linux) |
| FFmpeg (`-Dffaudio=...`) | `ffaudio` Input plugin (default enabled; `disabled` builds the minimal tree without FFmpeg) |
| Vorbis / MikMod / OpenGL | Optional Vorbis comment editor / Input / Vis plugins |
| `-Daac=...` | Deprecated compatibility no-op; AAC/ALAC uses ffaudio |
| IPv6 (`-Dipv6=true`) | Optional code path |
| `-Dgtk-mcp=enabled` | [gtk-mcp](https://github.com/alex-oleshkevich/gtk-mcp) debug agent (default off) |
| `-Dportable=true` | Executable-relative resources for packaged builds |

See `meson_options.txt`, `just` and `meson configure build/<profile>` for the
full option set and current values.

### gtk-mcp debug agent

The optional [gtk-mcp](https://github.com/alex-oleshkevich/gtk-mcp) agent lets
a coding agent inspect and drive a running instance: read the widget tree,
check layout and CSS, click and type, and capture widget PNGs. It is off by
default; leave it off in release builds.

`just setup-mcp` configures the isolated `build/mcp` directory and detects
gtk-mcp from pkg-config, `XMMS_GTK_MCP_PREFIX`, `$HOME/.local`, or normal
search paths; `just run-mcp` builds it through the scheduler and adds the
detected library directory to `LD_LIBRARY_PATH`. Each worktree's inspection
player uses its own persistent MCP profile under
`~/.local/share/xmms-classic/worktree-profiles/<id>/mcp/{user,tmp}`, separate
from manual playback in that worktree and from every other worktree. The
launcher clears inherited `XMMS_SOCKET_ABSTRACT` and `XMMS_CONFIG` and refuses
to start if the profile cannot be created or validated, rather than falling
back to the development or installed profile. Normal profiles pass
`-Dgtk-mcp=disabled` and reject a profile build directory with
`HAVE_GTK_MCP` enabled, so MCP stays out of ordinary development and release
builds.

To fetch the upstream agent and headers manually:

```sh
curl -fsSL https://raw.githubusercontent.com/alex-oleshkevich/gtk-mcp/main/install.sh | sh
# from a gtk-mcp checkout:
install -m 644 crates/gtk-mcp-agent-capi/include/gtk-mcp-agent.h ~/.local/include/
just setup-mcp
just run-mcp
```

The MCP profile is reused across `just run-mcp` launches and rebuilds. To
return it to first-run defaults, close the inspection player first and run:

```sh
just reset-mcp
```

Reset deletes and recreates only the current worktree's MCP profile, leaving
the development profile and other worktrees intact. It refuses while an
inspection player or its control socket is active. For control clients such
as `wmxmms` or `xmms-prefs` that must reach the inspection player, use the
same `XMMS_USER_DIR` and `TMPDIR` printed by
`tools/worktree-profile.sh mcp-ensure` and clear `XMMS_SOCKET_ABSTRACT`; never
reuse the development profile or the installed profile's variables.

The link step does not add an rpath, so `run-mcp` sets `LD_LIBRARY_PATH` for a
`$HOME/.local` install. The direct equivalent is:

```sh
eval "$(tools/worktree-profile.sh mcp-ensure)"
meson setup build/mcp -Dgtk-mcp=enabled -Dgtk-mcp-prefix="$HOME/.local"
meson compile -C build/mcp
env -u XMMS_SOCKET_ABSTRACT -u XMMS_CONFIG \
  LD_LIBRARY_PATH="$HOME/.local/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
  XMMS_USER_DIR="$user_dir" TMPDIR="$tmp_dir" \
  ./build/mcp/xmms/xmms-classic
```

---

## 2. What each major directory produces

| Tree | Artifact | Notes |
| --- | --- | --- |
| `libxmms/` | `libxmms.so.1.3.1` (SONAME `libxmms.so.1`) + headers | Remote API + config/title helpers |
| `xmms/` | `xmms-classic` executable | Core UI + glue; **does not** statically link codecs |
| `Input/*`, `Output/*`, … | `lib*.so` shared modules | One plugin per subdirectory |
| `Output/core/` | static helper library | Ring buffer, worker loop, timing, effect stage, conversion helper linked into output adapters |
| `vis/` | `xmms-vis` executable | Vis client host runtime |
| `vis/plugins/<name>/` | `VisClient/lib<name>_vis.so` | One vis host plugin per `snake_case` source directory named for its module stem |
| `prefs/` | `xmms-prefs` executable | Control-protocol preferences client |
| `wmxmms/` | `wmxmms` executable | Socket client only |
| `po/` | `.mo` translations | gettext via Meson i18n |
| `tests/` | test binaries + shell tests | Not installed |

Plugins export `get_*plugin_info` (see plugin-system). The main binary only
needs them at **run** time.

---

## 3. Test suite layout

Tests are registered in [`tests/meson.build`](../../tests/meson.build) and run
with `meson test` or `just test`. Suites are `unit`, `integration`, `plugins`,
`audio`, `audio-stress`, `ui`, `pixel`, `smoke`, `packaging`, and
`portability`; feature dependencies such as missing OpenGL or ALSA are
reported as documented skips. The tree registers 235 tests: 194 native and 41
pytest scenarios, classified in [test-classification.md](../test-classification.md);
five `test-pytest-*` harness/tooling registrations stay classified native.

Native tests are small C programs using GLib's `g_test_*`, plus shell contract
checks; several compile a slice of production `.c` files directly. Pytest
scenarios live under `tests/pytest/`, are registered through
`tests/pytest/run-cases.sh` and `tap_runner.py`, and observe the real player,
CLI, files, sockets, X display, UI workflows or generated media. They run in
the locked uv environment defined by `pyproject.toml` and `uv.lock`; no global
pytest is used. Test-only build targets are `build_by_default: false` and
tests declare their build/staging dependencies in `depends:`, so default builds
stay player-and-runtime-only.

```mermaid
flowchart LR
    MC[meson test / just test] --> UNIT[C g_test binaries]
    MC --> SH[shell scripts]
    MC --> PY[pytest scenarios<br/>tests/pytest/run-cases.sh]
    PY --> TAP[tap_runner.py]
    TAP --> UV["locked .venv<br/>(uv.lock)"]
    UNIT --> LIBT["libxmms pieces<br/>xentry, …"]
    UNIT --> CORET["xmms pieces<br/>pluginenum, util, outputplugin, …"]
    UNIT --> OUTT["Output/core<br/>ring, pacing, convert"]
    UNIT --> PLT["plugin pieces<br/>alsa pcm/volume, ffaudio, …"]
    SH --> REL[release metadata]
    SH --> PKG[packaging recipes]
    SH --> LINK[plugin linkage smoke]
    PY --> BIN[xmms-classic and helpers]
```

### C / g_test style (representative)

| Test | Focus |
| --- | --- |
| `test-xentry` | `libxmms` entry word-motion / UTF-8 |
| `test-xmms-paths` | packaged path overrides and vis host plugin asset resolution |
| `test-filebrowser` | file browser helpers in `xmms/util_filebrowser.c` |
| `test-font-load` | font fallback helpers |
| `test-popup-position` | menu/popup coordinate helpers (needs X11) |
| `test-pluginenum` | plugin scan/classify with fixture `.so` modules |
| `test-outputplugin` | ALSA path discovery helpers in `outputplugin.c` |
| `test-output-core` / `test-output-pacing` / `test-output-drain` / `test-output-convert` | `Output/core` ring, prebuffer, worker pacing, drain, and format conversion |
| `test-alsa-mixer-probe` / `test-alsa-volume` | ALSA output internals |
| `test-id3-edit` | decoder-independent MP3 tag writing and ID3v1 fallback |

Fixture plugins are built into `build/<profile>/tests/` by Meson so plugin
discovery can be tested without the full codec stack.

### Shell and pytest tooling tests

| Script | Focus |
| --- | --- |
| `test-intl-generated-sources.sh` | Meson gettext/i18n configuration |
| `test-package-commands.sh` | Shared package commands, tool diagnostics, artifact cleanup, and staged smoke fixture |
| `test-package-recipes.sh` | Packaging and distribution expectations |
| `test-plugin-linkage.sh` | Built plugins link sanely |
| `test-release-tools.sh` | `VERSION` consistency, `check-release-version`, `prepare-release`, and changelog extraction |
| `test-source-archive.sh` | Source archive creation, offline Meson verification and archived testlog |
| `test-inventory.sh` | Registered tests and executed results match the expected inventory |
| `test-pytest-env-guard.py`, `test-pytest-tap-mapping.py`, `test-pytest-wiring.py` | Provisioning refusals and no global fallback, TAP path mapping, and pytest inventory/report wiring |

### Pytest scenarios and environment

Provision the worktree-local `.venv` (gitignored):

```sh
tools/provision-pytest-env.sh             # first provision; may download
tools/provision-pytest-env.sh --offline   # warm run; no network access
tools/provision-pytest-env.sh --check     # validate without changing
```

`just test <name>` freshens on-demand targets and provisions the environment on
first use. `uv.lock` is committed and never modified by a test run; update it
with `uv lock` after changing `pyproject.toml`. `XMMS_PYTEST_VENV_DIR` selects
an absolute alternate environment directory. Fixtures and helpers in
`tests/pytest/fixture_support.py` and `conftest.py` cover isolated HOME/profile,
sockets, child process groups with deadlines and generated WAV files; shared
X11, window, scale, preferences fake-server and UI scenario helpers live next
to them. Case paths map from pytest node IDs to stable slash paths such as
`/cli/help/short` (see [TESTING.md](../TESTING.md#python-tests-with-uv-and-pytest)
and [test-classification.md](../test-classification.md) for adding or replacing
a test). CI and nightly warm the same uv cache before offline archive
provisioning; `tools/ci-provision-pytest.sh` installs pinned uv if needed and
proves the warm cache re-provisions offline.

### Running tests

```sh
just run                               # configure/build build/debug and launch
just test                              # canonical 11-test smoke suite
just test test-xentry                  # focused native test
just test test-pytest-cli-cases        # focused pytest scenario
just test-suite unit                   # one canonical suite
just test-suite pr                     # shared PR selection
meson test -C build/debug --print-errorlogs
```

GUI tests start their own Xvfb display through `tests/meson/run-test.sh`; no
outer wrapper is required. Tests launch build-tree binaries with
`XMMS_DATA_DIR` unset, so in-tree vis host plugin asset discovery is tested by
default; set `XMMS_DATA_DIR` explicitly only for missing/corrupt fallback or
alternate-data-root cases. `meson test -C build/<profile> <name>` builds that
test's declared dependencies; use `tools/ensure-test-artifacts.sh <build-dir> <name>`
before a direct `meson test --no-rebuild`.

`just dist` builds `xmms-$VERSION.tar.gz`, extracts it without Git metadata,
configures offline with Meson, compiles, runs the required tests, verifies a
staged install, and checks build cleanup and source integrity. Full archive
verification requires `uv` and a warm uv cache (warm it with
`tools/ci-provision-pytest.sh`), provisions the locked pytest environment
offline outside the extracted tree, and preserves `meson-logs/testlog.json`;
`XMMS_ARCHIVE_TEST_SELECTION=pr` keeps packaging-only archive checks free of
player tests. Set `SOURCE_DATE_EPOCH` for reproducible archive timestamps.

### Golden-image parity baselines

`tests/test-golden-parity` gates pixel parity for the three skinned windows
(main, playlist, equalizer) at skin scales 1x/2x/3x, shaded and unshaded:
18 PNGs under `tests/baselines/`, named `<window>-<scale>-<shade>.png`.
Each capture comes from a real XMMS instance on a private Xvfb with a
default-only configuration, read straight out of the X window with `XGetImage`.

The test compares every capture byte for byte against its baseline in the test
case `/golden-parity/current-build`, which runs against
`build/<profile>/xmms/xmms-classic`. Regenerate the baselines only when an
intentional rendering change has landed:

```sh
just test test-golden-parity
./build/debug/tests/test-golden-parity --capture build/debug/xmms/xmms-classic tests/baselines
git add tests/baselines   # review the PNG diff before committing
```

`--capture <xmms-classic-binary> <output-dir>` writes all 18 PNGs and exits
non-zero if any window cannot be captured. Re-running it against the same
build must produce byte-identical files; the comparison depends on it.

### C static analysis

`just lint` invokes Cppcheck through `tools/run-c-lint.sh` when changed paths
include C sources; non-C diffs report a skip. The runner owns the maintained
source-directory list, defect-oriented analyzer profile, library models,
relative paths, and fail-closed exit status. `just ci` and CI call the runner
directly.

Existing diagnostics are recorded narrowly as `diagnostic-id:path:line` in
`tools/cppcheck-suppressions.txt`. Unsuppressed diagnostics make Cppcheck and
`just lint` exit non-zero. `tools/check-cppcheck-suppressions.py` validates the
baseline: every entry must name an existing maintained source file and line,
and under the pinned Cppcheck 2.13.0 profile every entry must still match an
active diagnostic so stale suppressions fail. The baseline is review data, not
generated build output: maintainers update individual entries only after
triage, explain the change in the pull request, and reject broad project-wide
suppressions. Ubuntu 24.04's packaged Cppcheck is the authoritative CI version;
run `just pinned lint` before pushing C changes because a newer host Cppcheck
can hide pinned-only findings.

The optional Just workflow adds `just lint`, `just format`, `just format-check`
and `just clang-tidy`, implemented by `tools/run-quality.py`. Cppcheck stays
mandatory for C changes and CI; clang-format, clang-tidy, ShellCheck, shfmt and
`meson format` check changed lines against `origin/main` (or
`--base`/`XMMS_QUALITY_BASE`). `just checks-for-diff` uses
`tools/classify-changes.sh` to print the scope and recommended checks, and
`tools/find-test-targets.py` to derive concrete registered test targets from
changed paths in `tests/meson.build`. `tests/test-quality-tools.sh` covers the
changed-line filters, version pins, skips and diagnostics with stub tools.

### Comment ratio guard

Pushes are gated on the comment policy: no tracked `.c`/`.h` file may carry 5%
or more comments. The user-managed section of `.beads/hooks/pre-push` scans
each pushed tip tree that has C changes with
[`tools/check-comment-ratio.py`](../../tools/check-comment-ratio.py) and
rejects the push when a file crosses the line. License headers and
`/* XPM */` markers do not count toward the ratio, and comment markers inside
string literals are never counted. Audit any tree manually with
`python3 tools/check-comment-ratio.py [--tree COMMIT]`.

### File length guard

The same pre-push section caps file size, enforcing the 500-line convention
from AGENTS.md: no tracked `.c`/`.h` file may exceed 500 lines. Files already
over the limit when the guard landed are grandfathered in
[`tools/file-length-baseline.txt`](../../tools/file-length-baseline.txt); the
recorded count is a growth cap. Audit any tree with
`python3 tools/check-file-length.py --baseline tools/file-length-baseline.txt [--tree COMMIT]`.

### Architecture guard

[`tools/check-architecture.py`](../../tools/check-architecture.py) enforces the
deterministic architecture rules in normal CI through
`sh tools/ci-steps.sh architecture-guard` and the unconditional CI job. It
checks four source rules without timing thresholds:

- **Self-IPC:** in-process player and plugin sources do not call
  `xmms_remote_*`.
- **Blocked GUI operations:** GUI-process sources do not call synchronous
  sleeps, condition waits, thread joins or blocking child waits unless a
  reviewed exception marks a non-owner worker or shutdown path.
- **Callback context:** cross-context dispatch attaches callbacks to its
  explicit `GMainContext`, and context-owning modules avoid default-context
  helpers.
- **Queue capacity:** work-pool, control-reactor, outbox, vis-frame and wire
  queue constants and admission checks stay present. All rules inspect source
  with comments, literals and `#if 0` disabled blocks stripped.

Reviewed existing exceptions live in
[`tools/architecture-exceptions.tsv`](../../tools/architecture-exceptions.tsv)
as narrow rule, path, symbol, function and reason rows; stale rows fail so the
list only shrinks. `tests/test-architecture-guard.py` covers accepted and
rejected fixtures for every rule, including stale exceptions. Timing-sensitive
performance checks stay in opt-in measurements, not this guard.

### Plugin config writer guard

[`tools/check-plugin-config-writes.py`](../../tools/check-plugin-config-writes.py)
is registered as the required Meson test `test-plugin-config-writer-guard`
with its contract test
[`tests/test-plugin-config-writer-guard.py`](../../tests/test-plugin-config-writer-guard.py).
It scans the bundled General, Input, Output, Effect, Visualization and vis
host plugin sources for `xmms_cfg_write_default_file()`, explicit writes to the
shared config filename or `xmms_user_path("config")`, and unclassified
`xmms_cfg_write_file()` targets. Comments and `#if 0` regions are ignored.
Protected `xmms_cfg_apply_default_changes()` updates pass, private plugin files
such as `cdinfo` and cover exports pass when their target is clearly private,
and standalone plugin sources outside the bundled families are outside the
guard. Ambiguous private writes require a narrow reviewed entry in
[`tools/plugin-config-write-exceptions.tsv`](../../tools/plugin-config-write-exceptions.tsv);
stale entries fail. The source scan covers optional plugin families even when
their build options are disabled locally. The approved contributor path is in
[shared-settings.md](shared-settings.md#approved-plugin-writer-path).

---

## 4. Packaging

```mermaid
flowchart LR
    SRC[source tree] --> DIST[just dist tarball]
    SRC --> DEB[just package deb / tools/build-deb.sh]
    DEB --> ART["dist/deb/*.deb"]
    ART --> LINT[lintian / package smoke tests]
```

| Path | Role |
| --- | --- |
| `packaging/debian/` | `control`, `rules`, `.install` files for `xmms-classic` and `xmms-classic-dev` |
| `tools/package.sh` | Shared `package`, `package-check`, and `package-clean` backend for `just package`, `just package-check`, and `just package-clean`; creates ignored `dist/{deb,appimage,snap,checksums,reports}/` and checks tools per format |
| `tools/package-smoke.sh` | Shared staged-package smoke checks for playback, discovery, helpers, ffaudio exports, equalizer, legacy plugin, and removal |
| `tools/package-audit.py` | Audits staged shared libraries, EQ exports, codec availability, licenses, source/update obligations, and package footprint |
| `docs/PACKAGING.md` | Packaging commands, artifact layout, prerequisites, and smoke check interface |
| `tools/source-archive.sh` | Builds and verifies the source archive offline, invoked via `just dist` |
| `tools/build-deb.sh` | Builds and verifies the runtime and development DEBs from a source archive |
| `tools/build-appimage.sh` | Builds the self-contained Ubuntu 24.04 amd64 AppImage from the source archive |
| `tools/check-appimage.sh` | Gates the AppImage payload, relocatable path overrides, conditional PulseAudio ALSA routing, staged `unzip`, and `AppRun --version` |
| `tools/build-snap.sh` / `tools/check-snap.sh` | Packs and gates the strict core24 Snap |
| `libxmms/xmms_paths.h` | Runtime `XMMS_PLUGIN_DIR`, `XMMS_DATA_DIR`, and `XMMS_LOCALE_DIR` overrides plus build-tree vis host plugin asset resolution |
| `.github/workflows/release-linux-packages.yml` | Manual Ubuntu 24.04 LTS package, AppImage, and snap builds with draft Release assembly |

The shared packaging commands provide `just package deb|appimage|snap|all`,
check tools per format without installing anything, collect outputs under
ignored `dist/` subdirectories with separate `checksums/` and `reports/`
directories, and restrict `just package-clean` to generated outputs. All three
format recipes build with Meson. The Debian recipe keeps the Ubuntu 24.04 amd64
multiarch paths, installs both packages in an isolated root, runs the shared
staged smoke checks and an SDK fixture build, and verifies removal. See
[PACKAGING.md](../PACKAGING.md) for the layout and the shared
`tools/package-smoke.sh` checks.

Debian packages are a **distribution** concern; runtime architecture does not
change when installed from deb vs `meson install`. The AppImage build configures
the same source archive with `-Dportable=true`, strips development and static
files, bundles runtime library closure plus GTK 4 data, fonts, plugins,
gdk-pixbuf loaders, GLib schemas, and ALSA configuration, leaves glibc and the
host graphics/Wayland driver stack to the system, and exports the `XMMS_*` path
overrides from `AppRun`.

---

## 5. Package automation (GitHub Actions)

[`.github/workflows/release-linux-packages.yml`](../../.github/workflows/release-linux-packages.yml)
is manually dispatched on a matching annotated version tag. It validates that
tag before running a digest-pinned Ubuntu 24.04 LTS Noble amd64 package build,
an Ubuntu 24.04 AppImage build, and an Ubuntu 24.04 strict core24 snap build.
The final job re-verifies artifact checksums, assembles the release assets,
generates the SPDX SBOM and provenance attestations, and creates a draft GitHub
Release. Publishing remains a manual maintainer decision.

The website is not a package.
[`.github/workflows/pages.yml`](../../.github/workflows/pages.yml) runs
`tools/build-site.sh` on every pull request that touches `site/`, and on a
merge to `main` that touches `site/` it commits the assembled site to
`xmms-classic/xmms-classic.github.io`, where GitHub Pages serves it.

---

## 6. How this relates to runtime architecture

| Build concern | Runtime doc |
| --- | --- |
| `libxmms` linked by `xmms` + `wmxmms` | [external-control.md](external-control.md) |
| Plugins as `.so` | [plugin-system.md](plugin-system.md) |
| `xmms-classic` binary contents | [ui-interaction.md](ui-interaction.md), [processing-pipeline.md](processing-pipeline.md) |
| Tests for pluginenum / ALSA / ID3 editing | Guard rails for those subsystems—not a second architecture |

When you change glue code (`pluginenum`, `outputplugin`, playlist info,
control socket), look for a **targeted test** under `tests/` before relying
only on manual UI clicks.

---

## 7. Newcomer checklist

1. `just build && just test` (or `meson setup build/debug && meson compile -C build/debug && meson test -C build/debug`); provision the uv pytest environment with `tools/provision-pytest-env.sh` if you run the pytest scenarios offline
2. Run `xmms-classic` from the build tree (`just run`) or install it
3. Read [ui-interaction.md](ui-interaction.md) then [processing-pipeline.md](processing-pipeline.md)
4. For packaging work, start with `packaging/debian/` + `just package deb`
5. For release automation, start with `tools/*` + [docs/releases.md](../releases.md)

---

## Related reading

- [CONTRIBUTING.md](../../CONTRIBUTING.md) — PR expectations
- [docs/BUILDING.md](../BUILDING.md) and [docs/TESTING.md](../TESTING.md) — direct Meson and Just workflows
- [docs/releases.md](../releases.md) — release process
- [Plugin system](plugin-system.md) — what the build’s `.so` files mean at runtime
- [External control](external-control.md) — `libxmms` / `wmxmms` consumers
