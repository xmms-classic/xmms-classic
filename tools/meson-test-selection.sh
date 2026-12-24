#!/bin/sh
# Run the reviewed pull-request selection or the unrestricted full suite.
set -eu

usage()
{
	echo "usage: meson-test-selection.sh <build-dir> <pr|full> [meson-test args ...]" >&2
	exit 2
}

[ "$#" -ge 2 ] || usage
build_dir=$1
selection=$2
shift 2

case $selection in
	pr)
		echo "meson-test-selection: pr non-audio (--no-suite audio)"
		meson test -C "$build_dir" "$@" --no-suite audio \
			--print-errorlogs --logbase pr-non-audio
		echo "meson-test-selection: pr audio-fast (--suite audio-fast)"
		meson test -C "$build_dir" "$@" --suite audio-fast \
			--print-errorlogs --logbase pr-audio-fast
		;;
	full)
		echo "meson-test-selection: full"
		meson test -C "$build_dir" "$@" --print-errorlogs
		;;
	*)
		usage
		;;
esac
