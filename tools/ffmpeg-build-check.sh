#!/bin/sh
# Offline FFmpeg build checks shared by CI and local verification.
# Usage:
#   ffmpeg-build-check.sh versions [6.1|8]
#   ffmpeg-build-check.sh enabled <build-dir> [6.1|8]
#   ffmpeg-build-check.sh minimal <build-dir>
set -eu

script_dir=$(CDPATH='' cd -- "$(dirname "$0")" && pwd -P)
root=$(CDPATH='' cd -- "$script_dir/.." && pwd -P)
cd "$root" || exit 1

usage()
{
	cat >&2 <<'USAGE'
usage: tools/ffmpeg-build-check.sh <command> [args]
  versions [6.1|8]        check FFmpeg 6.1 library floors and series
  enabled <dir> [6.1|8]   build with AAC+ffaudio enabled and verify tests
  minimal <dir>           build with optional FFmpeg disabled and verify
USAGE
	exit 2
}

die()
{
	echo "ffmpeg-build-check: error: $*" >&2
	exit 1
}

jobs_for()
{
	if [ -n "${XMMS_CI_JOBS:-}" ]; then
		printf '%s\n' "$XMMS_CI_JOBS"
	else
		nproc
	fi
}

check_versions()
{
	expected=${1:-}
	command -v ffmpeg >/dev/null 2>&1 ||
		die "ffmpeg CLI not found in PATH"
	command -v ffprobe >/dev/null 2>&1 ||
		die "ffprobe CLI not found in PATH"
	command -v pkg-config >/dev/null 2>&1 ||
		die "pkg-config not found in PATH"
	version_line=$(ffmpeg -version | sed -n '1p')
	series=$(printf '%s\n' "$version_line" |
		sed -n 's/^ffmpeg version \([0-9][0-9]*\.[0-9][0-9]*\).*/\1/p')
	[ -n "$series" ] || die "cannot parse ffmpeg version: $version_line"
	if [ -n "$expected" ]; then
		case $expected in
			6.1|8) ;;
			8.*) ;;
			*) die "unsupported expected FFmpeg series: $expected" ;;
		esac
		case $series in
			$expected) ;;
			$expected.*) ;;
			*) die "expected FFmpeg $expected, found $version_line" ;;
		esac
	else
		case $series in
			6.1|8.*) ;;
			*) die "unsupported FFmpeg series $series (need 6.1 or 8.x)" ;;
		esac
	fi
	for entry in \
		'libavformat 60.16.100' \
		'libavcodec 60.31.102' \
		'libavutil 58.29.100' \
		'libswresample 4.12.100'; do
		lib=${entry% *}
		minimum=${entry#* }
		version=$(pkg-config --modversion "$lib") ||
			die "pkg-config cannot find $lib"
		pkg-config --atleast-version="$minimum" "$lib" ||
			die "$lib $version is below the FFmpeg 6.1 floor $minimum"
		printf 'ffmpeg-build-check: %s %s (floor %s)\n' \
			"$lib" "$version" "$minimum"
	done
	printf 'ffmpeg-build-check: %s\n' "$version_line"
}

meson_setup_tree()
{
	build_dir=$1
	shift
	if [ -f "$build_dir/build.ninja" ]; then
		meson setup "$build_dir" --reconfigure --wrap-mode=nodownload \
			-Dgtk-mcp=disabled --buildtype=debugoptimized "$@"
	else
		meson setup "$build_dir" --wrap-mode=nodownload \
			-Dgtk-mcp=disabled --buildtype=debugoptimized "$@"
	fi
}

