#!/bin/sh
# Meson profile helper for the Just developer commands. Sourced by
# tools/dev-just.sh for profile validation and ccache setup, and executed as
# a bounded child for setup/build/clean/distclean. Profiles live under
# build/<profile>/; the retired Autotools tree is not involved.
set -u

XMMS_MESON_PROFILES='debug release debugoptimized asan ubsan tsan coverage ci'

dev_meson_profile_valid()
{
	case ${1:-} in
		debug | release | debugoptimized | asan | ubsan | tsan | coverage | ci) return 0 ;;
		*) return 1 ;;
	esac
}

dev_meson_require_profile()
{
	if ! dev_meson_profile_valid "${1:-}"; then
		echo "dev-meson: unknown profile '${1:-}'; expected one of: $XMMS_MESON_PROFILES" >&2
		return 2
	fi
}

dev_meson_detect_compiler()
{
	for _dm_c in cc gcc clang; do
		if command -v "$_dm_c" >/dev/null 2>&1; then
			printf '%s\n' "$_dm_c"
			return 0
		fi
	done
	return 1
}

# Configure optional shared ccache for one profile/root. The ci profile and
# XMMS_CCACHE=0/false/off/disabled always take the uncached path. The cache
# directory defaults to the shared XDG cache; CCACHE_BASEDIR and
# CCACHE_NOHASHDIR let worktrees share entries safely.
dev_meson_configure_ccache()
{
	_dm_root=$1
	_dm_profile=$2
	_dm_mode=${XMMS_CCACHE:-auto}
	_dm_use=0
	case $_dm_mode in
		0|false|False|FALSE|no|No|NO|off|Off|OFF|disabled|DISABLED)
			_dm_use=0
			;;
		auto|AUTO|Auto|1|true|True|TRUE|yes|Yes|YES|on|On|ON|enabled|ENABLED)
			if [ "$_dm_profile" != ci ] &&
				command -v ccache >/dev/null 2>&1; then
				_dm_use=1
			fi
			;;
		*)
			echo "dev-meson: unknown XMMS_CCACHE value '$_dm_mode' (use auto, 1/on/enabled, or 0/off/disabled)" >&2
			return 2
			;;
	esac

	if [ "$_dm_use" = 1 ]; then
		_dm_cache=${XMMS_CCACHE_DIR:-${XDG_CACHE_HOME:-$HOME/.cache}/ccache}
		CCACHE_DIR=$_dm_cache
		CCACHE_BASEDIR=$_dm_root
		CCACHE_NOHASHDIR=1
		export CCACHE_DIR CCACHE_BASEDIR CCACHE_NOHASHDIR
		mkdir -p "$CCACHE_DIR" 2>/dev/null || :
		_dm_cc=${CC:-}
		if [ -z "$_dm_cc" ]; then
			_dm_cc=$(dev_meson_detect_compiler 2>/dev/null) || _dm_cc=cc
		fi
		case $_dm_cc in
			ccache\ *|*/ccache\ *) ;;
			*) _dm_cc="ccache $_dm_cc" ;;
		esac
		CC=$_dm_cc
		export CC
		XMMS_MESON_CCACHE_ACTIVE=1
	else
		CCACHE_DISABLE=1
		export CCACHE_DISABLE
		_dm_cc=${CC:-}
		if [ -z "$_dm_cc" ]; then
			_dm_cc=$(dev_meson_detect_compiler 2>/dev/null) || _dm_cc=cc
		fi
		case $_dm_cc in
			ccache\ *) _dm_cc=${_dm_cc#ccache } ;;
			*/ccache\ *) _dm_cc=${_dm_cc#*/ccache } ;;
		esac
		CC=$_dm_cc
		export CC
		XMMS_MESON_CCACHE_ACTIVE=0
	fi
	export XMMS_MESON_CCACHE_ACTIVE
	return 0
}

dev_meson_check_normal_profile()
{
	_dm_check_profile=$1
	_dm_check_dir=$root/build/$_dm_check_profile
	if [ -f "$_dm_check_dir/config.h" ] &&
		grep -q '^#define HAVE_GTK_MCP' "$_dm_check_dir/config.h"; then
		echo "dev-meson: build/$_dm_check_profile was configured with gtk-mcp enabled; normal profiles exclude gtk-mcp. Run 'just setup $_dm_check_profile' to reconfigure without it, or use 'just setup-mcp'/'just run-mcp' for the isolated build/mcp." >&2
		return 2
	fi
	return 0
}

