#!/bin/sh
# just doctor: report missing required tools and Meson dependencies plus
# optional recommendations, with Ubuntu install suggestions. Never installs
# anything and never modifies the tree. Exits nonzero only when a required
# item is missing.
set -u

missing_required=0
missing_optional=0
apt_required=
apt_optional=

version_ge()
{
	_vg_a=$1
	_vg_b=$2
	while [ -n "$_vg_a" ] || [ -n "$_vg_b" ]; do
		_vg_ap=${_vg_a%%.*}
		_vg_bp=${_vg_b%%.*}
		case $_vg_a in *.*) _vg_a=${_vg_a#*.} ;; *) _vg_a= ;; esac
		case $_vg_b in *.*) _vg_b=${_vg_b#*.} ;; *) _vg_b= ;; esac
		_vg_an=${_vg_ap%%[!0-9]*}
		_vg_bn=${_vg_bp%%[!0-9]*}
		[ -n "$_vg_an" ] || _vg_an=0
		[ -n "$_vg_bn" ] || _vg_bn=0
		if [ "$_vg_an" -gt "$_vg_bn" ]; then return 0; fi
		if [ "$_vg_an" -lt "$_vg_bn" ]; then return 1; fi
	done
	return 0
}

report_ok()
{
	printf '  ok: %s\n' "$1"
}

report_missing_required()
{
	printf '  MISSING required: %s\n' "$1"
	missing_required=$((missing_required + 1))
}

report_missing_optional()
{
	printf '  missing optional: %s\n' "$1"
	missing_optional=$((missing_optional + 1))
	[ -z "${2:-}" ] || apt_optional="$apt_optional $2"
}

suggest()
{
	_label=$1
	_packages=$2
	_seen=
	_unique=
	for _p in $_packages; do
		case " $_seen " in
			*" $_p "*) continue ;;
		esac
		_seen="$_seen $_p"
		_unique="${_unique:+$_unique }$_p"
	done
	[ -n "$_unique" ] || return 0
	printf '%s: sudo apt install %s\n' "$_label" "$_unique"
}

find_c_compiler()
{
	if [ -n "${CC:-}" ]; then
		set -- $CC
		while [ "$#" -gt 0 ]; do
			case $1 in
				ccache) shift ;;
				*)
					if command -v "$1" >/dev/null 2>&1; then
						printf '%s\n' "$1"
						return 0
					fi
					shift
					;;
			esac
		done
		return 1
	fi
	for _c in cc gcc clang; do
		if command -v "$_c" >/dev/null 2>&1; then
			printf '%s\n' "$_c"
			return 0
		fi
	done
	return 1
}

check_pkg()
{
	_pkg_name=$1
	_pkg_min=$2
	_pkg_apt=$3
	if [ -n "$_pkg_min" ]; then
		if pkg-config --atleast-version="$_pkg_min" "$_pkg_name" \
			>/dev/null 2>&1; then
			_pkg_ver=$(pkg-config --modversion "$_pkg_name" 2>/dev/null) ||
				_pkg_ver=?
			report_ok "$_pkg_name $_pkg_ver (>= $_pkg_min)"
		else
			_pkg_ver=$(pkg-config --modversion "$_pkg_name" 2>/dev/null) ||
				_pkg_ver='not found'
			report_missing_required "$_pkg_name >= $_pkg_min ($_pkg_ver)"
			apt_required="$apt_required $_pkg_apt"
		fi
	else
		if pkg-config --exists "$_pkg_name" >/dev/null 2>&1; then
			_pkg_ver=$(pkg-config --modversion "$_pkg_name" 2>/dev/null) ||
				_pkg_ver=?
			report_ok "$_pkg_name $_pkg_ver"
		else
			report_missing_required "$_pkg_name"
			apt_required="$apt_required $_pkg_apt"
		fi
	fi
}

printf 'XMMS Classic development doctor\n'
printf '\nRequired tools and dependencies:\n'

if command -v meson >/dev/null 2>&1; then
	meson_version=$(meson --version 2>/dev/null) || meson_version=
	if [ -n "$meson_version" ] && version_ge "$meson_version" 1.3.2; then
		report_ok "meson $meson_version (>= 1.3.2)"
	else
		report_missing_required "meson ${meson_version:-version unknown} (need >= 1.3.2)"
		apt_required="$apt_required meson"
	fi
else
	report_missing_required "meson (need >= 1.3.2)"
	apt_required="$apt_required meson"
fi

if command -v ninja >/dev/null 2>&1; then
	ninja_version=$(ninja --version 2>/dev/null) || ninja_version=
	report_ok "ninja${ninja_version:+ $ninja_version}"
