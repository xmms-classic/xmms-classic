#!/bin/sh
# Contract tests for the optional Just developer commands
# (xmms-classic-9bj.6.1 and 9bj.6.2): static Justfile/helper wiring, doctor
# required/optional reporting, profile setup/build/run, tests, bench-build,
# debugger targets, clangd exposure, isolated gtk-mcp builds and MCP profile
# isolation/reset, shared scheduler serialization, per-worktree locking,
# ccache configuration and cleanup isolation. Doctor scenarios use only shell-builtin utilities plus
# stubs, so they run in the pinned CI image. Dynamic just scenarios are
# reported as skipped there because the image has no just, meson, ninja or
# git; debugger and clangd assertions use stubs, not host installations.
#
# Run from just test or directly: tests/test-dev-just.sh <top_srcdir>
set -eu

srcdir=$(cd "${1:?usage: tests/test-dev-just.sh <top_srcdir>}" && pwd -P)
tools=$srcdir/tools

failures=0

ok()
{
	echo "ok - $1"
}

not_ok()
{
	echo "not ok - $1" >&2
	failures=$((failures + 1))
}

require_file()
{
	if test -f "$srcdir/$1"; then
		ok "includes $1"
	else
		not_ok "includes $1"
	fi
}

require_text()
{
	file=$1
	text=$2
	description=$3
	if test -f "$srcdir/$file" && grep -F -- "$text" "$srcdir/$file" >/dev/null; then
		ok "$description"
	else
		not_ok "$description"
	fi
}

for file in \
	Justfile \
	tools/dev-doctor.sh \
	tools/dev-just.sh \
	tools/dev-meson.sh \
	tools/dev-pinned.sh \
	tools/test-skip-hints.py
do
	require_file "$file"
done

require_text Justfile 'doctor:' 'exposes doctor in the Justfile'
require_text Justfile 'setup profile="debug":' 'exposes setup in the Justfile'
require_text Justfile 'build profile="debug":' 'exposes build in the Justfile'
require_text Justfile 'run *args:' 'exposes run in the Justfile'
require_text Justfile 'clean profile="debug":' 'exposes clean in the Justfile'
require_text Justfile 'distclean:' 'exposes distclean in the Justfile'
require_text Justfile 'test *tests:' 'exposes test in the Justfile'
require_text Justfile 'test-suite suite *args:' 'exposes test-suite in the Justfile'
require_text Justfile 'test-audio-library root *args:' 'exposes test-audio-library in the Justfile'
require_text Justfile 'smoke *args:' 'exposes smoke in the Justfile'
require_text Justfile 'test-audio:' 'exposes test-audio in the Justfile'
require_text Justfile '@sh tools/dev-just.sh test-suite audio-standard' \
	'runs the standard local audio suite'
require_text Justfile 'test-audio-full:' 'exposes test-audio-full in the Justfile'
require_text Justfile '@sh tools/dev-just.sh test-suite audio-full' \
	'runs the full offline audio suite'
require_text Justfile 'test-audio-corrupt:' 'exposes test-audio-corrupt in the Justfile'
require_text Justfile '@sh tools/dev-just.sh test-suite audio-corrupt' \
	'runs the damaged-media audio suite'
require_text Justfile 'test-audio-output:' 'exposes test-audio-output in the Justfile'
require_text Justfile '@sh tools/dev-just.sh test-suite audio-output' \
	'runs the simulated output audio suite'
require_text Justfile 'bench-build *args:' 'exposes bench-build in the Justfile'
require_text Justfile 'debug *args:' 'exposes debug in the Justfile'
require_text Justfile 'debug-prefs *args:' 'exposes debug-prefs in the Justfile'
require_text Justfile 'debug-vis *args:' 'exposes debug-vis in the Justfile'
require_text Justfile 'debug-test name *args:' 'exposes debug-test in the Justfile'
require_text Justfile 'clangd profile="debug":' 'exposes clangd in the Justfile'
require_text Justfile 'setup-mcp:' 'exposes setup-mcp in the Justfile'
require_text Justfile 'run-mcp *args:' 'exposes run-mcp in the Justfile'
require_text Justfile 'reset-mcp:' 'exposes reset-mcp in the Justfile'
require_text Justfile 'release-check:' 'exposes release-check in the Justfile'
require_text Justfile 'release-prepare version:' 'exposes release-prepare in the Justfile'
require_text Justfile 'pinned step="lint":' 'exposes pinned in the Justfile'
require_text Justfile 'tools/dev-pinned.sh' \
	'routes the pinned-image recipe through the podman helper'
require_text Justfile '@just --list' 'lists commands when just runs without arguments'

require_text tools/dev-just.sh 'dev-scheduler.sh' \
	'routes just operations through the shared scheduler helper'
require_text tools/dev-just.sh 'dev-bounds.sh' \
	'uses the shared ten-minute bounds'
require_text tools/dev-just.sh 'worktree-profile.sh' \
	'preserves the worktree development profile'
require_text tools/dev-just.sh 'mcp-ensure' \
	'uses the separate persistent MCP profile for inspection launches'
require_text tools/dev-just.sh 'mcp-reset' \
	'resets only the selected worktree MCP profile'
require_text tools/worktree-profile.sh 'mcp-ensure' \
	'manages the separate MCP profile'
require_text tools/worktree-profile.sh 'mcp-reset' \
	'exposes explicit MCP profile reset'
require_text tools/dev-just.sh 'cap_jobs' \
	'applies the approved hard job cap'
require_text tools/dev-just.sh 'native-build.lock' \
	'serializes writes per worktree build directory'
require_text tools/dev-just.sh 'bounded_log' \
	'runs builds and cleanup through bounded logs'
require_text tools/dev-just.sh 'XMMS_USER_DIR=' \
	'launches the player with the worktree user directory'
require_text tools/dev-just.sh 'XMMS_SOCKET_ABSTRACT' \
	'clears the abstract control socket flag for launches'
require_text tools/dev-just.sh 'meson test -C' \
	'runs tests through the Meson test runner'
require_text tools/dev-just.sh '--no-rebuild' \
	'keeps Meson test runs from rebuilding outside the bounded build'
require_text tools/dev-just.sh 'unit|integration|plugins|audio|audio-stress|audio-fast|audio-standard|audio-full|audio-corrupt|audio-output|ui|pixel|smoke|packaging|portability' \
	'validates canonical and audio-selection test suites'
require_text tools/dev-just.sh 'pr|full)' \
	'accepts the shared PR and unrestricted selections'
require_text tools/dev-just.sh 'meson-test-selection.sh' \
	'uses the same selection helper as CI'
require_text tools/dev-just.sh 'test-audio-library requires an explicit root directory' \
	'requires an explicit root for test-audio-library'
require_text tools/dev-just.sh 'bench-meson.py' \
	'uses the Meson benchmark tool'
require_text tools/dev-just.sh 'XMMS_DEBUGGER' \
	'selects the debugger and reports a missing one'
require_text tools/dev-just.sh '--args' \
	'launches GDB with target arguments'
require_text tools/dev-just.sh 'shell-backed' \
	'rejects shell-only tests for debug-test'
require_text tools/dev-just.sh 'CompilationDatabase' \
	'exposes a relative clangd compilation database'
require_text tools/dev-just.sh 'gtk-mcp-agent' \
	'detects gtk-mcp via pkg-config or prefix paths'
require_text tools/dev-just.sh 'libgtk_mcp_agent_capi' \
	'verifies the gtk-mcp agent library'
require_text tools/dev-just.sh 'LD_LIBRARY_PATH' \
	'sets the gtk-mcp runtime library path for run-mcp'
require_text tools/dev-just.sh 'nothing was installed' \
	'reports missing gtk-mcp without installing anything'
require_text tools/dev-just.sh 'test-skip-hints.py' \
	'prints re-enable hints after skipped focused tests'
require_text tools/dev-just.sh 'XMMS_VERBOSE' \
	'accepts XMMS_VERBOSE for full test output'
require_text tools/dev-just.sh '--verbose' \
	'accepts --verbose for full test output'
require_text tools/dev-just.sh '[ -t 1 ]' \
	'keeps full test output on a terminal'
require_text docs/dev-profiles.md 'XMMS_VERBOSE=1' \
	'documents verbose test output in dev profiles'
require_text tools/test-skip-hints.py 'meson configure' \
	'formats the exact re-enable command'
require_text tools/test-skip-hints.py 'ffaudio' \
	'handles the ffaudio feature option'
require_text tools/dev-pinned.sh 'ghcr.io/xmms-classic/xmms-classic/ci-noble@sha256:7dc77834c54234b00e33c7ae78ce3d486748527ca25d9c6e8023c8526a96ad15' \
	'pins the CI image digest'
require_text tools/dev-pinned.sh 'sudo apt install podman' \
	'prints a podman install hint when missing'
require_text tools/dev-pinned.sh '--network=none' \
	'runs the pinned container without network access'
require_text tools/dev-pinned.sh 'sh tools/ci-steps.sh lint' \
	'runs the shared lint step in the pinned image'
pinned_digest=$(sed -n 's/^image=.*@\(sha256:[0-9a-f]*\)$/\1/p' \
	"$tools/dev-pinned.sh")
if [ -n "$pinned_digest" ] &&
	grep -F "ci-noble@$pinned_digest" \
		"$srcdir/.github/workflows/release-gates.yml" >/dev/null; then
	ok "keeps the pinned lint image digest in sync with release gates"
else
	not_ok "keeps the pinned lint image digest in sync with release gates"
fi
require_text tools/dev-doctor.sh 'libvorbis-dev' \
	'reports missing Vorbis dev packages with an install hint'
require_text tools/dev-doctor.sh 'libmikmod-dev' \
	'reports missing MikMod dev packages with an install hint'
require_text tools/dev-doctor.sh 'libavformat-dev' \
	'requires the FFmpeg development packages for standard builds'
require_text docs/BUILDING.md 'just pinned' 'documents the pinned-image recipe'
require_text docs/BUILDING.md 'libvorbis-dev' \
	'documents optional plugin dev packages'
require_text docs/dev-profiles.md 'just pinned' \
	'documents the pinned-image recipe in dev profiles'
require_text docs/dev-profiles.md 'libvorbis-dev' \
	'documents optional plugin dev package checks'
require_text docs/TESTING.md 'meson configure build/debug -Dffaudio=enabled' \
	'documents the focused skip re-enable hint'
require_text AGENTS.md 'just doctor' \
	'points agents to doctor for missing optional plugin packages'
require_text tools/dev-meson.sh 'debug release debugoptimized asan ubsan tsan coverage ci' \
	'supports the documented Meson build profiles'
require_text tools/dev-meson.sh 'CCACHE_BASEDIR' \
	'sets the shared ccache basedir'
require_text tools/dev-meson.sh 'HAVE_GTK_MCP' \
	'rejects an MCP-enabled normal profile build directory'
require_text tools/dev-meson.sh '-Dgtk-mcp=disabled' \
	'explicitly disables gtk-mcp in normal profiles'
require_text tools/dev-meson.sh 'setup-mcp' \
	'configures the isolated gtk-mcp build'
require_text tools/dev-meson.sh 'build-mcp' \
	'builds the isolated gtk-mcp build'
require_text .gitignore '/.clangd' \
	'ignores the local clangd configuration'
require_text tools/dev-doctor.sh '1.3.2' \
	'requires Meson 1.3.2 or newer'
require_text tools/dev-doctor.sh 'sudo apt install' \
	'prints Ubuntu install suggestions without installing'
for file in Justfile tools/dev-just.sh tools/dev-doctor.sh tools/dev-meson.sh tools/dev-pinned.sh tools/worktree-profile.sh tools/test-skip-hints.py tests/test-dev-just.sh tools/prepare-release.sh; do
	require_file "$file"
done

dir=$(mktemp -d "${TMPDIR:-/tmp}/xmms-just-test.XXXXXX")
trap 'rm -rf "$dir"' EXIT INT TERM

# --- doctor contract scenarios ------------------------------------------
doctor_bin=$dir/doctor-bin
mkdir -p "$doctor_bin"

cat > "$doctor_bin/meson" <<'EOF'
#!/bin/sh
if [ "${1:-}" = --version ]; then
	printf '1.10.1\n'
	exit 0
fi
exit 1
EOF
cat > "$doctor_bin/ninja" <<'EOF'
#!/bin/sh
if [ "${1:-}" = --version ]; then
	printf '1.13.2\n'
	exit 0
fi
exit 1
EOF
cat > "$doctor_bin/cc" <<'EOF'
#!/bin/sh
exit 0
EOF
cat > "$doctor_bin/pkg-config" <<'EOF'
#!/bin/sh
case ${1:-} in
	--modversion)
		case ${2:-} in
			gtk4) printf '4.24.1\n' ;;
			glib-2.0|gmodule-2.0) printf '2.90.0\n' ;;
			epoxy) printf '1.5.10\n' ;;
			x11) printf '1.8.13\n' ;;
			xext) printf '1.3.4\n' ;;
			zlib) printf '1.3.2\n' ;;
			libavformat) printf '62.12.102\n' ;;
			libavcodec) printf '62.28.102\n' ;;
			libavutil) printf '60.26.102\n' ;;
			libswresample) printf '6.3.102\n' ;;
			*) exit 1 ;;
		esac
		;;
	--atleast-version=*)
		case ${2:-} in
			gtk4|glib-2.0|libavformat|libavcodec|libavutil|libswresample) exit 0 ;;
			*) exit 1 ;;
		esac
		;;
	--exists)
		case ${2:-} in
			gtk4|glib-2.0|gmodule-2.0|epoxy|x11|xext|zlib|libavformat|libavcodec|libavutil|libswresample) exit 0 ;;
			*) exit 1 ;;
		esac
		;;
	*) exit 1 ;;
