#!/bin/sh
# Backend for the optional Just commands (Justfile). Meson profiles live
# under build/<profile>/ and keep the worktree development profile separate.
# Builds, tests, benchmarks and runs use the same scheduler, bounds,
# per-worktree lock and bounded logs as make build/run; cleanup is limited
# to generated profile artifacts or known profile directories. The isolated
# build/mcp directory holds the optional gtk-mcp player.
set -u

case $0 in
	*/*) _script_dir=${0%/*} ;;
	*) _script_dir=. ;;
esac
here=$(CDPATH= cd -- "$_script_dir" && pwd) || exit 1

case ${1:-} in
	doctor)
		# shellcheck disable=SC1090
		. "$here/dev-doctor.sh"
		;;
esac

root=$(git rev-parse --show-toplevel 2>/dev/null) || {
	echo "dev-just: not inside a Git worktree" >&2
	exit 1
}
cd "$root" || exit 1
export XMMS_REPO_ROOT="$root"
# shellcheck disable=SC1090
. "$here/dev-bounds.sh"
# shellcheck disable=SC1090
. "$here/dev-scheduler.sh"
# shellcheck disable=SC1090
. "$here/dev-meson.sh"

wt_locked=

release_worktree_lock()
{
	if [ "${wt_locked:-0}" = 1 ]; then
		exec 9>&-
		wt_locked=
	fi
}

release_build_state()
{
	sched_release_all
	release_worktree_lock
}

prepare_worktree_profile()
{
	_profile_out=$("$here/worktree-profile.sh" ensure) || exit 1
	eval "$_profile_out"
}

acquire_worktree_state()
{
	_owner=$1
	_with_slot=$2
	_prio=${XMMS_BUILD_PRIORITY:-interactive}
	exec 9>> "$cache_dir/native-build.lock"
	if ! flock -w "$XMMS_SLOT_WAIT_SECS" 9; then
		echo "dev-just: timed out after ${XMMS_SLOT_WAIT_SECS}s waiting for the native build lock" >&2
		return 1
	fi
	wt_locked=1
	if [ "$_with_slot" = 1 ]; then
		if sched_acquire native "$_prio" "$_owner"; then
			:
		else
			_rc=$?
			if [ "$_rc" -eq 124 ]; then
				echo "dev-just: timed out after ${XMMS_SLOT_WAIT_SECS}s waiting for the native build slot; see $XMMS_SCHED_DIR/events.log" >&2
			else
				echo "dev-just: cannot request the native build slot (priority '$_prio' is interactive or background)" >&2
			fi
			release_build_state
			return "$_rc"
		fi
	fi
	return 0
}

make_log_path()
{
	_log_action=$1
	_log_profile=$2
	mkdir -p "$logs_dir" || return 1
	_stamp=$(date -u +%Y%m%dT%H%M%SZ)
	if [ -n "$_log_profile" ]; then
		printf '%s/%s-meson-%s-%s.log\n' \
			"$logs_dir" "$_stamp" "$_log_profile" "$_log_action"
	else
		printf '%s/%s-meson-%s.log\n' "$logs_dir" "$_stamp" "$_log_action"
	fi
}

make_unique_log_path()
{
	_log_action=$1
	_log_profile=$2
	mkdir -p "$logs_dir" || return 1
	_stamp=$(date -u +%Y%m%dT%H%M%SZ)
	if [ -n "$_log_profile" ]; then
		printf '%s/%s-meson-%s-%s-%s.log\n' \
			"$logs_dir" "$_stamp" "$_log_profile" "$_log_action" "$$"
	else
		printf '%s/%s-meson-%s-%s.log\n' \
			"$logs_dir" "$_stamp" "$_log_action" "$$"
	fi
}

report_operation_failure()
{
	_label=$1
	_log=$2
	_rc=$3
	_secs=$4
	if [ "$_rc" -eq 124 ]; then
		echo "dev-just: $_label exceeded ${_secs}s; killed; see $_log" >&2
	else
		echo "dev-just: $_label failed; see $_log" >&2
	fi
}

build_jobs()
{
	_requested=${XMMS_BUILD_JOBS:-$XMMS_NATIVE_MAX_JOBS}
	case $_requested in
		''|*[!0-9]*|0)
			echo "dev-just: XMMS_BUILD_JOBS must be a positive integer" >&2
			exit 2
			;;
	esac
	cap_jobs "$_requested" "$XMMS_NATIVE_MAX_JOBS"
}

build_profile_for_launch()
{
	_bfl_profile=$1
	_bfl_owner_prefix=$2
	prepare_worktree_profile
	dev_meson_check_normal_profile "$_bfl_profile" || exit $?
	_bfl_owner="$_bfl_owner_prefix:$id:$_bfl_profile"
	trap release_build_state EXIT
	trap 'exit 130' INT
	trap 'exit 143' TERM
	built_log=$(make_log_path build "$_bfl_profile") || exit 1
	acquire_worktree_state "$_bfl_owner" 1 || exit $?
	dev_meson_configure_ccache "$root" "$_bfl_profile" || exit $?
	_bfl_jobs=$(build_jobs)
	_bfl_op="meson build ($_bfl_profile)"
	if bounded_log "$XMMS_NATIVE_BUILD_SECS" "$_bfl_op" "$built_log" \
		"$here/dev-meson.sh" build "$_bfl_profile" "$_bfl_jobs"; then
		sched_release native
		release_worktree_lock
	else
		_bfl_rc=$?
		sched_release native
		release_worktree_lock
		report_operation_failure "$_bfl_op" "$built_log" "$_bfl_rc" \
			"$XMMS_NATIVE_BUILD_SECS"
		exit 1
	fi
}

cmd_setup()
{
	if [ "$#" -gt 1 ]; then
		echo "dev-just: setup takes at most one profile argument" >&2
		exit 2
	fi
	_profile=${1:-debug}
	dev_meson_require_profile "$_profile" || exit 2
	prepare_worktree_profile
	trap release_build_state EXIT
	trap 'exit 130' INT
	trap 'exit 143' TERM
	_log=$(make_log_path setup "$_profile") || exit 1
	acquire_worktree_state "just-setup:$id:$_profile" 1 || exit $?
	dev_meson_configure_ccache "$root" "$_profile" || exit $?
	_op="meson setup ($_profile)"
	if bounded_log "$XMMS_NATIVE_BUILD_SECS" "$_op" "$_log" \
		"$here/dev-meson.sh" setup "$_profile"; then
		sched_release native
		release_worktree_lock
		echo "dev-just: configured build/$_profile (log: $_log)"
	else
		_rc=$?
		sched_release native
		release_worktree_lock
		report_operation_failure "$_op" "$_log" "$_rc" \
			"$XMMS_NATIVE_BUILD_SECS"
		exit 1
	fi
}

cmd_build()
{
	if [ "$#" -gt 1 ]; then
		echo "dev-just: build takes at most one profile argument" >&2
		exit 2
	fi
	_profile=${1:-debug}
	dev_meson_require_profile "$_profile" || exit 2
	prepare_worktree_profile
	dev_meson_check_normal_profile "$_profile" || exit $?
	trap release_build_state EXIT
	trap 'exit 130' INT
	trap 'exit 143' TERM
	_log=$(make_log_path build "$_profile") || exit 1
	acquire_worktree_state "just-build:$id:$_profile" 1 || exit $?
	dev_meson_configure_ccache "$root" "$_profile" || exit $?
	_jobs=$(build_jobs)
	_op="meson build ($_profile)"
	if bounded_log "$XMMS_NATIVE_BUILD_SECS" "$_op" "$_log" \
		"$here/dev-meson.sh" build "$_profile" "$_jobs"; then
		sched_release native
		release_worktree_lock
		echo "dev-just: build is up to date (profile: $_profile, log: $_log)"
	else
		_rc=$?
		sched_release native
		release_worktree_lock
		report_operation_failure "$_op" "$_log" "$_rc" \
			"$XMMS_NATIVE_BUILD_SECS"
		exit 1
	fi
}

cmd_run()
{
	_profile=debug
	if [ "$#" -gt 0 ] && [ "$1" = -- ]; then
		shift
	fi
	if [ "$#" -gt 0 ] && dev_meson_profile_valid "$1"; then
		_profile=$1
		shift
	fi
	dev_meson_require_profile "$_profile" || exit 2
	build_profile_for_launch "$_profile" 'just-run'
	_player=$root/build/$_profile/xmms/xmms-classic
	if [ ! -x "$_player" ]; then
		echo "dev-just: $_player is missing after the build; see $built_log" >&2
		exit 1
	fi
	exec env -u XMMS_SOCKET_ABSTRACT \
		XMMS_USER_DIR="$user_dir" \
		TMPDIR="$tmp_dir" \
		"$_player" "$@"
}

cmd_clean()
{
	if [ "$#" -gt 1 ]; then
		echo "dev-just: clean takes at most one profile argument" >&2
		exit 2
	fi
	_profile=${1:-debug}
	dev_meson_require_profile "$_profile" || exit 2
	prepare_worktree_profile
	trap release_build_state EXIT
	trap 'exit 130' INT
	trap 'exit 143' TERM
	_log=$(make_log_path clean "$_profile") || exit 1
	acquire_worktree_state "just-clean:$id:$_profile" 0 || exit $?
	_op="meson clean ($_profile)"
	if bounded_log "$XMMS_NATIVE_BUILD_SECS" "$_op" "$_log" \
		"$here/dev-meson.sh" clean "$_profile"; then
		release_worktree_lock
		echo "dev-just: cleaned generated artifacts in build/$_profile (log: $_log)"
	else
		_rc=$?
		release_worktree_lock
		report_operation_failure "$_op" "$_log" "$_rc" \
			"$XMMS_NATIVE_BUILD_SECS"
		exit 1
	fi
}

cmd_distclean()
{
	if [ "$#" -ne 0 ]; then
		echo "dev-just: distclean takes no arguments" >&2
		exit 2
	fi
	prepare_worktree_profile
	trap release_build_state EXIT
	trap 'exit 130' INT
	trap 'exit 143' TERM
	_log=$(make_log_path distclean '') || exit 1
	acquire_worktree_state "just-distclean:$id" 0 || exit $?
	_op='meson distclean'
	if bounded_log "$XMMS_NATIVE_BUILD_SECS" "$_op" "$_log" \
		"$here/dev-meson.sh" distclean; then
		release_worktree_lock
		echo "dev-just: removed known profile build directories (log: $_log)"
	else
		_rc=$?
		release_worktree_lock
		report_operation_failure "$_op" "$_log" "$_rc" \
			"$XMMS_NATIVE_BUILD_SECS"
		exit 1
	fi
}

run_profile_tests()
{
	_rpt_profile=$1
	_rpt_owner=$2
	_rpt_label=$3
	shift 3
	if [ "$#" -gt 0 ] && [ "$1" = -- ]; then
		shift
	fi
	build_profile_for_launch "$_rpt_profile" "$_rpt_owner"
	_rpt_log=$(make_unique_log_path test "$_rpt_profile") || exit 1
	_rpt_op="meson test ($_rpt_label, profile: $_rpt_profile)"
	if bounded_log "$XMMS_FOCUSED_RUN_SECS" "$_rpt_op" "$_rpt_log" \
		meson test -C "$root/build/$_rpt_profile" --no-rebuild \
		--print-errorlogs "$@"; then
		cat "$_rpt_log"
		echo "dev-just: $_rpt_op passed (log: $_rpt_log)"
	else
		_rpt_rc=$?
		cat "$_rpt_log" >&2
		report_operation_failure "$_rpt_op" "$_rpt_log" "$_rpt_rc" \
			"$XMMS_FOCUSED_RUN_SECS"
		exit 1
	fi
}

cmd_test()
{
	_profile=${XMMS_PROFILE:-debug}
	dev_meson_require_profile "$_profile" || exit 2
	if [ "$#" -gt 0 ] && [ "$1" = -- ]; then
		shift
	fi
	if [ "$#" -eq 0 ]; then
		echo "dev-just: no test names given; running the canonical smoke suite"
		run_profile_tests "$_profile" 'just-test' \
			'smoke suite' --suite smoke
	else
		run_profile_tests "$_profile" 'just-test' \
			'focused tests' "$@"
	fi
}

cmd_test_suite()
{
	if [ "$#" -ne 1 ]; then
		echo "dev-just: test-suite takes exactly one suite name" >&2
		exit 2
	fi
	_suite=$1
	case $_suite in
		unit|integration|plugins|audio|ui|pixel|smoke|packaging|portability)
			;;
		*)
			echo "dev-just: unknown test suite '$_suite'; expected one of: unit, integration, plugins, audio, ui, pixel, smoke, packaging, portability" >&2
			exit 2
			;;
	esac
	_profile=${XMMS_PROFILE:-debug}
	dev_meson_require_profile "$_profile" || exit 2
	run_profile_tests "$_profile" 'just-test-suite' \
		"suite $_suite" --suite "$_suite"
}

cmd_smoke()
{
	if [ "$#" -ne 0 ]; then
		echo "dev-just: smoke takes no arguments" >&2
		exit 2
	fi
	_profile=${XMMS_PROFILE:-debug}
	dev_meson_require_profile "$_profile" || exit 2
	run_profile_tests "$_profile" 'just-smoke' \
		'smoke suite' --suite smoke
}

cmd_bench_build()
{
	prepare_worktree_profile
	mkdir -p "$root/build/bench-build" || exit 1
	_log=$(make_unique_log_path bench-build '') || exit 1
	_jobs=$(build_jobs)
	_op='bench-build'
	if bounded_log "$XMMS_FOCUSED_RUN_SECS" "$_op" "$_log" \
		python3 "$here/bench-build.py" \
		--out "$root/build/bench-build/results.json" \
		--sections metadata,native \
		--configs default \
		--native-reps 1 \
		--jobs "$_jobs" "$@"; then
		cat "$_log"
		echo "dev-just: bench-build finished; results: build/bench-build/results.json (log: $_log)"
	else
		_rc=$?
		cat "$_log" >&2
		report_operation_failure "$_op" "$_log" "$_rc" \
			"$XMMS_FOCUSED_RUN_SECS"
		exit 1
	fi
}

resolve_debugger()
{
	if [ -n "${XMMS_DEBUGGER:-}" ]; then
		if ! command -v "$XMMS_DEBUGGER" >/dev/null 2>&1; then
			echo "dev-just: XMMS_DEBUGGER '$XMMS_DEBUGGER' was not found; install gdb (sudo apt install gdb) or set XMMS_DEBUGGER to gdb or lldb" >&2
			exit 127
		fi
		printf '%s\n' "$XMMS_DEBUGGER"
		return 0
	fi
	if command -v gdb >/dev/null 2>&1; then
		printf 'gdb\n'
		return 0
	fi
	if command -v lldb >/dev/null 2>&1; then
		printf 'lldb\n'
		return 0
	fi
	echo "dev-just: no debugger found; install gdb (sudo apt install gdb) or set XMMS_DEBUGGER to gdb or lldb" >&2
	exit 127
}

debug_target_for_mode()
{
	case $1 in
		player) printf '%s\n' "$root/build/$2/xmms/xmms-classic" ;;
		prefs) printf '%s\n' "$root/build/$2/prefs/xmms-prefs" ;;
		vis) printf '%s\n' "$root/build/$2/vis/xmms-vis" ;;
	esac
}

launch_debugger()
{
	_target=$1
	shift
	_debugger=$(resolve_debugger) || exit $?
	case ${_debugger##*/} in
		*lldb*)
			exec env -u XMMS_SOCKET_ABSTRACT \
				XMMS_USER_DIR="$user_dir" \
				TMPDIR="$tmp_dir" \
				"$_debugger" -- "$_target" "$@"
			;;
		*)
			exec env -u XMMS_SOCKET_ABSTRACT \
				XMMS_USER_DIR="$user_dir" \
				TMPDIR="$tmp_dir" \
				"$_debugger" --args "$_target" "$@"
			;;
	esac
}

