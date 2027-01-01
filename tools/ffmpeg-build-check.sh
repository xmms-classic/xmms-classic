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
  enabled <dir> [6.1|8]   build with ffaudio and FFmpeg enabled and verify tests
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
	version_output=$(ffmpeg -version) ||
		die "ffmpeg CLI failed to report its version"
	version_line=$(printf '%s\n' "$version_output" | sed -n '1p')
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
			--prefix=/usr --libdir=lib -Dgtk-mcp=disabled \
			--buildtype=debugoptimized "$@"
	else
		meson setup "$build_dir" --wrap-mode=nodownload \
			--prefix=/usr --libdir=lib -Dgtk-mcp=disabled \
			--buildtype=debugoptimized "$@"
	fi
}

check_no_ffmpeg()
{
	_check_file=$1
	_check_label=$2
	[ -f "$_check_file" ] || {
		echo "ffmpeg-build-check: missing $_check_label at $_check_file" >&2
		return 1
	}
	if ! _check_dynamic=$(readelf -d "$_check_file" 2>/dev/null); then
		echo "ffmpeg-build-check: cannot inspect $_check_label at $_check_file" >&2
		return 1
	fi
	if printf '%s\n' "$_check_dynamic" | grep -Eq \
		'NEEDED.*lib(avformat|avcodec|avutil|swresample|avfilter|swscale|avdevice|postproc)\.so'; then
		echo "ffmpeg-build-check: $_check_label links directly to FFmpeg: $_check_file" >&2
		return 1
	fi
}

check_plugin()
{
	_check_file=$1
	_check_label=$2
	shift 2
	[ -f "$_check_file" ] || {
		echo "ffmpeg-build-check: missing $_check_label at $_check_file" >&2
		return 1
	}
	if ! _check_dynamic=$(readelf -d "$_check_file" 2>/dev/null); then
		echo "ffmpeg-build-check: cannot inspect $_check_label at $_check_file" >&2
		return 1
	fi
	_check_soname=$(printf '%s\n' "$_check_dynamic" |
		sed -n 's/.*(SONAME).*\[\(.*\)\].*/\1/p' | head -n 1)
	if [ "$_check_soname" != "$(basename "$_check_file")" ]; then
		echo "ffmpeg-build-check: $_check_label SONAME is '$_check_soname', expected '$(basename "$_check_file")'" >&2
		return 1
	fi
	if ! _check_symbols=$(nm -D --defined-only "$_check_file" 2>/dev/null); then
		echo "ffmpeg-build-check: cannot list symbols in $_check_label at $_check_file" >&2
		return 1
	fi
	_check_actual=$(printf '%s\n' "$_check_symbols" |
		awk 'NF >= 3 { print $3 }' | LC_ALL=C sort -u)
	_check_expected=$(printf '%s\n' "$@" | LC_ALL=C sort -u)
	if [ "$_check_actual" != "$_check_expected" ]; then
		echo "ffmpeg-build-check: $_check_label exports '$(printf '%s' "$_check_actual" | tr '\n' ' ')', expected '$(printf '%s' "$_check_expected" | tr '\n' ' ')'" >&2
		return 1
	fi
}

