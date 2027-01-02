#!/bin/sh
# Contract tests for source archive creation and offline Meson verification
# (xmms-classic-9bj.8.2, migrated in xmms-classic-9bj.11.1). Static wiring
# checks always run. Dynamic checks use small fixture archives and report a
# skip only when the required host tools are unavailable.
set -eu

unset XMMS_ARCHIVE_TEST_SELECTION XMMS_ARCHIVE_LOG_DIR
unset PYTHONDONTWRITEBYTECODE PYTHONPYCACHEPREFIX
srcdir=$(CDPATH='' cd -- "${1:-.}" && pwd -P)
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

require_absent_file()
{
	if test -e "$srcdir/$1"; then
		not_ok "does not include $1"
	else
		ok "does not include $1"
	fi
}

require_text()
{
	file=$1
	text=$2
	description=$3
	if test -f "$srcdir/$file" &&
		grep -F -- "$text" "$srcdir/$file" >/dev/null; then
		ok "$description"
	else
		not_ok "$description"
	fi
}

require_absent_text()
{
	file=$1
	text=$2
	description=$3
	if test -f "$srcdir/$file" &&
		! grep -F -- "$text" "$srcdir/$file" >/dev/null; then
		ok "$description"
	else
		not_ok "$description"
	fi
}

for file in \
	Justfile \
	meson.build \
	tools/source-archive.sh \
	tools/meson-test-selection.sh \
	tools/test-report.py \
	tests/test-source-archive.sh \
	docs/releases.md \
	docs/dev-profiles.md \
	docs/architecture/build-and-test.md \
	.github/workflows/release-gates.yml; do
	require_file "$file"
done
for file in configure configure.in Makefile.am Makefile.in tests/Makefile po/Makefile.in.in; do
	require_absent_file "$file"
done

require_text Justfile 'dist *args:' 'exposes just dist'
require_text Justfile 'tools/source-archive.sh' 'routes just dist through the archive helper'
require_text meson.build 'project(' 'defines the Meson project'
require_text tools/source-archive.sh 'SOURCE_DATE_EPOCH' \
	'supports SOURCE_DATE_EPOCH in the helper'
require_text tools/source-archive.sh 'PYTHONDONTWRITEBYTECODE=1' \
	'prevents Python bytecode writes during archive verification'
require_text tools/source-archive.sh '--mtime="@$epoch"' \
	'pins archive timestamps to SOURCE_DATE_EPOCH'
require_text tools/source-archive.sh 'gzip -n' \
	'uses deterministic gzip output'
require_text tools/source-archive.sh 'meson setup' \
	'configures the extracted archive offline'
require_text tools/source-archive.sh 'meson compile' \
	'builds the extracted archive'
require_text tools/source-archive.sh 'sh tools/meson-test-selection.sh build "$test_selection"' \
	'runs full tests from the extracted archive through the shared selector'
require_text tools/source-archive.sh 'XMMS_ARCHIVE_TEST_SELECTION' \
	'accepts the event-dependent archive test selection'
require_text tools/source-archive.sh 'meson install' \
	'verifies a staged install'
require_text tools/source-archive.sh 'libffaudio.so' \
	'verifies the staged ffaudio plugin'
require_text tools/source-archive.sh 'get_iplugin_eq_db_v1' \
	'verifies the staged equalizer plugin export'
require_text tools/source-archive.sh 'check_no_ffmpeg' \
	'checks player and SDK linkage in the offline archive'
require_text tools/source-archive.sh 'Input/ffaudio/policy.c' \
	'requires ffaudio sources in the archive'
require_text tools/source-archive.sh 'staged xmms-classic --version' \
	'checks the staged player smoke test'
require_text tools/source-archive.sh 'staged xmms-config --version' \
	'checks the staged helper smoke test'
require_text tools/source-archive.sh 'meson_options.txt' \
	'verifies required archive build inputs'