esac
EOF
chmod +x "$doctor_bin/meson" "$doctor_bin/ninja" "$doctor_bin/cc" "$doctor_bin/pkg-config"

rc=0
out=$(PATH="$doctor_bin" /bin/sh "$tools/dev-just.sh" doctor 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'meson 1.10.1 (>= 1.3.2)' &&
	printf '%s\n' "$out" | grep -q 'gtk4 4.24.1 (>= 4.10)' &&
	printf '%s\n' "$out" | grep -q 'missing optional: ccache' &&
	printf '%s\n' "$out" | grep -q 'missing optional: clangd' &&
	printf '%s\n' "$out" | grep -q 'missing optional: Vorbis comment editor dev files' &&
	printf '%s\n' "$out" | grep -q 'Ubuntu: sudo apt install libvorbis-dev' &&
	printf '%s\n' "$out" | grep -q 'missing optional: MikMod input plugin dev files' &&
	printf '%s\n' "$out" | grep -q 'Ubuntu: sudo apt install libmikmod-dev' &&
	printf '%s\n' "$out" | grep -q 'Ubuntu install suggestion for optional items: sudo apt install'; then
	ok "doctor exits 0 with optional tools absent and reports suggestions"
else
	not_ok "doctor exits 0 with optional tools absent and reports suggestions (rc $rc)"
fi

plugin_bin=$dir/plugin-bin
cp -R "$doctor_bin" "$plugin_bin"
cat > "$plugin_bin/pkg-config" <<'EOF'
#!/bin/sh
case ${1:-} in
	--modversion)
		case ${2:-} in
			gtk4) printf '4.24.1\n' ;;
			glib-2.0|gmodule-2.0) printf '2.90.0\n' ;;
			epoxy) printf '1.5.10\n' ;;
			x11) printf '1.8.13\n' ;;
			xext) printf '1.3.4\n' ;;
			zlib) printf '1.3.2\n' ;;
			ogg) printf '1.3.5\n' ;;
			vorbis) printf '1.3.7\n' ;;
			vorbisfile) printf '1.3.7\n' ;;
			libmikmod) printf '3.3.8\n' ;;
			libavformat) printf '62.12.102\n' ;;
			libavcodec) printf '62.28.102\n' ;;
			libavutil) printf '60.26.102\n' ;;
			libswresample) printf '6.3.102\n' ;;
			*) exit 1 ;;
		esac
		;;
	--atleast-version=*)
		case ${2:-} in
			gtk4|glib-2.0|vorbis|vorbisfile|libmikmod|libavformat|libavcodec|libavutil|libswresample) exit 0 ;;
			*) exit 1 ;;
		esac
		;;
	--exists)
		case ${2:-} in
			gtk4|glib-2.0|gmodule-2.0|epoxy|x11|xext|zlib|ogg|libavformat|libavcodec|libavutil|libswresample) exit 0 ;;
			*) exit 1 ;;
		esac
		;;
	*) exit 1 ;;
esac
EOF
chmod +x "$plugin_bin/pkg-config"
rc=0
out=$(PATH="$plugin_bin" /bin/sh "$tools/dev-just.sh" doctor 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'ok: Vorbis comment editor: vorbis 1.3.7 (>= 1.0)' &&
	printf '%s\n' "$out" | grep -q 'ok: MikMod input plugin: libmikmod 3.3.8 (>= 3.1.5)'; then
	ok "doctor reports optional plugin dev packages when present"
else
	not_ok "doctor reports optional plugin dev packages when present (rc $rc)"
fi

mikmod_bin=$dir/mikmod-bin
cp -R "$doctor_bin" "$mikmod_bin"
cat > "$mikmod_bin/pkg-config" <<'EOF'
#!/bin/sh
case ${1:-} in
	--modversion)
		case ${2:-} in
			gtk4) printf '4.24.1\n' ;;
			glib-2.0|gmodule-2.0) printf '2.90.0\n' ;;
			epoxy) printf '1.5.10\n' ;;
			x11) printf '1.8.13\n' ;;
			xext) printf '1.3.4\n' ;;
			zlib) printf '1.3.2\n' ;;
			libavformat) printf '62.12.102\n' ;;
			libavcodec) printf '62.28.102\n' ;;
			libavutil) printf '60.26.102\n' ;;
			libswresample) printf '6.3.102\n' ;;
			*) exit 1 ;;
		esac
		;;
	--atleast-version=*)
		case ${2:-} in
			gtk4|glib-2.0|libavformat|libavcodec|libavutil|libswresample) exit 0 ;;
			*) exit 1 ;;
		esac
		;;
	--exists)
		case ${2:-} in
			gtk4|glib-2.0|gmodule-2.0|epoxy|x11|xext|zlib|libavformat|libavcodec|libavutil|libswresample) exit 0 ;;
			*) exit 1 ;;
		esac
		;;
	*) exit 1 ;;
esac
EOF
cat > "$mikmod_bin/libmikmod-config" <<'EOF'
#!/bin/sh
if [ "${1:-}" = --version ]; then
	printf '%s\n' "${STUB_MIKMOD_CONFIG_VERSION:-3.3.8}"
	exit 0
fi
exit 1
EOF
chmod +x "$mikmod_bin/pkg-config" "$mikmod_bin/libmikmod-config"
rc=0
out=$(STUB_MIKMOD_CONFIG_VERSION=3.3.8 PATH="$mikmod_bin" /bin/sh "$tools/dev-just.sh" doctor 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'ok: MikMod input plugin: libmikmod >= 3.1.5'; then
	ok "doctor accepts a sufficient libmikmod-config fallback"
else
	not_ok "doctor accepts a sufficient libmikmod-config fallback (rc $rc)"
fi
rc=0
out=$(STUB_MIKMOD_CONFIG_VERSION=3.1.0 PATH="$mikmod_bin" /bin/sh "$tools/dev-just.sh" doctor 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'missing optional: MikMod input plugin dev files (need libmikmod >= 3.1.5; Ubuntu: sudo apt install libmikmod-dev)' &&
	printf '%s\n' "$out" | grep -q 'Ubuntu install suggestion for optional items: sudo apt install .*libmikmod-dev'; then
	ok "doctor rejects an old libmikmod-config fallback with an install hint"
else
	not_ok "doctor rejects an old libmikmod-config fallback with an install hint (rc $rc)"
fi

empty_bin=$dir/empty-bin
mkdir -p "$empty_bin"
rc=0
out=$(PATH="$empty_bin" /bin/sh "$tools/dev-just.sh" doctor 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'MISSING required: meson' &&
	printf '%s\n' "$out" | grep -q 'MISSING required: ninja' &&
	printf '%s\n' "$out" | grep -q 'MISSING required: C compiler' &&
	printf '%s\n' "$out" | grep -q 'MISSING required: pkg-config' &&
	printf '%s\n' "$out" | grep -q 'sudo apt install'; then
	ok "doctor exits nonzero when required tools are missing"
else
	not_ok "doctor exits nonzero when required tools are missing (rc $rc)"
fi

old_bin=$dir/old-bin
cp -R "$doctor_bin" "$old_bin"
cat > "$old_bin/meson" <<'EOF'
#!/bin/sh
if [ "${1:-}" = --version ]; then
	printf '1.2.0\n'
	exit 0
fi
exit 1
EOF
chmod +x "$old_bin/meson"
rc=0
out=$(PATH="$old_bin" /bin/sh "$tools/dev-just.sh" doctor 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'meson 1.2.0 (need >= 1.3.2)'; then
	ok "doctor rejects Meson older than 1.3.2"
else
	not_ok "doctor rejects Meson older than 1.3.2 (rc $rc)"
fi

rc=0
out=$(PATH="$empty_bin" /bin/sh "$tools/dev-pinned.sh" lint 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'podman is required' &&
	printf '%s\n' "$out" | grep -q 'sudo apt install podman' &&
	printf '%s\n' "$out" | grep -q 'nothing was installed'; then
	ok "pinned-image helper fails with a podman install hint"
else
	not_ok "pinned-image helper fails with a podman install hint (rc $rc)"
fi

podman_bin=$dir/podman-bin
mkdir -p "$podman_bin"
cat > "$podman_bin/podman" <<'EOF'
#!/bin/sh
{
	printf 'podman'
	for a in "$@"; do printf ' %s' "$a"; done
	printf '\n'
} >> "${PODMAN_STUB_LOG:?}"
exit 0
EOF
chmod +x "$podman_bin/podman"
PODMAN_STUB_LOG=$dir/podman-build.log
: > "$PODMAN_STUB_LOG"
rc=0
out=$(PODMAN_STUB_LOG="$PODMAN_STUB_LOG" PATH="$podman_bin" \
	/bin/sh "$tools/dev-pinned.sh" build 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	grep -q '^podman run --init --rm --network=none -e LC_ALL=C.UTF-8 -v .*:/src -w /src ghcr.io/xmms-classic/xmms-classic/ci-noble@sha256:7dc77834c54234b00e33c7ae78ce3d486748527ca25d9c6e8023c8526a96ad15 bash -ec sh tools/ci-steps.sh meson-setup /tmp/xmms-build && sh tools/ci-steps.sh meson-build /tmp/xmms-build$' "$PODMAN_STUB_LOG"; then
	ok "pinned-image helper runs build in the pinned CI image"
else
	not_ok "pinned-image helper runs build in the pinned CI image (rc $rc)"
fi

# --- dynamic just scenarios ---------------------------------------------
have_just=0
if command -v just >/dev/null 2>&1 &&
	command -v git >/dev/null 2>&1 &&
	command -v flock >/dev/null 2>&1 &&
	command -v timeout >/dev/null 2>&1; then
	have_just=1
fi

if [ "$have_just" -eq 0 ]; then
	ok "just lists commands (skipped: just or required host tools not available)"
	ok "just build auto-configures a missing profile (skipped: just or required host tools not available)"
	ok "second just build skips setup and is incremental (skipped: just or required host tools not available)"
	ok "just build caps jobs at the native slot limit (skipped: just or required host tools not available)"
	ok "just profile selection preserves the worktree development profile (skipped: just or required host tools not available)"
	ok "just run launches with the worktree profile and releases the slot (skipped: just or required host tools not available)"
	ok "just clean only runs meson clean for the selected profile (skipped: just or required host tools not available)"
	ok "just distclean removes only known profile directories (skipped: just or required host tools not available)"
	ok "just build uses shared ccache when installed and uncached otherwise (skipped: just or required host tools not available)"
	ok "concurrent just builds serialize on the shared native slot (skipped: just or required host tools not available)"
	ok "concurrent just builds on one worktree wait for the build lock (skipped: just or required host tools not available)"
	ok "just test builds and runs focused tests (skipped: just or required host tools not available)"
	ok "just test supports multiple test names and smoke default (skipped: just or required host tools not available)"
	ok "XMMS_VERBOSE=1 prints full test output (skipped: just or required host tools not available)"
	ok "--verbose prints full test output without reaching meson test (skipped: just or required host tools not available)"
	ok "test failures keep full Meson diagnostics (skipped: just or required host tools not available)"
	ok "just test prints a re-enable hint for skipped opt-in tests (skipped: just or required host tools not available)"
	ok "just test-suite runs canonical suites and rejects unknown ones (skipped: just or required host tools not available)"
	ok "just audio recipes run their Meson suites (skipped: just or required host tools not available)"
	ok "just test-suite selects PR and full runs (skipped: just or required host tools not available)"
	ok "just smoke runs the canonical smoke suite (skipped: just or required host tools not available)"
	ok "XMMS_PROFILE selects the test profile (skipped: just or required host tools not available)"
	ok "just bench-build runs bench-meson.py with defaults and extra arguments (skipped: just or required host tools not available)"
	ok "just debug launches the player under gdb with profile env after building (skipped: just or required host tools not available)"
	ok "just debug-prefs and debug-vis launch their targets (skipped: just or required host tools not available)"
	ok "just debug-test runs compiled tests from build/<profile>/tests (skipped: just or required host tools not available)"
	ok "just debug-test rejects shell-only tests (skipped: just or required host tools not available)"
	ok "just debug supports lldb and rejects a missing debugger (skipped: just or required host tools not available)"
	ok "just clangd writes a gitignored relative .clangd config (skipped: just or required host tools not available)"
	ok "just pinned runs lint in the pinned CI image through podman (skipped: just or required host tools not available)"
	ok "just pinned build configures and builds in the pinned CI image through podman (skipped: just or required host tools not available)"
	ok "just setup-mcp detects a prefix and configures isolated build/mcp (skipped: just or required host tools not available)"
	ok "just run-mcp builds build/mcp and sets the gtk-mcp runtime path (skipped: just or required host tools not available)"
	ok "just run-mcp reuses a persistent MCP profile separate from manual playback and inherited environment (skipped: just or required host tools not available)"
	ok "MCP profiles stay separate across worktrees and reset only the selected one (skipped: just or required host tools not available)"
	ok "active MCP and development profiles are protected from reset and deletion (skipped: just or required host tools not available)"
	ok "worktree profile identity persists across rebuilds and is fresh per worktree or replacement checkout (skipped: just or required host tools not available)"
	ok "MCP isolation failure stops before launching or touching fallback settings (skipped: just or required host tools not available)"
	ok "just setup-mcp fails actionably when gtk-mcp is unavailable (skipped: just or required host tools not available)"
	ok "normal profiles disable gtk-mcp and reject MCP-enabled directories (skipped: just or required host tools not available)"
else
	fakebin=$dir/fakebin
	ccache_bin=$dir/ccache-bin
	mkdir -p "$fakebin" "$ccache_bin"

	cat > "$fakebin/ninja" <<'EOF'
#!/bin/sh
printf '1.13.2\n'
EOF

	cat > "$fakebin/meson" <<'EOF'
#!/bin/sh
{
	printf 'meson'
	for a in "$@"; do printf ' %s' "$a"; done
	printf '\n'
	printf 'env CC=%s CCACHE_DIR=%s CCACHE_BASEDIR=%s CCACHE_DISABLE=%s\n' \
		"${CC:-}" "${CCACHE_DIR:-}" "${CCACHE_BASEDIR:-}" "${CCACHE_DISABLE:-}"
} >> "$STUB_LOG"
case ${1:-} in
	setup)
		shift
		case ${1:-} in
			--reconfigure) shift ;;
		esac
		bdir=$1
		mcp=0
		for a in "$@"; do
			case $a in
				-Dgtk-mcp=enabled) mcp=1 ;;
			esac
		done
		mkdir -p "$bdir/xmms" "$bdir/prefs" "$bdir/vis" "$bdir/tests" \
			"$bdir/meson-info"
		: > "$bdir/build.ninja"
		printf '[]\n' > "$bdir/compile_commands.json"
		if [ -n "${REAL_PYTHON:-}" ] && [ -f tests/expected-inventory.json ]; then
			"$REAL_PYTHON" -c 'import json,sys; from pathlib import Path; inv=json.loads(Path(sys.argv[1]).read_text()); Path(sys.argv[2]).write_text(json.dumps([{"name":n,"suite":["xmms-classic:"+s for s in e["suites"]]} for n,e in inv["tests"].items()]))' tests/expected-inventory.json "$bdir/meson-info/intro-tests.json"
		else
			printf '[{"name": "test-xentry", "suite": ["xmms-classic:packaging"], "depends": []}]\n' \
				> "$bdir/meson-info/intro-tests.json"
		fi
		printf '[]\n' > "$bdir/meson-info/intro-targets.json"
		if [ "$mcp" -eq 1 ]; then
			printf '#define HAVE_GTK_MCP 1\n' > "$bdir/config.h"
		else
			printf '/* #undef HAVE_GTK_MCP */\n' > "$bdir/config.h"
		fi
		cat > "$bdir/xmms/xmms-classic" <<'PLAYER'
#!/bin/sh
printf 'pid=%s\n' "$$"
printf 'args=%s\n' "$*"
printf 'XMMS_USER_DIR=%s\n' "${XMMS_USER_DIR:-}"
printf 'TMPDIR=%s\n' "${TMPDIR:-}"
printf 'LD_LIBRARY_PATH=%s\n' "${LD_LIBRARY_PATH:-}"
printf 'XMMS_CONFIG=%s\n' "${XMMS_CONFIG:-unset}"
printf 'cwd=%s\n' "$PWD"
if [ "${XMMS_SOCKET_ABSTRACT+x}" = x ]; then
	printf 'XMMS_SOCKET_ABSTRACT=%s\n' "$XMMS_SOCKET_ABSTRACT"
else
	printf 'XMMS_SOCKET_ABSTRACT=unset\n'
fi
if [ -e "${XMMS_SCHED_DIR:-/nonexistent}/native.holder" ]; then
	printf 'slot=held\n'
else
	printf 'slot=released\n'
fi
if [ -n "${STUB_PLAYER_PIDFILE:-}" ]; then
	printf '%s\n' "$$" > "$STUB_PLAYER_PIDFILE"
fi
if [ -n "${STUB_PLAYER_SOCKET:-}" ]; then
	: > "${TMPDIR:-/tmp}/xmms_stub.0"
fi
if [ -n "${STUB_PLAYER_SLEEP:-}" ]; then
	exec sleep "$STUB_PLAYER_SLEEP"
fi
exit 0
PLAYER
		cp "$bdir/xmms/xmms-classic" "$bdir/prefs/xmms-prefs"
		cp "$bdir/xmms/xmms-classic" "$bdir/vis/xmms-vis"
		cp "$bdir/xmms/xmms-classic" "$bdir/tests/test-xentry"
		chmod +x "$bdir/xmms/xmms-classic" "$bdir/prefs/xmms-prefs" \
			"$bdir/vis/xmms-vis" "$bdir/tests/test-xentry"
		;;
	compile)
		clean=0
		for a in "$@"; do
			[ "$a" = --clean ] && clean=1
		done
		if [ "$clean" -eq 1 ]; then
			exit 0
		fi
		if [ -n "${STUB_SLEEP:-}" ]; then
			if [ -n "${XMMS_SCHED_DIR:-}" ] &&
				! mkdir "$XMMS_SCHED_DIR/stub-active" 2>/dev/null; then
				printf 'OVERLAP\n' >> "$STUB_LOG"
			fi
			sleep "$STUB_SLEEP"
			if [ -n "${XMMS_SCHED_DIR:-}" ]; then
				rmdir "$XMMS_SCHED_DIR/stub-active" 2>/dev/null || :
			fi
		fi
		;;
	test)
		shift
		bdir=$PWD/build/debug
		logbase=testlog
		names=
		while [ "$#" -gt 0 ]; do
			case $1 in
				-C)
					bdir=$2
					shift 2
					;;
				--logbase)
					logbase=$2
					shift 2
					;;
				--suite|--no-suite)
					shift 2
					;;
				--no-rebuild|--print-errorlogs)
					shift
					;;
				-*)
					shift
					;;
				*)
					names="$names $1"
					shift
					;;
			esac
		done
		mkdir -p "$bdir/meson-logs"
		: > "$bdir/meson-logs/$logbase.txt"
		if [ "${STUB_TEST_FAIL:-0}" = 1 ]; then
			cat > "$bdir/meson-logs/$logbase.txt" <<'LOG'
