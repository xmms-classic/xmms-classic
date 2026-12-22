#!/bin/sh
set -eu

if [ "$#" -lt 1 ] || [ "$#" -gt 2 ]; then
	echo "usage: $0 VERSION [REPOSITORY_ROOT]" >&2
	exit 2
fi

version=$1
root=${2:-.}
script_dir=$(CDPATH= cd -- "$(dirname "$0")" && pwd)

if ! printf '%s\n' "$version" | grep -Eq '^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$'; then
	echo "error: '$version' is not a MAJOR.MINOR.PATCH version" >&2
	exit 1
fi

for file in VERSION configure.in configure meson.build CHANGELOG.md snap/snapcraft.yaml; do
	if [ ! -f "$root/$file" ]; then
		echo "error: required release file is missing: $file" >&2
		exit 1
	fi
done

source_versions=$(sed -n 's/^AM_INIT_AUTOMAKE(\[xmms\], \[\([^]]*\)\])$/\1/p' \
	"$root/configure.in")
source_count=$(printf '%s\n' "$source_versions" | grep -c . || true)
if [ "$source_count" -ne 1 ]; then
	echo "error: configure.in must contain exactly one XMMS package version" >&2
	exit 1
fi

generated_versions=$(sed -n 's/^[[:space:]]*VERSION=\([^[:space:]]*\)[[:space:]]*$/\1/p' \
	"$root/configure")
generated_count=$(printf '%s\n' "$generated_versions" | grep -c . || true)
if [ "$generated_count" -ne 1 ]; then
	echo "error: configure must contain exactly one generated package version" >&2
	exit 1
fi

if awk -v heading="## [$version]" '
	index($0, heading) == 1 {
		suffix = substr($0, length(heading) + 1)
		if (suffix == "" || index(suffix, " - ") == 1 ||
		    index(suffix, " — ") == 1)
			found = 1
	}
	END { exit(found ? 0 : 1) }
' "$root/CHANGELOG.md"; then
	echo "error: CHANGELOG.md already contains a [$version] release entry" >&2
	exit 1
fi

unreleased_count=$(grep -c '^## \[Unreleased\]$' "$root/CHANGELOG.md" || true)
if [ "$unreleased_count" -ne 1 ]; then
	echo "error: CHANGELOG.md must contain exactly one [Unreleased] heading" >&2
	exit 1
fi

unreleased_notes=$(awk '
	/^## \[Unreleased\]$/ { in_section = 1; next }
	in_section && /^## / { exit }
	in_section && /[^[:space:]]/ { count++ }
	END { print count + 0 }
' "$root/CHANGELOG.md")
if [ "$unreleased_notes" -eq 0 ]; then
	echo "error: CHANGELOG.md [Unreleased] has no changes to release" >&2
	exit 1
fi

release_date=$(date -u +%Y-%m-%d)
tmpdir=$(mktemp -d "${TMPDIR:-/tmp}/xmms-prepare-release.XXXXXX")
trap 'rm -rf "$tmpdir"' EXIT HUP INT TERM

printf '%s\n' "$version" > "$tmpdir/VERSION"
sed "s/^AM_INIT_AUTOMAKE(\[xmms\], \[[^]]*\])$/AM_INIT_AUTOMAKE([xmms], [$version])/" \
	"$root/configure.in" > "$tmpdir/configure.in"
sed "s/^\([[:space:]]*VERSION=\)[^[:space:]]*/\1$version/" \
	"$root/configure" > "$tmpdir/configure"
awk -v version="$version" -v date="$release_date" '
	/^## \[Unreleased\]$/ {
		print "## [Unreleased]"
		print ""
		print "## [" version "] - " date
		next
	}
	{ print }
' "$root/CHANGELOG.md" > "$tmpdir/CHANGELOG.md"

for file in VERSION configure.in configure CHANGELOG.md; do
	cat "$tmpdir/$file" > "$root/$file"
done

"$script_dir/extract-release-notes.sh" "$version" \
	"$root/release-notes.md" "$root/CHANGELOG.md"
"$script_dir/check-release-version.sh" "$version" "$root" >/dev/null

printf 'release-prepare: prepared XMMS Classic %s\n' "$version"
echo "release-prepare: updated VERSION, configure.in, configure and CHANGELOG.md"
printf 'release-prepare: wrote %s\n' "$root/release-notes.md"
echo "release-prepare: review the diff; no commit, tag, dispatch or publish was performed"