check_staged_common()
{
	_stage=$1
	_version=$(tr -d '\r\n' < "$root/VERSION") || {
		echo "ffmpeg-build-check: cannot read VERSION" >&2
		return 1
	}
	for _relative in \
		usr/bin/xmms-classic \
		usr/bin/xmms-config \
		usr/bin/xmms-prefs \
		usr/bin/xmms-vis \
		usr/bin/wmxmms \
		usr/include/xmms/plugin.h \
		usr/include/xmms/xmmsctrl.h \
		usr/lib/libxmms.so.1 \
		usr/lib/pkgconfig/xmms-classic.pc \
		usr/lib/xmms/General/libcoverviewerxp.so \
		usr/share/xmms/coverviewerxp/empty_cover.jpg; do
		[ -e "$_stage/$_relative" ] || {
			echo "ffmpeg-build-check: staged install is missing $_relative" >&2
			return 1
		}
	done
	if [ -e "$_stage/usr/lib/xmms/Input/libaac.so" ]; then
		echo "ffmpeg-build-check: staged install contains retired libaac.so" >&2
		return 1
	fi
	if [ -e "$_stage/usr/lib/xmms/Input/libmpg123.so" ]; then
		echo "ffmpeg-build-check: staged install contains retired libmpg123.so" >&2
		return 1
	fi
	check_no_ffmpeg "$_stage/usr/bin/xmms-classic" "installed player" ||
		return 1
	check_no_ffmpeg "$_stage/usr/lib/libxmms.so.1" "installed SDK libxmms" ||
		return 1
	if [ -e "$_stage/usr/lib/xmms/Input/libwav.so" ]; then
		echo "ffmpeg-build-check: retired WAV input is present in the stage" >&2
		return 1
	fi
	check_plugin "$_stage/usr/lib/xmms/Input/libtonegen.so" \
		"installed tonegen input" get_iplugin_info || return 1
	if [ -e "$_stage/usr/lib/xmms/Input/libvorbis.so" ]; then
		echo "ffmpeg-build-check: retired Vorbis input plugin is installed" >&2
		return 1
	fi
	_check_home=$_stage/.smoke-home
	mkdir -p "$_check_home" || {
		echo "ffmpeg-build-check: cannot create staged smoke home" >&2
		return 1
	}
	_check_version_output=$(HOME="$_check_home" \
		LD_LIBRARY_PATH="$_stage/usr/lib" \
		"$_stage/usr/bin/xmms-classic" --version) || {
		echo "ffmpeg-build-check: staged xmms-classic --version failed" >&2
		return 1
	}
	[ "$_check_version_output" = "xmms-classic $_version" ] || {
		echo "ffmpeg-build-check: staged xmms-classic reported '$_check_version_output'" >&2
		return 1
	}
	_check_config_output=$("$_stage/usr/bin/xmms-config" --version) || {
		echo "ffmpeg-build-check: staged xmms-config --version failed" >&2
		return 1
	}
	[ "$_check_config_output" = "$_version" ] || {
		echo "ffmpeg-build-check: staged xmms-config reported '$_check_config_output'" >&2
		return 1
	}
}

verify_enabled_stage()
{
	_stage=$1
	check_staged_common "$_stage" || return 1
	for _relative in \
		usr/lib/xmms/Input/libffaudio.so \
		usr/lib/xmms/libxmms-audio-tags.so; do
		[ -e "$_stage/$_relative" ] || {
			echo "ffmpeg-build-check: enabled staged install is missing $_relative" >&2
			return 1
		}
	done
	check_plugin "$_stage/usr/lib/xmms/Input/libffaudio.so" \
		"installed ffaudio input" \
		get_iplugin_info get_iplugin_eq_db_v1 || return 1
	check_plugin "$_stage/usr/lib/xmms/libxmms-audio-tags.so" \
		"installed audio tag provider" \
		xmms_audio_artwork_provider_read xmms_audio_tags_provider_read ||
		return 1
	_ffaudio=$_stage/usr/lib/xmms/Input/libffaudio.so
	if ! _ffaudio_dynamic=$(readelf -d "$_ffaudio" 2>/dev/null); then
		echo "ffmpeg-build-check: cannot inspect installed ffaudio input" >&2
		return 1
	fi
	if ! printf '%s\n' "$_ffaudio_dynamic" |
		grep -Eq 'NEEDED.*libavcodec\.so'; then
		echo "ffmpeg-build-check: installed ffaudio input does not link libavcodec" >&2
		return 1
	fi
	if printf '%s\n' "$_ffaudio_dynamic" |
		grep -Eq 'NEEDED.*libFLAC\.so'; then
		echo "ffmpeg-build-check: installed ffaudio input links libFLAC" >&2
		return 1
	fi
	grep -q 'get_iplugin_eq_db_v1' "$_stage/usr/include/xmms/plugin.h" || {
		echo "ffmpeg-build-check: installed plugin.h omits get_iplugin_eq_db_v1" >&2
		return 1
	}
}

