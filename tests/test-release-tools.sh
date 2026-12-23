#!/bin/sh
set -eu

repo_root=${1:-$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)}
checker="$repo_root/tools/check-release-version.sh"
extractor="$repo_root/tools/extract-release-notes.sh"
preparer="$repo_root/tools/prepare-release.sh"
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
	mkdir -p "$root" "$root/snap" "$root/libxmms"
	cat > "$root/VERSION" <<EOF
$version
EOF
	cat > "$root/meson.build" <<'EOF'
project(
  'xmms-classic',
  'c',
  version: run_command('cat', 'VERSION', check: true).stdout().strip(),
)
EOF
	cat > "$root/snap/snapcraft.yaml" <<'EOF'
parts:
  xmms:
    override-pull: |
      craftctl default
      version="$(cat "$SNAPCRAFT_PROJECT_DIR/VERSION")"
      test -n "$version"
      craftctl set version="$version"
EOF
	cat > "$root/libxmms/meson.build" <<'EOF'
libxmms_current = 4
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

version_mismatch="$tmpdir/version-mismatch"
write_fixture "$version_mismatch" 0.1.0
printf '0.1.1\n' > "$version_mismatch/VERSION"
expect_failure "rejects a VERSION file that does not match the requested version" \
	"$checker" 0.1.0 "$version_mismatch"

meson_literal="$tmpdir/meson-literal"
write_fixture "$meson_literal" 0.1.0
cat > "$meson_literal/meson.build" <<'EOF'
project('xmms-classic', 'c', version: '0.1.0')
EOF
expect_failure "rejects a Meson project version that does not read VERSION" \
	"$checker" 0.1.0 "$meson_literal"

snap_literal="$tmpdir/snap-literal"
write_fixture "$snap_literal" 0.1.0
cat > "$snap_literal/snap/snapcraft.yaml" <<'EOF'
parts:
  xmms:
    override-pull: |
      version="0.1.0"
      craftctl set version="$version"
EOF
expect_failure "rejects Snap metadata that does not read VERSION" \
	"$checker" 0.1.0 "$snap_literal"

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

empty_entry="$tmpdir/empty-entry"
write_fixture "$empty_entry" 0.1.0
cat > "$empty_entry/CHANGELOG.md" <<'EOF'
## [Unreleased]

## [0.1.0] - 2026-07-26

## [1.2.11] - 2007-11-16
EOF
expect_failure "rejects an empty changelog release entry" \
	"$checker" 0.1.0 "$empty_entry"

notes="$tmpdir/release-notes.md"
$extractor 0.1.0 "$notes" "$fixture/CHANGELOG.md"
grep -Fq '### Added' "$notes" || fail "extracts release section headings"
grep -Fq 'Release automation fixture.' "$notes" || fail "extracts release notes"
if grep -Fq 'Historical entry.' "$notes"; then
	fail "stops notes at the next version"
fi
echo "ok - extracts only the selected changelog section"

prepare_root="$tmpdir/prepare"
write_fixture "$prepare_root" 0.1.0
cat > "$prepare_root/CHANGELOG.md" <<'EOF'
# Changelog

## [Unreleased]

### Added
- New release flow.

## [0.1.0] - 2026-07-26

### Added
- Initial fixture.
EOF
libxmms_before=$(cat "$prepare_root/libxmms/meson.build")
prepare_output=$($preparer 0.2.0 "$prepare_root")
[ "$(cat "$prepare_root/VERSION")" = 0.2.0 ] ||
	fail "prepare updates VERSION"
grep -Eq '^## \[0\.2\.0\] - [0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9]$' \
	"$prepare_root/CHANGELOG.md" || fail "prepare dates the release entry"
[ "$(awk '
	/^## \[Unreleased\]$/ { u = NR }
	/^## \[0\.2\.0\]/ { r = NR }
	/^## \[0\.1\.0\]/ { o = NR }
	END {
		if (u && r && o && u < r && r < o)
			print "ok"
	}
' "$prepare_root/CHANGELOG.md")" = ok ] || fail "prepare orders changelog headings"
grep -Fq 'New release flow.' "$prepare_root/release-notes.md" ||
	fail "prepare writes release notes"
if grep -Fq 'Initial fixture.' "$prepare_root/release-notes.md"; then
	fail "prepare excludes older release notes"
fi
[ "$(cat "$prepare_root/libxmms/meson.build")" = "$libxmms_before" ] ||
	fail "prepare preserves independent libxmms ABI version"
"$checker" 0.2.0 "$prepare_root" >/dev/null ||
	fail "prepared metadata passes release check"
case "$prepare_output" in
*"no commit, tag, dispatch or publish"*) ;;
*) fail "prepare reports that it does not commit, tag, or publish" ;;
esac
echo "ok - prepares release metadata and notes without changing library ABI"

expect_failure "prepare rejects a version already in the changelog" \
	"$preparer" 0.1.0 "$fixture"
expect_failure "prepare rejects a non-SemVer version" \
	"$preparer" '0.2.0; echo unsafe' "$fixture"

empty_unreleased="$tmpdir/empty-unreleased"
write_fixture "$empty_unreleased" 0.1.0
expect_failure "prepare rejects an empty Unreleased section" \
	"$preparer" 0.2.0 "$empty_unreleased"

for file in Justfile meson.build tools/prepare-release.sh tools/check-release-version.sh; do
	if [ -f "$repo_root/$file" ]; then
		echo "ok - includes $file"
	else
		fail "includes $file"
	fi
done
if grep -Fq 'release-prepare' "$repo_root/Justfile" &&
	grep -Fq 'release-check' "$repo_root/Justfile"; then
	echo "ok - Justfile exposes release commands"
else
	fail "Justfile exposes release commands"
fi

empty="$tmpdir/empty-changelog.md"
cat > "$empty" <<EOF
## [0.1.0] - 2026-07-26

## [1.2.11] - 2007-11-16
EOF
expect_failure "rejects empty release notes" \
	"$extractor" 0.1.0 "$tmpdir/empty-notes.md" "$empty"