dev_meson_cmd_setup()
{
	_dm_profile=$1
	dev_meson_require_profile "$_dm_profile" || return $?
	_dm_dir=$root/build/$_dm_profile
	case $_dm_profile in
		debug) set -- -Dgtk-mcp=disabled --buildtype=debug ;;
		release) set -- -Dgtk-mcp=disabled --buildtype=release ;;
		debugoptimized) set -- -Dgtk-mcp=disabled --buildtype=debugoptimized ;;
		asan) set -- -Dgtk-mcp=disabled --buildtype=debug -Db_sanitize=address ;;
		ubsan) set -- -Dgtk-mcp=disabled --buildtype=debug -Db_sanitize=undefined ;;
		tsan) set -- -Dgtk-mcp=disabled --buildtype=debug -Db_sanitize=thread ;;
		coverage) set -- -Dgtk-mcp=disabled --buildtype=debugoptimized -Db_coverage=true ;;
		ci) set -- -Dgtk-mcp=disabled --buildtype=debugoptimized -Dwerror=true ;;
	esac
	if [ -f "$_dm_dir/build.ninja" ] ||
		[ -f "$_dm_dir/meson-private/build.dat" ]; then
		meson setup --reconfigure "$_dm_dir" "$root" "$@"
	else
		meson setup "$_dm_dir" "$root" "$@"
	fi
	_dm_rc=$?
	if [ "$_dm_rc" -eq 0 ]; then
		printf 'dev-meson: configured build/%s (profile: %s)\n' \
			"$_dm_profile" "$_dm_profile"
	fi
	return "$_dm_rc"
}

dev_meson_cmd_setup_mcp()
{
	_dm_mcp_prefix=${1:-}
	_dm_dir=$root/build/mcp
	if [ -f "$_dm_dir/build.ninja" ] ||
		[ -f "$_dm_dir/meson-private/build.dat" ]; then
		meson setup --reconfigure "$_dm_dir" "$root" \
			--buildtype=debug -Dgtk-mcp=enabled \
			"-Dgtk-mcp-prefix=$_dm_mcp_prefix"
	else
		meson setup "$_dm_dir" "$root" \
			--buildtype=debug -Dgtk-mcp=enabled \
			"-Dgtk-mcp-prefix=$_dm_mcp_prefix"
	fi
	_dm_rc=$?
	if [ "$_dm_rc" -eq 0 ]; then
		printf 'dev-meson: configured build/mcp (isolated gtk-mcp build)\n'
	fi
	return "$_dm_rc"
}

dev_meson_cmd_build_mcp()
{
	_dm_mcp_prefix=${1:-}
	_dm_jobs=${2:-6}
	_dm_dir=$root/build/mcp
	if [ ! -f "$_dm_dir/build.ninja" ]; then
		printf 'dev-meson: build/mcp is not configured; configuring isolated gtk-mcp build\n'
		dev_meson_cmd_setup_mcp "$_dm_mcp_prefix" || return $?
	fi
	meson compile -C "$_dm_dir" -j "$_dm_jobs"
}

dev_meson_cmd_build()
{
	_dm_profile=$1
	_dm_jobs=${2:-6}
	dev_meson_require_profile "$_dm_profile" || return $?
	_dm_dir=$root/build/$_dm_profile
	if [ ! -f "$_dm_dir/build.ninja" ]; then
		printf 'dev-meson: build/%s is not configured; configuring profile %s\n' \
			"$_dm_profile" "$_dm_profile"
		dev_meson_cmd_setup "$_dm_profile" || return $?
	fi
	dev_meson_check_normal_profile "$_dm_profile" || return $?
	meson compile -C "$_dm_dir" -j "$_dm_jobs"
}

dev_meson_cmd_build_targets()
{
	_dm_profile=$1
	_dm_jobs=${2:-6}
	shift 2
	dev_meson_require_profile "$_dm_profile" || return $?
	_dm_dir=$root/build/$_dm_profile
	if [ ! -f "$_dm_dir/build.ninja" ]; then
		printf 'dev-meson: build/%s is not configured; configuring profile %s\n' \
			"$_dm_profile" "$_dm_profile"
		dev_meson_cmd_setup "$_dm_profile" || return $?
	fi
	dev_meson_check_normal_profile "$_dm_profile" || return $?
	if [ "$#" -gt 0 ]; then
		meson compile -C "$_dm_dir" -j "$_dm_jobs" "$@"
	else
		meson compile -C "$_dm_dir" -j "$_dm_jobs"
	fi
}