require_text tools/source-archive.sh 'tools/meson-test-selection.sh' \
	'verifies the archive includes the full verification selector'
require_text tools/source-archive.sh 'PR packaging checks only' \
	'keeps PR archive verification free of player tests'
require_text tools/source-archive.sh 'GIT_CEILING_DIRECTORIES' \
	'blocks Git discovery during archive verification'
require_text tools/source-archive.sh 'rm -rf build' \
	'checks build directory cleanup'
require_text tools/source-archive.sh 'hash_manifest' \
	'checks source content integrity'
require_text tools/source-archive.sh '.git' \
	'rejects Git metadata in archives'
require_text tools/source-archive.sh 'sha256sum' \
	'reports archive and binary checksums'
require_text tools/source-archive.sh 'phase_begin' \
	'reports extraction, setup, build, tests and install phases'
require_text tools/source-archive.sh 'preserve_verify_logs' \
	'preserves verification logs before workspace cleanup'
require_text tools/source-archive.sh 'tools/test-report.py' \
	'reports archive test failures with the shared result reporter'
require_text tools/source-archive.sh 'logs preserved in' \
	'prints the preserved evidence location'
require_text tools/source-archive.sh 'meson-logs-final' \
	'stages meson-logs before the cleanup phase deletes the build tree'
require_text tools/source-archive.sh 'provision-pytest-env.sh' \
	'provisions the locked pytest environment for full archive verification'
require_text tools/source-archive.sh 'XMMS_PYTEST_VENV_DIR="$verify_tmp/venv"' \
	'places the archive pytest environment outside the extracted source'
require_text tools/source-archive.sh 'export XMMS_PYTEST_VENV_DIR' \
	'exports the archive pytest environment to the extracted test selection'
require_text .github/workflows/nightly.yml 'tools/ci-provision-pytest.sh' \
	'provisions the locked pytest environment before the nightly test suite'
require_text .github/workflows/nightly.yml 'uv-cache' \
	'caches the uv wheel cache for offline warm runs'
require_text .github/workflows/release-gates.yml 'tools/ci-provision-pytest.sh' \
	'provisions the locked pytest environment before archive verification'
require_text .github/workflows/release-gates.yml 'tools/source-archive.sh' \
	'runs offline archive verification in release gates'
require_text .github/workflows/release-gates.yml 'gates (noble pinned image)' \
	'keeps the required summary check name'
require_absent_text .github/workflows/release-gates.yml 'make distcheck' \
	'removes the Xvfb distcheck path from release gates'
require_text docs/releases.md 'just dist' 'documents just dist in the release process'
require_text docs/dev-profiles.md 'just dist' 'documents just dist'
require_text docs/architecture/build-and-test.md 'just dist' \
	'documents just dist in the build guide'
require_text tests/meson.build "'test-source-archive'" \
	'registers the archive contract test with Meson'
require_text tests/meson.build 'test-source-archive.sh' \
	'runs the archive contract test from Meson'
require_text tests/expected-inventory.json '"test-source-archive"' \
	'records the archive contract test in the expected inventory'

if ! command -v tar >/dev/null 2>&1 ||
	! command -v gzip >/dev/null 2>&1 ||
	! command -v meson >/dev/null 2>&1 ||
	! command -v ninja >/dev/null 2>&1 ||
	! command -v python3 >/dev/null 2>&1; then
	ok "source archive verification passes a clean fixture with a Python import (skipped: host tools not available)"
	ok "full archive verification rejects a failing drag test (skipped: host tools not available)"
	ok "source archive verification accepts the PR selection (skipped: host tools not available)"
	ok "PR archive rejects a missing installed resource (skipped: host tools not available)"
	ok "PR archive rejects a wrong staged player version (skipped: host tools not available)"
	ok "PR archive rejects a wrong staged helper version (skipped: host tools not available)"
	ok "source archive reports offline setup failures in the setup phase (skipped: host tools not available)"
	ok "source archive reports compile failures in the build phase (skipped: host tools not available)"
	ok "source archive verification runs without Git (skipped: host tools not available)"
	ok "source archive verification rejects changed source contents (skipped: host tools not available)"
	ok "source archive verification rejects Git metadata (skipped: host tools not available)"
	ok "source archive verification rejects an incomplete archive (skipped: host tools not available)"
	ok "source archive verification rejects missing ffaudio sources (skipped: host tools not available)"
	ok "source archive verification rejects a missing verification tool (skipped: host tools not available)"
	ok "source archive verification rejects leftover build files (skipped: host tools not available)"
	exit "$failures"
