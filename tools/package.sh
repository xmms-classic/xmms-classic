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
				'cc dpkg dpkg-architecture dpkg-buildpackage dpkg-deb dpkg-query ldd lintian meson ninja pkg-config python3 readelf tar timeout unzip xvfb-run'
			;;
		appimage)
			printf '%s\n' \
				'file ldd meson ninja pkg-config python3 readelf sha256sum tar unzip'
			;;
		snap)
			printf '%s\n' \
				'snapcraft python3 readelf sha256sum unsquashfs unzip'
			;;
	esac
}

apt_package_for()
{
	case $1 in
		cc) printf '%s\n' gcc ;;
		dpkg) printf '%s\n' dpkg ;;
		dpkg-architecture|dpkg-buildpackage) printf '%s\n' dpkg-dev ;;
		dpkg-deb|dpkg-query) printf '%s\n' dpkg ;;
		meson) printf '%s\n' meson ;;
		ninja) printf '%s\n' ninja-build ;;
		ldd) printf '%s\n' libc-bin ;;
		readelf) printf '%s\n' binutils ;;
		sha256sum|timeout) printf '%s\n' coreutils ;;
		xvfb-run) printf '%s\n' xvfb ;;
		python3) printf '%s\n' python3 ;;
		unzip) printf '%s\n' unzip ;;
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
	if [ "$_cft_fmt" = deb ]; then
		if [ "${XMMS_DEB_IN_CONTAINER:-}" != 1 ] &&
			! is_ubuntu_2404 &&
			! command -v podman >/dev/null 2>&1 &&
			! command -v docker >/dev/null 2>&1; then
			_cft_missing="${_cft_missing:+$_cft_missing }'podman or docker'"
			_cft_apt=$(append_unique "$_cft_apt" podman)
		fi
	fi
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
		if [ -z "${DISPLAY:-}" ] &&
			! command -v xvfb-run >/dev/null 2>&1; then
			_cft_missing="${_cft_missing:+$_cft_missing }xvfb-run"
			_cft_apt=$(append_unique "$_cft_apt" xvfb)
		fi
	fi
	if [ "$_cft_fmt" = snap ] &&
		! command -v xvfb-run >/dev/null 2>&1; then
		_cft_missing="${_cft_missing:+$_cft_missing }xvfb-run"
		_cft_apt=$(append_unique "$_cft_apt" xvfb)
	fi
	if [ -z "$_cft_missing" ]; then
		printf 'package: required tools for %s are present\n' "$_cft_fmt"
	else
		printf 'package: missing required tools for %s: %s\n' \
			"$_cft_fmt" "$_cft_missing" >&2
		if [ -n "$_cft_snap" ]; then
			printf 'package: install snapcraft with: sudo snap install snapcraft --classic\n' >&2
		fi
		if [ -n "$_cft_apt" ]; then
			printf 'package: install with: sudo apt install %s\n' "$_cft_apt" >&2
		fi
	fi
	_cft_auth_missing=0
	if [ "$_cft_fmt" = deb ] &&
		[ "${XMMS_DEB_IN_CONTAINER:-}" != 1 ] &&
		! is_ubuntu_2404 &&
		{ command -v podman >/dev/null 2>&1 ||
			command -v docker >/dev/null 2>&1; }; then
		/bin/sh "$root/tools/check-ghcr-auth.sh" \
			"${XMMS_DEB_IMAGE:-ghcr.io/xmms-classic/xmms-classic/ci-noble@sha256:7dc77834c54234b00e33c7ae78ce3d486748527ca25d9c6e8023c8526a96ad15}" ||
			_cft_auth_missing=1
	fi
	if [ -z "$_cft_missing" ] && [ "$_cft_auth_missing" -eq 0 ]; then
		return 0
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

