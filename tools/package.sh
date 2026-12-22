#!/bin/sh
# Shared packaging commands and artifact layout (xmms-classic-9bj.8.6).
# Usage:
#   package.sh package <deb|appimage|snap|all>
#   package.sh check <deb|appimage|snap|all>
#   package.sh clean [deb|appimage|snap|all]
set -eu

case $0 in
	*/*) script_dir=${0%/*} ;;
	*) script_dir=. ;;
esac
script_dir=$(CDPATH='' cd -- "$script_dir" && pwd -P) || exit 1
if [ -n "${XMMS_PACKAGE_ROOT:-}" ]; then
	root=$XMMS_PACKAGE_ROOT
else
	root=${script_dir%/*}
fi
if [ ! -d "$root" ]; then
	echo "package: project root not found: $root" >&2
	exit 1
fi
root=$(CDPATH='' cd -- "$root" && pwd -P) || exit 1
dist_dir=$root/dist
formats='deb appimage snap'

die()
{
	echo "package: error: $*" >&2
	exit 1
}

usage()
{
	cat >&2 <<'EOF'
usage:
  tools/package.sh package <deb|appimage|snap|all>
  tools/package.sh check <deb|appimage|snap|all>
  tools/package.sh clean [deb|appimage|snap|all]
EOF
	exit 2
}

valid_format()
{
	case ${1:-} in
		deb|appimage|snap|all) return 0 ;;
		*) return 1 ;;
	esac
}

format_tools()
{
	case $1 in
		deb)
			printf '%s\n' \
				'dpkg-architecture dpkg-buildpackage dpkg-deb ldd lintian readelf tar'
			;;
		appimage)
			printf '%s\n' 'file ldd make pkg-config sha256sum tar unzip'
			;;
		snap)
			printf '%s\n' 'snapcraft unsquashfs'
			;;
	esac
}

apt_package_for()
{
	case $1 in
		dpkg-architecture|dpkg-buildpackage) printf '%s\n' dpkg-dev ;;
		dpkg-deb) printf '%s\n' dpkg ;;
		ldd) printf '%s\n' libc-bin ;;
		readelf) printf '%s\n' binutils ;;
		sha256sum) printf '%s\n' coreutils ;;
		*) printf '%s\n' "$1" ;;
	esac
}

is_ubuntu_2404()
{
	[ -r /etc/os-release ] || return 1
	# shellcheck disable=SC1091
	. /etc/os-release
	[ "${ID:-}" = ubuntu ] && [ "${VERSION_ID:-}" = 24.04 ]
}

append_unique()
{
	_au_list=$1
	_au_item=$2
	case " $_au_list " in
		*" $_au_item "*) printf '%s\n' "$_au_list" ;;
		*) printf '%s\n' "${_au_list:+$_au_list }$_au_item" ;;
	esac
}

check_format_tools()
{
	_cft_fmt=$1
	_cft_missing=
	_cft_apt=
	_cft_snap=
	for _cft_tool in $(format_tools "$_cft_fmt"); do
		if command -v "$_cft_tool" >/dev/null 2>&1; then
			continue
		fi
		_cft_missing="${_cft_missing:+$_cft_missing }$_cft_tool"
		case $_cft_tool in
			snapcraft)
				_cft_snap="$_cft_snap snapcraft"
				;;
			*)
				_cft_apt=$(append_unique "$_cft_apt" "$(apt_package_for "$_cft_tool")")
				;;
		esac
	done
	if [ "$_cft_fmt" = appimage ]; then
		if [ -z "${APPIMAGETOOL:-}" ] &&
			! command -v curl >/dev/null 2>&1 &&
			! command -v wget >/dev/null 2>&1; then
			_cft_missing="${_cft_missing:+$_cft_missing }'curl or wget'"
			_cft_apt=$(append_unique "$_cft_apt" curl)
		fi
		if [ "${XMMS_APPIMAGE_IN_CONTAINER:-}" != 1 ] &&
			! is_ubuntu_2404 &&
			! command -v podman >/dev/null 2>&1 &&
			! command -v docker >/dev/null 2>&1; then
			_cft_missing="${_cft_missing:+$_cft_missing }'podman or docker'"
			_cft_apt=$(append_unique "$_cft_apt" podman)
		fi
	fi
	if [ -z "$_cft_missing" ]; then
		printf 'package: required tools for %s are present\n' "$_cft_fmt"
		return 0
	fi
	printf 'package: missing required tools for %s: %s\n' \
		"$_cft_fmt" "$_cft_missing" >&2
	if [ -n "$_cft_snap" ]; then
		printf 'package: install snapcraft with: sudo snap install snapcraft --classic\n' >&2
	fi
	if [ -n "$_cft_apt" ]; then
		printf 'package: install with: sudo apt install %s\n' "$_cft_apt" >&2
	fi
	printf 'package: nothing was installed\n' >&2
	return 1
}

ensure_layout()
{
	if [ -L "$dist_dir" ]; then
		die "$dist_dir is a symlink; refusing to create packaging outputs"
	fi
	for _el_sub in deb appimage snap checksums reports; do
		_el_dir=$dist_dir/$_el_sub
		if [ -L "$_el_dir" ]; then
			die "$_el_dir is a symlink; refusing to create packaging outputs"
		fi
		mkdir -p "$_el_dir" || die "cannot create $_el_dir"
	done
}

package_recipe()
{
	case $1 in
		deb)
			echo "package: deb recipe is reserved for a follow-up change; use 'make deb' until it lands" >&2
			;;
		appimage)
			echo "package: appimage recipe is reserved for a follow-up change; use 'make appimage' until it lands" >&2
			;;
		snap)
			echo "package: snap recipe is reserved for a follow-up change; use 'make snap' until it lands" >&2
			;;
	esac
	return 1
}

cmd_package()
{
	[ "$#" -eq 1 ] || usage
	_fmt=$1
	if ! valid_format "$_fmt"; then
		die "unknown format '$_fmt'; expected one of: deb, appimage, snap, all"
	fi
	ensure_layout
	_status=0
	if [ "$_fmt" = all ]; then
		for _pf in $formats; do
			check_format_tools "$_pf" || _status=1
		done
	else
		check_format_tools "$_fmt" || _status=1
	fi
	[ "$_status" -eq 0 ] || exit 1
	if [ "$_fmt" = all ]; then
		for _pf in $formats; do
			package_recipe "$_pf" || exit $?
		done
	else
		package_recipe "$_fmt"
	fi
}

cmd_check()
{
	[ "$#" -eq 1 ] || usage
	_fmt=$1
	if ! valid_format "$_fmt"; then
		die "unknown format '$_fmt'; expected one of: deb, appimage, snap, all"
	fi
	_status=0
	if [ "$_fmt" = all ]; then
		for _cf in $formats; do
			check_format_tools "$_cf" || _status=1
		done
	else
		check_format_tools "$_fmt" || _status=1
	fi
	[ "$_status" -eq 0 ] || exit 1
}

clean_format_dir()
{
	_cf_fmt=$1
	_cf_dir=$dist_dir/$_cf_fmt
	if [ -L "$_cf_dir" ]; then
		die "$_cf_dir is a symlink; refusing to clean it"
	fi
	[ -d "$_cf_dir" ] || return 0
	case $_cf_fmt in
		deb)
			rm -f -- "$_cf_dir"/xmms-classic_*.deb \
				"$_cf_dir"/xmms-classic-dev_*.deb \
				"$_cf_dir"/xmms_*.deb "$_cf_dir"/libxmms-dev_*.deb
			;;
		appimage)
			rm -f -- "$_cf_dir"/xmms-classic_*.AppImage
			;;
		snap)
			rm -f -- "$_cf_dir"/xmms-classic_*.snap
			;;
	esac
}

clean_checksums()
{
	_cc_fmt=$1
	_cc_dir=$dist_dir/checksums
	if [ -L "$_cc_dir" ]; then
		die "$_cc_dir is a symlink; refusing to clean it"
	fi
	[ -d "$_cc_dir" ] || return 0
	if [ "$_cc_fmt" = all ]; then
		rm -f -- "$_cc_dir"/SHA256SUMS "$_cc_dir"/*-SHA256SUMS \
			"$_cc_dir"/*.sha256
	else
		rm -f -- "$_cc_dir/$_cc_fmt-SHA256SUMS" \
			"$_cc_dir/$_cc_fmt.sha256"
	fi
}

clean_reports()
{
	_cr_fmt=$1
	_cr_dir=$dist_dir/reports
	if [ -L "$_cr_dir" ]; then
		die "$_cr_dir is a symlink; refusing to clean it"
	fi
	[ -d "$_cr_dir" ] || return 0
	if [ "$_cr_fmt" = all ]; then
		rm -f -- "$_cr_dir"/*-smoke.log "$_cr_dir"/*-report.txt \
			"$_cr_dir"/*-report.json
	else
		rm -f -- "$_cr_dir/$_cr_fmt-smoke.log" \
			"$_cr_dir/$_cr_fmt-report.txt" \
			"$_cr_dir/$_cr_fmt-report.json"
	fi
}

cmd_clean()
{
	[ "$#" -le 1 ] || usage
	_fmt=${1:-all}
	if ! valid_format "$_fmt"; then
		die "unknown format '$_fmt'; expected one of: deb, appimage, snap, all"
	fi
	if [ -L "$dist_dir" ]; then
		die "$dist_dir is a symlink; refusing to clean it"
	fi
	if [ "$_fmt" = all ]; then
		for _cl_f in $formats; do
			clean_format_dir "$_cl_f"
		done
		clean_checksums all
		clean_reports all
	else
		clean_format_dir "$_fmt"
		clean_checksums "$_fmt"
		clean_reports "$_fmt"
	fi
}

action=${1:-}
[ "$#" -eq 0 ] || shift
case $action in
	package) cmd_package "$@" ;;
	check) cmd_check "$@" ;;
	clean) cmd_clean "$@" ;;
	*) usage ;;
esac
