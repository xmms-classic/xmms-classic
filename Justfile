# Optional developer commands for Meson profiles (docs/dev-profiles.md).
# Run `just` or `just --list` to list commands.

set shell := ["sh", "-eu", "-c"]
set positional-arguments := true

# List available commands.
default:
    @just --list

# Report missing required tools/dependencies and optional recommendations.
doctor:
    @sh tools/dev-just.sh doctor

# Configure a Meson development profile under build/<profile> (debug default).
setup profile="debug":
    @sh tools/dev-just.sh setup "$1"

# Build a Meson profile through the bounded shared scheduler (debug default).
build profile="debug":
    @sh tools/dev-just.sh build "$1"

# Build and launch the Meson player with this worktree's development profile.
run *args:
    @sh tools/dev-just.sh run "$@"

# Clean generated artifacts in one Meson profile build directory.
clean profile="debug":
    @sh tools/dev-just.sh clean "$1"

# Remove known profile build directories and the isolated build/mcp.
distclean:
    @sh tools/dev-just.sh distclean

# Run focused Meson tests (XMMS_PROFILE, default debug); builds on-demand artifacts and provisions the uv pytest env; no names run smoke.
test *tests:
    @sh tools/dev-just.sh test "$@"

# Run a canonical suite, named audio selection, or shared pr/full selection; freshens on-demand artifacts first.
test-suite suite *args:
    @sh tools/dev-just.sh test-suite "$@"

# Validate an explicit local music directory read-only through built decoders.
test-audio-library root *args:
    @sh tools/dev-just.sh test-audio-library "$@"

# Run the canonical 11-test smoke suite through the Meson build (builds on-demand artifacts; provisions uv pytest env when needed).
smoke *args:
    @sh tools/dev-just.sh smoke "$@"

# Run the standard deterministic local audio tests.
test-audio:
    @sh tools/dev-just.sh test-suite audio-standard

# Run all offline audio tests, including the bounded-read workload.
test-audio-full:
    @sh tools/dev-just.sh test-suite audio-full

# Run generated damaged-media and malformed-metadata tests.
test-audio-corrupt:
    @sh tools/dev-just.sh test-suite audio-corrupt

# Run local audio output timing and failure simulation tests.
test-audio-output:
    @sh tools/dev-just.sh test-suite audio-output

# Run the local verification gate: build, lint, and smoke tests.
check:
    @sh tools/dev-just.sh check

# Run the deterministic offline final-revision preflight on an incremental build (requires uv and a provisioned or warm pytest env).
preflight *args:
    @sh tools/preflight.sh "$@"

# Run the full required verification with the same commands as GitHub Actions (full suite includes locked uv pytest scenarios).
ci:
    @sh tools/dev-ci.sh

# Report changed-path scope and recommended local checks against a base ref.
checks-for-diff base="origin/main":
    @sh tools/check-scope.sh "$1"

# Run extended diagnostics: sanitizers, coverage, warning policy, TSan, Valgrind.
deep-check:
    @sh tools/dev-just.sh deep-check

# Validate real ALSA and PipeWire-backed ALSA audio with packaged builds (opt-in, audible).
test-audio-hardware *args:
    @python3 tools/audio-hardware.py "$@"

# Validate live station metadata and cancellation with an explicit URL (opt-in, network).
test-radio-live url *args:
    @url="$1"; shift; python3 tools/audio-hardware.py --live-station "$url" "$@"

# Verify VERSION matches both builds, package metadata and the changelog.
release-check:
    @version="$(cat VERSION)" && sh tools/check-release-version.sh "$version" . >/dev/null && echo "release-check: OK ($version)"

# Prepare release metadata and notes without committing, tagging or publishing.
release-prepare version:
    @sh tools/prepare-release.sh "$1"

# Build the source archive and verify it offline without Git metadata.
dist *args:
    @sh tools/source-archive.sh dist "$@"

# Build and verify one maintained package format (deb, appimage, snap) or all.
package format:
    @sh tools/package.sh package "$1"

# Report missing packaging tools for one format (deb, appimage, snap, all).
package-check format:
    @sh tools/package.sh check "$1"

# Remove generated package artifacts for one format (default: all).
package-clean format="all":
    @sh tools/package.sh clean "$1"

# Build and run compiled smoke tests under AddressSanitizer with narrow suppressions.
asan *tests:
    @sh tools/dev-just.sh asan "$@"

# Build and run compiled smoke tests under UndefinedBehaviorSanitizer.
ubsan *tests:
    @sh tools/dev-just.sh ubsan "$@"

# Build and run compiled smoke tests under ThreadSanitizer (skips if unsupported).
tsan *tests:
    @sh tools/dev-just.sh tsan "$@"

# Run compiled smoke tests under Valgrind memcheck (skips if valgrind is absent).
valgrind *tests:
    @sh tools/dev-just.sh valgrind "$@"

# Build, run the unit suite, and write per-component HTML/XML/JSON coverage reports.
coverage *tests:
    @sh tools/dev-just.sh coverage "$@"

# Verify the controlled Meson warning policy with each available GCC/Clang compiler.
warning-policy *args:
    @sh tools/dev-just.sh warning-policy "$@"

# Run mandatory Cppcheck plus available changed-code checks (--verbose shows tool hints).
lint *args:
    @python3 tools/run-quality.py lint "$@"

# Run lint or build in the pinned CI image with podman (steps: lint, build).
pinned step="lint":
    @sh tools/dev-pinned.sh "$1"

# Format changed C lines in place with clang-format.
format *args:
    @python3 tools/run-quality.py format "$@"

# Check changed-code clang-format without writing files.
format-check *args:
    @python3 tools/run-quality.py format-check "$@"

# Run clang-tidy on changed C translation units using the Meson compilation database.
clang-tidy *args:
    @python3 tools/run-quality.py clang-tidy "$@"

# Benchmark Meson builds with tools/bench-meson.py (default: one bounded default scenario under build/bench-build).
bench-build *args:
    @sh tools/dev-just.sh bench-build "$@"

# Build and launch the player under the debugger (gdb, or lldb via XMMS_DEBUGGER).
debug *args:
    @sh tools/dev-just.sh debug "$@"

# Build and launch xmms-prefs under the debugger.
debug-prefs *args:
    @sh tools/dev-just.sh debug-prefs "$@"

# Build and launch xmms-vis under the debugger.
debug-vis *args:
    @sh tools/dev-just.sh debug-vis "$@"

# Build and debug one compiled test executable in build/<profile>/tests.
debug-test name *args:
    @sh tools/dev-just.sh debug-test "$@"

# Ensure a profile setup and write a local gitignored .clangd pointing at its compile_commands.json.
clangd profile="debug":
    @sh tools/dev-just.sh clangd "$1"

# Configure the isolated build/mcp player with the detected gtk-mcp installation.
setup-mcp:
    @sh tools/dev-just.sh setup-mcp

# Build and launch the isolated build/mcp player in this worktree's MCP profile.
run-mcp *args:
    @sh tools/dev-just.sh run-mcp "$@"

# Reset only this worktree's persistent MCP inspection profile.
reset-mcp:
    @sh tools/dev-just.sh reset-mcp