cmd_debug_mode()
{
	_mode=$1
	shift
	_profile=debug
	if [ "$#" -gt 0 ] && [ "$1" = -- ]; then
		shift
	fi
	if [ "$#" -gt 0 ] && dev_meson_profile_valid "$1"; then
		_profile=$1
		shift
	fi
	dev_meson_require_profile "$_profile" || exit 2
	case $_mode in
		player) _target=$(debug_target_for_mode player "$_profile") ;;
		prefs) _target=$(debug_target_for_mode prefs "$_profile") ;;
		vis) _target=$(debug_target_for_mode vis "$_profile") ;;
	esac
	build_profile_for_launch "$_profile" "just-debug-$_mode"
	if [ ! -x "$_target" ]; then
		echo "dev-just: $_target is missing after the build; see $built_log" >&2
		exit 1
	fi
	launch_debugger "$_target" "$@"
}

cmd_debug()
{
	cmd_debug_mode player "$@"
}

cmd_debug_prefs()
{
	cmd_debug_mode prefs "$@"
}

cmd_debug_vis()
{
	cmd_debug_mode vis "$@"
}

cmd_debug_test()
{
	if [ "$#" -lt 1 ]; then
		echo "usage: just debug-test <name> [args...]" >&2
		exit 2
	fi
	_name=$1
	shift
	case $_name in
		''|*/*|.|..)
			echo "dev-just: invalid test name '$_name'" >&2
			exit 2
			;;
		*[!A-Za-z0-9._-]*)
			echo "dev-just: invalid test name '$_name'" >&2
			exit 2
			;;
	esac
	_profile=${XMMS_PROFILE:-debug}
	dev_meson_require_profile "$_profile" || exit 2
	build_profile_for_launch "$_profile" 'just-debug-test'
	_target="$root/build/$_profile/tests/$_name"
	if [ ! -x "$_target" ]; then
		if [ -f "$root/tests/$_name.sh" ]; then
			echo "dev-just: test '$_name' is shell-backed (tests/$_name.sh); debug-test only runs compiled test executables. Use 'just test $_name' for shell tests." >&2
		else
			echo "dev-just: compiled test '$_name' was not found at $_target; pass a compiled test name (not a shell-only check)" >&2
		fi
		exit 1
	fi
	cd "$root/build/$_profile/tests" || exit 1
	launch_debugger "$_target" "$@"
}

cmd_clangd()
{
	if [ "$#" -gt 1 ]; then
		echo "dev-just: clangd takes at most one profile argument" >&2
		exit 2
	fi
	_profile=${1:-debug}
	dev_meson_require_profile "$_profile" || exit 2
	_dir=$root/build/$_profile
	if [ ! -f "$_dir/build.ninja" ] ||
		[ ! -f "$_dir/compile_commands.json" ]; then
		cmd_setup "$_profile"
	fi
	dev_meson_check_normal_profile "$_profile" || exit 2
	if [ ! -f "$_dir/compile_commands.json" ]; then
		echo "dev-just: build/$_profile/compile_commands.json is missing after setup" >&2
		exit 1
	fi
	{
		printf '# Generated by just clangd; local only and gitignored.\n'
		printf 'CompileFlags:\n'
		printf '  CompilationDatabase: build/%s\n' "$_profile"
	} > "$root/.clangd"
	echo "dev-just: wrote .clangd with relative CompilationDatabase build/$_profile"
	if ! command -v clangd >/dev/null 2>&1; then
		echo "dev-just: clangd is not installed (optional; sudo apt install clangd)"
	fi
}

mcp_prefix_has_files()
{
	_mp_prefix=$1
	[ -n "$_mp_prefix" ] &&
		[ -f "$_mp_prefix/include/gtk-mcp-agent.h" ] &&
		[ -e "$_mp_prefix/lib/libgtk_mcp_agent_capi.so" ]
}

mcp_pkgconfig_check()
{
	command -v pkg-config >/dev/null 2>&1 || return 1
	pkg-config --exists 'gtk-mcp-agent >= 0.3.1' 2>/dev/null || return 1
	_cflags=$(pkg-config --cflags gtk-mcp-agent 2>/dev/null) || return 1
	_libs=$(pkg-config --libs gtk-mcp-agent 2>/dev/null) || return 1
	_cc=cc
	if [ -n "${CC:-}" ]; then
		for _cand in $CC; do
			case $_cand in
				ccache) continue ;;
				*) _cc=$_cand; break ;;
			esac
		done
	fi
	command -v "$_cc" >/dev/null 2>&1 || return 0
	_tmp=$(mktemp -d "${TMPDIR:-/tmp}/xmms-mcp-check.XXXXXX") || return 1
	cat > "$_tmp/check.c" <<'CHECK'
#include <gtk-mcp-agent.h>
int main(void)
{
	gtk_mcp_agent_attach((GtkApplication *) 0);
	return 0;
}
CHECK
	_gtk_cflags=$(pkg-config --cflags gtk4 2>/dev/null) || _gtk_cflags=
	_gtk_libs=$(pkg-config --libs gtk4 2>/dev/null) || _gtk_libs=
	# shellcheck disable=SC2086
	if "$_cc" "$_tmp/check.c" $_gtk_cflags $_cflags \
		-o "$_tmp/check" $_gtk_libs $_libs >/dev/null 2>&1; then
		rm -rf "$_tmp"
		return 0
	fi
	rm -rf "$_tmp"
	return 1
}

detect_gtk_mcp()
{
	GM_PREFIX=
	GM_LIBDIR=
	if [ -n "${XMMS_GTK_MCP_PREFIX:-}" ]; then
		if ! mcp_prefix_has_files "$XMMS_GTK_MCP_PREFIX"; then
			echo "dev-just: XMMS_GTK_MCP_PREFIX=$XMMS_GTK_MCP_PREFIX is missing include/gtk-mcp-agent.h or lib/libgtk_mcp_agent_capi.so" >&2
			return 1
		fi
		GM_PREFIX=$XMMS_GTK_MCP_PREFIX
		GM_LIBDIR=$XMMS_GTK_MCP_PREFIX/lib
		return 0
	fi
	if mcp_pkgconfig_check; then
		GM_PREFIX=$(pkg-config --variable=prefix gtk-mcp-agent 2>/dev/null || :)
		GM_LIBDIR=$(pkg-config --variable=libdir gtk-mcp-agent 2>/dev/null || :)
		return 0
	fi
	if mcp_prefix_has_files "${HOME:-}/.local"; then
		GM_PREFIX=${HOME}/.local
		GM_LIBDIR=${HOME}/.local/lib
		return 0
	fi
	for _mp_prefix in /usr/local /usr; do
		if [ -f "$_mp_prefix/include/gtk-mcp-agent.h" ]; then
			if [ -e "$_mp_prefix/lib/libgtk_mcp_agent_capi.so" ]; then
				GM_PREFIX=$_mp_prefix
				GM_LIBDIR=$_mp_prefix/lib
				return 0
			fi
			for _mp_libdir in "$_mp_prefix/lib64" \
				"$_mp_prefix/lib/x86_64-linux-gnu" \
				"$_mp_prefix/lib/aarch64-linux-gnu"; do
				if [ -e "$_mp_libdir/libgtk_mcp_agent_capi.so" ]; then
					GM_PREFIX=
					GM_LIBDIR=$_mp_libdir
					return 0
				fi
			done
		fi
	done
	return 1
}

report_missing_gtk_mcp()
{
	echo "dev-just: gtk-mcp development files were not found; nothing was installed." >&2
	echo "dev-just: need gtk-mcp-agent >= 0.3.1 (pkg-config) or include/gtk-mcp-agent.h and lib/libgtk_mcp_agent_capi.so under XMMS_GTK_MCP_PREFIX or \$HOME/.local." >&2
}

cmd_setup_mcp()
{
	if [ "$#" -ne 0 ]; then
		echo "dev-just: setup-mcp takes no arguments" >&2
		exit 2
	fi
	if ! detect_gtk_mcp; then
		report_missing_gtk_mcp
		exit 1
	fi
	prepare_worktree_profile
	trap release_build_state EXIT
	trap 'exit 130' INT
	trap 'exit 143' TERM
	_log=$(make_unique_log_path setup-mcp '') || exit 1
	acquire_worktree_state "just-setup-mcp:$id" 1 || exit $?
	dev_meson_configure_ccache "$root" mcp || exit $?
	_op='meson setup (build/mcp)'
	if bounded_log "$XMMS_NATIVE_BUILD_SECS" "$_op" "$_log" \
		"$here/dev-meson.sh" setup-mcp "$GM_PREFIX"; then
		sched_release native
		release_worktree_lock
		echo "dev-just: configured build/mcp (isolated gtk-mcp build; prefix: ${GM_PREFIX:-auto}; log: $_log)"
	else
		_rc=$?
		sched_release native
		release_worktree_lock
		report_operation_failure "$_op" "$_log" "$_rc" \
			"$XMMS_NATIVE_BUILD_SECS"
		exit 1
	fi
}

cmd_run_mcp()
{
	if [ "$#" -gt 0 ] && [ "$1" = -- ]; then
		shift
	fi
	if ! detect_gtk_mcp; then
		report_missing_gtk_mcp
		exit 1
	fi
	if [ -z "$GM_LIBDIR" ]; then
		_gm_lib=$(cc -print-file-name=libgtk_mcp_agent_capi.so 2>/dev/null || :)
		case $_gm_lib in
			/*)
				if [ -f "$_gm_lib" ]; then
					GM_LIBDIR=${_gm_lib%/*}
				fi
				;;
		esac
	fi
	prepare_worktree_profile
	trap release_build_state EXIT
	trap 'exit 130' INT
	trap 'exit 143' TERM
	built_log=$(make_unique_log_path build-mcp '') || exit 1
	acquire_worktree_state "just-run-mcp:$id" 1 || exit $?
	dev_meson_configure_ccache "$root" mcp || exit $?
	_jobs=$(build_jobs)
	_op='meson build (build/mcp)'
	if bounded_log "$XMMS_NATIVE_BUILD_SECS" "$_op" "$built_log" \
		"$here/dev-meson.sh" build-mcp "$GM_PREFIX" "$_jobs"; then
		sched_release native
		release_worktree_lock
	else
		_rc=$?
		sched_release native
		release_worktree_lock
		report_operation_failure "$_op" "$built_log" "$_rc" \
			"$XMMS_NATIVE_BUILD_SECS"
		exit 1
	fi
	_player=$root/build/mcp/xmms/xmms-classic
	if [ ! -x "$_player" ]; then
		echo "dev-just: $_player is missing after the build; see $built_log" >&2
		exit 1
	fi
	if [ -n "$GM_LIBDIR" ]; then
		LD_LIBRARY_PATH="${GM_LIBDIR}${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
		export LD_LIBRARY_PATH
		echo "dev-just: launching build/mcp/xmms/xmms-classic (gtk-mcp runtime path: $GM_LIBDIR)"
	else
		echo "dev-just: launching build/mcp/xmms/xmms-classic (gtk-mcp on the default runtime path)"
	fi
	exec env -u XMMS_SOCKET_ABSTRACT \
		XMMS_USER_DIR="$user_dir" \
		TMPDIR="$tmp_dir" \
		"$_player" "$@"
}

command=${1:-}
case $command in
	setup) shift; cmd_setup "$@" ;;
	build) shift; cmd_build "$@" ;;
	run) shift; cmd_run "$@" ;;
	clean) shift; cmd_clean "$@" ;;
	distclean) shift; cmd_distclean "$@" ;;
	test) shift; cmd_test "$@" ;;
	test-suite) shift; cmd_test_suite "$@" ;;
	smoke) shift; cmd_smoke "$@" ;;
	bench-build) shift; cmd_bench_build "$@" ;;
	debug) shift; cmd_debug "$@" ;;
	debug-prefs) shift; cmd_debug_prefs "$@" ;;
	debug-vis) shift; cmd_debug_vis "$@" ;;
	debug-test) shift; cmd_debug_test "$@" ;;
	clangd) shift; cmd_clangd "$@" ;;
	setup-mcp) shift; cmd_setup_mcp "$@" ;;
	run-mcp) shift; cmd_run_mcp "$@" ;;
	*)
		echo "usage: dev-just.sh doctor|setup|build|run|clean|distclean|test|test-suite|smoke|bench-build|debug|debug-prefs|debug-vis|debug-test|clangd|setup-mcp|run-mcp ..." >&2
		exit 2
		;;
esac