fi

dir=$(mktemp -d "${TMPDIR:-/tmp}/xmms-source-archive-test.XXXXXX")
trap 'rm -rf "$dir"' EXIT HUP INT TERM
XMMS_ARCHIVE_LOG_DIR=$dir/archive-logs
export XMMS_ARCHIVE_LOG_DIR

write_fixture()
{
	root=$1
	mkdir -p "$root/tests" "$root/tools" "$root/xmms" "$root/wmxmms" \
		"$root/prefs" "$root/vis" "$root/libxmms" \
		"$root/Input/ffmpeg" "$root/Input/ffaudio" "$root/docs"
	mkdir -p "$root/fixture-install/usr/bin" \
		"$root/fixture-install/usr/include/xmms" \
		"$root/fixture-install/usr/lib/pkgconfig" \
		"$root/fixture-install/usr/lib/xmms/Output" \
		"$root/fixture-install/usr/lib/xmms/Input" \
		"$root/fixture-install/usr/lib/xmms/Effect" \
		"$root/fixture-install/usr/lib/xmms/General" \
		"$root/fixture-install/usr/lib/xmms/Visualization" \
		"$root/fixture-install/usr/share/aclocal" \
		"$root/fixture-install/usr/share/man/man1" \
		"$root/fixture-install/usr/share/xmms/coverviewerxp" \
		"$root/fixture-install/usr/share/locale/fi/LC_MESSAGES"
	printf '0.1.0\n' > "$root/VERSION"
	cat > "$root/meson_options.txt" <<'EOF'
option('gtk-mcp', type: 'feature', value: 'auto')
option('ffaudio', type: 'feature', value: 'enabled')
EOF
	printf '# fixture input build\n' > "$root/Input/meson.build"
	printf '/* fixture ffaudio policy */\n' > "$root/Input/ffaudio/policy.c"
	printf '/* fixture ffmpeg decoder */\n' > "$root/Input/ffmpeg/decoder.c"
	printf '{}\n' > "$root/tests/expected-inventory.json"
	printf '# fixture migration\n' > "$root/docs/ffaudio-migration.md"
	printf '# fixture format matrix\n' > "$root/docs/ffaudio-formats.md"
	printf '# fixture testing\n' > "$root/docs/TESTING.md"
	# Plain python3 keeps bytecode writes inside the extracted tree observable;
	# the locked uv environment lives outside it.
	cat > "$root/meson.build" <<'EOF'
project(
  'xmms-classic',
  'c',
  version: run_command('cat', 'VERSION', check: true).stdout().strip(),
)
subdir('xmms')
subdir('wmxmms')
subdir('prefs')
subdir('vis')
subdir('libxmms')
test('fixture-python-import', find_program('python3'),
  args: [files('tests/import_fixture.py')], suite: 'audio-fast')
install_subdir('fixture-install', install_dir: '/', strip_directory: true)
EOF
	cat > "$root/Justfile" <<'EOF'
fixture:
    @true
EOF
	cat > "$root/tools/run-c-lint.sh" <<'EOF'
#!/bin/sh
exit 0
EOF
	cat > "$root/tools/source-archive.sh" <<'EOF'
#!/bin/sh
exit 0
EOF
	: > "$root/tools/check-cppcheck-suppressions.py"
	: > "$root/tools/cppcheck-suppressions.txt"
	cp "$tools/meson-test-selection.sh" "$root/tools/meson-test-selection.sh"
	cp "$tools/ensure-test-artifacts.sh" "$root/tools/ensure-test-artifacts.sh"
	cp "$tools/test-selection-targets.py" "$root/tools/test-selection-targets.py"
	cp "$tools/test-report.py" "$root/tools/test-report.py"
	# The locked pytest environment files ship in real archives and full
	# verification provisions from them offline (xmms-classic-tzkp.3.3).
	cp "$srcdir/pyproject.toml" "$root/pyproject.toml"
	cp "$srcdir/uv.lock" "$root/uv.lock"
	cp "$tools/provision-pytest-env.sh" "$root/tools/provision-pytest-env.sh"
	mkdir -p "$root/tests/pytest"
	cp "$srcdir/tests/pytest/tap_runner.py" "$root/tests/pytest/tap_runner.py"
	printf 'VALUE = 42\n' > "$root/tools/fixture_module.py"
	cat > "$root/tests/import_fixture.py" <<'EOF'
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import fixture_module
assert fixture_module.VALUE == 42
EOF
	chmod +x "$root/tools/run-c-lint.sh" "$root/tools/source-archive.sh" \
		"$root/tools/meson-test-selection.sh" \
		"$root/tools/ensure-test-artifacts.sh" \
		"$root/tools/test-report.py"
	printf 'int main(void) { return 0; }\n' > "$root/xmms/player.c"
	printf 'int main(void) { return 0; }\n' > "$root/wmxmms/wmxmms.c"
	printf 'int main(void) { return 0; }\n' > "$root/prefs/prefs.c"
	printf 'int main(void) { return 0; }\n' > "$root/vis/vis.c"
	printf 'int fixture_lib(void) { return 0; }\n' > "$root/libxmms/lib.c"
	printf "executable('xmms-classic', 'player.c')\n" > "$root/xmms/meson.build"
	printf "executable('wmxmms', 'wmxmms.c')\n" > "$root/wmxmms/meson.build"
	printf "executable('xmms-prefs', 'prefs.c')\n" > "$root/prefs/meson.build"
	printf "executable('xmms-vis', 'vis.c')\n" > "$root/vis/meson.build"
	cat > "$root/libxmms/meson.build" <<'EOF'
shared_library('xmms', 'lib.c', version: '1.3.1', soversion: '1')
EOF
	cat > "$root/player-fixture.c" <<'EOF'
#include <stdio.h>
int main(void) { puts("xmms-classic 0.1.0"); return 0; }
EOF
	cc -o "$root/fixture-install/usr/bin/xmms-classic" "$root/player-fixture.c"
	printf '#!/bin/sh\necho "0.1.0"\n' > "$root/fixture-install/usr/bin/xmms-config"
	chmod +x "$root/fixture-install/usr/bin/xmms-config"
	for name in wmxmms xmms-prefs xmms-vis; do
		printf '#!/bin/sh\nexit 0\n' > "$root/fixture-install/usr/bin/$name"
		chmod +x "$root/fixture-install/usr/bin/$name"
	done
	cat > "$root/drag-failure.sh" <<'EOF'
#!/bin/sh
echo 'not ok - first drag assertion failed'
echo 'drag diagnostic marker: stationary-press' >&2
exit 1
EOF
	chmod +x "$root/drag-failure.sh"
	printf 'int get_iplugin_eq_db_v1(void);\n' \
		> "$root/fixture-install/usr/include/xmms/plugin.h"
	printf 'header\n' > "$root/fixture-install/usr/include/xmms/xmmsctrl.h"
	cc -shared -fPIC -Wl,-soname,libxmms.so.1 \
		-o "$root/fixture-install/usr/lib/libxmms.so.1.3.1" \
		"$root/libxmms/lib.c"
	ln -s libxmms.so.1.3.1 "$root/fixture-install/usr/lib/libxmms.so.1"
	printf 'Name: xmms-classic\n' > "$root/fixture-install/usr/lib/pkgconfig/xmms-classic.pc"
	printf 'm4\n' > "$root/fixture-install/usr/share/aclocal/xmms.m4"
	printf 'man\n' > "$root/fixture-install/usr/share/man/man1/xmms-classic.1"
	printf 'man\n' > "$root/fixture-install/usr/share/man/man1/wmxmms.1"
	for plugin in Output/libdisk_writer.so Input/libtonegen.so \
		Effect/libecho.so General/libcoverviewerxp.so Visualization/libsanalyzer.so; do
		printf 'plugin\n' > "$root/fixture-install/usr/lib/xmms/$plugin"
	done
	printf 'cover\n' > "$root/fixture-install/usr/share/xmms/coverviewerxp/empty_cover.jpg"
	printf 'catalog\n' > "$root/fixture-install/usr/share/locale/fi/LC_MESSAGES/xmms.mo"
}