else
	report_missing_required "ninja"
	apt_required="$apt_required ninja-build"
fi

compiler=$(find_c_compiler) || compiler=
if [ -n "$compiler" ]; then
	report_ok "C compiler: $compiler"
else
	report_missing_required "C compiler (cc, gcc, or clang)"
	apt_required="$apt_required build-essential"
fi

if command -v pkg-config >/dev/null 2>&1; then
	report_ok "pkg-config"
	check_pkg gtk4 4.10 libgtk-4-dev
	check_pkg glib-2.0 2.66 libglib2.0-dev
	check_pkg gmodule-2.0 '' libglib2.0-dev
	check_pkg epoxy '' libepoxy-dev
	check_pkg x11 '' libx11-dev
	check_pkg xext '' libxext-dev
	check_pkg zlib '' zlib1g-dev
	check_pkg libavformat 60.16.100 libavformat-dev
	check_pkg libavcodec 60.31.102 libavcodec-dev
	check_pkg libavutil 58.29.100 libavutil-dev
	check_pkg libswresample 4.12.100 libswresample-dev
else
	report_missing_required "pkg-config"
	apt_required="$apt_required pkg-config"
	printf '  note: pkg-config unavailable; library dependency checks skipped\n'
fi

check_optional_plugins()
{
	if pkg-config --exists ogg 2>/dev/null &&
		pkg-config --atleast-version=1.0 vorbis 2>/dev/null &&
		pkg-config --atleast-version=1.0 vorbisfile 2>/dev/null; then
		_vorbis_ver=$(pkg-config --modversion vorbis 2>/dev/null) || _vorbis_ver=?
		report_ok "Ogg Vorbis input plugin: vorbis $_vorbis_ver (>= 1.0)"
	else
		report_missing_optional \
			"Ogg Vorbis input plugin dev files (Ubuntu: sudo apt install libvorbis-dev)" \
			libvorbis-dev
	fi
	if pkg-config --atleast-version=3.1.5 libmikmod 2>/dev/null; then
		_mikmod_ver=$(pkg-config --modversion libmikmod 2>/dev/null) ||
			_mikmod_ver=?
		report_ok "MikMod input plugin: libmikmod $_mikmod_ver (>= 3.1.5)"
	elif command -v libmikmod-config >/dev/null 2>&1; then
		_mikmod_ver=$(libmikmod-config --version 2>/dev/null) || _mikmod_ver=
		if [ -n "$_mikmod_ver" ] && version_ge "$_mikmod_ver" 3.1.5; then
			report_ok "MikMod input plugin: libmikmod >= 3.1.5"
		else
			report_missing_optional \
				"MikMod input plugin dev files (need libmikmod >= 3.1.5; Ubuntu: sudo apt install libmikmod-dev)" \
				libmikmod-dev
		fi
	else
		report_missing_optional \
			"MikMod input plugin dev files (Ubuntu: sudo apt install libmikmod-dev)" \
			libmikmod-dev
	fi
}

printf '\nOptional recommendations:\n'

if command -v pkg-config >/dev/null 2>&1; then
	check_optional_plugins
fi

if command -v just >/dev/null 2>&1; then
	just_version=$(just --version 2>/dev/null) || just_version=
	report_ok "${just_version:-just}"
else
	report_missing_optional "just (Ubuntu: sudo apt install just)" just
fi

if command -v ccache >/dev/null 2>&1; then
	report_ok "ccache"
else
	report_missing_optional "ccache (Ubuntu: sudo apt install ccache)" ccache
fi

if command -v gdb >/dev/null 2>&1; then
	report_ok "debugger: gdb"
elif command -v lldb >/dev/null 2>&1; then
	report_ok "debugger: lldb"
else
	report_missing_optional \
		"debugger: gdb or lldb (Ubuntu: sudo apt install gdb)" gdb
fi

if command -v clangd >/dev/null 2>&1; then
	report_ok "clangd"
else
	report_missing_optional "clangd (Ubuntu: sudo apt install clangd)" clangd
fi

printf '\n'
if [ "$missing_required" -ne 0 ]; then
	suggest 'Ubuntu install suggestion for required items' "$apt_required"
	printf 'doctor: %s required item(s) missing.\n' "$missing_required" >&2
	exit 1
fi

printf 'doctor: all required tools and dependencies are present.\n'
if [ "$missing_optional" -ne 0 ]; then
	suggest 'Ubuntu install suggestion for optional items' "$apt_optional"
	printf 'doctor: %s optional recommendation(s) missing (see above).\n' \
		"$missing_optional"
else
	printf 'doctor: optional recommendations are present.\n'
fi
exit 0
