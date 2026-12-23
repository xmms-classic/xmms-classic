#!/bin/sh
set -eu

if [ "$#" -lt 1 ] || [ "$#" -gt 2 ]; then
	echo "usage: $0 VERSION [REPOSITORY_ROOT]" >&2
	exit 2
fi

expected=$1
root=${2:-.}

if ! printf '%s\n' "$expected" | grep -Eq '^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$'; then
	echo "error: '$expected' is not a MAJOR.MINOR.PATCH version" >&2
	exit 1
fi

for file in VERSION meson.build CHANGELOG.md snap/snapcraft.yaml; do
	if [ ! -f "$root/$file" ]; then
		echo "error: required release file is missing: $file" >&2
		exit 1
	fi
done

version_actual=$(awk '
	NF {
		if (count == 0)
			value = $0
		count++
	}
	END {
		if (count == 1)
			print value
	}
' "$root/VERSION")
if [ -z "$version_actual" ]; then
	echo "error: VERSION must contain exactly one non-empty version line" >&2
	exit 1
fi
if [ "$version_actual" != "$expected" ]; then
	echo "error: requested version $expected does not match VERSION $version_actual" >&2
	exit 1
fi

if ! grep -Fq "version: run_command('cat', 'VERSION', check: true).stdout().strip()," \
	"$root/meson.build"; then
	echo "error: meson.build must read the application version from VERSION" >&2
	exit 1
fi

if ! grep -Fq 'version="$(cat "$SNAPCRAFT_PROJECT_DIR/VERSION")"' \
	"$root/snap/snapcraft.yaml"; then
	echo "error: snap/snapcraft.yaml must read the application version from VERSION" >&2
	exit 1
fi

changelog_count=$(awk -v heading="## [$expected]" '
	index($0, heading) == 1 {
		suffix = substr($0, length(heading) + 1)
		if (suffix == "" || index(suffix, " - ") == 1 ||
		    index(suffix, " — ") == 1)
			count++
	}
	END { print count + 0 }
' "$root/CHANGELOG.md")
if [ "$changelog_count" -ne 1 ]; then
	echo "error: CHANGELOG.md must contain exactly one [$expected] release heading" >&2
	exit 1
fi

changelog_notes=$(awk -v heading="## [$expected]" '
	index($0, heading) == 1 {
		suffix = substr($0, length(heading) + 1)
		if (suffix == "" || index(suffix, " - ") == 1 ||
		    index(suffix, " — ") == 1) {
			found = 1
			next
		}
	}
	found && /^## / { exit }
	found && /[^[:space:]]/ { count++ }
	END { print count + 0 }
' "$root/CHANGELOG.md")
if [ "$changelog_notes" -eq 0 ]; then
	echo "error: CHANGELOG.md entry [$expected] has no release notes" >&2
	exit 1
fi

printf '%s\n' "$expected"
