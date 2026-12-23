# XMMS Classic build migration

[ADR 0011](adr/0011-meson-and-ninja.md) records the decision to replace Autotools with Meson and Ninja. This document preserves the migration plan, the cutover record, and the rollback procedure. Beads epic `xmms-classic-9bj` tracks implementation, blockers, and evidence.

> **Historical record.** Autotools has been retired. The imperative wording in
> the migration sections below describes the plan as it was carried out, not
> current build instructions. For active procedures see the quick start in
> [README.md](../README.md#building-from-source),
> [docs/BUILDING.md](BUILDING.md), [docs/TESTING.md](TESTING.md),
> [docs/PACKAGING.md](PACKAGING.md), and [docs/releases.md](releases.md).

## Delivery and rollback

Keep Autotools authoritative while Meson checks run experimentally. Continue application development and update both definitions for any component already ported. Require both CI paths during validation. Merge small, independently verifiable PRs into `main`. Separate runtime refactoring, warning fixes, formatting sweeps, and ABI work from build changes.

| Phase | Evidence for completion |
| --- | --- |
| 0. Baseline | Feature, file, ABI, and executed-test inventories plus repeatable timings |
| 1. Foundation | Offline setup, feature probes, isolated generated headers and profiles |
| 2. Applications | Libraries, player, helpers, translations, and resources build and stage |
| 3. Plugins | All supported modules load and an external SDK fixture works |
| 4. Tests | Existing suites run and omitted required tests fail verification |
| 5. Developer tools | Just commands preserve scheduling and worktree isolation |
| 6. Diagnostics | Both compilers, lint, formatting, coverage, and sanitizer checks exercised |
| 7. Distribution | Offline archive and clean DEB, AppImage, and Snap checks pass |
| 8. Automation | Local and required CI checks agree and release artifacts retain identity |
| 9. Validation | Compatibility and benchmark comparisons reviewed, full release rehearsed |
| 10. Cutover | Both fresh-checkout workflows below pass after legacy removal |
| 11. Follow-ups | Flatpak, Windows CI, portable exports, signing, optimization, and scheduling evaluated separately |

Phases group outcomes. Follow the task dependencies for execution order. Start experimental CI once setup works. Assign one owner to shared entry points before splitting plugin categories or package recipes across worktrees. Prepare version checks before building archives. Phase 11 never blocks Linux cutover.

For each PR, record verification and how to revert it. Before removal, record the last green dual-build commit and rehearse a release without publishing. If cutover fails, revert the removal and dependent changes and rerun both gates. Keep no permanent legacy branch.

## Migration inventory

This source inventory describes `7987b67`. Phase 0 must capture observed outputs under default, minimal, and release configurations before implementation. The captured outputs live in [inventory/autotools-phase0.md](inventory/autotools-phase0.md).

| Area | Existing inputs and behavior to check |
| --- | --- |
| Configuration | `configure.in`, `libxmms/configure.in`, `Makefile.am` and 33 nested Automake files. Compare separate headers, version, endian and function probes, gettext, install paths, IPv6 and GTK-MCP defaults, CD overrides and plugin selections. |
| Libraries | `libxmms/Makefile.am` builds `libxmms.so.1.3.1` with SONAME `libxmms.so.1`. Compare exports, ten installed headers, `xmms-config` and `xmms.m4`. Private libraries include bitmap fonts, GTK themes, and `Output/core`. |
| Applications | `xmms/xmms-classic` exports symbols. Check `prefs/xmms-prefs`, `vis/xmms-vis`, `wmxmms/wmxmms`, helper lookup in `xmms/prefs_launch.c` and `xmms/vis_host_lifecycle.c`, `xmms/defskin`, `intl`, and `po`. |
| Dependencies | GTK ≥ 4.10, GLib ≥ 2.66, GModule, threads, X11/Xext, epoxy, math, gettext and iconv. Check direct zlib links even when detection says optional. Exercise SM/ICE, XF86VidMode, Wayland, GLX and EGL feature combinations. |
| Classic modules | `Input`: cdaudio, mikmod, mpg123, tonegen, vorbis, wav. `Output`: alsa, disk_writer. `Effect`: echo_plugin, stereo_plugin, voice. `General`: coverviewerxp, ir, joystick, song_change. `Visualization`: blur_scope, opengl_spectrum, sanalyzer. |
| Vis host plugins | `vis/plugins`: opengl_spectrum and christmas_santa_dj. Verify `xmms_vis_client_info`, ABI v1, and flat `VisClient` install. Compare Santa's generated and source install rules before replacing them. |
| Discovery | `xmms/pluginenum.c`, `xmms/outputplugin.c`, and `xmms/vis_host_plugins.c` assume `.libs`. Check installed category paths, shared `Plugins`, `libALSA.so`, host exports and CoverViewerXP assets against [ADR 0010](adr/0010-coverviewerxp-as-in-process-general-plugin.md). |
| Tests and worktrees | `tests/Makefile`, `tests/test-pluginenum.c`, `tools/dev-container.sh`, `tools/dev-{build,run,scheduler,bounds}.sh`, `tools/worktree-profile.sh`, `tools/run-c-lint.sh`. Compare conditional test selection, resource limits, and profile paths. |
| Packaging | `packaging/debian/rules` uses multiarch paths. `tools/build-appimage.sh` stages `/usr/lib`. `snap/snapcraft.yaml` uses `/snap/xmms-classic/current/usr`. Revisit `tests/test-package-recipes.sh` assertions and `tools/check-release-version.sh` checks of generated files. |
| Automation | `.github/workflows/` includes `ci.yml`, `ci-image.yml`, `release-gates.yml`, `release-linux-packages.yml`, and `snap-publish.yml`. Trace `dist-gzip`, Xvfb `distcheck`, manual draft creation, and separate store promotion. |

## Before changing the build

Record configuration time, clean build time, peak memory, and rebuild times after changing one source file, changing one plugin, and changing nothing. Time a focused test, the full suite, and concurrent builds in separate worktrees. Record the machine, revision, compiler, enabled features, job limits, and cache state so we can repeat the comparison.

Provisional elapsed-time reduction targets are 30% for configuration, 70% for a no-change build, and 30% each for single-source and single-plugin rebuilds. Use phase 0 variance to define material regressions for clean builds and focused tests and document a memory budget. Revisit targets against the baseline before enforcing any threshold.

## Build architecture

Use one Meson project with component-owned definitions and a single Ninja graph. Put generated files and artifacts in `build/<profile>/`. Provide `debug` (the default), `release`, `debugoptimized`, `asan`, `ubsan`, `tsan`, `coverage`, and `ci`. Switching build profiles must preserve the worktree's development profile.

Prefer system packages and pkg-config. Disable automatic downloads. Require explicit approval for dependency fallbacks. Give optional plugins and dependencies `auto`, `enabled`, and `disabled` settings. Fail when an explicitly requested feature is unavailable. Summarize the platform, compiler, profile, enabled features, and reasons for omissions at setup. Release builds must request their required features explicitly.

Keep platform probes separate from common definitions. Support GCC and Clang, generate `compile_commands.json`, and share optional ccache storage across worktrees. Provide an uncached CI path. Introduce warnings consistently and reserve warnings as errors for controlled CI jobs once they pass cleanly.

## Plugin compatibility

Give development runs an explicit `build/<profile>/plugins/` root with `Input`, `Output`, `Effect`, `General`, `Visualization`, and `VisClient` directories. Test with a second installation present and verify the loaded paths. Update discovery and test fixtures together.

Move classic plugin loading to GModule in a separate change. Check existing binaries, entry points, Linux filenames, and access to player symbols. Preserve the public headers, library ABI, `xmms-config`, and `xmms.m4`. Add `xmms-classic.pc` and check that an external plugin can build against the installed SDK.

## Developer commands and scheduling

Use Just as an optional command runner. `just` lists commands. `just build` configures a missing build directory automatically. `just doctor` reports missing tools and dependencies and suggests installation commands without installing anything.

| Area | Recipes |
| --- | --- |
| Development | `setup`, `build`, `run`, `debug`, `doctor` |
| Verification | `test [name]`, `test-suite <suite>`, `smoke`, `lint`, `format`, `check`, `ci`, `coverage` |
| Maintenance | `clean`, `distclean`, `bench-build` |
| Distribution | `package`, `dist` |

Limit `clean` to generated artifacts in the selected build and `distclean` to known project build directories. Keep mutable outputs and player settings local to each worktree. Only share caches that support concurrent use.

Route scheduled builds through the existing scheduler. Keep one native slot with up to six jobs, one container slot with up to four jobs and four CPUs, interactive priority, and the ten-minute wait limit. Evaluate configurable, resource-aware limits separately after benchmarking.

## Tests and CI

Register existing tests with Meson. Allow multiple suites per test: `unit`, `integration`, `plugins`, `audio`, `ui`, `pixel`, `smoke`, `packaging`, and `portability`. Report why each omitted test did not run. Check the expected inventory in CI and release jobs so missing or skipped required tests fail verification.

Use native builds for everyday work. Start isolated Xvfb displays automatically for Linux GUI tests that need them. Preserve committed pixel baselines. Run reproducibility checks in containers and verify releases in a clean environment.

Share verification commands between `just ci` and GitHub Actions. Keep credentials, artifact uploads, and publishing in the workflow. Audit existing scripts and retire each one once its replacement covers its responsibilities.

## Development tools and quality gates

Require Meson, Ninja, a C compiler, pkg-config, and project dependencies for a basic build. Recommend Just, ccache, GDB, and clangd. Install analysis, diagnostic, and packaging tools only for the jobs that use them.

Build as GNU C17 with GCC by default. Verify GCC and Clang in CI. Expose the selected compilation database to clangd without committing local paths. Support GDB and optionally LLDB for `debug`, `debug-prefs`, `debug-vis`, and `debug-test <name>`. Give `setup-mcp` and `run-mcp` an isolated GTK-MCP build with dependency and runtime path detection. Keep GTK-MCP off in normal and release builds.

| Command | Scope |
| --- | --- |
| `just check` | Build, focused checks, lint, and smoke tests |
| `just ci` | Full required tests, formatting checks, analysis, and distribution verification |
| `just deep-check` | Scheduled or on-demand sanitizers, coverage, and extended diagnostics |

Keep Cppcheck mandatory with its existing baseline and narrow suppressions. Phase in clang-tidy using the compilation database. Match clang-format to the existing eight-column tabs and start `format` and `format-check` on changed code. Introduce ShellCheck, shfmt, actionlint, and the Meson and Just formatters incrementally. Use consistent tool versions in CI.

Start with `asan` and `ubsan`. Offer `tsan` and `valgrind` separately. Investigate baseline findings, justify suppressions, and promote stable sanitizer suites into required CI. Report line and branch coverage by component in HTML and machine-readable formats. Track regressions against the measured baseline before setting thresholds. Prioritize audio, playlists, plugins, configuration, skins, and interprocess communication.

## Performance evidence

Use Hyperfine where suitable and measure CPU and peak memory separately. Include cold and warm compiler caches and a shared-header change in the baseline scenarios. Save machine-readable results and compare migration milestones and releases. Investigate regressions before enforcing timing limits on shared runners.

Start with standard optimization levels. Compare existing inlining, loop unrolling, and fast-math flags against them. Require audio correctness checks and measured benefits for aggressive floating-point options. Evaluate LTO, ThinLTO, mold, and LLD while checking plugin exports, ABI, and CPU compatibility. Keep native CPU tuning local and defer profile-guided optimization.

## Packaging and releases

Keep Ubuntu 24.04 amd64 as the official Linux build environment. Ship a source tarball, runtime and development DEBs, AppImage, and strict core24 Snap. Add Flatpak as a separate milestone after migration. Leave RPM and Windows ZIP and installer packages for future work and PKGBUILD maintenance to the community.

Use `just package <format>` or `just package all` for maintained formats. Check prerequisites and isolate format-specific recipes from the core build. Collect artifacts under ignored `dist/` subdirectories by format, with separate `checksums/` and `reports/` directories. Restrict cleanup to generated outputs.

Support configurable prefixes, multiarch library directories, and staged installs. Opt portable packages into executable-relative resource discovery. Define how development, installed, and portable builds locate plugins, assets, skins, translations, icons, desktop files, helpers, and libraries. Preserve user overrides.

Test each format in a clean environment. Check installation or extraction, launch, plugin and skin discovery, preferences, visualization, controlled audio playback, and removal as applicable. Replace `distcheck` with a gate that extracts the source archive, configures offline without Git metadata, builds, runs required tests, stages and verifies installation, then checks cleanup and source integrity.

Use `VERSION` for application SemVer and keep library ABI versions independent. Have `just release-check` verify the tree and version consistency. Have `just release-prepare <version>` prepare metadata and notes and run verification. Leave commits, annotated `vMAJOR.MINOR.PATCH` tags on `main`, workflow dispatch, and publication to maintainers.

Build official packages once. Verify those exact files, generate SHA-256 checksums and an SPDX SBOM, and attach provenance where available. Review a draft GitHub release before publication. Keep published releases immutable. Promote the verified Snap separately through edge, beta, candidate, and stable. Keep successful nightly builds in short-lived Actions artifacts outside official channels.

Support `SOURCE_DATE_EPOCH`, remove machine-specific paths, record tool and dependency versions, and compare independent clean builds starting with archives and core binaries. Introduce signed tags once keys are configured. Evaluate signed checksum manifests separately and defer Windows signing to the port.

## Windows readiness

Keep the Linux migration independent of the Windows port. During migration, separate platform probes, identify plugin capabilities, and report unsupported platforms separately from disabled features or missing dependencies. Check paths with spaces and Unicode, case sensitivity, temporary and configuration directories, executable discovery, and filename extensions. Track substantial runtime changes separately.

Prefer GLib and GTK APIs. Where platforms differ, select implementation files in Meson and keep conditional compilation local. Use Python 3 for new complex cross-platform scripts. Retain useful platform-specific scripts and expose common `doctor`, `setup`, `build`, `run`, `test`, and `clean` commands through Just.

Target Windows 11 x86-64 first, with MinGW-w64 GCC in the MSYS2 UCRT64 shell. End users should need no MSYS2 installation. Start experimental native Windows CI with dependency checks, then configuration, portable libraries and tests, plugins, the player, and packaging. Require checks only when supported and reliable. Add Linux cross-compilation later and keep native runtime tests.

Document the plugin ABI and introduce portable symbol visibility macros with Linux binary compatibility tests. Move new host services toward documented library or host interfaces. Treat reducing existing executable symbol dependencies as a separate milestone.

Keep GTK4 and the current process roles and control protocol. Isolate X11 behavior and preserve Linux pixel baselines. Evaluate Windows sockets or named pipes for access control and session isolation. Start a separate WASAPI output plugin in shared mode. Defer exclusive mode and native Wayland work.

Ship a portable ZIP with optional local settings and an installer with shortcuts and uninstall support once the port is ready. Bundle GTK, runtime libraries, plugins, and assets. Choose installer tooling during the port.

## Checks before retiring Autotools

- Compare the player, helpers, libraries, translations, plugins, and installed development files under equivalent configurations. Verify existing plugins and user settings still work. Record any intentional compatibility break as a separate decision.
- Check plugin discovery in a development build and after installation. Compare the tests that actually ran, including pixel checks. Some current tests depend on finding Libtool output directories.
- Verify debugging, sanitizers, coverage, static analysis, and CI. Repeat the performance measurements and investigate regressions.
- Build and test a release from its source archive. Check Debian, AppImage, and Snap packages with their own installation paths.
- Document setup, build, run, test, clean, and packaging commands in `docs/BUILDING.md`. Cover direct Meson use, worktree development profiles, and workflows for contributors and coding agents.

Require clean, incremental, and concurrent runs, unchanged playlists and settings, working GTK-MCP, audio fixtures, and pixel comparisons without unexplained differences. Record evidence and any approved exceptions in Beads.

## Cutover and handoff

Audit removal of `configure`, `configure.in`, Automake inputs and generated Makefiles, obsolete helper scripts, Libtool machinery, private M4 macros, `.libs` lookup, and legacy CI and documentation. Preserve external SDK compatibility files. Update the Snap and vis host layout decisions as their replacements ship.

From separate clean checkouts without Autotools, verify both workflows:

```sh
just doctor
just build
just run
just test
just check
just package deb
```

```sh
meson setup build
meson compile -C build
meson test -C build
DESTDIR="$PWD/stage" meson install -C build
```

Keep the quick start in `README.md`, build options in `docs/BUILDING.md`, test procedures in `docs/TESTING.md`, packages in `docs/PACKAGING.md`, and publishing in `docs/releases.md`. Point `AGENTS.md` to those procedures. Retain this migration history, ADRs, and glossary definitions.

## Cutover record

Task `xmms-classic-9bj.11.1` performed the cutover on 2026-12-23 from the
integration base `8157e46494f91720b2d9e457e3d6a697b9807864` (merge commit of
PR #238 into `integration/xmms-classic-9bj.11`, which was green for the
required checks including the Meson GCC/Clang dual build). That is the last
green dual-build revision: PR #238's checks passed both the Autotools and
Meson paths before this cutover PR removed Autotools. The earlier release
rehearsal base `85efd6ceb2537e8e7460c739a3fa5d2e61a77ed4` remains the recorded
rehearsal revision in [release-rehearsal.md](release-rehearsal.md).

The cutover removed `configure`, `configure.in`, all Automake inputs and
generated Makefiles, Libtool machinery and `.libs` build-tree lookups, private
M4 macros, the vendored `intl/` tree, obsolete gettext Autotools scaffolding,
obsolete benchmark/container helper scripts, and the Autotools CI and
instruction paths. It preserved `xmms.m4`, `xmms-config`, `xmms-classic.pc`,
the installed headers and library ABI, and the Linux runtime and packaging
behaviour. Meson and Ninja are now the sole build definition; active
instructions live in `README.md`, `CONTRIBUTING.md`, `AGENTS.md`,
[docs/BUILDING.md](BUILDING.md), [docs/TESTING.md](TESTING.md),
[docs/PACKAGING.md](PACKAGING.md), and [docs/releases.md](releases.md).

### Reverting the cutover

No public tag or release was created by the cutover. If a required gate
regresses after the cutover, revert the cutover commit(s) (or `git revert` the
merge commit with `-m 1`) to restore the last green dual-build revision
`8157e46494f91720b2d9e457e3d6a697b9807864`, or the newer green dual-build
commit recorded in the cutover task evidence if one exists, then rerun both
the restored gates (the historical Autotools `make gate-local` and the Meson
`just ci`) and the release rehearsal in
[release-rehearsal.md](release-rehearsal.md) before retrying cutover. Keep no
permanent legacy branch. Fresh-clone verification of both current workflows is
recorded in bead `xmms-classic-9bj.11.2`.
