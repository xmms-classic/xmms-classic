#!/bin/sh
# Contract tests for source archive creation and offline Meson verification
# (xmms-classic-9bj.8.2, migrated in xmms-classic-9bj.11.1). Static wiring
# checks always run. Dynamic checks use small fixture archives and report a
# skip only when the required host tools are unavailable.
set -eu

unset XMMS_ARCHIVE_TEST_SELECTION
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
require_text tools/source-archive.sh 'rm -rf build' \
	'checks build directory cleanup'
require_text tools/source-archive.sh 'hash_manifest' \
	'checks source content integrity'
require_text tools/source-archive.sh '.git' \
	'rejects Git metadata in archives'
require_text tools/source-archive.sh 'sha256sum' \
	'reports archive and binary checksums'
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
	! command -v ninja >/dev/null 2>&1; then
	ok "source archive verification passes a clean fixture (skipped: host tools not available)"
	ok "source archive verification accepts the PR selection (skipped: host tools not available)"
	ok "source archive verification rejects Git metadata (skipped: host tools not available)"
	ok "source archive verification rejects an incomplete archive (skipped: host tools not available)"
	ok "source archive verification rejects leftover build files (skipped: host tools not available)"
	exit "$failures"
fi

dir=$(mktemp -d "${TMPDIR:-/tmp}/xmms-source-archive-test.XXXXXX")
trap 'rm -rf "$dir"' EXIT HUP INT TERM

write_fixture()
{
	root=$1
	mkdir -p "$root/tests" "$root/tools" "$root/xmms" "$root/wmxmms" \
		"$root/prefs" "$root/vis" "$root/libxmms"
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
	printf "option('gtk-mcp', type: 'feature', value: 'auto')\n" > "$root/meson_options.txt"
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
test('fixture-test', find_program('true'), suite: 'audio-fast')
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
	chmod +x "$root/tools/run-c-lint.sh" "$root/tools/source-archive.sh" \
		"$root/tools/meson-test-selection.sh"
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
	cat > "$root/fixture-install/usr/bin/xmms-classic" <<'EOF'
#!/bin/sh
echo "xmms-classic 0.1.0"
EOF
	chmod +x "$root/fixture-install/usr/bin/xmms-classic"
	for name in xmms-config wmxmms xmms-prefs xmms-vis; do
		printf '#!/bin/sh\nexit 0\n' > "$root/fixture-install/usr/bin/$name"
		chmod +x "$root/fixture-install/usr/bin/$name"
	done
	printf 'header\n' > "$root/fixture-install/usr/include/xmms/plugin.h"
	printf 'header\n' > "$root/fixture-install/usr/include/xmms/xmmsctrl.h"
	printf 'lib\n' > "$root/fixture-install/usr/lib/libxmms.so.1.3.1"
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
	printf '%s\n' "$out" | grep -q 'build cleanup restored source integrity' &&
	printf '%s\n' "$out" | grep -q 'archive good.tar.gz sha256' &&
	printf '%s\n' "$out" | grep -q 'verify OK (xmms-0.1.0)'; then
	ok "source archive verification passes a clean fixture"
else
	not_ok "source archive verification passes a clean fixture (rc $rc)"
	printf '%s\n' "$out" >&2
fi

# An unrelated player failure must not mask the staged install checks.
printf "test('player-failure', find_program('false'))\n" >> "$good/xmms-0.1.0/meson.build"
archive_fixture "$good/xmms-0.1.0" "$dir/pr.tar.gz"
rc=0
out=$(sh "$tools/source-archive.sh" verify "$dir/pr.tar.gz" 2>&1) || rc=$?
if [ "$rc" -ne 0 ] && printf '%s\n' "$out" | grep -q 'required tests failed'; then
	ok 'full archive verification rejects a failing player test'
else
	not_ok 'full archive verification rejects a failing player test'
fi

rc=0
out=$(XMMS_ARCHIVE_TEST_SELECTION=pr \
	sh "$tools/source-archive.sh" verify "$dir/pr.tar.gz" 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'staged install verified' &&
	printf '%s\n' "$out" | grep -q 'build cleanup restored source integrity'; then
	ok "source archive verification accepts the PR selection"
else
	not_ok "source archive verification accepts the PR selection (rc $rc)"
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
if [ "$rc" -ne 0 ] && printf '%s\n' "$out" | grep -q 'missing meson.build'; then
	ok "source archive verification rejects an incomplete archive"
else
	not_ok "source archive verification rejects an incomplete archive (rc $rc)"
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
