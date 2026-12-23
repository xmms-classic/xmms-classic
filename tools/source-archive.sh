#!/bin/sh
# Build and verify the source archive offline (xmms-classic-9bj.8.2).
# Usage:
#   source-archive.sh dist [ARCHIVE]
#   source-archive.sh create [ARCHIVE]
#   source-archive.sh verify ARCHIVE
set -eu

script_dir=$(CDPATH='' cd -- "$(dirname "$0")" && pwd -P)
source_root=$(CDPATH='' cd -- "$script_dir/.." && pwd -P)

die()
{
	echo "source-archive: error: $*" >&2
	exit 1
}

show_log()
{
	echo "source-archive: last lines of $1:" >&2
	tail -n 80 "$1" >&2 || :
}

resolve_epoch()
{
	if [ -n "${SOURCE_DATE_EPOCH:-}" ]; then
		if ! printf '%s\n' "$SOURCE_DATE_EPOCH" | grep -Eq '^[0-9]+$'; then
			die "SOURCE_DATE_EPOCH must be a non-negative integer"
		fi
		epoch=$SOURCE_DATE_EPOCH
		return 0
	fi
	epoch=
	if command -v git >/dev/null 2>&1 &&
		[ "$(git -C "$source_root" rev-parse --show-toplevel 2>/dev/null || :)" = "$source_root" ]; then
		epoch=$(git -C "$source_root" log -1 --format=%ct 2>/dev/null || :)
	fi
	if [ -z "$epoch" ]; then
		epoch=0
	fi
}

prepare_source()
{
	prepare_dir=$1
	prepare_log=$2
	(
		cd "$prepare_dir" || exit 1
		for file in aclocal.m4 configure config.h.in Makefile.in \
			xmms/i18n.h.in libxmms/aclocal.m4 libxmms/configure \
			libxmms/config.h.in libxmms/Makefile.in; do
			[ -e "$file" ] && touch "$file"
		done
		find . -name Makefile.in -exec touch {} +
		find . -name config.h.in -exec touch {} +
		./configure
	) > "$prepare_log" 2>&1
}

