#!/bin/sh
# Contract tests for source archive creation and offline verification
# (xmms-classic-9bj.8.2). Static wiring checks always run. Dynamic checks
# use small fixture archives and report a skip only when git is unavailable.
set -eu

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
	Makefile.am \
	Makefile.in \
	docs/releases.md \
	docs/dev-profiles.md \
	docs/architecture/build-and-test.md \
	po/Makefile.in.in \
	tools/source-archive.sh \
	tests/test-source-archive.sh \
	.github/workflows/release-gates.yml; do
	require_file "$file"
done

require_text Justfile 'dist *args:' 'exposes just dist'
require_text Justfile 'tools/source-archive.sh' 'routes just dist through the archive helper'
require_text Makefile.am 'tools/source-archive.sh' 'distributes the archive helper'
require_text Makefile.am 'tests/test-source-archive.sh' \
	'distributes the archive contract test'
require_text Makefile.am 'SOURCE_DATE_EPOCH' 'supports SOURCE_DATE_EPOCH in archive rules'
require_text Makefile.am 'TAR_OPTIONS' 'passes deterministic tar options'
require_text Makefile.am 'GZIP_ENV' 'uses deterministic gzip settings'
require_text Makefile.am 'dist-verify:' 'exposes the offline archive verification target'
require_text Makefile.in 'tools/source-archive.sh' \
	'ships the archive helper in the distribution list'
require_text Makefile.in 'tests/test-source-archive.sh' \
	'ships the archive contract test in the distribution list'
require_text Makefile.in 'SOURCE_DATE_EPOCH' \
	'ships SOURCE_DATE_EPOCH support in the generated Makefile'
require_text Makefile.in 'dist-verify:' \
	'ships the offline archive verification target'
require_text tools/source-archive.sh 'SOURCE_DATE_EPOCH' \
	'supports SOURCE_DATE_EPOCH in the helper'
require_text po/Makefile.in.in 'SOURCE_DATE_EPOCH' \
	'pins gettext template dates to SOURCE_DATE_EPOCH'
require_text po/Makefile.in.in 'POT-Creation-Date' \
	'normalizes the gettext template creation date'
require_text tools/source-archive.sh 'make check' \
	'runs required tests from the extracted archive'
require_text tools/source-archive.sh 'make install DESTDIR=' \
	'verifies a staged install'
require_text tools/source-archive.sh 'make uninstall DESTDIR=' \
	'checks staged install cleanup'
require_text tools/source-archive.sh 'make distclean' \
	'checks extraction cleanup'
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
require_text tests/Makefile 'test-source-archive:' \
	'registers the archive contract test with Autotools'
require_text tests/Makefile 'test-source-archive' \
	'lists the archive contract test in the Autotools inventory'
require_text tests/meson.build "'test-source-archive'" \
	'registers the archive contract test with Meson'
require_text tests/meson.build 'test-source-archive.sh' \
	'runs the archive contract test from Meson'
require_text tests/expected-inventory.json '"test-source-archive"' \
	'records the archive contract test in the expected inventory'

if ! command -v tar >/dev/null 2>&1 ||
	! command -v gzip >/dev/null 2>&1 ||
	! command -v make >/dev/null 2>&1; then
	ok "source archive verification passes a clean fixture (skipped: host tools not available)"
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
	mkdir -p "$root/tests" "$root/tools"
	printf '0.1.0\n' > "$root/VERSION"
	printf 'Project fixture.\n' > "$root/Makefile.am"
	printf 'prefix = @prefix@\n' > "$root/Makefile.in"
	printf "%s\n" "project('xmms-classic', 'c')" > "$root/meson.build"
	printf 'fixture:\n    @true\n' > "$root/Justfile"
	printf 'check:\n\t@true\n' > "$root/tests/Makefile"
	printf '#!/bin/sh\nexit 0\n' > "$root/tools/run-c-lint.sh"
	chmod +x "$root/tools/run-c-lint.sh"
	cat > "$root/configure" <<'EOF'