select_deb_audit_image()
{
	_pa_engine=
	if command -v podman >/dev/null 2>&1; then
		_pa_engine=podman
	elif command -v docker >/dev/null 2>&1; then
		_pa_engine=docker
	else
		return 1
	fi
	_pa_base=${XMMS_DEB_IMAGE:-ghcr.io/xmms-classic/xmms-classic/ci-noble@sha256:7dc77834c54234b00e33c7ae78ce3d486748527ca25d9c6e8023c8526a96ad15}
	for _pa_candidate in "$_pa_base" xmms-classic-deb:24.04-ffmpeg; do
		if [ "$_pa_candidate" != "$_pa_base" ] &&
			! "$_pa_engine" image inspect "$_pa_candidate" >/dev/null 2>&1; then
			continue
		fi
		if "$_pa_engine" run --rm --network=none "$_pa_candidate" sh -c '
			command -v python3 >/dev/null 2>&1 &&
			test -e /usr/lib/x86_64-linux-gnu/libavformat.so.60 &&
			test -e /usr/lib/x86_64-linux-gnu/libavcodec.so.60
		' >/dev/null 2>&1; then
			_pa_audit_engine=$_pa_engine
			_pa_audit_image=$_pa_candidate
			return 0
		fi
	done
	return 1
}

