#!/bin/sh
set -eu

top_builddir=${1:-..}
plugin=$top_builddir/plugins/Input/libmpg123.so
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

if test -f "$plugin"; then
	ok "built MP3 input plugin exists"
else
	not_ok "built MP3 input plugin exists"
fi

if readelf -d "$plugin" | grep 'NEEDED' | grep -F 'libm.so' >/dev/null; then
	ok "MP3 input plugin links directly to libm"
else
	not_ok "MP3 input plugin links directly to libm"
fi

# glibc vector math entry points such as _ZGVbN2v_cos must resolve from the
# plugin's own dependencies, not accidentally from the main executable.
if ldd -r "$plugin" 2>&1 | grep 'undefined symbol: .*_ZGV' \
	>/tmp/xmms-plugin-linkage-vector-undefined.$$; then
	cat /tmp/xmms-plugin-linkage-vector-undefined.$$ >&2
	not_ok "MP3 input plugin resolves vector math symbols"
else
	ok "MP3 input plugin resolves vector math symbols"
fi
rm -f /tmp/xmms-plugin-linkage-vector-undefined.$$

check_no_ffmpeg()
{
	if ! dynamic=$(readelf -d "$1"); then
		not_ok "cannot inspect $1"
	elif printf '%s\n' "$dynamic" |
		grep -Eq 'NEEDED.*lib(avformat|avcodec|avutil|swresample|avfilter|swscale)\.so'; then
		not_ok "$2 links directly to FFmpeg"
	else
		ok "$2 has no direct FFmpeg dependencies"
	fi
}

host=
if test -f "$top_builddir/xmms/xmms-classic"; then
	host=$top_builddir/xmms/xmms-classic
fi
if test -n "$host"; then
	check_no_ffmpeg "$host" "player host"
else
	not_ok "player host binary exists"
fi

coverviewerxp=
for candidate in \
	"$top_builddir/plugins/General/libcoverviewerxp.so" \
	"$top_builddir/plugins/Plugins/libcoverviewerxp.so"
do
	if test -f "$candidate"; then
		coverviewerxp=$candidate
		break
	fi
done
if test -n "$coverviewerxp"; then
	check_no_ffmpeg "$coverviewerxp" "CoverViewerXP plugin"
else
	not_ok "CoverViewerXP plugin exists"
fi

provider=$top_builddir/Input/libxmms-audio-tags.so
if test -f "$provider"; then
	symbols=$(nm -D --defined-only "$provider" 2>/dev/null |
		awk 'NF >= 3 { print $3 }' | LC_ALL=C sort -u)
	expected_symbols=$(printf '%s\n' \
		xmms_audio_artwork_provider_read \
		xmms_audio_tags_provider_read | LC_ALL=C sort -u)
	if test "$symbols" = "$expected_symbols"; then
		ok "local audio provider exports only its tags and artwork readers"
	else
		not_ok "local audio provider exports '$symbols'"
	fi
	if readelf -d "$provider" | grep 'NEEDED' |
		grep -Eq 'libavformat\.so'; then
		ok "local audio provider keeps FFmpeg linkage private"
	else
		not_ok "local audio provider does not link libavformat"
	fi
else
	ok "local audio provider not built; host fallback remains linkable"
fi

ffaudio=
for candidate in \
	"$top_builddir/plugins/Input/libffaudio.so" \
	"$top_builddir/Input/libffaudio.so"
do
	if test -f "$candidate"; then
		ffaudio=$candidate
		break
	fi
done
if test -n "$ffaudio"; then
	if ! dynamic=$(readelf -d "$ffaudio"); then
		not_ok "cannot inspect $ffaudio"
	elif printf '%s\n' "$dynamic" |
		grep -Eq 'NEEDED.*libFLAC\.so'; then
		not_ok "ffaudio input plugin links directly to libFLAC"
	elif printf '%s\n' "$dynamic" |
		grep -Eq 'NEEDED.*libopus\.so'; then
		not_ok "ffaudio input plugin links directly to libopus"
	elif printf '%s\n' "$dynamic" |
		grep -Eq 'NEEDED.*libvorbisfile\.so'; then
		not_ok "ffaudio input plugin links libvorbisfile"
	elif ! printf '%s\n' "$dynamic" |
		grep -Eq 'NEEDED.*libavcodec\.so'; then
		not_ok "ffaudio input plugin does not link libavcodec"
	else
		ok "ffaudio input plugin uses FFmpeg without libFLAC or libopus"
	fi
else
	ok "ffaudio input plugin not built; no standalone decoder added"
fi

if test "$failures" -ne 0; then
	echo "$failures plugin linkage checks failed" >&2
	exit 1
fi