1/2 test-xentry OK 0.01s
2/2 test-failing FAIL 0.01s exit status 1

Summary of Failures:

2/2 test-failing FAIL 0.01s exit status 1

Ok: 1
Fail: 1
Skipped: 0
LOG
			printf '1/2 test-xentry OK 0.01s\n'
			printf '2/2 test-failing FAIL 0.01s exit status 1\n'
			printf '\nSummary of Failures:\n\n'
			printf 'stub test failure output\n'
			printf '2/2 test-failing FAIL 0.01s exit status 1\n'
			printf '\nOk: 1\nFail: 1\nSkipped: 0\n'
			printf 'Full log written to %s/meson-logs/%s.txt\n' \
				"$bdir" "$logbase"
			exit 1
		fi
		if [ -n "${STUB_TEST_SKIP_FFAUDIO:-}" ]; then
			mkdir -p "$bdir/meson-info"
			printf '[{"name": "ffaudio", "value": "disabled"}]\n' \
				> "$bdir/meson-info/intro-buildoptions.json"
			printf '{"name": "test-ffaudio", "result": "SKIP", "stderr": "test-ffaudio: SKIP (ffaudio plugin omitted)\\n"}\n' \
				> "$bdir/meson-logs/$logbase.json"
			printf '1/2 test-xentry OK 0.01s\n'
			printf '2/2 test-ffaudio SKIP 0.01s exit status 77\n'
			printf '\nOk: 1\nFail: 0\nSkipped: 1\n'
			printf 'Full log written to %s/meson-logs/%s.txt\n' \
				"$bdir" "$logbase"
		elif [ -n "${STUB_TEST_SKIP_SUMMARY:-}" ]; then
			printf '1/2 test-xentry OK 0.01s\n'
			printf '2/2 test-ffaudio SKIP 0.01s exit status 77\n'
			printf '\nOk: 1\nFail: 0\nSkipped: 1\n'
			printf 'Full log written to %s/meson-logs/%s.txt\n' \
				"$bdir" "$logbase"
		else
			# shellcheck disable=SC2086
			set -- $names
			if [ "$#" -eq 0 ]; then
				set -- test-xentry
			fi
			total=$#
			index=0
			for name in "$@"; do
				index=$((index + 1))
				printf '%d/%d %s OK              0.01s\n' \
					"$index" "$total" "$name"
			done
			printf '\nOk: %d\nFail: 0\nSkipped: 0\n' "$total"
			printf 'Full log written to %s/meson-logs/%s.txt\n' \
				"$bdir" "$logbase"
		fi
		;;
esac
exit 0
EOF
	cat > "$fakebin/gdb" <<'EOF'
#!/bin/sh
printf 'debugger=gdb\n'
for a in "$@"; do printf 'debugger-arg=%s\n' "$a"; done
printf 'cwd=%s\n' "$PWD"
printf 'XMMS_USER_DIR=%s\n' "${XMMS_USER_DIR:-}"
printf 'TMPDIR=%s\n' "${TMPDIR:-}"
printf 'LD_LIBRARY_PATH=%s\n' "${LD_LIBRARY_PATH:-}"
if [ "${XMMS_SOCKET_ABSTRACT+x}" = x ]; then
	printf 'XMMS_SOCKET_ABSTRACT=%s\n' "$XMMS_SOCKET_ABSTRACT"
else
	printf 'XMMS_SOCKET_ABSTRACT=unset\n'
fi
if [ -e "${XMMS_SCHED_DIR:-/nonexistent}/native.holder" ]; then
	printf 'slot=held\n'
else
	printf 'slot=released\n'
fi
exit 0
EOF
	sed 's/debugger=gdb/debugger=lldb/' "$fakebin/gdb" > "$fakebin/lldb"
	REAL_PYTHON=$(command -v python3 2>/dev/null || :)
	export REAL_PYTHON
	cat > "$fakebin/python3" <<'EOF'
#!/bin/sh
for a in "$@"; do
	case ${a##*/} in
		test-skip-hints.py)
			exec "$REAL_PYTHON" "$@"
			;;
	esac
done
if [ "${1:-}" = "-" ]; then
	exec "$REAL_PYTHON" "$@"
fi
{
	printf 'python3'
	for a in "$@"; do printf ' %s' "$a"; done
	printf '\n'
} >> "$STUB_LOG"
out=
prev=
for a in "$@"; do
	if [ "$prev" = --out ]; then out=$a; fi
	prev=$a
done
if [ -n "$out" ]; then
	mkdir -p "${out%/*}"
	printf '{}\n' > "$out"
fi
exit 0
EOF
	cat > "$fakebin/podman" <<'EOF'
#!/bin/sh
{
	printf 'podman'
	for a in "$@"; do printf ' %s' "$a"; done
	printf '\n'
} >> "$STUB_LOG"
exit "${STUB_PODMAN_RC:-0}"
EOF
	cp "$fakebin/meson" "$fakebin/ninja" "$ccache_bin/"
	cat > "$ccache_bin/ccache" <<'EOF'