verify_minimal_stage()
{
	_stage=$1
	check_staged_common "$_stage" || return 1
	for _relative in \
		usr/lib/xmms/Input/libaac.so \
		usr/lib/xmms/Input/libffaudio.so \
		usr/lib/xmms/Input/libmpg123.so \
		usr/lib/xmms/libxmms-audio-tags.so; do
		if [ -e "$_stage/$_relative" ]; then
			echo "ffmpeg-build-check: unexpected installed $_relative" >&2
			return 1
		fi
	done
}

cmd_enabled()
{
	[ "$#" -ge 1 ] && [ "$#" -le 2 ] || usage
	build_dir=$1
	expected=${2:-}
	check_versions "$expected"
	meson_setup_tree "$build_dir" -Dffaudio=enabled
	meson compile -C "$build_dir" -j"$(jobs_for)"
	rc=0
	sh tools/ensure-test-artifacts.sh "$build_dir" --suite audio-fast ||
		die "enabled FFmpeg test artifacts are not fresh"
	sh tools/ensure-test-artifacts.sh "$build_dir" \
		test-ffaudio-format-policy ||
		die "enabled FFmpeg format-policy artifacts are not fresh"
	meson test -C "$build_dir" --no-rebuild --print-errorlogs \
		--suite audio-fast --logbase ffmpeg-enabled || rc=$?
	meson test -C "$build_dir" --no-rebuild --print-errorlogs \
		test-ffaudio-format-policy --logbase ffmpeg-format-policy || rc=$?
	log="$build_dir/meson-logs/ffmpeg-enabled.json"
	format_log="$build_dir/meson-logs/ffmpeg-format-policy.json"
	if [ -f "$log" ] && [ -f "$format_log" ]; then
		python3 tools/check-ffmpeg-results.py enabled \
			--results "$log" --results "$format_log" \
			--require-suite audio-fast \
			--require test-ffaudio-format-policy || rc=$?
	else
		[ -f "$log" ] ||
			echo "ffmpeg-build-check: missing test log $log" >&2
		[ -f "$format_log" ] ||
			echo "ffmpeg-build-check: missing test log $format_log" >&2
		rc=1
	fi
	stage=$(mktemp -d "${TMPDIR:-/tmp}/xmms-ffmpeg-enabled-stage.XXXXXX")
	trap 'rm -rf "$stage"' EXIT HUP INT TERM
	DESTDIR="$stage" meson install -C "$build_dir" --no-rebuild >/dev/null ||
		rc=1
	verify_enabled_stage "$stage" || rc=1
	rm -rf "$stage"
	trap - EXIT HUP INT TERM
	[ "$rc" -eq 0 ] || die "enabled FFmpeg checks failed"
	echo "ffmpeg-build-check: enabled FFmpeg checks passed"
}

cmd_minimal()
{
	[ "$#" -eq 1 ] || usage
	build_dir=$1
	meson_setup_tree "$build_dir" \
		-Dffaudio=disabled -Dopengl=disabled \
		-Dmikmod=disabled -Dvorbis=disabled -Dalsa=disabled
	meson compile -C "$build_dir" -j"$(jobs_for)"
	tests='test-ffmpeg-probe test-ffmpeg-decoder test-audio-fixtures test-ffaudio test-ffaudio-format-policy test-ffaudio-playlist test-ffaudio-variations test-audio-tags test-audio-artwork test-abi-compat test-plugin-linkage'
	rc=0
	# shellcheck disable=SC2086
	sh tools/ensure-test-artifacts.sh "$build_dir" $tests ||
		die "minimal FFmpeg test artifacts are not fresh"
	# shellcheck disable=SC2086
	meson test -C "$build_dir" --no-rebuild --print-errorlogs \
		--logbase ffmpeg-minimal $tests || rc=$?
	stage=$(mktemp -d "${TMPDIR:-/tmp}/xmms-ffmpeg-minimal-stage.XXXXXX")
	trap 'rm -rf "$stage"' EXIT HUP INT TERM
	DESTDIR="$stage" meson install -C "$build_dir" --no-rebuild >/dev/null ||
		rc=1
	verify_minimal_stage "$stage" || rc=1
	for relative in \
		Input/libinput-ffmpeg.a \
		Input/libffaudio.so \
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