run_package_audit()
{
	_pa_audit_fmt=$1
	_pa_audit_artifact=$2
	_pa_audit_version=$(tr -d '\r\n' < "$root/VERSION")
	_pa_audit_report=$dist_dir/reports/${_pa_audit_fmt}-report.json
	_pa_audit_revision=
	if command -v git >/dev/null 2>&1 &&
		git -C "$root" rev-parse --verify HEAD >/dev/null 2>&1; then
		_pa_audit_revision=$(git -C "$root" rev-parse HEAD)
	fi
	if [ "$_pa_audit_fmt" = deb ] &&
		[ "${XMMS_DEB_IN_CONTAINER:-}" != 1 ] &&
		{ ! is_ubuntu_2404 ||
			[ "$(uname -m 2>/dev/null || :)" != x86_64 ]; }; then
		_pa_audit_engine=
		_pa_audit_image=
		if ! select_deb_audit_image; then
			die "deb audit needs an Ubuntu 24.04 amd64 environment with FFmpeg runtime libraries; build the DEB image or run inside Ubuntu 24.04"
		fi
		case $_pa_audit_artifact in
			"$root"/*) _pa_artifact_rel=${_pa_audit_artifact#"$root"/} ;;
			*) die "deb artifact is outside the package root: $_pa_audit_artifact" ;;
		esac
		set -- --format deb --artifact "/project/$_pa_artifact_rel" \
			--version "$_pa_audit_version" --print
		if [ -n "$_pa_audit_revision" ]; then
			set -- "$@" --source-revision "$_pa_audit_revision"
		fi
		"$_pa_audit_engine" run --rm --init --network=none \
			-v "$root":/project -w /project "$_pa_audit_image" \
			python3 /project/tools/package-audit.py "$@" \
			> "$_pa_audit_report"
		return
	fi
	set -- --format "$_pa_audit_fmt" --artifact "$_pa_audit_artifact" \
		--version "$_pa_audit_version" --report "$_pa_audit_report"
	if [ -n "$_pa_audit_revision" ]; then
		set -- "$@" --source-revision "$_pa_audit_revision"
	fi
	python3 "$root/tools/package-audit.py" "$@"
}

package_appimage()
{
	_pa_version=$(tr -d '\r\n' < "$root/VERSION")
	[ -n "$_pa_version" ] || die "VERSION is empty"
	_pa_tmp=$(mktemp -d "${TMPDIR:-/tmp}/xmms-package-appimage.XXXXXX") ||
		die "cannot create temporary directory for appimage"
	trap 'if [ -n "${_pa_tmp:-}" ]; then rm -rf "$_pa_tmp"; fi' EXIT HUP INT TERM
	_pa_archive=$_pa_tmp/xmms-$_pa_version.tar.gz
	"$root/tools/source-archive.sh" create "$_pa_archive" ||
		die "could not create source archive for appimage"
	"$root/tools/build-appimage.sh" "$_pa_version" "$_pa_archive" \
		"$dist_dir/appimage" "$root" || die "appimage build failed"
	rm -rf "$_pa_tmp"
	_pa_tmp=
	_pa_name=xmms-classic_${_pa_version}_amd64.AppImage
	[ -f "$dist_dir/appimage/$_pa_name" ] ||
		die "appimage build did not produce $_pa_name"
	(
		cd "$dist_dir/appimage" &&
			sha256sum "$_pa_name" > "$dist_dir/checksums/appimage-SHA256SUMS" &&
			sha256sum --check "$dist_dir/checksums/appimage-SHA256SUMS"
	) || die "could not checksum the appimage"
	_pa_report=$dist_dir/reports/appimage-report.txt
	_pa_rc=0
	"$root/tools/check-appimage.sh" "$root" "$dist_dir/appimage" \
		> "$_pa_report" 2>&1 || _pa_rc=$?
	if [ "$_pa_rc" -ne 0 ]; then
		cat "$_pa_report" >&2
		die "appimage check failed"
	fi
	cat "$_pa_report"
	run_package_audit appimage "$dist_dir/appimage/$_pa_name" ||
		die "appimage audit failed"
}

package_snap()
{
	_ps_version=$(tr -d '\r\n' < "$root/VERSION")
	[ -n "$_ps_version" ] || die "VERSION is empty"
	"$root/tools/build-snap.sh" "$root" "$dist_dir/snap" ||
		die "snap build failed"
	_ps_name=xmms-classic_${_ps_version}_amd64.snap
	[ -f "$dist_dir/snap/$_ps_name" ] ||
		die "snap build did not produce $_ps_name"
	(
		cd "$dist_dir/snap" &&
			sha256sum "$_ps_name" > "$dist_dir/checksums/snap-SHA256SUMS" &&
			sha256sum --check "$dist_dir/checksums/snap-SHA256SUMS"
	) || die "could not checksum the snap"
	_ps_report=$dist_dir/reports/snap-report.txt
	_ps_rc=0
	"$root/tools/check-snap.sh" "$root" "$dist_dir/snap" \
		> "$_ps_report" 2>&1 || _ps_rc=$?
	if [ "$_ps_rc" -ne 0 ]; then
		cat "$_ps_report" >&2
		die "snap check failed"
	fi
	cat "$_ps_report"
	run_package_audit snap "$dist_dir/snap/$_ps_name" ||
		die "snap audit failed"
}

package_deb()
{
	_pd_version=$(tr -d '\r\n' < "$root/VERSION")
	[ -n "$_pd_version" ] || die "VERSION is empty"
	(
		_pd_tmp=$(mktemp -d "${TMPDIR:-/tmp}/xmms-package-deb.XXXXXX") || exit 1
		trap 'rm -rf "$_pd_tmp"' EXIT HUP INT TERM
		_pd_archive=$_pd_tmp/xmms-$_pd_version.tar.gz
		/bin/sh "$root/tools/source-archive.sh" create "$_pd_archive"
		/bin/sh "$root/tools/build-deb.sh" "$_pd_version" "$_pd_archive" \
			"$dist_dir/deb" "$root/packaging"
	)
	_pd_runtime=
	for _pd_deb in "$dist_dir/deb"/xmms-classic_*.deb; do
		[ -f "$_pd_deb" ] || continue
		case $_pd_deb in
			*xmms-classic-dev_*) continue ;;
		esac
		_pd_runtime=$_pd_deb
		break
	done
	[ -n "$_pd_runtime" ] || die "deb build did not produce the runtime package"
	run_package_audit deb "$_pd_runtime" || die "deb audit failed"
}

package_recipe()
{
	case $1 in
		deb)
			package_deb
			return $?
			;;
		appimage)
			package_appimage
			return $?
			;;
		snap)
			package_snap
			return $?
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
