#!/bin/sh
set -eu

repo_root=${1:-$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)}
checker="$repo_root/tools/check-release-version.sh"
extractor="$repo_root/tools/extract-release-notes.sh"
tmpdir=$(mktemp -d)
trap 'rm -rf "$tmpdir"' EXIT HUP INT TERM

fail()
{
	echo "not ok - $1" >&2
	exit 1
}

expect_failure()
{
	name=$1
	shift
	if "$@" >/dev/null 2>&1; then
		fail "$name"
	fi
	echo "ok - $name"
}

write_fixture()
{
	root=$1
	version=$2
	mkdir -p "$root"
	cat > "$root/configure.in" <<EOF
AC_INIT([xmms/main.c])
AM_INIT_AUTOMAKE([xmms], [$version])
EOF
	cat > "$root/configure" <<EOF
#!/bin/sh
 VERSION=$version
EOF
	cat > "$root/CHANGELOG.md" <<EOF
# Changelog

## [Unreleased]

## [$version] - 2026-07-26

### Added
- Release automation fixture.

## [1.2.11] - 2007-11-16

Historical entry.
EOF
}

fixture="$tmpdir/valid"
write_fixture "$fixture" 0.1.0

actual=$($checker 0.1.0 "$fixture")
[ "$actual" = 0.1.0 ] || fail "reports the validated version"
echo "ok - validates matching release metadata"

expect_failure "rejects a mismatched requested version" \
	"$checker" 0.1.1 "$fixture"
expect_failure "rejects a non-SemVer requested version" \
	"$checker" '0.1.0; echo unsafe' "$fixture"

stale="$tmpdir/stale-configure"
write_fixture "$stale" 0.1.0
sed 's/VERSION=0.1.0/VERSION=1.2.11/' "$stale/configure" > "$stale/configure.new"
mv "$stale/configure.new" "$stale/configure"
expect_failure "rejects a stale generated configure script" \
	"$checker" 0.1.0 "$stale"

missing="$tmpdir/missing-changelog"
write_fixture "$missing" 0.1.0
sed '/^## \[0.1.0\]/,/^## \[1.2.11\]/d' "$missing/CHANGELOG.md" > "$missing/CHANGELOG.new"
mv "$missing/CHANGELOG.new" "$missing/CHANGELOG.md"
expect_failure "requires a versioned changelog entry" \
	"$checker" 0.1.0 "$missing"

duplicate="$tmpdir/duplicate-changelog"
write_fixture "$duplicate" 0.1.0
cat >> "$duplicate/CHANGELOG.md" <<EOF

## [0.1.0] - 2026-07-27

Duplicate entry.
EOF
expect_failure "rejects duplicate changelog entries" \
	"$checker" 0.1.0 "$duplicate"

notes="$tmpdir/release-notes.md"
$extractor 0.1.0 "$notes" "$fixture/CHANGELOG.md"
grep -Fq '### Added' "$notes" || fail "extracts release section headings"
grep -Fq 'Release automation fixture.' "$notes" || fail "extracts release notes"
if grep -Fq 'Historical entry.' "$notes"; then
	fail "stops notes at the next version"
fi
echo "ok - extracts only the selected changelog section"

if ! make -C "$repo_root" -f tests/Makefile -n \
	srcdir=tests top_srcdir=. top_builddir=. CFLAGS='-g -O2' test-xentry | \
	grep -F -- "$(pkg-config --cflags gtk4)" >/dev/null; then
	fail "preserves GTK test flags when CFLAGS is supplied by distcheck"
fi
echo "ok - preserves GTK test flags when CFLAGS is supplied by distcheck"

if ! grep -Fq -- '-Wno-error=incompatible-pointer-types' \
	"$repo_root/configure.in" || \
	! grep -Fq -- '-Wno-error=incompatible-pointer-types' "$repo_root/configure"; then
	fail "preserves legacy GTK callback compatibility with current GCC"
fi
echo "ok - preserves legacy GTK callback compatibility with current GCC"

empty="$tmpdir/empty-changelog.md"
cat > "$empty" <<EOF
## [0.1.0] - 2026-07-26

## [1.2.11] - 2007-11-16
EOF
expect_failure "rejects empty release notes" \
	"$extractor" 0.1.0 "$tmpdir/empty-notes.md" "$empty"