archive_fixture()
{
	root=$1
	archive=$2
	tar -C "$(dirname "$root")" -czf "$archive" "$(basename "$root")"
}

good=$dir/good
write_fixture "$good/xmms-0.1.0"
good_archive=$dir/good.tar.gz
archive_fixture "$good/xmms-0.1.0" "$good_archive"

rc=0
out=$(sh "$tools/source-archive.sh" verify "$good_archive" 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'configured xmms-0.1.0 offline' &&
	printf '%s\n' "$out" | grep -q 'required tests passed' &&
	printf '%s\n' "$out" | grep -q 'required tests passed (full selection)' &&
	printf '%s\n' "$out" | grep -q 'xmms-classic sha256' &&
	printf '%s\n' "$out" | grep -q 'staged install verified' &&
	printf '%s\n' "$out" | grep -q 'phase=extraction status=done' &&
	printf '%s\n' "$out" | grep -q 'phase=setup status=done' &&
	printf '%s\n' "$out" | grep -q 'phase=build status=done' &&
	printf '%s\n' "$out" | grep -q 'phase=install status=done' &&
	printf '%s\n' "$out" | grep -q 'logs preserved in' &&
	printf '%s\n' "$out" | grep -q 'build cleanup restored source integrity' &&
	printf '%s\n' "$out" | grep -q 'archive good.tar.gz sha256' &&
	printf '%s\n' "$out" | grep -q 'verify OK (xmms-0.1.0)'; then
	ok "source archive verification passes a clean fixture with a Python import"
else
	not_ok "source archive verification passes a clean fixture with a Python import (rc $rc)"
	printf '%s\n' "$out" >&2
fi

preserved_testlog=$(find "$dir/archive-logs" -path '*/meson-logs/testlog.json' -print | head -n 1)
if [ -n "$preserved_testlog" ] && python3 -c '
import json, sys
with open(sys.argv[1]) as handle:
	json.load(handle)
' "$preserved_testlog" 2>/dev/null &&
	grep -Fq 'fixture-python-import' "$preserved_testlog"; then
	ok 'successful archive verification preserves meson-logs/testlog.json'
else
	not_ok 'successful archive verification preserves meson-logs/testlog.json'
	printf 'preserved testlog: %s\n' "${preserved_testlog:-missing}" >&2
fi

# An unrelated drag assertion must not abort PR archive validation, and it
# must still fail the full extracted-source check with its diagnostics.
rm -rf "$dir/archive-logs"
printf "test('test-first-drag-e2e', find_program('drag-failure.sh'))\n" \
	>> "$good/xmms-0.1.0/meson.build"
archive_fixture "$good/xmms-0.1.0" "$dir/pr.tar.gz"
rc=0
out=$(sh "$tools/source-archive.sh" verify "$dir/pr.tar.gz" 2>&1) || rc=$?
preserved_check=$(find "$dir/archive-logs" -name check.log | head -n 1)
preserved_report=$(find "$dir/archive-logs" -name report.txt | head -n 1)
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'required tests failed' &&
	printf '%s\n' "$out" | grep -q 'FAILURE: phase=tests' &&
	printf '%s\n' "$out" | grep -q 'logs preserved in' &&
	printf '%s\n' "$out" | grep -Fq 'not ok - first drag assertion failed' &&
	printf '%s\n' "$out" | grep -Fq 'drag diagnostic marker: stationary-press' &&
	printf '%s\n' "$out" | grep -q 'kind: assertion' &&
	printf '%s\n' "$out" | grep -q 'reproduction: XMMS_ARCHIVE_TEST_SELECTION=full just dist' &&
	printf '%s\n' "$out" | grep -q 'profile: debugoptimized' &&
	printf '%s\n' "$out" | grep -q 'isolated-run:' &&
	[ -n "$preserved_check" ] &&
	grep -Fq 'not ok - first drag assertion failed' "$preserved_check" &&
	[ -n "$preserved_report" ] &&
	grep -Fq 'kind: assertion' "$preserved_report"; then
	ok 'full archive verification rejects a failing drag test with preserved diagnostics'
else
	not_ok 'full archive verification rejects a failing drag test with preserved diagnostics'
	printf '%s\n' "$out" >&2
fi
rm -rf "$dir/archive-logs"

rc=0
out=$(XMMS_ARCHIVE_TEST_SELECTION=pr \
	sh "$tools/source-archive.sh" verify "$dir/pr.tar.gz" 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'staged install verified' &&
	printf '%s\n' "$out" | grep -q 'build cleanup restored source integrity' &&
	! printf '%s\n' "$out" | grep -q 'required tests failed'; then
	ok "source archive verification accepts the PR selection despite a drag failure"
else
	not_ok "source archive verification accepts the PR selection despite a drag failure (rc $rc)"
	printf '%s\n' "$out" >&2
fi

nogit=$dir/nogit
mkdir -p "$nogit"
cat > "$nogit/git" <<'EOF'
#!/bin/sh
echo "source-archive test: unexpected Git invocation" >&2
exit 127
EOF
chmod +x "$nogit/git"
rc=0
out=$(PATH="$nogit:$PATH" XMMS_ARCHIVE_TEST_SELECTION=pr \
	sh "$tools/source-archive.sh" verify "$good_archive" 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'staged install verified'; then
	ok 'source archive verification runs without Git'
else
	not_ok "source archive verification runs without Git (rc $rc)"
	printf '%s\n' "$out" >&2
fi

bad_player=$dir/bad-player
write_fixture "$bad_player/xmms-0.1.0"
printf '#!/bin/sh\necho "xmms-classic 9.9.9"\n' \
	> "$bad_player/xmms-0.1.0/fixture-install/usr/bin/xmms-classic"
archive_fixture "$bad_player/xmms-0.1.0" "$dir/bad-player.tar.gz"
rc=0
out=$(XMMS_ARCHIVE_TEST_SELECTION=pr \
	sh "$tools/source-archive.sh" verify "$dir/bad-player.tar.gz" 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'staged xmms-classic reported' &&
	printf '%s\n' "$out" | grep -q 'FAILURE: phase=install' &&
	printf '%s\n' "$out" | grep -q 'logs preserved in'; then
	ok 'PR archive rejects a wrong staged player version during install'
else
	not_ok "PR archive rejects a wrong staged player version (rc $rc)"
	printf '%s\n' "$out" >&2
fi

bad_config=$dir/bad-config
write_fixture "$bad_config/xmms-0.1.0"
printf '#!/bin/sh\necho "9.9.9"\n' \
	> "$bad_config/xmms-0.1.0/fixture-install/usr/bin/xmms-config"
archive_fixture "$bad_config/xmms-0.1.0" "$dir/bad-config.tar.gz"
rc=0
out=$(XMMS_ARCHIVE_TEST_SELECTION=pr \
	sh "$tools/source-archive.sh" verify "$dir/bad-config.tar.gz" 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'staged xmms-config reported'; then
	ok 'PR archive rejects a wrong staged helper version'
else
	not_ok "PR archive rejects a wrong staged helper version (rc $rc)"
	printf '%s\n' "$out" >&2
fi

bad_setup=$dir/bad-setup
write_fixture "$bad_setup/xmms-0.1.0"
printf "run_command('false', check: true)\n" \
	>> "$bad_setup/xmms-0.1.0/meson.build"
archive_fixture "$bad_setup/xmms-0.1.0" "$dir/bad-setup.tar.gz"
rc=0
out=$(XMMS_ARCHIVE_TEST_SELECTION=pr XMMS_ARCHIVE_LOG_DIR="$dir/setup-logs" \
	sh "$tools/source-archive.sh" verify "$dir/bad-setup.tar.gz" 2>&1) || rc=$?
preserved_configure=$(find "$dir/setup-logs" -name configure.log | head -n 1)
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'offline Meson setup failed' &&
	printf '%s\n' "$out" | grep -q 'FAILURE: phase=setup' &&
	printf '%s\n' "$out" | grep -q 'logs preserved in' &&
	[ -n "$preserved_configure" ]; then
	ok 'source archive reports offline setup failures in the setup phase'
else
	not_ok "source archive reports offline setup failures in the setup phase (rc $rc)"
	printf '%s\n' "$out" >&2
fi

bad_build=$dir/bad-build
write_fixture "$bad_build/xmms-0.1.0"
printf 'this is not valid C\n' > "$bad_build/xmms-0.1.0/xmms/player.c"
archive_fixture "$bad_build/xmms-0.1.0" "$dir/bad-build.tar.gz"
rc=0
out=$(XMMS_ARCHIVE_TEST_SELECTION=pr XMMS_ARCHIVE_LOG_DIR="$dir/build-logs" \
	sh "$tools/source-archive.sh" verify "$dir/bad-build.tar.gz" 2>&1) || rc=$?
preserved_build=$(find "$dir/build-logs" -name build.log | head -n 1)
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'build failed' &&
	printf '%s\n' "$out" | grep -q 'FAILURE: phase=build' &&
	printf '%s\n' "$out" | grep -q 'logs preserved in' &&
	[ -n "$preserved_build" ] &&
	grep -qi 'error' "$preserved_build"; then
	ok 'source archive reports compile failures in the build phase'
else
	not_ok "source archive reports compile failures in the build phase (rc $rc)"
	printf '%s\n' "$out" >&2
fi

tampered=$dir/tampered
write_fixture "$tampered/xmms-0.1.0"
printf "run_command('sh', '-c', 'echo //tampered >> xmms/player.c', check: true)\n" \
	>> "$tampered/xmms-0.1.0/meson.build"
archive_fixture "$tampered/xmms-0.1.0" "$dir/tampered.tar.gz"
rc=0
out=$(XMMS_ARCHIVE_TEST_SELECTION=pr \
	sh "$tools/source-archive.sh" verify "$dir/tampered.tar.gz" 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'source files changed during archive verification'; then
	ok 'source archive verification rejects changed source contents'
else
	not_ok "source archive verification rejects changed source contents (rc $rc)"
	printf '%s\n' "$out" >&2
fi

rm "$good/xmms-0.1.0/fixture-install/usr/share/xmms/coverviewerxp/empty_cover.jpg"
archive_fixture "$good/xmms-0.1.0" "$dir/missing-cover.tar.gz"
rc=0
out=$(XMMS_ARCHIVE_TEST_SELECTION=pr \
	sh "$tools/source-archive.sh" verify "$dir/missing-cover.tar.gz" 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'staged install is missing .*empty_cover.jpg'; then
	ok 'PR archive rejects a missing installed resource'
else
	not_ok 'PR archive rejects a missing installed resource'
fi

git_tree=$dir/git
write_fixture "$git_tree/xmms-0.1.0"
mkdir -p "$git_tree/xmms-0.1.0/.git"
printf 'ref: refs/heads/main\n' > "$git_tree/xmms-0.1.0/.git/HEAD"
git_archive=$dir/git.tar.gz
archive_fixture "$git_tree/xmms-0.1.0" "$git_archive"
rc=0
out=$(sh "$tools/source-archive.sh" verify "$git_archive" 2>&1) || rc=$?
if [ "$rc" -ne 0 ] && printf '%s\n' "$out" | grep -q '.git metadata'; then
	ok "source archive verification rejects Git metadata"
else
	not_ok "source archive verification rejects Git metadata (rc $rc)"
	printf '%s\n' "$out" >&2
fi

incomplete=$dir/incomplete
write_fixture "$incomplete/xmms-0.1.0"
rm "$incomplete/xmms-0.1.0/meson.build"
incomplete_archive=$dir/incomplete.tar.gz
archive_fixture "$incomplete/xmms-0.1.0" "$incomplete_archive"
rc=0
out=$(sh "$tools/source-archive.sh" verify "$incomplete_archive" 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'missing meson.build' &&
	printf '%s\n' "$out" | grep -q 'FAILURE: phase=extraction' &&
	printf '%s\n' "$out" | grep -q 'logs preserved in'; then
	ok "source archive verification rejects an incomplete archive in the extraction phase"
else
	not_ok "source archive verification rejects an incomplete archive (rc $rc)"
	printf '%s\n' "$out" >&2
fi

missing_ffaudio=$dir/missing-ffaudio
write_fixture "$missing_ffaudio/xmms-0.1.0"
rm "$missing_ffaudio/xmms-0.1.0/Input/ffaudio/policy.c"
missing_ffaudio_archive=$dir/missing-ffaudio.tar.gz
archive_fixture "$missing_ffaudio/xmms-0.1.0" "$missing_ffaudio_archive"
rc=0
out=$(sh "$tools/source-archive.sh" verify "$missing_ffaudio_archive" 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'missing Input/ffaudio/policy.c' &&
	printf '%s\n' "$out" | grep -q 'FAILURE: phase=extraction'; then
	ok "source archive verification rejects missing ffaudio sources"
else
	not_ok "source archive verification rejects missing ffaudio sources (rc $rc)"
	printf '%s\n' "$out" >&2
fi

missing_tool=$dir/missing-tool
write_fixture "$missing_tool/xmms-0.1.0"
rm "$missing_tool/xmms-0.1.0/tools/meson-test-selection.sh"
missing_tool_archive=$dir/missing-tool.tar.gz
archive_fixture "$missing_tool/xmms-0.1.0" "$missing_tool_archive"
rc=0
out=$(sh "$tools/source-archive.sh" verify "$missing_tool_archive" 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'missing tools/meson-test-selection.sh'; then
	ok 'source archive verification rejects a missing verification tool'
else
	not_ok "source archive verification rejects a missing verification tool (rc $rc)"
	printf '%s\n' "$out" >&2
fi

leftover=$dir/leftover
write_fixture "$leftover/xmms-0.1.0"
printf "run_command('touch', 'generated-build-file', check: true)\n" \
	>> "$leftover/xmms-0.1.0/meson.build"
leftover_archive=$dir/leftover.tar.gz
archive_fixture "$leftover/xmms-0.1.0" "$leftover_archive"
rc=0
out=$(sh "$tools/source-archive.sh" verify "$leftover_archive" 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'build cleanup changed the extracted source file set'; then
	ok "source archive verification rejects leftover build files"
else
	not_ok "source archive verification rejects leftover build files (rc $rc)"
	printf '%s\n' "$out" >&2
fi

if test "$failures" -ne 0; then
	echo "$failures source archive checks failed" >&2
	exit 1
fi
