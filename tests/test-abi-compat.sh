#!/bin/sh
set -u

top_builddir=${1:-..}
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

find_libxmms()
{
	for candidate in \
		"$top_builddir/libxmms/libxmms.so.1" \
		"$top_builddir/libxmms/libxmms.so"
	do
		if [ -e "$candidate" ]; then
			printf '%s\n' "$candidate"
			return 0
		fi
	done
	return 1
}

plugin_path()
{
	category=$1
	filename=$2
	if [ -d "$top_builddir/plugins" ]; then
		candidate="$top_builddir/plugins/$category/$filename"
		if [ -f "$candidate" ]; then
			printf '%s\n' "$candidate"
			return 0
		fi
		candidate="$top_builddir/plugins/Plugins/$filename"
		[ -f "$candidate" ] || return 1
		printf '%s\n' "$candidate"
		return 0
	fi
	for candidate in \
		"$top_builddir/$category/$filename" \
		"$top_builddir/Plugins/$filename"
	do
		if [ -f "$candidate" ]; then
			printf '%s\n' "$candidate"
			return 0
		fi
	done
	return 1
}

symbols_expected()
{
	printf '%s\n' "$@" | LC_ALL=C sort -u
}

check_plugin_path()
{
	path=$1
	expected_symbol=$2
	label=$3
	filename=$(basename "$path")
	soname=$(readelf -d "$path" 2>/dev/null |
		sed -n 's/.*(SONAME).*\[\(.*\)\].*/\1/p' | head -n 1)
	if [ "$soname" = "$filename" ]; then
		ok "$label uses the unversioned SONAME $filename"
	else
		not_ok "$label SONAME is '$soname', expected '$filename'"
	fi
	symbols=$(nm -D --defined-only "$path" 2>/dev/null |
		awk 'NF >= 3 { print $3 }' | LC_ALL=C sort -u)
	if [ "$symbols" = "$expected_symbol" ]; then
		ok "$label exports only $expected_symbol"
	else
		not_ok "$label exports '$(printf '%s' "$symbols" | tr '\n' ' ')', expected '$expected_symbol'"
	fi
}

check_required_plugin()
{
	category=$1
	filename=$2
	expected_symbol=$3
	if path=$(plugin_path "$category" "$filename"); then
		ok "required $category plugin $filename exists"
		check_plugin_path "$path" "$expected_symbol" "$category/$filename"
	else
		not_ok "required $category plugin $filename is missing"
	fi
}

check_no_trace()
{
	if nm -D --defined-only "$1" 2>/dev/null |
		awk 'NF >= 3 { print $3 }' | grep -q '^xmms_trace_'; then
		not_ok "$1 exports private xmms_trace symbols"
	else
		ok "$1 does not export private xmms_trace symbols"
	fi
}

check_libxmms()
{
	if lib=$(find_libxmms); then
		ok "libxmms shared library exists"
		check_no_ffmpeg "$lib"
		check_no_trace "$lib"
		soname=$(readelf -d "$lib" 2>/dev/null |
			sed -n 's/.*(SONAME).*\[\(.*\)\].*/\1/p' | head -n 1)
		if [ "$soname" = "libxmms.so.1" ]; then
			ok "libxmms SONAME is libxmms.so.1"
		else
			not_ok "libxmms SONAME is '$soname', expected 'libxmms.so.1'"
		fi
	else
		not_ok "libxmms shared library is missing"
	fi
}

check_visclient_paths()
{
	for path do
		[ -f "$path" ] || continue
		found=$((found + 1))
		check_plugin_path "$path" "xmms_vis_client_info" \
			"VisClient/$(basename "$path")"
	done
}

