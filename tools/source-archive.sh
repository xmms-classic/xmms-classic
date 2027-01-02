#!/bin/sh
# Build and verify the source archive offline (xmms-classic-9bj.8.2,
# migrated to Meson in xmms-classic-9bj.11.1).
# Usage:
#   source-archive.sh dist [ARCHIVE]
#   source-archive.sh create [ARCHIVE]
#   source-archive.sh verify ARCHIVE
# PRs verify packaging and the installed player. Full also runs the extracted suite.
# Archive timestamps come from SOURCE_DATE_EPOCH when it is set, else the
# Git commit time, else the newest mtime of the source files going into the
# archive (announced on stderr). A tree with no usable non-zero timestamp
# fails with a clear error instead of silently stamping the archive with
# epoch 0 (xmms-classic-gh6p).
set -eu

script_dir=$(CDPATH='' cd -- "$(dirname "$0")" && pwd -P)
source_root=$(CDPATH='' cd -- "$script_dir/.." && pwd -P)
test_selection=${XMMS_ARCHIVE_TEST_SELECTION:-full}

verify_started_at=
verify_phase=extraction
verify_phase_started=
verify_tmp=
verify_run_dir=
verify_src=
verify_jobs=

phase_begin()
{
	verify_phase=$1
	verify_phase_started=$(date +%s)
	printf 'source-archive: phase=%s status=start\n' "$1"
}

phase_done()
{
	_now=$(date +%s)
	_elapsed=$((_now - ${verify_phase_started:-$_now}))
	printf 'source-archive: phase=%s status=done elapsed=%ss\n' "$1" "$_elapsed"
}