#!/bin/sh
exec "$@"
EOF
	chmod +x "$fakebin/meson" "$fakebin/ninja" "$fakebin/gdb" \
		"$fakebin/lldb" "$fakebin/python3" "$fakebin/podman" \
		"$ccache_bin/meson" "$ccache_bin/ninja" "$ccache_bin/ccache"

	# Helpers copy the Justfile and symlink the source tools into throwaway
	# Git repositories, exactly as a checkout would expose them.
	make_repo()
	{
		_repo=$1
		mkdir -p "$_repo"
		git init -q -b main "$_repo"
		cp "$srcdir/Justfile" "$_repo/Justfile"
		cp "$srcdir/.gitignore" "$_repo/.gitignore"
		ln -s "$tools" "$_repo/tools"
		ln -s "$srcdir/tests" "$_repo/tests"
	}

	STUB_LOG=$dir/stub.log
	: > "$STUB_LOG"
	export STUB_LOG
	unset XMMS_BUILD_JOBS CCACHE_DISABLE CCACHE_DIR CCACHE_BASEDIR CC 2>/dev/null || :
	# Force the deterministic uncached path without depending on whether the
	# host has ccache installed; the ccache scenarios below enable it.
	export XMMS_CCACHE=0

	run_just_in()
	{
		_r=$1
		_f=$2
		_d=$3
		_c=$4
		_s=$5
		shift 5
		(
			cd "$_r" || exit 1
			unset CCACHE_DISABLE CCACHE_DIR CCACHE_BASEDIR CC 2>/dev/null || :
			PATH="$_f:$PATH" \
			XDG_DATA_HOME="$_d" \
			XDG_CACHE_HOME="$_c" \
			XMMS_SCHED_DIR="$_s" \
			just "$@"
		)
	}

	# Listing contract.
	repo_a=$dir/repo-a
	make_repo "$repo_a"
	data_a=$dir/data-a
	cache_a=$dir/cache-a
	sched_a=$dir/sched-a
	rc=0
	out=$(run_just_in "$repo_a" "$fakebin" "$data_a" "$cache_a" "$sched_a" 2>&1) || rc=$?
	if [ "$rc" -eq 0 ] &&
		printf '%s\n' "$out" | grep -q 'doctor' &&
		printf '%s\n' "$out" | grep -q 'distclean'; then
		ok "just lists commands"
	else
		not_ok "just lists commands (rc $rc)"
	fi

	# First build auto-configures missing build/debug.
	rc=0
	run_just_in "$repo_a" "$fakebin" "$data_a" "$cache_a" "$sched_a" \
		build debug > "$dir/build1.out" 2>&1 || rc=$?
	setup_count1=$(grep -c '^meson setup ' "$STUB_LOG" || :)
	compile_count1=$(grep -c '^meson compile ' "$STUB_LOG" || :)
	if [ "$rc" -eq 0 ] &&
		[ -f "$repo_a/build/debug/build.ninja" ] &&
		[ "$setup_count1" -eq 1 ] &&
		[ "$compile_count1" -eq 1 ] &&
		grep -q 'env CC=cc .*CCACHE_DISABLE=1' "$STUB_LOG"; then
		ok "just build auto-configures a missing profile"
	else
		not_ok "just build auto-configures a missing profile (rc $rc, setup $setup_count1, compile $compile_count1)"
	fi

	found_log=
	for f in "$data_a"/xmms-classic/worktree-profiles/*/logs/*-meson-debug-build.log; do
		if [ -f "$f" ]; then
			found_log=1
		fi
	done
	if [ "$found_log" = 1 ] &&
		grep -q 'start: meson build (debug)' "$data_a"/xmms-classic/worktree-profiles/*/logs/*-meson-debug-build.log; then
		ok "just build keeps bounded diagnostic logs in the worktree profile"
	else
		not_ok "just build keeps bounded diagnostic logs in the worktree profile"
	fi

	# Second build is a no-change compile without re-running setup.
	rc=0
	run_just_in "$repo_a" "$fakebin" "$data_a" "$cache_a" "$sched_a" \
		build debug > "$dir/build2.out" 2>&1 || rc=$?
	setup_count2=$(grep -c '^meson setup ' "$STUB_LOG" || :)
	compile_count2=$(grep -c '^meson compile ' "$STUB_LOG" || :)
	if [ "$rc" -eq 0 ] &&
		[ "$setup_count2" -eq "$setup_count1" ] &&
		[ "$compile_count2" -eq $((compile_count1 + 1)) ] &&
		grep -q 'build is up to date' "$dir/build2.out"; then
		ok "second just build skips setup and is incremental"
	else
		not_ok "second just build skips setup and is incremental (rc $rc, setup $setup_count2, compile $compile_count2)"
	fi

	# Jobs cap: an override may lower the approved six-job native limit,
	# never raise it.
	: > "$STUB_LOG"
	export XMMS_BUILD_JOBS=99
	rc=0
	run_just_in "$repo_a" "$fakebin" "$data_a" "$cache_a" "$sched_a" \
		build debug > "$dir/build-jobs.out" 2>&1 || rc=$?
	unset XMMS_BUILD_JOBS
	jobs_six=0
	if grep -q '^meson compile .* -j 6$' "$STUB_LOG"; then
		jobs_six=1
	fi
	: > "$STUB_LOG"
	export XMMS_BUILD_JOBS=2
	rc2=0
	run_just_in "$repo_a" "$fakebin" "$data_a" "$cache_a" "$sched_a" \
		build debug > "$dir/build-jobs2.out" 2>&1 || rc2=$?
	unset XMMS_BUILD_JOBS
	jobs_two=0
	if grep -q '^meson compile .* -j 2$' "$STUB_LOG"; then
		jobs_two=1
	fi
	if [ "$rc" -eq 0 ] && [ "$rc2" -eq 0 ] &&
		[ "$jobs_six" = 1 ] && [ "$jobs_two" = 1 ]; then
		ok "just build caps jobs at the native slot limit"
	else
		not_ok "just build caps jobs at the native slot limit (rc $rc/$rc2)"
	fi

	# Selecting another profile keeps the same worktree development profile.
	profile_id=
	for d in "$data_a"/xmms-classic/worktree-profiles/*; do
		if [ -d "$d" ]; then
			profile_id=${d##*/}
		fi
	done
	: > "$STUB_LOG"
	rc=0
	run_just_in "$repo_a" "$fakebin" "$data_a" "$cache_a" "$sched_a" \
		setup release > "$dir/setup-release.out" 2>&1 || rc=$?
	profile_id_after=
	for d in "$data_a"/xmms-classic/worktree-profiles/*; do
		if [ -d "$d" ]; then
			profile_id_after=${d##*/}
		fi
	done
	if [ "$rc" -eq 0 ] &&
		[ -f "$repo_a/build/release/build.ninja" ] &&
		[ -n "$profile_id" ] && [ "$profile_id" = "$profile_id_after" ] &&
		grep -q '^meson setup .*build/release .*--buildtype=release$' "$STUB_LOG"; then
		ok "just profile selection preserves the worktree development profile"
	else
		not_ok "just profile selection preserves the worktree development profile (rc $rc)"
	fi

	# just run builds, releases the slot, then execs the player with the
	# worktree profile environment and passed arguments.
	: > "$STUB_LOG"
	export XMMS_SOCKET_ABSTRACT=1
	rc=0
	out=$(run_just_in "$repo_a" "$fakebin" "$data_a" "$cache_a" "$sched_a" \
		run debug --version 'two words' 2>&1) || rc=$?
	unset XMMS_SOCKET_ABSTRACT
	if [ "$rc" -eq 0 ] &&
		printf '%s\n' "$out" | grep -q '^args=--version two words$' &&
		printf '%s\n' "$out" | grep -q "^XMMS_USER_DIR=$data_a/xmms-classic/worktree-profiles/$profile_id/user$" &&
		printf '%s\n' "$out" | grep -q "^TMPDIR=$data_a/xmms-classic/worktree-profiles/$profile_id/tmp$" &&
		printf '%s\n' "$out" | grep -q '^XMMS_SOCKET_ABSTRACT=unset$' &&
		printf '%s\n' "$out" | grep -q '^slot=released$' &&
		grep -q 'acquire native .*owner=just-run:' "$sched_a/events.log" &&
		grep -q 'release native owner=just-run:' "$sched_a/events.log"; then
		ok "just run launches with the worktree profile and releases the slot"
	else
		not_ok "just run launches with the worktree profile and releases the slot (rc $rc)"
	fi

	# just clean invokes meson clean only for the selected profile and
	# leaves unrelated files, other profiles and the profile data alone.
	mkdir -p "$repo_a/build/custom" "$repo_a/build/debug"
	printf 'keep\n' > "$repo_a/build/debug/unrelated.txt"
	printf 'keep\n' > "$repo_a/build/release/keep.txt"
	printf 'keep\n' > "$repo_a/build/custom/keep.txt"
	printf 'keep\n' > "$repo_a/build/unrelated.txt"
	printf 'settings\n' > "$data_a/xmms-classic/worktree-profiles/$profile_id/user/settings.ini"
	: > "$STUB_LOG"
	rc=0
	run_just_in "$repo_a" "$fakebin" "$data_a" "$cache_a" "$sched_a" \
		clean debug > "$dir/clean.out" 2>&1 || rc=$?
	if [ "$rc" -eq 0 ] &&
		grep -q '^meson compile -C .*build/debug --clean$' "$STUB_LOG" &&
		! grep -q 'build/release --clean' "$STUB_LOG" &&
		[ -f "$repo_a/build/debug/unrelated.txt" ] &&
		[ -f "$repo_a/build/release/keep.txt" ] &&
		[ -f "$repo_a/build/custom/keep.txt" ] &&
		[ -f "$repo_a/build/unrelated.txt" ] &&
		[ -f "$data_a/xmms-classic/worktree-profiles/$profile_id/user/settings.ini" ]; then
		ok "just clean only runs meson clean for the selected profile"
	else
		not_ok "just clean only runs meson clean for the selected profile (rc $rc)"
	fi

	# just distclean removes only known profile directories.
	mkdir -p "$repo_a/build/ci" "$repo_a/build/ubsan" "$repo_a/build/asan" \
		"$repo_a/build/mcp"
	printf 'x\n' > "$repo_a/build/ci/marker"
	printf 'x\n' > "$repo_a/build/ubsan/marker"
	printf 'x\n' > "$repo_a/build/asan/marker"
	printf 'x\n' > "$repo_a/build/mcp/marker"
	printf 'cache\n' > "$cache_a/marker"
	rc=0
	run_just_in "$repo_a" "$fakebin" "$data_a" "$cache_a" "$sched_a" \
		distclean > "$dir/distclean.out" 2>&1 || rc=$?
	if [ "$rc" -eq 0 ] &&
		[ ! -e "$repo_a/build/debug" ] &&
		[ ! -e "$repo_a/build/release" ] &&
		[ ! -e "$repo_a/build/ci" ] &&
		[ ! -e "$repo_a/build/ubsan" ] &&
		[ ! -e "$repo_a/build/asan" ] &&
		[ ! -e "$repo_a/build/mcp" ] &&
		[ -f "$repo_a/build/custom/keep.txt" ] &&
		[ -f "$repo_a/build/unrelated.txt" ] &&
		[ -f "$data_a/xmms-classic/worktree-profiles/$profile_id/user/settings.ini" ] &&
		[ -f "$data_a/xmms-classic/worktree-profiles/$profile_id/meta.conf" ] &&
		[ -f "$cache_a/marker" ]; then
		ok "just distclean removes only known profile directories"
	else
		not_ok "just distclean removes only known profile directories (rc $rc)"
	fi

	# Shared ccache storage when ccache is installed; ci and XMMS_CCACHE=0
	# use the uncached path.
	unset XMMS_CCACHE
	repo_cc=$dir/repo-cc
	make_repo "$repo_cc"
	: > "$STUB_LOG"
	rc=0
	run_just_in "$repo_cc" "$ccache_bin" "$dir/data-cc" "$dir/cache-cc" "$dir/sched-cc" \
		setup debug > "$dir/setup-cc.out" 2>&1 || rc=$?
	cached=0
	if [ "$rc" -eq 0 ] &&
		grep -F -q "env CC=ccache cc CCACHE_DIR=$dir/cache-cc/ccache CCACHE_BASEDIR=$repo_cc CCACHE_DISABLE=" "$STUB_LOG"; then
		cached=1
	fi
	: > "$STUB_LOG"
	export XMMS_CCACHE_DIR="$dir/custom-ccache"
	rc2=0
	run_just_in "$repo_cc" "$ccache_bin" "$dir/data-cc" "$dir/cache-cc" "$dir/sched-cc" \
		setup release > "$dir/setup-cc2.out" 2>&1 || rc2=$?
	unset XMMS_CCACHE_DIR
	custom=0
	if [ "$rc2" -eq 0 ] &&
		grep -q "CCACHE_DIR=$dir/custom-ccache" "$STUB_LOG"; then
		custom=1
	fi
	: > "$STUB_LOG"
	rc3=0
	run_just_in "$repo_cc" "$ccache_bin" "$dir/data-cc" "$dir/cache-cc" "$dir/sched-cc" \
		setup ci > "$dir/setup-ci.out" 2>&1 || rc3=$?
	ci_uncached=0
	if [ "$rc3" -eq 0 ] &&
		grep -q 'env CC=cc .*CCACHE_DISABLE=1' "$STUB_LOG"; then
		ci_uncached=1
	fi
	: > "$STUB_LOG"
	export XMMS_CCACHE=0
	rc4=0
	run_just_in "$repo_cc" "$ccache_bin" "$dir/data-cc" "$dir/cache-cc" "$dir/sched-cc" \
		setup debugoptimized > "$dir/setup-uncached.out" 2>&1 || rc4=$?
	unset XMMS_CCACHE
	env_uncached=0
	if [ "$rc4" -eq 0 ] &&
		grep -q 'env CC=cc .*CCACHE_DISABLE=1' "$STUB_LOG"; then
		env_uncached=1
	fi
	if [ "$cached" = 1 ] && [ "$custom" = 1 ] &&
		[ "$ci_uncached" = 1 ] && [ "$env_uncached" = 1 ]; then
		ok "just build uses shared ccache when installed and uncached otherwise"
	else
		not_ok "just build uses shared ccache when installed and uncached otherwise (cached=$cached custom=$custom ci=$ci_uncached env=$env_uncached)"
	fi

	# Concurrent worktrees share the single native slot and serialize.
	conc_a=$dir/conc-a
	conc_b=$dir/conc-b
	make_repo "$conc_a"
	make_repo "$conc_b"
	conc_sched=$dir/sched-conc
	export STUB_LOG="$dir/conc.log"
	: > "$STUB_LOG"
	export STUB_SLEEP=2
	(
		run_just_in "$conc_a" "$fakebin" "$dir/data-conc-a" "$dir/cache-conc-a" \
			"$conc_sched" build debug
	) > "$dir/conc-a.out" 2>&1 &
	pid_a=$!
	sleep 0.3
	(
		run_just_in "$conc_b" "$fakebin" "$dir/data-conc-b" "$dir/cache-conc-b" \
			"$conc_sched" build debug
	) > "$dir/conc-b.out" 2>&1 &
	pid_b=$!
	rc_a=0
	rc_b=0
	wait "$pid_a" || rc_a=$?
	wait "$pid_b" || rc_b=$?
	unset STUB_SLEEP
	acquires=$(grep -c 'acquire native .*owner=just-build:' "$conc_sched/events.log" || :)
	releases=$(grep -c 'release native owner=just-build:' "$conc_sched/events.log" || :)
	waited=$(grep -c 'acquire native .*owner=just-build:.*waited=[1-9]' "$conc_sched/events.log" || :)
	overlap=$(grep -c '^OVERLAP$' "$STUB_LOG" || :)
	if [ "$rc_a" -eq 0 ] && [ "$rc_b" -eq 0 ] &&
		[ -f "$conc_a/build/debug/build.ninja" ] &&
		[ -f "$conc_b/build/debug/build.ninja" ] &&
		[ "$acquires" -eq 2 ] && [ "$releases" -eq 2 ] &&
		[ "$waited" -ge 1 ] && [ "$overlap" -eq 0 ]; then
		ok "concurrent just builds serialize on the shared native slot"
	else
		not_ok "concurrent just builds serialize on the shared native slot (rc $rc_a/$rc_b, acquire $acquires, release $releases, waited $waited, overlap $overlap)"
	fi
	export STUB_LOG="$dir/stub.log"

	# The per-worktree build lock serializes writes even on a free slot.
	lock=
	for f in "$cache_a"/xmms-classic/worktree-profiles/*/native-build.lock; do
		if [ -e "$f" ]; then
			lock=$f
		fi
	done
	if [ -n "$lock" ]; then
		(
			exec 9>> "$lock"
			flock 9
			sleep 2
		) &
		locker=$!
		sleep 0.2
		export XMMS_SLOT_WAIT_SECS=1
		rc=0
		out=$(run_just_in "$repo_a" "$fakebin" "$data_a" "$cache_a" "$sched_a" \
			build debug 2>&1) || rc=$?
		unset XMMS_SLOT_WAIT_SECS
		kill "$locker" 2>/dev/null || :
		wait "$locker" 2>/dev/null || :
		if [ "$rc" -ne 0 ] &&
			printf '%s\n' "$out" | grep -q 'waiting for the native build lock'; then
			ok "concurrent just builds on one worktree wait for the build lock"
		else
			not_ok "concurrent just builds on one worktree wait for the build lock (rc $rc)"
		fi
	else
		not_ok "concurrent just builds on one worktree wait for the build lock (missing lock file)"
	fi

	# --- tests, suites, smoke and profile selection ---------------------
	repo_t=$dir/repo-t
	make_repo "$repo_t"
	data_t=$dir/data-t
	cache_t=$dir/cache-t
	sched_t=$dir/sched-t
	: > "$STUB_LOG"
	rc=0
	out=$(run_just_in "$repo_t" "$fakebin" "$data_t" "$cache_t" "$sched_t" \
		test test-xentry 2>&1) || rc=$?
	if [ "$rc" -eq 0 ] &&
		grep -q '^meson setup .*build/debug .* -Dgtk-mcp=disabled --buildtype=debug$' "$STUB_LOG" &&
		grep -q '^meson compile -C .*build/debug -j 6$' "$STUB_LOG" &&
		grep -q '^meson test -C .*build/debug --no-rebuild --print-errorlogs test-xentry$' "$STUB_LOG" &&
		printf '%s\n' "$out" | grep -q 'passed: Ok: 1, Fail: 0, Skipped: 0' &&
		printf '%s\n' "$out" | grep -q '^dev-just: log: build/debug/meson-logs/testlog.txt$' &&
		! printf '%s\n' "$out" | grep -q '^1/1 test-xentry OK' &&
		! printf '%s\n' "$out" | grep -q 'Full log written to'; then
		ok "just test builds and runs focused tests"
	else
		not_ok "just test builds and runs focused tests (rc $rc)"
	fi

	: > "$STUB_LOG"
	rc=0
	out=$(run_just_in "$repo_t" "$fakebin" "$data_t" "$cache_t" "$sched_t" \
		test test-xentry test-eq-state 2>&1) || rc=$?
	rc_noargs=0
	out_noargs=$(run_just_in "$repo_t" "$fakebin" "$data_t" "$cache_t" \
		"$sched_t" test 2>&1) || rc_noargs=$?
	if [ "$rc" -eq 0 ] && [ "$rc_noargs" -eq 0 ] &&
		grep -q -- '^meson test -C .*build/debug --no-rebuild --print-errorlogs test-xentry test-eq-state$' "$STUB_LOG" &&
		grep -q -- '^meson test -C .*build/debug --no-rebuild --print-errorlogs --suite smoke$' "$STUB_LOG" &&
		printf '%s\n' "$out" | grep -q 'passed: Ok: 2, Fail: 0, Skipped: 0' &&
		printf '%s\n' "$out_noargs" | grep -q 'no test names given' &&
		printf '%s\n' "$out_noargs" | grep -q 'passed: Ok: 1, Fail: 0, Skipped: 0'; then
		ok "just test supports multiple test names and smoke default"
	else
		not_ok "just test supports multiple test names and smoke default (rc $rc/$rc_noargs)"
	fi

	: > "$STUB_LOG"
	rc=0
	out=$(XMMS_VERBOSE=1 run_just_in "$repo_t" "$fakebin" "$data_t" \
		"$cache_t" "$sched_t" test test-xentry 2>&1) || rc=$?
	if [ "$rc" -eq 0 ] &&
		printf '%s\n' "$out" | grep -q '^1/1 test-xentry OK' &&
		printf '%s\n' "$out" | grep -q 'start: meson test' &&
		printf '%s\n' "$out" | grep -q "Full log written to $repo_t/build/debug/meson-logs/testlog.txt" &&
		! printf '%s\n' "$out" | grep -q 'passed: Ok:'; then
		ok "XMMS_VERBOSE=1 prints full test output"
	else
		not_ok "XMMS_VERBOSE=1 prints full test output (rc $rc)"
	fi

	: > "$STUB_LOG"
	rc=0
	out=$(run_just_in "$repo_t" "$fakebin" "$data_t" "$cache_t" "$sched_t" \
		test --verbose test-xentry 2>&1) || rc=$?
	rc_suite=0
	out_suite=$(run_just_in "$repo_t" "$fakebin" "$data_t" "$cache_t" \
		"$sched_t" test-suite --verbose unit 2>&1) || rc_suite=$?
	rc_smoke=0
	out_smoke=$(run_just_in "$repo_t" "$fakebin" "$data_t" "$cache_t" \
		"$sched_t" smoke --verbose 2>&1) || rc_smoke=$?
	if [ "$rc" -eq 0 ] && [ "$rc_suite" -eq 0 ] && [ "$rc_smoke" -eq 0 ] &&
		grep -q '^meson test -C .*build/debug --no-rebuild --print-errorlogs test-xentry$' "$STUB_LOG" &&
		grep -q '^meson test -C .*build/debug --no-rebuild --print-errorlogs --suite unit$' "$STUB_LOG" &&
		grep -q '^meson test -C .*build/debug --no-rebuild --print-errorlogs --suite smoke$' "$STUB_LOG" &&
		! grep -q -- '--verbose' "$STUB_LOG" &&
		printf '%s\n' "$out" | grep -q '^1/1 test-xentry OK' &&
		printf '%s\n' "$out_suite" | grep -q '^1/1 test-xentry OK' &&
		printf '%s\n' "$out_smoke" | grep -q '^1/1 test-xentry OK'; then
		ok "--verbose prints full test output without reaching meson test"
	else
		not_ok "--verbose prints full test output without reaching meson test (rc $rc/$rc_suite/$rc_smoke)"
	fi

	: > "$STUB_LOG"
	rc=0
	out=$(STUB_TEST_FAIL=1 run_just_in "$repo_t" "$fakebin" "$data_t" \
		"$cache_t" "$sched_t" test test-xentry 2>&1) || rc=$?
	if [ "$rc" -ne 0 ] &&
		printf '%s\n' "$out" | grep -q '^2/2 test-failing FAIL' &&
		printf '%s\n' "$out" | grep -q '^stub test failure output$' &&
		printf '%s\n' "$out" | grep -q '^Summary of Failures:$' &&
		printf '%s\n' "$out" | grep -q "Full log written to $repo_t/build/debug/meson-logs/testlog.txt" &&
		printf '%s\n' "$out" | grep -q 'dev-just: meson test (focused tests, profile: debug) failed; see ' &&
		! printf '%s\n' "$out" | grep -q 'passed: Ok:'; then
		ok "test failures keep full Meson diagnostics"
	else
		not_ok "test failures keep full Meson diagnostics (rc $rc)"
	fi

	if [ -n "$REAL_PYTHON" ]; then
		: > "$STUB_LOG"
		rc=0
		out=$(STUB_TEST_SKIP_FFAUDIO=1 run_just_in "$repo_t" "$fakebin" \
			"$data_t" "$cache_t" "$sched_t" test test-ffaudio 2>&1) || rc=$?
		if [ "$rc" -eq 0 ] &&
			printf '%s\n' "$out" | grep -q 'passed: Ok: 1, Fail: 0, Skipped: 1' &&
			printf '%s\n' "$out" | grep -q '^dev-just: skipped: test-ffaudio$' &&
			printf '%s\n' "$out" | grep -q '^dev-just: log: build/debug/meson-logs/testlog.txt$' &&
			printf '%s\n' "$out" | grep -q 'opt-in features disabled in build/debug' &&
			printf '%s\n' "$out" | grep -q 'meson configure build/debug -Dffaudio=enabled' &&
			! printf '%s\n' "$out" | grep -q '^2/2 test-ffaudio SKIP'; then
			ok "just test prints a re-enable hint for skipped opt-in tests"
		else
			not_ok "just test prints a re-enable hint for skipped opt-in tests (rc $rc)"
		fi
		: > "$STUB_LOG"
		rc=0
		out=$(STUB_TEST_SKIP_FFAUDIO=1 run_just_in "$repo_t" "$fakebin" \
			"$data_t" "$cache_t" "$sched_t" test-suite full 2>&1) || rc=$?
		if [ "$rc" -eq 0 ] &&
			printf '%s\n' "$out" | grep -q 'passed: Ok: 1, Fail: 0, Skipped: 1' &&
			printf '%s\n' "$out" | grep -q '^dev-just: skipped: test-ffaudio$' &&
			printf '%s\n' "$out" | grep -q 'opt-in features disabled in build/debug' &&
			printf '%s\n' "$out" | grep -q 'meson configure build/debug -Dffaudio=enabled'; then
			ok "just test-suite full prints skip hints from its testlog"
		else
			not_ok "just test-suite full prints skip hints from its testlog (rc $rc)"
		fi
		: > "$STUB_LOG"
		rc=0
		out=$(STUB_TEST_SKIP_FFAUDIO=1 run_just_in "$repo_t" "$fakebin" \
			"$data_t" "$cache_t" "$sched_t" test-suite pr 2>&1) || rc=$?
		if [ "$rc" -eq 0 ] &&
			[ -f "$repo_t/build/debug/meson-logs/pr-core.json" ] &&
			[ -f "$repo_t/build/debug/meson-logs/pr-audio-fast.json" ] &&
			[ -f "$repo_t/build/debug/meson-logs/pr-quarantine.json" ] &&
			printf '%s\n' "$out" | grep -q 'passed: Ok: 3, Fail: 0, Skipped: 3' &&
			printf '%s\n' "$out" | grep -q '^dev-just: skipped: test-ffaudio$' &&
			printf '%s\n' "$out" | grep -q '^dev-just: log: build/debug/meson-logs/pr-core.txt$' &&
			printf '%s\n' "$out" | grep -q '^dev-just: log: build/debug/meson-logs/pr-audio-fast.txt$' &&
			printf '%s\n' "$out" | grep -q '^dev-just: log: build/debug/meson-logs/pr-quarantine.txt$' &&
			printf '%s\n' "$out" | grep -q 'opt-in features disabled in build/debug' &&
			! printf '%s\n' "$out" | grep -q 'Full log written to'; then
			ok "just test-suite pr prints skip hints from its pr-* logs"
		else
			not_ok "just test-suite pr prints skip hints from its pr-* logs (rc $rc)"
		fi
		rm -f "$repo_t/build/debug/meson-logs/testlog.json"
		printf '{"name": "test-ffaudio", "result": "SKIP", "stderr": "test-ffaudio: SKIP (ffaudio plugin omitted)\\n"}\n' \
			> "$repo_t/build/debug/meson-logs/pr-core.json"
		printf '{"name": "test-ffaudio", "result": "SKIP", "stderr": "test-ffaudio: SKIP (ffaudio plugin omitted)\\n"}\n' \
			> "$repo_t/build/debug/meson-logs/pr-audio-fast.json"
		: > "$STUB_LOG"
		rc=0
		out=$(STUB_TEST_SKIP_SUMMARY=1 run_just_in "$repo_t" "$fakebin" \
			"$data_t" "$cache_t" "$sched_t" test-suite full 2>&1) || rc=$?
		if [ "$rc" -eq 0 ] &&
			printf '%s\n' "$out" | grep -q 'Skipped:' &&
			! printf '%s\n' "$out" | grep -q 'opt-in features disabled'; then
			ok "just test-suite full ignores stale pr-* skip logs"
		else
			not_ok "just test-suite full ignores stale pr-* skip logs (rc $rc)"
		fi
		rm -f "$repo_t/build/debug/meson-logs/testlog.json" \
			"$repo_t/build/debug/meson-logs/pr-core.json" \
			"$repo_t/build/debug/meson-logs/pr-audio-fast.json" \
			"$repo_t/build/debug/meson-logs/pr-quarantine.json"
	else
		ok "just test prints a re-enable hint for skipped opt-in tests (skipped: python3 not available)"
		ok "just test-suite full prints skip hints from its testlog (skipped: python3 not available)"
		ok "just test-suite pr prints skip hints from its pr-* logs (skipped: python3 not available)"
		ok "just test-suite full ignores stale pr-* skip logs (skipped: python3 not available)"
	fi

	: > "$STUB_LOG"
	rc=0
	out=$(run_just_in "$repo_t" "$fakebin" "$data_t" "$cache_t" "$sched_t" \
		test-suite unit 2>&1) || rc=$?
	rc_bad=0
	out_bad=$(run_just_in "$repo_t" "$fakebin" "$data_t" "$cache_t" \
		"$sched_t" test-suite bogus-suite 2>&1) || rc_bad=$?
	if [ "$rc" -eq 0 ] && [ "$rc_bad" -ne 0 ] &&
		grep -q -- '^meson test -C .*build/debug --no-rebuild --print-errorlogs --suite unit$' "$STUB_LOG" &&
		printf '%s\n' "$out_bad" | grep -q "unknown test suite 'bogus-suite'" &&
		! printf '%s\n' "$out_bad" | grep -q 'meson test'; then
		ok "just test-suite runs canonical suites and rejects unknown ones"
	else
		not_ok "just test-suite runs canonical suites and rejects unknown ones (rc $rc/$rc_bad)"
	fi

	for recipe_suite in \
		'test-audio audio-standard' \
		'test-audio-full audio-full' \
		'test-audio-corrupt audio-corrupt' \
		'test-audio-output audio-output'
	do
		recipe=${recipe_suite%% *}
		suite=${recipe_suite#* }
		: > "$STUB_LOG"
		rc=0
		out=$(run_just_in "$repo_t" "$fakebin" "$data_t" "$cache_t" "$sched_t" \
			"$recipe" 2>&1) || rc=$?
		if [ "$rc" -eq 0 ] &&
			grep -q -- "^meson test -C .*build/debug --no-rebuild --print-errorlogs --suite $suite$" "$STUB_LOG"; then
			ok "just $recipe runs the $suite Meson suite"
		else
			not_ok "just $recipe runs the $suite Meson suite (rc $rc)"
		fi
	done

	for selection in pr full; do
		: > "$STUB_LOG"
		rc=0
		out=$(run_just_in "$repo_t" "$fakebin" "$data_t" "$cache_t" "$sched_t" \
			test-suite "$selection" 2>&1) || rc=$?
		selected=0
		if [ "$selection" = pr ]; then
			grep -Eq -- '^meson test -C .*build/debug --no-rebuild test-charset-repair test-pytest-cli-cases test-pytest-enqueue-cases test-ctrlproto .* --print-errorlogs --logbase pr-core$' "$STUB_LOG" &&
				grep -q -- '^meson test -C .*build/debug --no-rebuild --suite audio-fast --print-errorlogs --logbase pr-audio-fast$' "$STUB_LOG" || selected=$?
		else
			grep -q -- '^meson test -C .*build/debug --no-rebuild --print-errorlogs$' "$STUB_LOG" &&
				! grep -q -- '^meson test .*--\(no-\)\?suite' "$STUB_LOG" || selected=$?
		fi
		if [ "$rc" -eq 0 ] && [ "$selected" -eq 0 ]; then
			ok "just test-suite $selection uses the shared $selection selection"
		else
			not_ok "just test-suite $selection uses the shared $selection selection (rc $rc/$selected)"
		fi
	done

	: > "$STUB_LOG"
	rc=0
	out=$(run_just_in "$repo_t" "$fakebin" "$data_t" "$cache_t" "$sched_t" \
		smoke 2>&1) || rc=$?
	if [ "$rc" -eq 0 ] &&
		grep -q -- '^meson test -C .*build/debug --no-rebuild --print-errorlogs --suite smoke$' "$STUB_LOG"; then
		ok "just smoke runs the canonical smoke suite"
	else
		not_ok "just smoke runs the canonical smoke suite (rc $rc)"
	fi

	: > "$STUB_LOG"
	export XMMS_PROFILE=release
	rc=0
	out=$(run_just_in "$repo_t" "$fakebin" "$data_t" "$cache_t" "$sched_t" \
		test test-xentry 2>&1) || rc=$?
	unset XMMS_PROFILE
	if [ "$rc" -eq 0 ] &&
		grep -q '^meson setup .*build/release .* -Dgtk-mcp=disabled --buildtype=release$' "$STUB_LOG" &&
		grep -q '^meson test -C .*build/release --no-rebuild --print-errorlogs test-xentry$' "$STUB_LOG"; then
		ok "XMMS_PROFILE selects the test profile"
	else
		not_ok "XMMS_PROFILE selects the test profile (rc $rc)"
	fi

	# --- bench-build wrapper --------------------------------------------
	: > "$STUB_LOG"
	rc=0
	out=$(run_just_in "$repo_t" "$fakebin" "$data_t" "$cache_t" "$sched_t" \
		bench-build 2>&1) || rc=$?
	rc_extra=0
	out_extra=$(run_just_in "$repo_t" "$fakebin" "$data_t" "$cache_t" \
		"$sched_t" bench-build --native-reps 2 --keep 2>&1) || rc_extra=$?
	if [ "$rc" -eq 0 ] && [ "$rc_extra" -eq 0 ] &&
		[ -f "$repo_t/build/bench-build/results.json" ] &&
		grep -q 'python3 .*bench-meson.py --out .*build/bench-build/results.json --sections metadata,native --configs default --native-reps 1 --jobs 6$' "$STUB_LOG" &&
		grep -q 'python3 .*bench-meson.py --out .*build/bench-build/results.json --sections metadata,native --configs default --native-reps 1 --jobs 6 --native-reps 2 --keep$' "$STUB_LOG" &&
		printf '%s\n' "$out" | grep -q 'bench-build finished'; then
		ok "just bench-build runs bench-meson.py with defaults and extra arguments"
	else
		not_ok "just bench-build runs bench-meson.py with defaults and extra arguments (rc $rc/$rc_extra)"
	fi

	# --- debugger recipes -----------------------------------------------
	profile_t=
	for d in "$data_t"/xmms-classic/worktree-profiles/*; do
		if [ -d "$d" ]; then
			profile_t=${d##*/}
		fi
	done
	: > "$STUB_LOG"
	export XMMS_SOCKET_ABSTRACT=1
	rc=0
	out=$(run_just_in "$repo_t" "$fakebin" "$data_t" "$cache_t" "$sched_t" \
		debug debug --version 'two words' 2>&1) || rc=$?
	unset XMMS_SOCKET_ABSTRACT
	if [ "$rc" -eq 0 ] &&
		grep -q '^meson compile -C .*build/debug -j 6$' "$STUB_LOG" &&
		printf '%s\n' "$out" | grep -q '^debugger=gdb$' &&
		printf '%s\n' "$out" | grep -q '^debugger-arg=--args$' &&
		printf '%s\n' "$out" | grep -q "^debugger-arg=$repo_t/build/debug/xmms/xmms-classic$" &&
		printf '%s\n' "$out" | grep -q '^debugger-arg=--version$' &&
		printf '%s\n' "$out" | grep -q '^debugger-arg=two words$' &&
		printf '%s\n' "$out" | grep -q "^XMMS_USER_DIR=$data_t/xmms-classic/worktree-profiles/$profile_t/user$" &&
		printf '%s\n' "$out" | grep -q "^TMPDIR=$data_t/xmms-classic/worktree-profiles/$profile_t/tmp$" &&
		printf '%s\n' "$out" | grep -q '^XMMS_SOCKET_ABSTRACT=unset$' &&
		printf '%s\n' "$out" | grep -q '^slot=released$'; then
		ok "just debug launches the player under gdb with profile env after building"
	else
		not_ok "just debug launches the player under gdb with profile env after building (rc $rc)"
	fi

	rc_prefs=0
	out_prefs=$(run_just_in "$repo_t" "$fakebin" "$data_t" "$cache_t" \
		"$sched_t" debug-prefs release 2>&1) || rc_prefs=$?
	rc_vis=0
	out_vis=$(run_just_in "$repo_t" "$fakebin" "$data_t" "$cache_t" \
		"$sched_t" debug-vis debug 2>&1) || rc_vis=$?
	if [ "$rc_prefs" -eq 0 ] && [ "$rc_vis" -eq 0 ] &&
		printf '%s\n' "$out_prefs" | grep -q "^debugger-arg=$repo_t/build/release/prefs/xmms-prefs$" &&
		printf '%s\n' "$out_vis" | grep -q "^debugger-arg=$repo_t/build/debug/vis/xmms-vis$"; then
		ok "just debug-prefs and debug-vis launch their targets"
	else
		not_ok "just debug-prefs and debug-vis launch their targets (rc $rc_prefs/$rc_vis)"
	fi

	: > "$STUB_LOG"
	rc=0
	out=$(run_just_in "$repo_t" "$fakebin" "$data_t" "$cache_t" "$sched_t" \
		debug-test test-xentry one 'two words' 2>&1) || rc=$?
	if [ "$rc" -eq 0 ] &&
		grep -q '^meson compile -C .*build/debug -j 6$' "$STUB_LOG" &&
		printf '%s\n' "$out" | grep -q "^debugger-arg=$repo_t/build/debug/tests/test-xentry$" &&
		printf '%s\n' "$out" | grep -q '^debugger-arg=one$' &&
		printf '%s\n' "$out" | grep -q '^debugger-arg=two words$' &&
		printf '%s\n' "$out" | grep -q "^cwd=$repo_t/build/debug/tests$" &&
		printf '%s\n' "$out" | grep -q '^slot=released$'; then
		ok "just debug-test runs compiled tests from build/<profile>/tests"
	else
		not_ok "just debug-test runs compiled tests from build/<profile>/tests (rc $rc)"
	fi

	rc_shell=0
	out_shell=$(run_just_in "$repo_t" "$fakebin" "$data_t" "$cache_t" \
		"$sched_t" debug-test test-source-archive 2>&1) || rc_shell=$?
	if [ "$rc_shell" -ne 0 ] &&
		printf '%s\n' "$out_shell" | grep -q 'shell-backed' &&
		! printf '%s\n' "$out_shell" | grep -q '^debugger='; then
		ok "just debug-test rejects shell-only tests"
	else
		not_ok "just debug-test rejects shell-only tests (rc $rc_shell)"
	fi

	export XMMS_DEBUGGER=lldb
	rc=0
	out=$(run_just_in "$repo_t" "$fakebin" "$data_t" "$cache_t" "$sched_t" \
		debug debug --version 2>&1) || rc=$?
	unset XMMS_DEBUGGER
	export XMMS_DEBUGGER=definitely-not-a-debugger
	rc_missing=0
	out_missing=$(run_just_in "$repo_t" "$fakebin" "$data_t" "$cache_t" \
		"$sched_t" debug debug 2>&1) || rc_missing=$?
	unset XMMS_DEBUGGER
	if [ "$rc" -eq 0 ] && [ "$rc_missing" -ne 0 ] &&
		printf '%s\n' "$out" | grep -q '^debugger=lldb$' &&
		printf '%s\n' "$out" | grep -q '^debugger-arg=--$' &&
		! printf '%s\n' "$out" | grep -q '^debugger-arg=--args$' &&
		printf '%s\n' "$out_missing" | grep -q 'was not found'; then
		ok "just debug supports lldb and rejects a missing debugger"
	else
		not_ok "just debug supports lldb and rejects a missing debugger (rc $rc/$rc_missing)"
	fi

	# --- clangd database exposure ---------------------------------------
	: > "$STUB_LOG"
	rm -f "$repo_t/.clangd"
	rc=0
	out=$(run_just_in "$repo_t" "$fakebin" "$data_t" "$cache_t" "$sched_t" \
		clangd debugoptimized 2>&1) || rc=$?
	if [ "$rc" -eq 0 ] && [ -f "$repo_t/.clangd" ] &&
		grep -q '^  CompilationDatabase: build/debugoptimized$' "$repo_t/.clangd" &&
		! grep -q "$repo_t" "$repo_t/.clangd" &&
		grep -q '^meson setup .*build/debugoptimized .* -Dgtk-mcp=disabled --buildtype=debugoptimized$' "$STUB_LOG" &&
		git -C "$repo_t" check-ignore -q .clangd; then
		ok "just clangd writes a gitignored relative .clangd config"
	else
		not_ok "just clangd writes a gitignored relative .clangd config (rc $rc)"
	fi

	# --- pinned CI image recipe -----------------------------------------
	: > "$STUB_LOG"
	rc=0
	out=$(run_just_in "$repo_t" "$fakebin" "$data_t" "$cache_t" "$sched_t" \
		pinned lint 2>&1) || rc=$?
	if [ "$rc" -eq 0 ] &&
		grep -q '^podman run --init --rm --network=none -e LC_ALL=C.UTF-8 -v .*:/src -w /src ghcr.io/xmms-classic/xmms-classic/ci-noble@sha256:7dc77834c54234b00e33c7ae78ce3d486748527ca25d9c6e8023c8526a96ad15 bash -ec sh tools/ci-steps.sh lint$' "$STUB_LOG" &&
		! grep -q '^meson ' "$STUB_LOG"; then
		ok "just pinned runs lint in the pinned CI image through podman"
	else
		not_ok "just pinned runs lint in the pinned CI image through podman (rc $rc)"
	fi

	: > "$STUB_LOG"
	rc=0
	out=$(run_just_in "$repo_t" "$fakebin" "$data_t" "$cache_t" "$sched_t" \
		pinned build 2>&1) || rc=$?
	if [ "$rc" -eq 0 ] &&
		grep -q '^podman run --init --rm --network=none -e LC_ALL=C.UTF-8 -v .*:/src -w /src ghcr.io/xmms-classic/xmms-classic/ci-noble@sha256:7dc77834c54234b00e33c7ae78ce3d486748527ca25d9c6e8023c8526a96ad15 bash -ec sh tools/ci-steps.sh meson-setup /tmp/xmms-build && sh tools/ci-steps.sh meson-build /tmp/xmms-build$' "$STUB_LOG" &&
		! grep -q '^meson ' "$STUB_LOG"; then
		ok "just pinned build configures and builds in the pinned CI image through podman"
	else
		not_ok "just pinned build configures and builds in the pinned CI image through podman (rc $rc)"
	fi

	# --- isolated gtk-mcp recipes and normal profile exclusion ----------
	mcp_prefix=$dir/mcp-prefix
	mkdir -p "$mcp_prefix/include" "$mcp_prefix/lib"
	: > "$mcp_prefix/include/gtk-mcp-agent.h"
	: > "$mcp_prefix/lib/libgtk_mcp_agent_capi.so"

	export XMMS_GTK_MCP_PREFIX="$dir/missing-mcp"
	rc=0
	out=$(run_just_in "$repo_t" "$fakebin" "$data_t" "$cache_t" "$sched_t" \
		setup-mcp 2>&1) || rc=$?
	unset XMMS_GTK_MCP_PREFIX
	if [ "$rc" -ne 0 ] &&
		printf '%s\n' "$out" | grep -q 'missing include/gtk-mcp-agent.h' &&
		printf '%s\n' "$out" | grep -q 'nothing was installed'; then
		ok "just setup-mcp fails actionably when gtk-mcp is unavailable"
	else
		not_ok "just setup-mcp fails actionably when gtk-mcp is unavailable (rc $rc)"
	fi

	: > "$STUB_LOG"
	export XMMS_GTK_MCP_PREFIX="$mcp_prefix"
	rc=0
	out=$(run_just_in "$repo_t" "$fakebin" "$data_t" "$cache_t" "$sched_t" \
		setup-mcp 2>&1) || rc=$?
	unset XMMS_GTK_MCP_PREFIX
	if [ "$rc" -eq 0 ] &&
		grep -q "^meson setup .*build/mcp .* --buildtype=debug -Dgtk-mcp=enabled -Dgtk-mcp-prefix=$mcp_prefix$" "$STUB_LOG" &&
		[ -f "$repo_t/build/mcp/config.h" ] &&
		grep -q '^#define HAVE_GTK_MCP 1' "$repo_t/build/mcp/config.h"; then
		ok "just setup-mcp detects a prefix and configures isolated build/mcp"
	else
		not_ok "just setup-mcp detects a prefix and configures isolated build/mcp (rc $rc)"
	fi

	mcp_user_t=$data_t/xmms-classic/worktree-profiles/$profile_t/mcp/user
	mcp_tmp_t=$data_t/xmms-classic/worktree-profiles/$profile_t/mcp/tmp
	mkdir -p "$dir/sentinel-user" "$dir/sentinel-tmp"
	: > "$STUB_LOG"
	export XMMS_GTK_MCP_PREFIX="$mcp_prefix"
	export XMMS_SOCKET_ABSTRACT=1
	export XMMS_USER_DIR="$dir/sentinel-user"
	export TMPDIR="$dir/sentinel-tmp"
	export XMMS_CONFIG="$dir/sentinel-config"
	rc=0
	out=$(run_just_in "$repo_t" "$fakebin" "$data_t" "$cache_t" "$sched_t" \
		run-mcp --version 'two words' 2>&1) || rc=$?
	unset XMMS_GTK_MCP_PREFIX XMMS_SOCKET_ABSTRACT XMMS_USER_DIR TMPDIR XMMS_CONFIG
	if [ "$rc" -eq 0 ] &&
		grep -q '^meson compile -C .*build/mcp -j 6$' "$STUB_LOG" &&
		printf '%s\n' "$out" | grep -q '^args=--version two words$' &&
		printf '%s\n' "$out" | grep -q "^LD_LIBRARY_PATH=$mcp_prefix/lib" &&
		printf '%s\n' "$out" | grep -q "gtk-mcp runtime path: $mcp_prefix/lib)" &&
		printf '%s\n' "$out" | grep -q '^slot=released$' &&
		printf '%s\n' "$out" | grep -q "^XMMS_USER_DIR=$mcp_user_t$" &&
		printf '%s\n' "$out" | grep -q "^TMPDIR=$mcp_tmp_t$" &&
		printf '%s\n' "$out" | grep -q '^XMMS_CONFIG=unset$' &&
		printf '%s\n' "$out" | grep -q '^XMMS_SOCKET_ABSTRACT=unset$'; then
		ok "just run-mcp builds build/mcp and sets the gtk-mcp runtime path"
	else
		not_ok "just run-mcp builds build/mcp and sets the gtk-mcp runtime path (rc $rc)"
	fi

	# The MCP profile persists across launches and stays separate from the
	# development profile, even while manual playback is active.
	printf 'mcp-settings\n' > "$mcp_user_t/settings.ini"
	dev_user_t=$data_t/xmms-classic/worktree-profiles/$profile_t/user
	dev_tmp_t=$data_t/xmms-classic/worktree-profiles/$profile_t/tmp
	printf 'dev-settings\n' > "$dev_user_t/settings.ini"
	printf 'dev-marker\n' > "$dev_tmp_t/dev.marker"
	export XMMS_GTK_MCP_PREFIX="$mcp_prefix"
	STUB_PLAYER_SOCKET=1 STUB_PLAYER_SLEEP=3 \
		STUB_PLAYER_PIDFILE="$dir/manual-player.pid" \
		run_just_in "$repo_t" "$fakebin" "$data_t" "$cache_t" "$sched_t" \
		run debug --version > "$dir/manual-active.out" 2>&1 &
	manual_bg=$!
	wait_count=0
	while [ ! -s "$dir/manual-player.pid" ] && [ "$wait_count" -lt 50 ]; do
		sleep 0.1
		wait_count=$((wait_count + 1))
	done
	manual_pid=$(cat "$dir/manual-player.pid" 2>/dev/null || :)
	export XMMS_SOCKET_ABSTRACT=1
	export XMMS_USER_DIR="$dir/sentinel-user"
	export TMPDIR="$dir/sentinel-tmp"
	export XMMS_CONFIG="$dir/sentinel-config"
	rc=0
	out=$(run_just_in "$repo_t" "$fakebin" "$data_t" "$cache_t" "$sched_t" \
		run-mcp --version 2>&1) || rc=$?
	unset XMMS_GTK_MCP_PREFIX XMMS_SOCKET_ABSTRACT XMMS_USER_DIR TMPDIR \
		XMMS_CONFIG
	[ -n "$manual_pid" ] && kill "$manual_pid" 2>/dev/null || :
	wait "$manual_bg" 2>/dev/null || :
	if [ "$rc" -eq 0 ] && [ -n "$manual_pid" ] &&
		[ -e "$dev_tmp_t/xmms_stub.0" ] &&
		printf '%s\n' "$out" | grep -q "^XMMS_USER_DIR=$mcp_user_t$" &&
		printf '%s\n' "$out" | grep -q "^TMPDIR=$mcp_tmp_t$" &&
		[ -f "$mcp_user_t/settings.ini" ] &&
		[ -f "$dev_user_t/settings.ini" ] &&
		[ -f "$dev_tmp_t/dev.marker" ]; then
		ok "just run-mcp reuses a persistent MCP profile separate from manual playback and inherited environment"
	else
		not_ok "just run-mcp reuses a persistent MCP profile separate from manual playback and inherited environment (rc $rc)"
	fi

	# A second worktree gets its own MCP profile; reset applies only to the
	# selected worktree and preserves development and other-worktree data.
	repo_mcp_b=$dir/repo-mcp-b
	make_repo "$repo_mcp_b"
	: > "$STUB_LOG"
	export XMMS_GTK_MCP_PREFIX="$mcp_prefix"
	rc_b=0
	out_b=$(run_just_in "$repo_mcp_b" "$fakebin" "$data_t" "$cache_t" "$sched_t" \
		run-mcp --version 2>&1) || rc_b=$?
	mcp_user_b=$(printf '%s\n' "$out_b" | sed -n 's/^XMMS_USER_DIR=//p')
	if [ -n "$mcp_user_b" ]; then
		mkdir -p "$mcp_user_b"
		printf 'b-settings\n' > "$mcp_user_b/settings.ini"
	fi
	printf 'changed\n' > "$mcp_user_t/settings.ini"
	rc_reset=0
	out_reset=$(run_just_in "$repo_t" "$fakebin" "$data_t" "$cache_t" "$sched_t" \
		reset-mcp 2>&1) || rc_reset=$?
	rc_after=0
	out_after=$(run_just_in "$repo_t" "$fakebin" "$data_t" "$cache_t" "$sched_t" \
		run-mcp --version 2>&1) || rc_after=$?
	unset XMMS_GTK_MCP_PREFIX
	if [ "$rc_b" -eq 0 ] && [ "$rc_reset" -eq 0 ] && [ "$rc_after" -eq 0 ] &&
		[ -n "$mcp_user_b" ] && [ "$mcp_user_b" != "$mcp_user_t" ] &&
		printf '%s\n' "$out_after" | grep -q "^XMMS_USER_DIR=$mcp_user_t$" &&
		[ ! -e "$mcp_user_t/settings.ini" ] &&
		[ -f "$dev_user_t/settings.ini" ] &&
		[ -f "$dev_tmp_t/dev.marker" ] &&
		[ -f "$mcp_user_b/settings.ini" ] &&
		printf '%s\n' "$out_reset" | grep -qi 'reset'; then
		ok "MCP profiles stay separate across worktrees and reset only the selected one"
	else
		not_ok "MCP profiles stay separate across worktrees and reset only the selected one (rc $rc_b/$rc_reset/$rc_after)"
	fi

	# Active MCP and development profiles refuse reset and deletion.
	printf 'active-keep\n' > "$mcp_user_t/settings.ini"
	mcp_active_file=$data_t/xmms-classic/worktree-profiles/$profile_t/mcp/active.pid
	rm -f "$mcp_active_file" "$dir/mcp-active.pid"
	: > "$STUB_LOG"
	export XMMS_GTK_MCP_PREFIX="$mcp_prefix"
	export STUB_PLAYER_SLEEP=3 STUB_PLAYER_PIDFILE="$dir/mcp-active.pid"
	run_just_in "$repo_t" "$fakebin" "$data_t" "$cache_t" "$sched_t" \
		run-mcp --version > "$dir/mcp-active.out" 2>&1 &
	mcp_bg=$!
	wait_count=0
	while [ ! -s "$mcp_active_file" ] && [ "$wait_count" -lt 50 ]; do
		sleep 0.1
		wait_count=$((wait_count + 1))
	done
	wait_count=0
	while [ ! -s "$dir/mcp-active.pid" ] && [ "$wait_count" -lt 50 ]; do
		sleep 0.1
		wait_count=$((wait_count + 1))
	done
	export XMMS_SCHED_DIR="$sched_t"
	rc_active_reset=0
	out_active_reset=$(run_just_in "$repo_t" "$fakebin" "$data_t" \
		"$cache_t" "$sched_t" reset-mcp 2>&1) || rc_active_reset=$?
	rc_active_delete=0
	out_active_delete=$(cd "$repo_t" && \
		XDG_DATA_HOME="$data_t" XDG_CACHE_HOME="$cache_t" \
		sh "$tools/worktree-profile.sh" delete "$profile_t" 2>&1) || \
		rc_active_delete=$?
	active_kept=0
	[ -f "$mcp_user_t/settings.ini" ] && active_kept=1
	mcp_pid=$(cat "$dir/mcp-active.pid" 2>/dev/null || :)
	[ -n "$mcp_pid" ] && kill "$mcp_pid" 2>/dev/null || :
	wait "$mcp_bg" 2>/dev/null || :
	unset XMMS_GTK_MCP_PREFIX STUB_PLAYER_SLEEP STUB_PLAYER_PIDFILE
	rc_reset_live=0
	out_reset_live=$(run_just_in "$repo_t" "$fakebin" "$data_t" \
		"$cache_t" "$sched_t" reset-mcp 2>&1) || rc_reset_live=$?
	# Development profile deletion is also refused while its socket exists.
	profile_repo=$dir/repo-profile-tool
	make_repo "$profile_repo"
	data_p=$dir/data-profile-tool
	cache_p=$dir/cache-profile-tool
	profile_id_p=$(cd "$profile_repo" && XDG_DATA_HOME="$data_p" \
		XDG_CACHE_HOME="$cache_p" sh "$tools/worktree-profile.sh" ensure |
		sed -n 's/^id=//p')
	if [ -n "$profile_id_p" ]; then
		printf '%s\n' "$$" > \
			"$data_p/xmms-classic/worktree-profiles/$profile_id_p/active.pid"
	fi
	rc_dev_delete=0
	out_dev_delete=$(cd "$profile_repo" && XDG_DATA_HOME="$data_p" \
		XDG_CACHE_HOME="$cache_p" sh "$tools/worktree-profile.sh" \
		delete "$profile_id_p" 2>&1) || rc_dev_delete=$?
	if [ "$rc_active_reset" -ne 0 ] && [ "$rc_active_delete" -ne 0 ] &&
		[ "$rc_reset_live" -eq 0 ] && [ "$rc_dev_delete" -ne 0 ] &&
		[ "$active_kept" -eq 1 ] &&
		printf '%s\n' "$out_active_reset" | grep -q 'active' &&
		printf '%s\n' "$out_active_delete" | grep -q 'active' &&
		printf '%s\n' "$out_dev_delete" | grep -q 'active' &&
		[ ! -e "$mcp_user_t/settings.ini" ] &&
		[ -f "$dev_user_t/settings.ini" ] &&
		[ -d "$data_p/xmms-classic/worktree-profiles/$profile_id_p" ]; then
		ok "active MCP and development profiles are protected from reset and deletion"
	else
		not_ok "active MCP and development profiles are protected from reset and deletion (rc $rc_active_reset/$rc_active_delete/$rc_reset_live/$rc_dev_delete)"
	fi

	# Worktree profile identity survives rebuilds, stays distinct across
	# worktrees, and is fresh after a checkout is replaced at the same path.
	profile_git=$dir/profile-git-base
	mkdir -p "$profile_git"
	git init -q -b main "$profile_git"
	printf 'base\n' > "$profile_git/README"
	git -C "$profile_git" add README
	git -C "$profile_git" -c user.name=Test -c user.email=test@example.com \
		commit -q -m initial
	profile_wt="$dir/wt with spaces"
	git -C "$profile_git" worktree add -q -b profile-wt "$profile_wt"
	profile_data_w=$dir/data-profile-wt
	profile_cache_w=$dir/cache-profile-wt
	profile_id_w1=$(cd "$profile_wt" && XDG_DATA_HOME="$profile_data_w" \
		XDG_CACHE_HOME="$profile_cache_w" \
		sh "$tools/worktree-profile.sh" ensure | sed -n 's/^id=//p')
	profile_id_w2=$(cd "$profile_wt" && XDG_DATA_HOME="$profile_data_w" \
		XDG_CACHE_HOME="$profile_cache_w" \
		sh "$tools/worktree-profile.sh" ensure | sed -n 's/^id=//p')
	profile_wt_other="$dir/wt-other"
	git -C "$profile_git" worktree add -q -b profile-wt-other \
		"$profile_wt_other"
	profile_id_other=$(cd "$profile_wt_other" && \
		XDG_DATA_HOME="$profile_data_w" XDG_CACHE_HOME="$profile_cache_w" \
		sh "$tools/worktree-profile.sh" ensure | sed -n 's/^id=//p')
	git -C "$profile_git" worktree remove --force "$profile_wt"
	git -C "$profile_git" worktree add -q -b profile-wt-replacement \
		"$profile_wt"
	profile_id_replacement=$(cd "$profile_wt" && \
		XDG_DATA_HOME="$profile_data_w" XDG_CACHE_HOME="$profile_cache_w" \
		sh "$tools/worktree-profile.sh" ensure | sed -n 's/^id=//p')
	if [ -n "$profile_id_w1" ] && [ "$profile_id_w1" = "$profile_id_w2" ] &&
		[ "$profile_id_w1" != "$profile_id_other" ] &&
		[ "$profile_id_w1" != "$profile_id_replacement" ] &&
		[ -n "$profile_id_replacement" ]; then
		ok "worktree profile identity persists across rebuilds and is fresh per worktree or replacement checkout"
	else
		not_ok "worktree profile identity persists across rebuilds and is fresh per worktree or replacement checkout (ids '$profile_id_w1' '$profile_id_w2' '$profile_id_other' '$profile_id_replacement')"
	fi

	# Concurrent ensure calls on one fresh worktree mint one shared ID.
	profile_concurrent="$dir/wt-concurrent"
	git -C "$profile_git" worktree add -q -b profile-concurrent \
		"$profile_concurrent"
	concurrent_data=$dir/data-profile-concurrent
	concurrent_cache=$dir/cache-profile-concurrent
	concurrent_pids=
	i=1
	while [ "$i" -le 16 ]; do
		(
			cd "$profile_concurrent" || exit 1
			XDG_DATA_HOME="$concurrent_data" \
				XDG_CACHE_HOME="$concurrent_cache" \
				sh "$tools/worktree-profile.sh" ensure |
				sed -n 's/^id=//p' > "$dir/concurrent-id-$i"
		) &
		concurrent_pids="$concurrent_pids $!"
		i=$((i + 1))
	done
	concurrent_rc=0
	for pid in $concurrent_pids; do
		wait "$pid" || concurrent_rc=1
	done
	concurrent_id=$(cat "$dir/concurrent-id-1" 2>/dev/null || :)
	concurrent_same=1
	i=1
	while [ "$i" -le 16 ]; do
		if [ ! -s "$dir/concurrent-id-$i" ] ||
			[ "$(cat "$dir/concurrent-id-$i")" != "$concurrent_id" ]; then
			concurrent_same=0
		fi
		i=$((i + 1))
	done
	concurrent_count=0
	for d in "$concurrent_data"/xmms-classic/worktree-profiles/*/; do
		[ -d "$d" ] && concurrent_count=$((concurrent_count + 1))
	done
	if [ "$concurrent_rc" -eq 0 ] && [ "$concurrent_same" -eq 1 ] &&
		[ -n "$concurrent_id" ] && [ "$concurrent_count" -eq 1 ]; then
		ok "concurrent ensure calls share one atomically created worktree profile ID"
	else
		not_ok "concurrent ensure calls share one atomically created worktree profile ID (rc $concurrent_rc same $concurrent_same count $concurrent_count)"
	fi

	# A failed atomic ID publication must stop ensure instead of falling
	# through with an empty ID and shared profile root directories.
	profile_fail="$dir/wt-profile-fail"
	git -C "$profile_git" worktree add -q -b profile-fail \
		"$profile_fail"
	fail_bin=$dir/bin-profile-fail
	mkdir -p "$fail_bin"
	cat > "$fail_bin/ln" <<'EOF'
#!/bin/sh
exit 1
EOF
	chmod +x "$fail_bin/ln"
	fail_data=$dir/data-profile-fail
	fail_rc=0
	(
		cd "$profile_fail" || exit 1
		PATH="$fail_bin:$PATH" XDG_DATA_HOME="$fail_data" \
			XDG_CACHE_HOME="$dir/cache-profile-fail" \
			sh "$tools/worktree-profile.sh" ensure >/dev/null 2>&1
	) || fail_rc=$?
	if [ "$fail_rc" -ne 0 ] &&
		[ ! -d "$fail_data/xmms-classic/worktree-profiles" ]; then
		ok "failed atomic worktree profile ID publication stops ensure"
	else
		not_ok "failed atomic worktree profile ID publication stops ensure (rc $fail_rc)"
	fi

	# Symlinked MCP directories or canonical overlap with the development
	# profile are rejected instead of redirecting inspection onto it.
	link_repo=$dir/repo-profile-links
	make_repo "$link_repo"
	link_data=$dir/data-profile-links
	link_cache=$dir/cache-profile-links
	export XMMS_GTK_MCP_PREFIX="$mcp_prefix"
	link_id=$(cd "$link_repo" && XDG_DATA_HOME="$link_data" \
		XDG_CACHE_HOME="$link_cache" \
		sh "$tools/worktree-profile.sh" ensure | sed -n 's/^id=//p')
	link_base=$link_data/xmms-classic/worktree-profiles/$link_id
	(cd "$link_repo" && XDG_DATA_HOME="$link_data" \
		XDG_CACHE_HOME="$link_cache" \
		sh "$tools/worktree-profile.sh" mcp-ensure >/dev/null)
	rm -rf "$link_base/mcp/user"
	ln -s "$link_base/user" "$link_base/mcp/user"
	rc_link_user=0
	out_link_user=$(cd "$link_repo" && XDG_DATA_HOME="$link_data" \
		XDG_CACHE_HOME="$link_cache" \
		sh "$tools/worktree-profile.sh" mcp-ensure 2>&1) || rc_link_user=$?
	rm -f "$link_base/mcp/user"
	mkdir -p "$link_base/mcp/user"
	rm -rf "$link_base/mcp/tmp"
	ln -s "$link_base/tmp" "$link_base/mcp/tmp"
	rc_link_tmp=0
	out_link_tmp=$(cd "$link_repo" && XDG_DATA_HOME="$link_data" \
		XDG_CACHE_HOME="$link_cache" \
		sh "$tools/worktree-profile.sh" mcp-ensure 2>&1) || rc_link_tmp=$?
	rc_link_launch=0
	out_link_launch=$(run_just_in "$link_repo" "$fakebin" "$link_data" \
		"$link_cache" "$sched_t" run-mcp --version 2>&1) || \
		rc_link_launch=$?
	if [ "$rc_link_user" -ne 0 ] && [ "$rc_link_tmp" -ne 0 ] &&
		[ "$rc_link_launch" -ne 0 ] &&
		printf '%s\n' "$out_link_user" | grep -q 'not usable\|overlap' &&
		printf '%s\n' "$out_link_tmp" | grep -q 'not usable\|overlap' &&
		printf '%s\n' "$out_link_launch" | grep -q 'refusing' &&
		! printf '%s\n' "$out_link_launch" | grep -q '^args='; then
		ok "symlinked MCP profile directories are rejected and launches fail closed"
	else
		not_ok "symlinked MCP profile directories are rejected and launches fail closed (rc $rc_link_user/$rc_link_tmp/$rc_link_launch)"
	fi

	# Launcher validation rejects canonical overlap even through a symlinked
	# ancestor component that leaves the final directory entries unsymlinked.
	fake_tools=$dir/fake-profile-tools
	mkdir -p "$fake_tools"
	for script in dev-just.sh dev-bounds.sh dev-scheduler.sh dev-meson.sh; do
		ln -s "$tools/$script" "$fake_tools/$script"
	done
	fake_prof_parent=$link_data/xmms-classic/worktree-profiles
	ln -s "$fake_prof_parent" "$dir/profile-alias"
	fake_user_dir=$dir/profile-alias/$link_id/user
	fake_tmp_dir=$dir/safe-mcp-tmp
	mkdir -p "$fake_tmp_dir"
	cat > "$fake_tools/worktree-profile.sh" <<EOF
#!/bin/sh
case \$1 in
mcp-ensure)
	echo "id=$link_id"
	echo "user_dir=$fake_user_dir"
	echo "tmp_dir=$fake_tmp_dir"
	echo "logs_dir=$fake_tmp_dir"
	echo "runs_dir=$fake_tmp_dir"
	echo "cache_dir=$fake_tmp_dir"
	echo "base_user_dir=$link_base/user"
	echo "base_tmp_dir=$link_base/tmp"
	echo "mcp_dir=$dir/profile-alias/$link_id"
	echo "active_file=$fake_tmp_dir/active.pid"
	;;
*) exit 1 ;;
esac
EOF
	chmod +x "$fake_tools/worktree-profile.sh"
	fake_repo=$dir/repo-fake-profile
	make_repo "$fake_repo"
	rm -f "$fake_repo/tools"
	ln -s "$fake_tools" "$fake_repo/tools"
	rc_fake_overlap=0
	out_fake_overlap=$(run_just_in "$fake_repo" "$fakebin" "$link_data" \
		"$link_cache" "$sched_t" run-mcp --version 2>&1) || \
		rc_fake_overlap=$?
	unset XMMS_GTK_MCP_PREFIX
	if [ "$rc_fake_overlap" -ne 0 ] &&
		printf '%s\n' "$out_fake_overlap" | grep -q 'refusing' &&
		! printf '%s\n' "$out_fake_overlap" | grep -q '^args=' &&
		! printf '%s\n' "$out_fake_overlap" | grep -q '^slot='; then
		ok "MCP launcher rejects canonical profile overlap through a symlinked component"
	else
		not_ok "MCP launcher rejects canonical profile overlap through a symlinked component (rc $rc_fake_overlap)"
	fi

	# An unusable profile root stops inspection launches before they can
	# fall back to inherited, manual or installed settings.
	printf 'iso-keep\n' > "$dev_user_t/iso-keep"
	printf 'sentinel-keep\n' > "$dir/sentinel-user/keep"
	data_bad=$dir/data-not-a-directory
	: > "$data_bad"
	export XMMS_GTK_MCP_PREFIX="$mcp_prefix"
	export XMMS_USER_DIR="$dir/sentinel-user" TMPDIR="$dir/sentinel-tmp"
	rc=0
	out=$(run_just_in "$repo_t" "$fakebin" "$data_bad" "$cache_t" "$sched_t" \
		run-mcp --version 2>&1) || rc=$?
	rc_bad_reset=0
	out_bad_reset=$(run_just_in "$repo_t" "$fakebin" "$data_bad" \
		"$cache_t" "$sched_t" reset-mcp 2>&1) || rc_bad_reset=$?
	unset XMMS_GTK_MCP_PREFIX XMMS_USER_DIR TMPDIR
	if [ "$rc" -ne 0 ] && [ "$rc_bad_reset" -ne 0 ] &&
		printf '%s\n' "$out" | grep -q 'cannot establish\|cannot create' &&
		printf '%s\n' "$out" | grep -q 'refusing' &&
		! printf '%s\n' "$out" | grep -q '^args=' &&
		! printf '%s\n' "$out" | grep -q '^slot=' &&
		printf '%s\n' "$out_bad_reset" | grep -q 'cannot\|failed' &&
		[ -f "$dev_user_t/iso-keep" ] &&
		[ -f "$dir/sentinel-user/keep" ]; then
		ok "MCP isolation failure stops before launching or touching fallback settings"
	else
		not_ok "MCP isolation failure stops before launching or touching fallback settings (rc $rc/$rc_bad_reset)"
	fi

	: > "$STUB_LOG"
	rc=0
	out=$(run_just_in "$repo_t" "$fakebin" "$data_t" "$cache_t" "$sched_t" \
		setup debug 2>&1) || rc=$?
	if [ "$rc" -eq 0 ] &&
		grep -q '^meson setup --reconfigure .*build/debug .* -Dgtk-mcp=disabled --buildtype=debug$' "$STUB_LOG" &&
		! grep -q '^#define HAVE_GTK_MCP' "$repo_t/build/debug/config.h"; then
		rc_mcp=0
		printf '#define HAVE_GTK_MCP 1\n' > "$repo_t/build/debug/config.h"
		: > "$STUB_LOG"
		out_mcp=$(run_just_in "$repo_t" "$fakebin" "$data_t" "$cache_t" \
			"$sched_t" build debug 2>&1) || rc_mcp=$?
		if [ "$rc_mcp" -ne 0 ] &&
			printf '%s\n' "$out_mcp" | grep -q 'configured with gtk-mcp enabled' &&
			! grep -q '^meson compile' "$STUB_LOG"; then
			ok "normal profiles disable gtk-mcp and reject MCP-enabled directories"
		else
			not_ok "normal profiles disable gtk-mcp and reject MCP-enabled directories (mcp rc $rc_mcp)"
		fi
	else
		not_ok "normal profiles disable gtk-mcp and reject MCP-enabled directories (rc $rc)"
	fi
fi

if ! sh "$srcdir/tests/test-preflight.sh" "$srcdir"; then
	failures=$((failures + 1))
fi

if test "$failures" -ne 0; then
	echo "$failures Just command checks failed" >&2
	exit 1
fi