cmd_enabled()
{
	[ "$#" -ge 1 ] && [ "$#" -le 2 ] || usage
	build_dir=$1
	expected=${2:-}
	check_versions "$expected"
	meson_setup_tree "$build_dir" -Daac=enabled -Dffaudio=enabled
	meson compile -C "$build_dir" -j"$(jobs_for)"
	tests='test-ffmpeg-probe test-ffmpeg-decoder test-audio-fixtures test-aac test-ffaudio test-ffaudio-file-info test-audio-tags test-audio-artwork test-abi-compat test-plugin-linkage test-codec-file-info'
	rc=0
	# shellcheck disable=SC2086
	meson test -C "$build_dir" --no-rebuild --print-errorlogs \
		--logbase ffmpeg-enabled $tests || rc=$?
	checker_args=
	for test in $tests; do
		checker_args="$checker_args --require $test"
	done
	log="$build_dir/meson-logs/ffmpeg-enabled.json"
	if [ -f "$log" ]; then
		# shellcheck disable=SC2086
		python3 tools/check-ffmpeg-results.py enabled \
			--results "$log" $checker_args ||
			rc=$?
	else
		echo "ffmpeg-build-check: missing test log $log" >&2
		rc=1
	fi
	[ "$rc" -eq 0 ] || die "enabled FFmpeg checks failed"
	echo "ffmpeg-build-check: enabled FFmpeg checks passed"
}

cmd_minimal()
{
	[ "$#" -eq 1 ] || usage
	build_dir=$1
	meson_setup_tree "$build_dir" \
		-Daac=disabled -Dffaudio=disabled -Dopengl=disabled \
		-Dmikmod=disabled -Dvorbis=disabled -Dalsa=disabled
	meson compile -C "$build_dir" -j"$(jobs_for)"
	tests='test-ffmpeg-probe test-ffmpeg-decoder test-audio-fixtures test-aac test-ffaudio test-audio-tags test-audio-artwork test-abi-compat test-plugin-linkage'
	rc=0
	# shellcheck disable=SC2086
	meson test -C "$build_dir" --no-rebuild --print-errorlogs \
		--logbase ffmpeg-minimal $tests || rc=$?
	stage=$(mktemp -d "${TMPDIR:-/tmp}/xmms-ffmpeg-minimal-stage.XXXXXX")
	trap 'rm -rf "$stage"' EXIT HUP INT TERM
	DESTDIR="$stage" meson install -C "$build_dir" --no-rebuild >/dev/null ||
		rc=1
	for relative in \
		usr/lib/xmms/Input/libaac.so \
		usr/lib/xmms/Input/libffaudio.so \
		usr/lib/xmms/libxmms-audio-tags.so; do
		if [ -e "$stage/$relative" ]; then
			echo "ffmpeg-build-check: unexpected installed $relative" >&2
			rc=1
		fi
	done
	for relative in \
		Input/libinput-ffmpeg.a \
		Input/libaac-policy.a \
		Input/libaac.so \
		Input/libffaudio.so \
		plugins/Input/libaac.so \
		plugins/Input/libffaudio.so; do
		if [ -e "$build_dir/$relative" ]; then
			echo "ffmpeg-build-check: unexpected FFmpeg build artifact $relative" >&2
			rc=1
		fi
	done
	checker_args=
	for test in $tests; do
		case $test in
			test-abi-compat|test-plugin-linkage)
				checker_args="$checker_args --require $test" ;;
			*)
				checker_args="$checker_args --skip-test $test" ;;
		esac
	done
	log="$build_dir/meson-logs/ffmpeg-minimal.json"
	if [ -f "$log" ]; then
		# shellcheck disable=SC2086
		python3 tools/check-ffmpeg-results.py minimal \
			--results "$log" --feature-root "$build_dir" \
			$checker_args || rc=$?
	else
		echo "ffmpeg-build-check: missing test log $log" >&2
		rc=1
	fi
	rm -rf "$stage"
	trap - EXIT HUP INT TERM
	[ "$rc" -eq 0 ] || die "minimal FFmpeg checks failed"
	echo "ffmpeg-build-check: minimal FFmpeg checks passed"
}

command=${1:-}
[ "$#" -gt 0 ] && shift
case $command in
	versions)
		[ "$#" -le 1 ] || usage
		check_versions "${1:-}"
		;;
	enabled)
		cmd_enabled "$@"
		;;
	minimal)
		cmd_minimal "$@"
		;;
	''|-h|--help|help)
		usage
		;;
	*)
		die "unknown command '$command'"
		;;
esac
