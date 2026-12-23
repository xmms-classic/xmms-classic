#!/bin/sh
set -eu

top_srcdir=${1:-..}
top_builddir=${2:-$top_srcdir}
baseline="$top_srcdir/tests/expected-inventory.json"

if [ ! -f "$baseline" ]; then
	echo "inventory: missing baseline $baseline" >&2
	exit 1
fi

tmpdir=$(mktemp -d "${TMPDIR:-/tmp}/xmms inventory üñïçødé.XXXXXX")
trap 'rm -rf "$tmpdir"' EXIT HUP INT TERM
spaced_baseline="$tmpdir/expected inventory üñïçødé.json"
cp "$baseline" "$spaced_baseline"

python3 "$top_srcdir/tools/check-test-inventory.py" \
	--baseline "$spaced_baseline" \
	--meson-build-dir "$top_builddir"