create_archive()
{
	create_output=${1:-}
	version=$(tr -d '\r\n' < "$source_root/VERSION")
	[ -n "$version" ] || die "VERSION is empty"
	if [ -z "$create_output" ]; then
		create_output=$PWD/xmms-$version.tar.gz
	else
		case $create_output in
			/*) ;;
			*) create_output=$PWD/$create_output ;;
		esac
	fi
	mkdir -p "$(dirname "$create_output")"
	create_output=$(CDPATH='' cd -- "$(dirname "$create_output")" && pwd -P)/$(basename "$create_output")
	resolve_epoch
	export SOURCE_DATE_EPOCH=$epoch

	create_tmp=$(mktemp -d "${TMPDIR:-/tmp}/xmms-source-archive.XXXXXX")
	trap 'rm -rf "$create_tmp"' EXIT HUP INT TERM

	create_src=$source_root
	if command -v git >/dev/null 2>&1 &&
		[ "$(git -C "$source_root" rev-parse --show-toplevel 2>/dev/null || :)" = "$source_root" ]; then
		mkdir -p "$create_tmp/src"
		git -C "$source_root" ls-files --cached --others --exclude-standard |
			while IFS= read -r file; do
				if [ -e "$source_root/$file" ] || [ -L "$source_root/$file" ]; then
					printf '%s\n' "$file"
				fi
			done > "$create_tmp/files"
		if [ -s "$create_tmp/files" ]; then
			tar -C "$source_root" -T "$create_tmp/files" -cf - |
				tar -C "$create_tmp/src" -xf -
		fi
		create_src=$create_tmp/src
		prepare_source "$create_src" "$create_tmp/configure.log" || {
			show_log "$create_tmp/configure.log"
			die "configure failed while preparing the source archive"
		}
	elif [ ! -f "$source_root/Makefile" ]; then
		prepare_source "$source_root" "$create_tmp/configure.log" || {
			show_log "$create_tmp/configure.log"
			die "configure failed while preparing the source archive"
		}
	fi

	(
		cd "$create_src" || exit 1
		make dist-gzip
	) > "$create_tmp/dist.log" 2>&1 || {
		show_log "$create_tmp/dist.log"
		die "make dist-gzip failed"
	}
	created=$create_src/xmms-$version.tar.gz
	[ -f "$created" ] || die "make dist-gzip did not create xmms-$version.tar.gz"
	if [ "$created" != "$create_output" ]; then
		cp "$created" "$create_output"
		if [ "$create_src" = "$source_root" ]; then
			rm -f "$created"
		fi
	fi
	printf 'source-archive: wrote %s (SOURCE_DATE_EPOCH=%s)\n' \
		"$create_output" "$epoch"
	rm -rf "$create_tmp"
	trap - EXIT HUP INT TERM
}

record_manifest()
{
	(
		cd "$1" || exit 1
		find . -type f -printf 'f %m %p\n'
		find . -type l -printf 'l %m %p -> %l\n'
	) | LC_ALL=C sort
}

hash_manifest()
{
	(
		cd "$1" || exit 1
		find . -type f -exec sha256sum {} + | LC_ALL=C sort
	)
}

print_binary_hash()
{
	hash_label=$1
	hash_path=$2
	[ -f "$hash_path" ] || die "missing built binary $hash_label ($hash_path)"
	hash_value=$(sha256sum "$hash_path" | awk '{print $1}')
	printf 'source-archive: %s sha256 %s\n' "$hash_label" "$hash_value"
}

verify_archive()
{
	verify_input=${1:-}
	[ -n "$verify_input" ] || die "usage: $0 verify ARCHIVE"
	[ -f "$verify_input" ] || die "archive not found: $verify_input"
	verify_archive_path=$(CDPATH='' cd -- "$(dirname "$verify_input")" && pwd -P)/$(basename "$verify_input")

	verify_tmp=$(mktemp -d "${TMPDIR:-/tmp}/xmms-source-verify.XXXXXX")
	trap 'rm -rf "$verify_tmp"' EXIT HUP INT TERM

	gzip -t "$verify_archive_path" || die "not a gzip archive: $verify_archive_path"
	tar -tzf "$verify_archive_path" > "$verify_tmp/entries" || \
		die "cannot list archive: $verify_archive_path"
	[ -s "$verify_tmp/entries" ] || die "archive is empty"
	if grep -Eq '(^/|(^|/)\.\.(/|$))' "$verify_tmp/entries"; then
		die "archive contains an absolute or parent path"
	fi
	if grep -Eq '(^|/)\.git(/|$)' "$verify_tmp/entries"; then
		die "archive contains .git metadata"
	fi
	verify_top=$(sed -n '1s|/.*||p' "$verify_tmp/entries")
	[ -n "$verify_top" ] || die "archive has no top-level directory"
	if ! awk -v top="$verify_top" \
		'$0 != top && index($0, top "/") != 1 { exit 1 }' \
		"$verify_tmp/entries"; then
		die "archive does not have a single top-level directory"
	fi

	mkdir -p "$verify_tmp/extract"
	tar -xzf "$verify_archive_path" -C "$verify_tmp/extract" || \
		die "cannot extract archive"
	verify_src=$verify_tmp/extract/$verify_top
	[ -d "$verify_src" ] || die "archive top-level directory is missing"
	[ ! -e "$verify_src/.git" ] || die "archive contains .git metadata"

	for verify_file in configure Makefile.am Makefile.in VERSION meson.build \
		Justfile tests/Makefile tools/run-c-lint.sh; do
		[ -f "$verify_src/$verify_file" ] || \
			die "archive is missing $verify_file"
	done
	[ -x "$verify_src/configure" ] || die "archive configure is not executable"
	verify_version=$(tr -d '\r\n' < "$verify_src/VERSION")
	case $verify_top in
		xmms-*) ;;
		*) die "unexpected archive top-level directory: $verify_top" ;;
	esac
	[ "$verify_top" = "xmms-$verify_version" ] || \
		die "archive top-level directory $verify_top does not match VERSION $verify_version"

	record_manifest "$verify_src" > "$verify_tmp/manifest.before"
	hash_manifest "$verify_src" > "$verify_tmp/hashes.before"

	unset GIT_DIR GIT_WORK_TREE GIT_WORK_DIR 2>/dev/null || :
	GIT_CEILING_DIRECTORIES=$verify_tmp
	export GIT_CEILING_DIRECTORIES

	(
		cd "$verify_src" || exit 1
		./configure --prefix=/usr
	) > "$verify_tmp/configure.log" 2>&1 || {
		show_log "$verify_tmp/configure.log"
		die "offline configure failed"
	}
	printf 'source-archive: configured %s offline\n' "$verify_top"

	verify_jobs=${XMMS_DIST_JOBS:-}
	if [ -z "$verify_jobs" ]; then
		verify_jobs=$(getconf _NPROCESSORS_ONLN 2>/dev/null ||
			nproc 2>/dev/null || printf '2\n')
		verify_jobs=$(printf '%s\n' "$verify_jobs" | tr -d ' \t')
		case $verify_jobs in
			'' | *[!0-9]* | 0) verify_jobs=2 ;;
		esac
		if [ "$verify_jobs" -gt 6 ]; then
			verify_jobs=6
		fi
	fi
	case $verify_jobs in
		'' | *[!0-9]* | 0) die "XMMS_DIST_JOBS must be a positive integer" ;;
	esac
	(
		cd "$verify_src" || exit 1
		make -j"$verify_jobs"
	) > "$verify_tmp/build.log" 2>&1 || {
		show_log "$verify_tmp/build.log"
		die "build failed"
	}
	printf 'source-archive: built with %s jobs\n' "$verify_jobs"

	if command -v xvfb-run >/dev/null 2>&1; then
		if [ -z "${DBUS_SESSION_BUS_ADDRESS:-}" ] &&
			command -v dbus-run-session >/dev/null 2>&1; then
			(cd "$verify_src" && dbus-run-session -- \
				xvfb-run --auto-servernum make check)
		else
			(cd "$verify_src" && xvfb-run --auto-servernum make check)
		fi
	elif [ -n "${DISPLAY:-}" ]; then
		if [ -z "${DBUS_SESSION_BUS_ADDRESS:-}" ] &&
			command -v dbus-run-session >/dev/null 2>&1; then
			(cd "$verify_src" && dbus-run-session -- make check)
		else
			(cd "$verify_src" && make check)
		fi
	else
		die "make check needs Xvfb (xvfb-run not found)"
	fi > "$verify_tmp/check.log" 2>&1 || {
		show_log "$verify_tmp/check.log"
		die "required tests failed"
	}
	printf 'source-archive: required tests passed\n'

	print_binary_hash xmms-classic "$verify_src/xmms/.libs/xmms-classic"
	print_binary_hash wmxmms "$verify_src/wmxmms/.libs/wmxmms"
	print_binary_hash xmms-prefs "$verify_src/prefs/.libs/xmms-prefs"
	print_binary_hash xmms-vis "$verify_src/vis/.libs/xmms-vis"
	print_binary_hash libxmms "$verify_src/libxmms/.libs/libxmms.so.1.3.1"

	verify_stage=$verify_tmp/stage
	(
		cd "$verify_src" || exit 1
		make install DESTDIR="$verify_stage"
	) > "$verify_tmp/install.log" 2>&1 || {
		show_log "$verify_tmp/install.log"
		die "staged install failed"
	}
	for verify_path in \
		usr/bin/xmms-classic \
		usr/bin/xmms-config \
		usr/bin/wmxmms \
		usr/bin/xmms-prefs \
		usr/bin/xmms-vis \
		usr/include/xmms/plugin.h \
		usr/include/xmms/xmmsctrl.h \
		usr/lib/libxmms.so.1 \
		usr/lib/libxmms.so.1.3.1 \
		usr/lib/pkgconfig/xmms-classic.pc \
		usr/share/aclocal/xmms.m4 \
		usr/share/man/man1/xmms-classic.1 \
		usr/share/man/man1/wmxmms.1 \
		usr/lib/xmms/Output/libdisk_writer.so \
		usr/lib/xmms/Input/libtonegen.so \
		usr/lib/xmms/Effect/libecho.so \
		usr/lib/xmms/General/libcoverviewerxp.so \
		usr/lib/xmms/Visualization/libsanalyzer.so \
		usr/share/xmms/coverviewerxp/empty_cover.jpg; do
		[ -e "$verify_stage/$verify_path" ] || \
			die "staged install is missing $verify_path"
	done
	verify_aac=$verify_stage/usr/lib/xmms/Input/libaac.so
	if [ -f "$verify_src/Input/aac/.libs/libaac.so" ]; then
		cmp "$verify_src/Input/aac/.libs/libaac.so" "$verify_aac" ||
			die "installed libaac.so differs from the ABI-tested module"
	elif [ -e "$verify_aac" ]; then
		die "unexpected libaac.so in staged install"
	fi
	for verify_exec in xmms-classic xmms-config wmxmms xmms-prefs xmms-vis; do
		[ -x "$verify_stage/usr/bin/$verify_exec" ] || \
			die "staged install is not executable: usr/bin/$verify_exec"
	done
	find "$verify_stage/usr/share/locale" -name xmms.mo -print |
		grep -q . || die "staged install has no translation catalog"
	mkdir -p "$verify_tmp/home"
	verify_version_output=$(HOME="$verify_tmp/home" \
		LD_LIBRARY_PATH="$verify_stage/usr/lib" \
		"$verify_stage/usr/bin/xmms-classic" --version) || \
		die "staged xmms-classic --version failed"
	[ "$verify_version_output" = "xmms-classic $verify_version" ] || \
		die "staged xmms-classic reported '$verify_version_output'"
	printf 'source-archive: staged install verified\n'

	(
		cd "$verify_src" || exit 1
		make uninstall DESTDIR="$verify_stage"
	) > "$verify_tmp/uninstall.log" 2>&1 || {
		show_log "$verify_tmp/uninstall.log"
		die "uninstall failed"
	}
	verify_left=$(find "$verify_stage" \( -type f -o -type l \) -print |
		head -n 20)
	if [ -n "$verify_left" ]; then
		printf '%s\n' "$verify_left" >&2
		die "staged install left files after uninstall"
	fi
	printf 'source-archive: uninstall cleaned the stage\n'

	(
		cd "$verify_src" || exit 1
		make distclean
	) > "$verify_tmp/distclean.log" 2>&1 || {
		show_log "$verify_tmp/distclean.log"
		die "distclean failed"
	}
	record_manifest "$verify_src" > "$verify_tmp/manifest.after"
	if ! cmp -s "$verify_tmp/manifest.before" "$verify_tmp/manifest.after"; then
		diff -u "$verify_tmp/manifest.before" "$verify_tmp/manifest.after" >&2 || :
		die "distclean changed the extracted source file set"
	fi
	hash_manifest "$verify_src" > "$verify_tmp/hashes.after"
	if ! cmp -s "$verify_tmp/hashes.before" "$verify_tmp/hashes.after"; then
		diff -u "$verify_tmp/hashes.before" "$verify_tmp/hashes.after" >&2 || :
		die "source files changed during archive verification"
	fi
	printf 'source-archive: distclean restored source integrity\n'

	verify_sha=$(sha256sum "$verify_archive_path" | awk '{print $1}')
	printf 'source-archive: archive %s sha256 %s\n' \
		"$(basename "$verify_archive_path")" "$verify_sha"
	printf 'source-archive: verify OK (%s)\n' "$verify_top"
	rm -rf "$verify_tmp"
	trap - EXIT HUP INT TERM
}

action=${1:-dist}
[ "$#" -eq 0 ] || shift
case $action in
	dist)
		[ "$#" -le 1 ] || die "usage: $0 dist [ARCHIVE]"
		create_archive "${1:-}"
		archive_path=${1:-}
		if [ -z "$archive_path" ]; then
			archive_path=xmms-$(tr -d '\r\n' < "$source_root/VERSION").tar.gz
		fi
		verify_archive "$archive_path"
		;;
	create)
		[ "$#" -le 1 ] || die "usage: $0 create [ARCHIVE]"
		create_archive "${1:-}"
		;;
	verify)
		[ "$#" -eq 1 ] || die "usage: $0 verify ARCHIVE"
		verify_archive "$1"
		;;
	*)
		die "usage: $0 [dist [ARCHIVE] | create [ARCHIVE] | verify ARCHIVE]"
		;;
esac