check_visclient_modules()
{
	found=0
	if [ -d "$top_builddir/plugins/VisClient" ]; then
		check_visclient_paths "$top_builddir"/plugins/VisClient/*.so
	fi
	if [ "$found" -eq 0 ]; then
		ok "no optional VisClient modules built; descriptor ABI is covered by test-vis-host-plugin"
	fi
}

check_no_ffmpeg()
{
	if ! dynamic=$(readelf -d "$1"); then
		not_ok "cannot inspect $1"
	elif printf '%s\n' "$dynamic" | grep -Eq 'NEEDED.*lib(avformat|avcodec|avutil|swresample|avfilter|swscale)\.so'; then
		not_ok "$1 links directly to FFmpeg"
	else
		ok "$1 has no direct FFmpeg dependencies"
	fi
}

check_libxmms
check_no_ffmpeg "$top_builddir/xmms/xmms-classic"

if path=$(plugin_path Input libffaudio.so); then
	if [ "${2:-auto}" = no ]; then
		not_ok "libffaudio.so is discoverable with ffaudio disabled"
	fi
	check_plugin_path "$path" \
		"$(symbols_expected get_iplugin_info get_iplugin_eq_db_v1)" \
		"Input/libffaudio.so"
elif [ "${2:-auto}" = yes ]; then
	not_ok "ffaudio enabled but libffaudio.so is missing"
fi

if plugin_path Input libaac.so; then
	not_ok "retired legacy Input/libaac.so is present"
else
	ok "retired legacy Input/libaac.so is absent"
fi
if plugin_path Input libmpg123.so; then
	not_ok "retired legacy Input/libmpg123.so is present"
else
	ok "retired legacy Input/libmpg123.so is absent"
fi
check_required_plugin Input libtonegen.so get_iplugin_info
if path=$(plugin_path Input libwav.so); then
	not_ok "retired WAV input plugin libwav.so is present"
else
	ok "retired WAV input plugin libwav.so is absent"
fi
check_required_plugin Output libdisk_writer.so \
	"$(symbols_expected get_oplugin_info get_oplugin_notify_v1)"
check_required_plugin Effect libecho.so get_eplugin_info
check_required_plugin Effect libstereo.so get_eplugin_info
check_required_plugin Effect libvoice.so get_eplugin_info
check_required_plugin Visualization libsanalyzer.so get_vplugin_info
check_required_plugin Visualization libbscope.so get_vplugin_info

if path=$(plugin_path Output libALSA.so); then
	ok "optional Output plugin libALSA.so exists"
	check_plugin_path "$path" \
		"$(symbols_expected get_oplugin_info get_oplugin_notify_v1)" \
		"Output/libALSA.so"
fi
if path=$(plugin_path Visualization libogl_spectrum.so); then
	ok "optional Visualization plugin libogl_spectrum.so exists"
	check_plugin_path "$path" get_vplugin_info \
		"Visualization/libogl_spectrum.so"
fi

for path in \
	"$top_builddir"/plugins/General/*.so
do
	[ -f "$path" ] || continue
	expected=get_gplugin_info
	if [ "$(basename "$path")" = "libcoverviewerxp.so" ]; then
		expected=$(printf '%s\n' cvr_plugin_apply_window_geometry \
			cvr_plugin_apply_window_size cvr_plugin_get_drag_bar \
			cvr_plugin_get_window cvr_plugin_get_window_geometry \
			get_gplugin_info | LC_ALL=C sort -u)
	fi
	check_plugin_path "$path" "$expected" \
		"General/$(basename "$path")"
	check_no_ffmpeg "$path"
done
if path=$(plugin_path Input libmikmod.so); then
	ok "optional Input plugin libmikmod.so exists"
	check_plugin_path "$path" get_iplugin_info "Input/libmikmod.so"
fi
if path=$(plugin_path Input libvorbis.so); then
	not_ok "retired Input plugin libvorbis.so is present"
else
	ok "retired Input plugin libvorbis.so is absent"
fi

check_visclient_modules

if [ "$failures" -ne 0 ]; then
	echo "$failures ABI compatibility checks failed" >&2
	exit 1
fi
