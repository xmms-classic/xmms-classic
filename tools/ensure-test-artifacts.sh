#!/bin/sh
# Build the on-demand artifacts a test selection needs, so a later
# `meson test --no-rebuild` in the same build directory is provably fresh.
#
# usage: ensure-test-artifacts.sh <build-dir> [name | --suite <suite> | --all]...
#
# Resolution and error reporting live in tools/test-selection-targets.py.
# When the selection needs no build products, this is a no-op.
set -eu

case $0 in
	*/*) here=${0%/*} ;;
	*) here=. ;;
esac
here=$(CDPATH='' cd -- "$here" && pwd -P) || exit 1

[ "$#" -ge 2 ] || {
	echo "usage: ensure-test-artifacts.sh <build-dir> [name | --suite <suite> | --all]..." >&2
	exit 2
}

build_dir=$1
shift

# A bare ninja pass regenerates Meson introspection when meson.build changed,
# so the resolver sees current test registrations. Skipped when the build
# directory is not configured; the resolver then reports any missing
# introspection clearly.
if [ -f "$build_dir/build.ninja" ]; then
	ninja -C "$build_dir" || exit $?
fi

targets=$(python3 "$here/test-selection-targets.py" "$build_dir" "$@") || exit $?
[ -n "$targets" ] || exit 0

# Ninja is used directly because `meson compile` cannot address custom-target
# outputs such as plugin staging stamps; these paths are exact build.ninja
# outputs resolved by tools/test-selection-targets.py.
# shellcheck disable=SC2086
exec ninja -C "$build_dir" $targets