#!/bin/sh
set -eu
prefix=/usr/local
for arg in "$@"; do
	case $arg in
		--prefix=*) prefix=${arg#--prefix=} ;;
	esac
done
cat > Makefile <<MAKE
prefix = $prefix
all:
	mkdir -p xmms/.libs wmxmms/.libs prefs/.libs vis/.libs libxmms/.libs
	printf 'player\n' > xmms/.libs/xmms-classic
	printf 'dock\n' > wmxmms/.libs/wmxmms
	printf 'prefs\n' > prefs/.libs/xmms-prefs
	printf 'vis\n' > vis/.libs/xmms-vis
	printf 'lib\n' > libxmms/.libs/libxmms.so.1.3.1
	touch generated-build-file
check:
	test -f generated-build-file
install: all
	install -d "\$(DESTDIR)\$(prefix)/bin" "\$(DESTDIR)\$(prefix)/include/xmms" \\
		"\$(DESTDIR)\$(prefix)/lib/pkgconfig" "\$(DESTDIR)\$(prefix)/share/aclocal" \\
		"\$(DESTDIR)\$(prefix)/share/man/man1" "\$(DESTDIR)\$(prefix)/share/locale/fi/LC_MESSAGES" \\
		"\$(DESTDIR)\$(prefix)/share/xmms/coverviewerxp" \\
		"\$(DESTDIR)\$(prefix)/lib/xmms/Output" "\$(DESTDIR)\$(prefix)/lib/xmms/Input" \\
		"\$(DESTDIR)\$(prefix)/lib/xmms/Effect" "\$(DESTDIR)\$(prefix)/lib/xmms/General" \\
		"\$(DESTDIR)\$(prefix)/lib/xmms/Visualization"
	printf '#!/bin/sh\necho "xmms-classic 0.1.0"\n' > "\$(DESTDIR)\$(prefix)/bin/xmms-classic"
	chmod +x "\$(DESTDIR)\$(prefix)/bin/xmms-classic"
	for name in xmms-config wmxmms xmms-prefs xmms-vis; do \\
		printf '#!/bin/sh\nexit 0\n' > "\$(DESTDIR)\$(prefix)/bin/\$\$name"; \\
		chmod +x "\$(DESTDIR)\$(prefix)/bin/\$\$name"; \\
	done
	printf 'header\n' > "\$(DESTDIR)\$(prefix)/include/xmms/plugin.h"
	printf 'header\n' > "\$(DESTDIR)\$(prefix)/include/xmms/xmmsctrl.h"
	printf 'lib\n' > "\$(DESTDIR)\$(prefix)/lib/libxmms.so.1.3.1"
	ln -s libxmms.so.1.3.1 "\$(DESTDIR)\$(prefix)/lib/libxmms.so.1"
	printf 'Name: xmms-classic\n' > "\$(DESTDIR)\$(prefix)/lib/pkgconfig/xmms-classic.pc"
	printf 'm4\n' > "\$(DESTDIR)\$(prefix)/share/aclocal/xmms.m4"
	printf 'man\n' > "\$(DESTDIR)\$(prefix)/share/man/man1/xmms-classic.1"
	printf 'man\n' > "\$(DESTDIR)\$(prefix)/share/man/man1/wmxmms.1"
	for plugin in Output/libdisk_writer.so Input/libtonegen.so \\
		Effect/libecho.so General/libcoverviewerxp.so Visualization/libsanalyzer.so; do \\
		printf 'plugin\n' > "\$(DESTDIR)\$(prefix)/lib/xmms/\$\$plugin"; \\
	done
	printf 'cover\n' > "\$(DESTDIR)\$(prefix)/share/xmms/coverviewerxp/empty_cover.jpg"
	printf 'catalog\n' > "\$(DESTDIR)\$(prefix)/share/locale/fi/LC_MESSAGES/xmms.mo"
uninstall:
	rm -rf "\$(DESTDIR)\$(prefix)"
distclean:
	rm -f Makefile generated-build-file
	rm -rf xmms wmxmms prefs vis libxmms
MAKE
EOF
	chmod +x "$root/configure"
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
	printf '%s\n' "$out" | grep -q 'xmms-classic sha256' &&
	printf '%s\n' "$out" | grep -q 'staged install verified' &&
	printf '%s\n' "$out" | grep -q 'uninstall cleaned the stage' &&
	printf '%s\n' "$out" | grep -q 'distclean restored source integrity' &&
	printf '%s\n' "$out" | grep -q 'archive good.tar.gz sha256' &&
	printf '%s\n' "$out" | grep -q 'verify OK (xmms-0.1.0)'; then
	ok "source archive verification passes a clean fixture"
else
	not_ok "source archive verification passes a clean fixture (rc $rc)"
	printf '%s\n' "$out" >&2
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
rm "$incomplete/xmms-0.1.0/configure"
incomplete_archive=$dir/incomplete.tar.gz
archive_fixture "$incomplete/xmms-0.1.0" "$incomplete_archive"
rc=0
out=$(sh "$tools/source-archive.sh" verify "$incomplete_archive" 2>&1) || rc=$?
if [ "$rc" -ne 0 ] && printf '%s\n' "$out" | grep -q 'missing configure'; then
	ok "source archive verification rejects an incomplete archive"
else
	not_ok "source archive verification rejects an incomplete archive (rc $rc)"
	printf '%s\n' "$out" >&2
fi

leftover=$dir/leftover
write_fixture "$leftover/xmms-0.1.0"
sed 's/rm -f Makefile generated-build-file/rm -f Makefile/' \
	"$leftover/xmms-0.1.0/configure" > "$leftover/xmms-0.1.0/configure.new"
mv "$leftover/xmms-0.1.0/configure.new" "$leftover/xmms-0.1.0/configure"
chmod +x "$leftover/xmms-0.1.0/configure"
leftover_archive=$dir/leftover.tar.gz
archive_fixture "$leftover/xmms-0.1.0" "$leftover_archive"
rc=0
out=$(sh "$tools/source-archive.sh" verify "$leftover_archive" 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'distclean changed the extracted source file set'; then
	ok "source archive verification rejects leftover build files"
else
	not_ok "source archive verification rejects leftover build files (rc $rc)"
	printf '%s\n' "$out" >&2
fi

if test "$failures" -ne 0; then
	echo "$failures source archive checks failed" >&2
	exit 1
fi