dev_meson_cmd_ninja_targets()
{
	# Build exact build.ninja output paths, including custom-target stamps
	# that `meson compile` cannot address. Caller resolves paths with
	# tools/test-selection-targets.py. A bare pass runs first so Meson
	# introspection reflects any meson.build change before resolution.
	_dm_profile=$1
	_dm_jobs=${2:-6}
	shift 2
	dev_meson_require_profile "$_dm_profile" || return $?
	_dm_dir=$root/build/$_dm_profile
	if [ ! -f "$_dm_dir/build.ninja" ]; then
		printf 'dev-meson: build/%s is not configured; run just setup %s\n' \
			"$_dm_profile" "$_dm_profile" >&2
		return 2
	fi
	dev_meson_check_normal_profile "$_dm_profile" || return $?
	ninja -C "$_dm_dir" -j "$_dm_jobs" || return $?
	[ "$#" -gt 0 ] || return 0
	ninja -C "$_dm_dir" -j "$_dm_jobs" "$@"
}

dev_meson_cmd_clean()
{
	_dm_profile=$1
	dev_meson_require_profile "$_dm_profile" || return $?
	_dm_dir=$root/build/$_dm_profile
	if [ -f "$_dm_dir/build.ninja" ]; then
		meson compile -C "$_dm_dir" --clean
	else
		printf 'dev-meson: build/%s is not configured; nothing to clean\n' \
			"$_dm_profile"
	fi
}

dev_meson_cmd_distclean()
{
	if [ -L "$root/build" ]; then
		echo "dev-meson: $root/build is a symlink; refusing to distclean" >&2
		return 1
	fi
	_dm_removed=0
	for _dm_profile in $XMMS_MESON_PROFILES; do
		_dm_dir=$root/build/$_dm_profile
		if [ -d "$_dm_dir" ] || [ -L "$_dm_dir" ]; then
			rm -rf -- "$_dm_dir" || return $?
			printf 'dev-meson: removed build/%s\n' "$_dm_profile"
			_dm_removed=$((_dm_removed + 1))
		fi
	done
	_dm_mcp_dir=$root/build/mcp
	if [ -d "$_dm_mcp_dir" ] || [ -L "$_dm_mcp_dir" ]; then
		rm -rf -- "$_dm_mcp_dir" || return $?
		printf 'dev-meson: removed build/mcp\n'
		_dm_removed=$((_dm_removed + 1))
	fi
	_dm_preflight_dir=$root/build/preflight
	if [ -d "$_dm_preflight_dir" ] || [ -L "$_dm_preflight_dir" ]; then
		rm -rf -- "$_dm_preflight_dir" || return $?
		printf 'dev-meson: removed build/preflight\n'
		_dm_removed=$((_dm_removed + 1))
	fi
	if [ -d "$root/build" ]; then
		rmdir "$root/build" 2>/dev/null || :
	fi
	printf 'dev-meson: distclean removed %s build director%s\n' \
		"$_dm_removed" "$(if [ "$_dm_removed" -eq 1 ]; then printf y; else printf ies; fi)"
}

case ${0##*/} in
	dev-meson.sh)
		root=${XMMS_REPO_ROOT:-}
		if [ -z "$root" ]; then
			root=$(git rev-parse --show-toplevel 2>/dev/null) || {
				echo "dev-meson: not inside a Git worktree" >&2
				exit 1
			}
		fi
		cd "$root" || exit 1
		export XMMS_REPO_ROOT="$root"
		action=${1:-}
		[ "$#" -eq 0 ] || shift
		case $action in
			setup) dev_meson_cmd_setup "$@" ;;
			build) dev_meson_cmd_build "$@" ;;
			build-targets) dev_meson_cmd_build_targets "$@" ;;
			ninja-targets) dev_meson_cmd_ninja_targets "$@" ;;
			setup-mcp) dev_meson_cmd_setup_mcp "$@" ;;
			build-mcp) dev_meson_cmd_build_mcp "$@" ;;
			clean) dev_meson_cmd_clean "$@" ;;
			distclean) dev_meson_cmd_distclean "$@" ;;
			*)
				echo "usage: dev-meson.sh setup|build|build-targets|ninja-targets|setup-mcp|build-mcp|clean|distclean ..." >&2
				exit 2
				;;
		esac
		;;
esac