preserve_verify_logs()
{
	[ -n "${verify_run_dir:-}" ] || return 0
	[ -n "${verify_tmp:-}" ] && [ -d "$verify_tmp" ] || return 0
	mkdir -p "$verify_run_dir" 2>/dev/null || return 0
	for _log in "$verify_tmp"/*.log; do
		[ -f "$_log" ] || continue
		cp "$_log" "$verify_run_dir/" 2>/dev/null || :
	done
	if [ -n "${verify_src:-}" ] &&
		[ -d "$verify_src/build/meson-logs" ]; then
		mkdir -p "$verify_run_dir/meson-logs" 2>/dev/null || :
		for _json in "$verify_src/build/meson-logs/"*.json; do
			[ -f "$_json" ] || continue
			cp "$_json" "$verify_run_dir/meson-logs/" 2>/dev/null || :
		done
	elif [ -d "${verify_tmp:-}/meson-logs-final" ]; then
		# The cleanup phase staged these before deleting the build tree,
		# so a successful run still archives its testlog.json.
		mkdir -p "$verify_run_dir/meson-logs" 2>/dev/null || :
		for _json in "$verify_tmp/meson-logs-final/"*.json; do
			[ -f "$_json" ] || continue
			cp "$_json" "$verify_run_dir/meson-logs/" 2>/dev/null || :
		done
	fi
}

report_verify_tests()
{
	_check_log=$1
	[ -f "$source_root/tools/test-report.py" ] || return 0
	[ -f "$_check_log" ] || return 0
	python3 "$source_root/tools/test-report.py" \
		--label "offline archive verification ($test_selection)" \
		--phase tests \
		--build "archive debugoptimized" \
		--profile debugoptimized \
		--display "headless archive verify; tests use private Xvfb" \
		--concurrency "${verify_jobs:-unknown} build jobs" \
		--evidence "$verify_run_dir/$(basename "$_check_log")" \
		--repro "XMMS_ARCHIVE_TEST_SELECTION=$test_selection just dist" \
		--isolated-diff "isolated focused rerun uses the debug profile and one case without archive build/install concurrency; a pass does not erase this failure" \
		--raw-log "archive check=$_check_log" \
		> "$verify_run_dir/report.txt" 2>&1 || :
	cat "$verify_run_dir/report.txt" >&2 2>/dev/null || :
}

die()
{
	preserve_verify_logs || :
	if [ -n "${verify_run_dir:-}" ] && [ -d "$verify_run_dir" ]; then
		_now=$(date +%s)
		_elapsed=$((_now - ${verify_started_at:-$_now}))
		printf 'source-archive: FAILURE: phase=%s build="archive debugoptimized" profile=debugoptimized display="headless archive verify; tests use private Xvfb" concurrency="%s build jobs" elapsed=%ss evidence=%s repro="XMMS_ARCHIVE_TEST_SELECTION=%s just dist" reason="%s"\n' \
			"${verify_phase:-unknown}" "${verify_jobs:-unknown}" \
			"$_elapsed" "$verify_run_dir" "$test_selection" "$*" >&2
		printf 'source-archive: logs preserved in %s\n' "$verify_run_dir" >&2
	fi
	echo "source-archive: error: $*" >&2
	exit 1
}

case $test_selection in
	pr | full) ;;
	*) die "unsupported XMMS_ARCHIVE_TEST_SELECTION: $test_selection" ;;
esac

show_log()
{
	echo "source-archive: last lines of $1:" >&2
	tail -n 80 "$1" >&2 || :
}

check_no_ffmpeg()
{
	_ff_file=$1
	_ff_label=$2
	[ -f "$_ff_file" ] || die "missing $_ff_label at $_ff_file"
	_ff_dynamic=$(readelf -d "$_ff_file" 2>/dev/null) ||
		die "cannot inspect $_ff_label at $_ff_file"
	if printf '%s\n' "$_ff_dynamic" | grep -Eq \
		'NEEDED.*lib(avformat|avcodec|avutil|swresample|avfilter|swscale|avdevice|postproc)\.so'; then
		die "$_ff_label links directly to FFmpeg: $_ff_file"
	fi
}

check_plugin_exports()
{
	_export_file=$1
	_export_label=$2
	shift 2
	_export_actual=$(nm -D --defined-only "$_export_file" 2>/dev/null |
		awk 'NF >= 3 { print $3 }' | LC_ALL=C sort -u)
	_export_expected=$(printf '%s\n' "$@" | LC_ALL=C sort -u)
	[ "$_export_actual" = "$_export_expected" ] ||
		die "$_export_label exports '$_export_actual', expected '$_export_expected'"
}

# resolve_epoch FILE_LIST sets epoch from SOURCE_DATE_EPOCH when set, then
# the Git commit time, then the newest mtime of the listed source files.
# The mtime fallback keeps gitless trees working. The pinned ci-noble
# release image has no Git, and a pristine `git archive` export or an
# extracted release archive carries the release timestamps, so the
# fallback reproduces the release epoch. A tree whose newest timestamp is
# still the epoch fails loudly instead of writing the 1970 files lintian
# rejects (xmms-classic-gh6p: the silent epoch-0 fallback behind the 0.2.0
# release breakage).
resolve_epoch()
{
	epoch_list=$1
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
	if [ -n "$epoch" ]; then
		return 0
	fi
	epoch=$(newest_source_mtime "$epoch_list")
	if ! printf '%s\n' "$epoch" | grep -Eq '^[1-9][0-9]*$'; then
		die "cannot determine SOURCE_DATE_EPOCH without Git history; refusing to write an epoch-0 archive (set SOURCE_DATE_EPOCH to a non-zero Unix timestamp)"
	fi
	printf 'source-archive: SOURCE_DATE_EPOCH is unset and Git history is unavailable; using newest source mtime %s\n' \
		"$epoch" >&2
}

newest_source_mtime()
{
	(
		cd "$source_root" || exit 1
		xargs -d '\n' -r stat -c %Y -- < "$1"
	) | sort -n | tail -n 1
}

list_source_files()
{
	list_root=$1
	list_out=$2
	if command -v git >/dev/null 2>&1 &&
		[ "$(git -C "$list_root" rev-parse --show-toplevel 2>/dev/null || :)" = "$list_root" ]; then
		git -C "$list_root" ls-files --cached --others --exclude-standard |
			grep -Ev '^(\.beads|\.agents|\.opencode|\.worktrees|\.pi|graft|\.graft)/' |
			while IFS= read -r file; do
				if [ -e "$list_root/$file" ] || [ -L "$list_root/$file" ]; then
					printf '%s\n' "$file"
				fi
			done > "$list_out"
	else
		(
			cd "$list_root" || exit 1
			find . -mindepth 1 \
				\( -path './.git' -o -path './.beads' -o -path './.agents' \
				-o -path './.opencode' -o -path './.worktrees' \
				-o -path './build' -o -path './dist' \
				-o -path './.venv' -o -path './.venv.lock' \
				-o -path './.uv-cache' \
				-o -path './deb-artifacts' -o -path './snap-artifacts' \
				-o -path './appimage-artifacts' -o -path './parts' \
				-o -path './prime' -o -path './stage' \
				-o -path './graft' -o -path './.graft' \
				-o -path './.pi' -o -name '__pycache__' \) -prune \
				-o \( -type f -o -type l \) -print |
				sed 's|^\./||' | LC_ALL=C sort
		) > "$list_out"
	fi
	[ -s "$list_out" ] || die "no source files found in $list_root"
}

write_archive()
{
	archive_tree=$1
	archive_files=$2
	archive_output=$3

	tar -C "$archive_tree" --sort=name --mtime="@$epoch" \
		--owner=0 --group=0 --numeric-owner --format=gnu \
		-T "$archive_files" -cf - |
		gzip -n > "$archive_output"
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

	create_tmp=$(mktemp -d "${TMPDIR:-/tmp}/xmms-source-archive.XXXXXX")
	trap 'rm -rf "$create_tmp"' EXIT HUP INT TERM

	create_top=xmms-$version
	create_tree=$create_tmp/$create_top
	mkdir -p "$create_tree"
	list_source_files "$source_root" "$create_tmp/files"
	resolve_epoch "$create_tmp/files"
	tar -C "$source_root" -T "$create_tmp/files" -cf - |
		tar -C "$create_tree" -xf -
	if [ -e "$create_tree/.git" ]; then
		die "source tree preparation included Git metadata"
	fi
	sed "s|^|$create_top/|" "$create_tmp/files" > "$create_tmp/archive-files"
	write_archive "$create_tmp" "$create_tmp/archive-files" "$create_output"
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
	verify_started_at=$(date +%s)
	verify_phase=extraction
	verify_log_root=${XMMS_ARCHIVE_LOG_DIR:-$source_root/build/archive-verification-logs}
	verify_run_dir=$verify_log_root/$(date +%Y%m%dT%H%M%SZ)-$$
	verify_cleanup()
	{
		preserve_verify_logs || :
		if [ -n "${verify_tmp:-}" ]; then
			rm -rf "$verify_tmp"
			verify_tmp=
		fi
	}
	trap verify_cleanup EXIT
	trap 'exit 129' HUP
	trap 'exit 130' INT
	trap 'exit 143' TERM

	# Keep Python subprocesses from writing __pycache__ into the extracted source.
	PYTHONDONTWRITEBYTECODE=1
	export PYTHONDONTWRITEBYTECODE

	phase_begin extraction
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

	for verify_file in meson.build meson_options.txt VERSION Justfile \
		Input/meson.build Input/ffaudio/policy.c \
		Input/ffmpeg/decoder.c \
		pyproject.toml uv.lock \
		tests/expected-inventory.json \
		docs/ffaudio-migration.md docs/ffaudio-formats.md \
		docs/TESTING.md \
		tools/source-archive.sh tools/meson-test-selection.sh \
		tools/ensure-test-artifacts.sh tools/test-selection-targets.py \
		tools/test-report.py tools/provision-pytest-env.sh \
		tools/run-c-lint.sh tools/check-cppcheck-suppressions.py \
		tools/cppcheck-suppressions.txt; do
		[ -f "$verify_src/$verify_file" ] || \
			die "archive is missing $verify_file"
	done
	verify_version=$(tr -d '\r\n' < "$verify_src/VERSION")
	case $verify_top in
		xmms-*) ;;
		*) die "unexpected archive top-level directory: $verify_top" ;;
	esac
	[ "$verify_top" = "xmms-$verify_version" ] || \
		die "archive top-level directory $verify_top does not match VERSION $verify_version"

	record_manifest "$verify_src" > "$verify_tmp/manifest.before"
	hash_manifest "$verify_src" > "$verify_tmp/hashes.before"
	phase_done extraction

	unset GIT_DIR GIT_WORK_TREE GIT_WORK_DIR 2>/dev/null || :
	GIT_CEILING_DIRECTORIES=$verify_tmp
	export GIT_CEILING_DIRECTORIES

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
	phase_begin setup
	(
		cd "$verify_src" || exit 1
		meson setup build --prefix=/usr --libdir=lib --buildtype=debugoptimized \
			-Dgtk-mcp=disabled -Dffaudio=enabled \
			--wrap-mode=nodownload
	) > "$verify_tmp/configure.log" 2>&1 || {
		show_log "$verify_tmp/configure.log"
		die "offline Meson setup failed"
	}
	printf 'source-archive: configured %s offline\n' "$verify_top"
	phase_done setup

	phase_begin build
	(
		cd "$verify_src" || exit 1
		meson compile -C build -j"$verify_jobs"
	) > "$verify_tmp/build.log" 2>&1 || {
		show_log "$verify_tmp/build.log"
		die "build failed"
	}
	printf 'source-archive: built with %s jobs\n' "$verify_jobs"
	phase_done build

	if [ "$test_selection" = full ]; then
		phase_begin pytest-provision
		if ! command -v uv >/dev/null 2>&1; then
			die "uv is not installed or not on PATH; the full archive verification runs the registered pytest cases through the locked environment, so install uv (https://docs.astral.sh/uv/getting-started/installation/) or warm the cache with tools/ci-provision-pytest.sh; packaging-only runs can set XMMS_ARCHIVE_TEST_SELECTION=pr; this runner never falls back to a global pytest"
		fi
		# The environment lives outside the extracted tree so the cleanup
		# manifest comparison stays clean, and syncs offline from the uv
		# cache warmed by tools/ci-provision-pytest.sh.
		XMMS_PYTEST_VENV_DIR="$verify_tmp/venv"
		export XMMS_PYTEST_VENV_DIR
		if ! UV_NO_PROGRESS=1 \
			sh "$verify_src/tools/provision-pytest-env.sh" --offline; then
			die "offline pytest provisioning failed inside the archive; warm the uv cache once with tools/ci-provision-pytest.sh (needs network) and retry; this runner never falls back to a global pytest"
		fi
		phase_done pytest-provision
		phase_begin tests
		(
			cd "$verify_src" || exit 1
			sh tools/meson-test-selection.sh build "$test_selection"
		) > "$verify_tmp/check.log" 2>&1 || {
			show_log "$verify_tmp/check.log"
			preserve_verify_logs || :
			report_verify_tests "$verify_tmp/check.log"
			die "required tests failed"
		}
		printf 'source-archive: required tests passed (full selection)\n'
		phase_done tests
	else
		printf 'source-archive: phase=tests status=skipped selection=pr\n'
		printf 'source-archive: PR packaging checks only; player tests run separately\n'
	fi

	phase_begin install
	print_binary_hash xmms-classic "$verify_src/build/xmms/xmms-classic"
	print_binary_hash wmxmms "$verify_src/build/wmxmms/wmxmms"
	print_binary_hash xmms-prefs "$verify_src/build/prefs/xmms-prefs"
	print_binary_hash xmms-vis "$verify_src/build/vis/xmms-vis"
	print_binary_hash libxmms "$verify_src/build/libxmms/libxmms.so.1.3.1"
	check_no_ffmpeg "$verify_src/build/xmms/xmms-classic" "player"
	check_no_ffmpeg "$verify_src/build/libxmms/libxmms.so.1.3.1" "SDK libxmms"

	verify_stage=$verify_tmp/stage
	(
		cd "$verify_src" || exit 1
		DESTDIR="$verify_stage" meson install -C build --no-rebuild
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
	verify_ffaudio=$verify_stage/usr/lib/xmms/Input/libffaudio.so
	if [ -f "$verify_src/build/plugins/Input/libffaudio.so" ]; then
		[ -f "$verify_ffaudio" ] || \
			die "staged install is missing libffaudio.so"
		nm -D --defined-only "$verify_src/build/plugins/Input/libffaudio.so" |
			awk 'NF >= 3 { print $3 }' | LC_ALL=C sort > "$verify_tmp/ffaudio-built.syms"
		nm -D --defined-only "$verify_ffaudio" |
			awk 'NF >= 3 { print $3 }' | LC_ALL=C sort > "$verify_tmp/ffaudio-installed.syms"
		cmp -s "$verify_tmp/ffaudio-built.syms" "$verify_tmp/ffaudio-installed.syms" ||
			die "installed libffaudio.so exports differ from the ABI-tested module"
		check_plugin_exports "$verify_ffaudio" "installed libffaudio.so" \
			get_iplugin_info get_iplugin_eq_db_v1
		verify_ffaudio_dynamic=$(readelf -d "$verify_ffaudio" 2>/dev/null) ||
			die "cannot inspect installed libffaudio.so"
		printf '%s\n' "$verify_ffaudio_dynamic" |
			grep -Eq 'NEEDED.*libavcodec\.so' ||
			die "installed libffaudio.so does not link libavcodec"
		if printf '%s\n' "$verify_ffaudio_dynamic" |
			grep -Eq 'NEEDED.*libFLAC\.so'; then
			die "installed libffaudio.so links libFLAC"
		fi
	elif [ -e "$verify_ffaudio" ]; then
		die "unexpected libffaudio.so in staged install"
	fi
	verify_provider=$verify_stage/usr/lib/xmms/libxmms-audio-tags.so
	if [ -f "$verify_src/build/Input/libxmms-audio-tags.so" ]; then
		[ -f "$verify_provider" ] || \
			die "staged install is missing libxmms-audio-tags.so"
		check_plugin_exports "$verify_provider" "installed audio tag provider" \
			xmms_audio_artwork_provider_read xmms_audio_tags_provider_read
	elif [ -e "$verify_provider" ]; then
		die "unexpected libxmms-audio-tags.so in staged install"
	fi
	grep -q 'get_iplugin_eq_db_v1' "$verify_stage/usr/include/xmms/plugin.h" ||
		die "staged install plugin.h omits get_iplugin_eq_db_v1"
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
	verify_config_version_output="$("$verify_stage/usr/bin/xmms-config" --version)" || \
		die "staged xmms-config --version failed"
	[ "$verify_config_version_output" = "$verify_version" ] || \
		die "staged xmms-config reported '$verify_config_version_output'"
	check_no_ffmpeg "$verify_stage/usr/bin/xmms-classic" "installed player"
	check_no_ffmpeg "$verify_stage/usr/lib/libxmms.so.1.3.1" \
		"installed SDK libxmms"
	printf 'source-archive: staged install verified\n'
	phase_done install

	phase_begin cleanup
	# Stage this attempt's meson-logs (including testlog.json) before the
	# integrity check deletes the build tree, so successful runs archive
	# their test evidence too; the nightly report reads
	# nightly-archive-verification-logs/*/meson-logs/testlog.json.
	if [ -d "$verify_src/build/meson-logs" ]; then
		rm -rf "$verify_tmp/meson-logs-final"
		mkdir -p "$verify_tmp/meson-logs-final"
		for _json in "$verify_src/build/meson-logs/"*.json; do
			[ -f "$_json" ] || continue
			cp "$_json" "$verify_tmp/meson-logs-final/" 2>/dev/null || :
		done
	fi
	(
		cd "$verify_src" || exit 1
		rm -rf build
	) > "$verify_tmp/cleanup.log" 2>&1 || {
		show_log "$verify_tmp/cleanup.log"
		die "build directory cleanup failed"
	}
	record_manifest "$verify_src" > "$verify_tmp/manifest.after"
	if ! cmp -s "$verify_tmp/manifest.before" "$verify_tmp/manifest.after"; then
		diff -u "$verify_tmp/manifest.before" "$verify_tmp/manifest.after" >&2 || :
		die "build cleanup changed the extracted source file set"
	fi
	hash_manifest "$verify_src" > "$verify_tmp/hashes.after"
	if ! cmp -s "$verify_tmp/hashes.before" "$verify_tmp/hashes.after"; then
		diff -u "$verify_tmp/hashes.before" "$verify_tmp/hashes.after" >&2 || :
		die "source files changed during archive verification"
	fi
	printf 'source-archive: build cleanup restored source integrity\n'
	phase_done cleanup

	verify_sha=$(sha256sum "$verify_archive_path" | awk '{print $1}')
	printf 'source-archive: archive %s sha256 %s\n' \
		"$(basename "$verify_archive_path")" "$verify_sha"
	printf 'source-archive: verify OK (%s)\n' "$verify_top"
	preserve_verify_logs || :
	if [ -d "$verify_run_dir" ]; then
		printf 'source-archive: logs preserved in %s\n' "$verify_run_dir"
	fi
	if [ -n "${verify_tmp:-}" ]; then
		rm -rf "$verify_tmp"
		verify_tmp=
	fi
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
