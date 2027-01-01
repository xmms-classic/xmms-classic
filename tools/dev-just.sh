#!/bin/sh
# Backend for the optional Just commands (Justfile). Meson profiles live
# under build/<profile>/ and keep the worktree development profile separate.
# Builds, tests, benchmarks and runs use the same scheduler, bounds,
# per-worktree lock and bounded logs as just build/run; cleanup is limited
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

# Compiled smoke tests used by the bounded sanitizer and Valgrind diagnostics.
diagnostic_smoke_tests='test-xentry test-util-header test-xmms-paths
	test-charset-repair test-ctrlproto test-ctrlsocket-address test-text-filter
	test-jtf-search test-eq-state test-vis-frame'

wt_locked=
test_verbose=0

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
	if [ -z "${id:-}" ] || [ -z "${user_dir:-}" ] ||
		[ -z "${tmp_dir:-}" ] || [ -z "${logs_dir:-}" ] ||
		[ -z "${runs_dir:-}" ] || [ -z "${cache_dir:-}" ]; then
		echo "dev-just: incomplete worktree profile from worktree-profile.sh; refusing to launch" >&2
		exit 1
	fi
	case $user_dir:$tmp_dir:$logs_dir:$cache_dir in
		/*:/*:/*:/*) ;;
		*)
			echo "dev-just: worktree profile paths must be absolute; refusing to launch" >&2
			exit 1
			;;
	esac
}

canonical_dir()
{
	(CDPATH= cd -- "$1" 2>/dev/null && pwd -P)
}

paths_overlap()
{
	case $1 in
		"$2"|"$2"/*) return 0 ;;
	esac
	case $2 in
		"$1"|"$1"/*) return 0 ;;
	esac
	return 1
}

prepare_mcp_profile()
{
	if ! _mcp_out=$("$here/worktree-profile.sh" mcp-ensure); then
		echo "dev-just: cannot establish the isolated MCP profile; refusing to fall back to development or installed settings" >&2
		exit 1
	fi
	eval "$_mcp_out"
	if [ -z "${id:-}" ] || [ -z "${user_dir:-}" ] ||
		[ -z "${tmp_dir:-}" ] || [ -z "${logs_dir:-}" ] ||
		[ -z "${runs_dir:-}" ] || [ -z "${cache_dir:-}" ] ||
		[ -z "${active_file:-}" ] || [ -z "${base_user_dir:-}" ] ||
		[ -z "${base_tmp_dir:-}" ] || [ -z "${mcp_dir:-}" ]; then
		echo "dev-just: incomplete MCP profile from worktree-profile.sh; refusing to launch" >&2
		exit 1
	fi
	case $user_dir:$tmp_dir:$logs_dir:$cache_dir:$active_file:$mcp_dir in
		/*:/*:/*:/*:/*:/*) ;;
		*)
			echo "dev-just: MCP profile paths must be absolute; refusing to launch" >&2
			exit 1
			;;
	esac
	_prof_root=${base_user_dir%/*}
	_base_user_real=$(canonical_dir "$base_user_dir")
	_base_tmp_real=$(canonical_dir "$base_tmp_dir")
	_user_real=$(canonical_dir "$user_dir")
	_tmp_real=$(canonical_dir "$tmp_dir")
	_home_xmms=${HOME:-}/.xmms
	_home_xmms_real=$(canonical_dir "$_home_xmms")
	if [ "$user_dir" = "$base_user_dir" ] ||
		[ "$tmp_dir" = "$base_tmp_dir" ] ||
		[ "$user_dir" = "$_home_xmms" ] ||
		[ -L "$_prof_root" ] || [ -L "$base_user_dir" ] ||
		[ -L "$base_tmp_dir" ] || [ -L "$mcp_dir" ] ||
		[ -L "$user_dir" ] || [ -L "$tmp_dir" ] ||
		[ -L "$logs_dir" ] || [ -L "$runs_dir" ] ||
		[ ! -d "$user_dir" ] || [ ! -d "$tmp_dir" ] ||
		[ ! -w "$user_dir" ] || [ ! -w "$tmp_dir" ] ||
		[ -z "${_base_user_real:-}" ] || [ -z "${_base_tmp_real:-}" ] ||
		[ -z "${_user_real:-}" ] || [ -z "${_tmp_real:-}" ]; then
		echo "dev-just: inspection profile isolation could not be established; refusing to fall back to development or installed settings" >&2
		exit 1
	fi
	if paths_overlap "$_user_real" "$_base_user_real" ||
		paths_overlap "$_user_real" "$_base_tmp_real" ||
		paths_overlap "$_tmp_real" "$_base_user_real" ||
		paths_overlap "$_tmp_real" "$_base_tmp_real" ||
		paths_overlap "$_user_real" "$_tmp_real" ||
		{ [ -n "${_home_xmms_real:-}" ] &&
		paths_overlap "$_user_real" "$_home_xmms_real"; } ||
		{ [ -n "${_home_xmms_real:-}" ] &&
		paths_overlap "$_tmp_real" "$_home_xmms_real"; }; then
		echo "dev-just: inspection profile isolation could not be established; refusing to fall back to development or installed settings" >&2
		exit 1
	fi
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
	echo "dev-just: $_bfl_op started (log: $built_log)"
	if [ "${XMMS_STREAM_BUILD:-0}" = 1 ]; then
		_bfl_runner=bounded_log_tee
	else
		_bfl_runner=bounded_log
	fi
	if "$_bfl_runner" "$XMMS_NATIVE_BUILD_SECS" "$_bfl_op" "$built_log" \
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
	echo "dev-just: $_bfl_op finished"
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
	XMMS_STREAM_BUILD=1
	build_profile_for_launch "$_profile" 'just-run'
	_player=$root/build/$_profile/xmms/xmms-classic
	if [ ! -x "$_player" ]; then
		echo "dev-just: $_player is missing after the build; see $built_log" >&2
		exit 1
	fi
	echo "dev-just: launching $_player (profile: $_profile, user dir: $user_dir)"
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

test_verbose_enabled()
{
	if [ "${test_verbose:-0}" = 1 ]; then
		return 0
	fi
	case ${XMMS_VERBOSE:-} in
		''|0|false|no|off)
			return 1
			;;
	esac
	return 0
}

short_path()
{
	_short_input=$1
	case $_short_input in
		"$root"/*)
			printf '%s\n' "${_short_input#"$root"/}"
			;;
		"${HOME:-/nonexistent}"/*)
			printf '~/%s\n' \
				"${_short_input#"${HOME:-/nonexistent}"/}"
			;;
		*)
			printf '%s\n' "$_short_input"
			;;
	esac
}

summarize_test_log()
{
	_sum_log=$1
	_sum_op=$2
	awk -v op="$_sum_op" '
		function add_name(kind, name, key) {
			key = kind SUBSEP name
			if (key in seen) {
				return
			}
			seen[key] = 1
			if (kind == "skip") {
				skip_names = skip_names " " name
			} else {
				fail_names = fail_names " " name
			}
		}
		{
			line = $0
			sub(/^[ \t]+/, "", line)
			if (line ~ /^Ok:[ \t]+[0-9]+/) {
				split(line, fields, /[ \t]+/)
				ok += fields[2]
				found = 1
			} else if (line ~ /^Fail:[ \t]+[0-9]+/) {
				split(line, fields, /[ \t]+/)
				fail += fields[2]
				found = 1
			} else if (line ~ /^Skipped:[ \t]+[0-9]+/) {
				split(line, fields, /[ \t]+/)
				skipped += fields[2]
				found = 1
			} else if (line ~ /^[0-9]+\/[0-9]+[ \t]+/) {
				split(line, fields, /[ \t]+/)
				if (fields[3] == "SKIP") {
					add_name("skip", fields[2])
				} else if (fields[3] == "FAIL" ||
					fields[3] == "TIMEOUT") {
					add_name("fail", fields[2])
				}
			}
		}
		END {
			if (!found) {
				exit 1
			}
			printf "dev-just: %s passed: Ok: %d, Fail: %d, Skipped: %d\n", \
				op, ok, fail, skipped
			if (skip_names != "") {
				print "dev-just: skipped:" skip_names
			}
			if (fail_names != "") {
				print "dev-just: failed:" fail_names
			}
		}
	' "$_sum_log"
}

print_test_log_locations()
{
	_ptl_log=$1
	awk -v root="$root/" '
		/^Full log written to / {
			path = substr($0, length("Full log written to ") + 1)
			if (index(path, root) == 1) {
				path = substr(path, length(root) + 1)
			}
			if (!(path in seen)) {
				seen[path] = 1
				print "dev-just: log: " path
			}
			found = 1
		}
		END {
			if (!found) {
				exit 1
			}
		}
	' "$_ptl_log"
}

run_built_profile_tests()
{
	_rbt_profile=$1
	_rbt_label=$2
	shift 2
	_rbt_log=$(make_unique_log_path test "$_rbt_profile") || exit 1
	_rbt_op="meson test ($_rbt_label, profile: $_rbt_profile)"
	_rbt_selection=
	if [ "${1:-}" = --selection ]; then
		_rbt_selection=$2
		shift 2
		set -- sh "$root/tools/meson-test-selection.sh" \
			"$root/build/$_rbt_profile" "$_rbt_selection" --no-rebuild
	else
		set -- meson test -C "$root/build/$_rbt_profile" --no-rebuild \
			--print-errorlogs "$@"
	fi
	if bounded_log "$XMMS_FOCUSED_RUN_SECS" "$_rbt_op" "$_rbt_log" "$@"; then
		_rbt_compact=0
		if test_verbose_enabled || [ -t 1 ]; then
			cat "$_rbt_log"
		elif summarize_test_log "$_rbt_log" "$_rbt_op"; then
			_rbt_compact=1
		else
			cat "$_rbt_log"
		fi
		if grep -Eq 'Skipped:[[:space:]]+[1-9]' "$_rbt_log"; then
			_skip_log="$root/build/$_rbt_profile/meson-logs/testlog.json"
			if [ "$_rbt_selection" = pr ]; then
				python3 "$here/test-skip-hints.py" \
					"build/$_rbt_profile" \
					"$root/build/$_rbt_profile/meson-logs/pr-core.json" \
					"$root/build/$_rbt_profile/meson-logs/pr-audio-fast.json" || :
			else
				python3 "$here/test-skip-hints.py" \
					"build/$_rbt_profile" "$_skip_log" || :
			fi
		fi
		if [ "$_rbt_compact" = 1 ]; then
			if ! print_test_log_locations "$_rbt_log"; then
				printf 'dev-just: log: %s\n' \
					"$(short_path "$_rbt_log")"
			fi
		else
			echo "dev-just: $_rbt_op passed (log: $_rbt_log)"
		fi
	else
		_rbt_rc=$?
		cat "$_rbt_log" >&2
		report_operation_failure "$_rbt_op" "$_rbt_log" "$_rbt_rc" \
			"$XMMS_FOCUSED_RUN_SECS"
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
	# Default builds stay player-only, so the selected tests' executables,
	# staged plugins and generated fixtures must be built on demand before
	# the bounded --no-rebuild run.
	freshen_profile_tests "$_rpt_profile" "$_rpt_owner" "$@"
	run_built_profile_tests "$_rpt_profile" "$_rpt_label" "$@"
}

# Build the on-demand artifacts for a named-test or --suite selection through
# the shared scheduler, per-worktree lock and bounded logs. Delegated pr/full
# selections freshen inside tools/meson-test-selection.sh instead.
freshen_profile_tests()
{
	_fpt_profile=$1
	_fpt_owner=$2
	shift 2
	_fpt_suites=
	_fpt_names=
	while [ "$#" -gt 0 ]; do
		case $1 in
			--suite)
				[ "$#" -ge 2 ] ||
					{ echo "dev-just: --suite needs a name" >&2; exit 2; }
				_fpt_suites="$_fpt_suites --suite $2"
				shift 2
				;;
			--*)
				shift
				;;
			*)
				_fpt_names="$_fpt_names $1"
				shift
				;;
		esac
	done
	# shellcheck disable=SC2086
	set -- $_fpt_names
	if [ -n "$_fpt_suites" ]; then
		# shellcheck disable=SC2086
		set -- "$@" $_fpt_suites
	elif [ "$#" -eq 0 ]; then
		return 0
	fi
	# Refresh Meson introspection before resolving so a meson.build change
	# (for example newly registered tests) is visible to the resolver.
	build_profile_ninja_targets "$_fpt_profile" "regen:$_fpt_owner"
	_fpt_targets=$(python3 "$here/test-selection-targets.py" \
		"$root/build/$_fpt_profile" "$@") || exit $?
	[ -n "$_fpt_targets" ] || return 0
	build_profile_ninja_targets "$_fpt_profile" "freshen:$_fpt_owner" \
		$_fpt_targets
}

# build_profile_targets variant for exact build.ninja output paths resolved by
# tools/test-selection-targets.py; `meson compile` cannot address
# custom-target stamps (plugin staging, generated fixtures).
build_profile_ninja_targets()
{
	_bpt_profile=$1
	_bpt_owner_prefix=$2
	shift 2
	prepare_worktree_profile
	dev_meson_check_normal_profile "$_bpt_profile" || exit $?
	_bpt_owner="$_bpt_owner_prefix:$id:$_bpt_profile"
	trap release_build_state EXIT
	trap 'exit 130' INT
	trap 'exit 143' TERM
	built_log=$(make_log_path build "$_bpt_profile") || exit 1
	acquire_worktree_state "$_bpt_owner" 1 || exit $?
	dev_meson_configure_ccache "$root" "$_bpt_profile" || exit $?
	_bpt_jobs=$(build_jobs)
	_bpt_op="meson freshen ($_bpt_profile)"
	if bounded_log "$XMMS_NATIVE_BUILD_SECS" "$_bpt_op" "$built_log" \
		"$here/dev-meson.sh" ninja-targets "$_bpt_profile" "$_bpt_jobs" "$@"; then
		sched_release native
		release_worktree_lock
	else
		_bpt_rc=$?
		sched_release native
		release_worktree_lock
		report_operation_failure "$_bpt_op" "$built_log" "$_bpt_rc" \
			"$XMMS_NATIVE_BUILD_SECS"
		exit 1
	fi
}

cmd_test()
{
	test_verbose=0
	_profile=${XMMS_PROFILE:-debug}
	dev_meson_require_profile "$_profile" || exit 2
	_test_names=
	_test_options=1
	while [ "$#" -gt 0 ]; do
		if [ "$_test_options" = 1 ]; then
			case $1 in
				--verbose)
					test_verbose=1
					shift
					continue
					;;
				--)
					_test_options=0
					shift
					continue
					;;
			esac
		fi
		_test_names="$_test_names
$1"
		shift
	done
	if [ -z "$_test_names" ]; then
		echo "dev-just: no test names given; running the canonical smoke suite"
		run_profile_tests "$_profile" 'just-test' \
			'smoke suite' --suite smoke
	else
		set -f
		# shellcheck disable=SC2086
		set -- $_test_names
		set +f
		run_profile_tests "$_profile" 'just-test' \
			'focused tests' "$@"
	fi
}

cmd_test_audio_library()
{
	if [ "$#" -lt 1 ] || [ -z "${1:-}" ]; then
		echo "dev-just: test-audio-library requires an explicit root directory" >&2
		exit 2
	fi
	_tal_root=$1
	shift
	if [ ! -d "$_tal_root" ]; then
		echo "dev-just: test-audio-library root is not a directory" >&2
		exit 2
	fi
	_tal_profile=${XMMS_PROFILE:-debug}
	dev_meson_require_profile "$_tal_profile" || exit 2
	build_profile_for_launch "$_tal_profile" 'just-test-audio-library'
	_tal_tool=$root/build/$_tal_profile/tools/xmms-audio-library
	if [ ! -x "$_tal_tool" ]; then
		echo "dev-just: $_tal_tool is missing after the build; see $built_log" >&2
		exit 1
	fi
	exec env -u XMMS_SOCKET_ABSTRACT \
		XMMS_USER_DIR="$tmp_dir" \
		TMPDIR="$tmp_dir" \
		"$_tal_tool" --plugin-dir "$root/build/$_tal_profile/plugins/Input" \
		"$_tal_root" "$@"
}

cmd_test_suite()
{
	test_verbose=0
	_suite=
	_suite_options=1
	while [ "$#" -gt 0 ]; do
		if [ "$_suite_options" = 1 ]; then
			case $1 in
				--verbose)
					test_verbose=1
					shift
					continue
					;;
				--)
					_suite_options=0
					shift
					continue
					;;
				--*)
					echo "dev-just: unknown test-suite option '$1'" >&2
					exit 2
					;;
			esac
		fi
		if [ -n "$_suite" ]; then
			echo "dev-just: test-suite takes exactly one suite name" >&2
			exit 2
		fi
		_suite=$1
		shift
	done
	if [ -z "$_suite" ]; then
		echo "dev-just: test-suite takes exactly one suite name" >&2
		exit 2
	fi
	_profile=${XMMS_PROFILE:-debug}
	dev_meson_require_profile "$_profile" || exit 2
	case $_suite in
		pr|full)
			build_profile_for_launch "$_profile" 'just-test-suite'
			run_built_profile_tests "$_profile" "suite $_suite" \
				--selection "$_suite"
			return
			;;
		unit|integration|plugins|audio|audio-stress|audio-fast|audio-standard|audio-full|audio-corrupt|audio-output|ui|pixel|smoke|packaging|portability|pr-deferred)
			;;
		*)
			echo "dev-just: unknown test suite '$_suite'; expected one of: pr, full, unit, integration, plugins, audio, audio-stress, audio-fast, audio-standard, audio-full, audio-corrupt, audio-output, ui, pixel, smoke, packaging, portability, pr-deferred" >&2
			exit 2
			;;
	esac
	run_profile_tests "$_profile" 'just-test-suite' \
		"suite $_suite" --suite "$_suite"
}

cmd_smoke()
{
	test_verbose=0
	while [ "$#" -gt 0 ]; do
		case $1 in
			--verbose)
				test_verbose=1
				shift
				;;
			--)
				shift
				if [ "$#" -ne 0 ]; then
					echo "dev-just: smoke takes no arguments" >&2
					exit 2
				fi
				;;
			*)
				echo "dev-just: smoke takes no arguments" >&2
				exit 2
				;;
		esac
	done
	_profile=${XMMS_PROFILE:-debug}
	dev_meson_require_profile "$_profile" || exit 2
	run_profile_tests "$_profile" 'just-smoke' \
		'smoke suite' --suite smoke
}

build_profile_targets()
{
	_bpt_profile=$1
	_bpt_owner_prefix=$2
	shift 2
	prepare_worktree_profile
	dev_meson_check_normal_profile "$_bpt_profile" || exit $?
	_bpt_owner="$_bpt_owner_prefix:$id:$_bpt_profile"
	trap release_build_state EXIT
	trap 'exit 130' INT
	trap 'exit 143' TERM
	built_log=$(make_log_path build "$_bpt_profile") || exit 1
	acquire_worktree_state "$_bpt_owner" 1 || exit $?
	dev_meson_configure_ccache "$root" "$_bpt_profile" || exit $?
	_bpt_jobs=$(build_jobs)
	_bpt_op="meson build ($_bpt_profile)"
	if bounded_log "$XMMS_NATIVE_BUILD_SECS" "$_bpt_op" "$built_log" \
		"$here/dev-meson.sh" build-targets "$_bpt_profile" "$_bpt_jobs" "$@"; then
		sched_release native
		release_worktree_lock
	else
		_bpt_rc=$?
		sched_release native
		release_worktree_lock
		report_operation_failure "$_bpt_op" "$built_log" "$_bpt_rc" \
			"$XMMS_NATIVE_BUILD_SECS"
		exit 1
	fi
}

diagnostic_validate_test_name()
{
	_dvtn_name=$1
	case $_dvtn_name in
		'' | */* | . | ..)
			echo "dev-just: invalid test name '$_dvtn_name'" >&2
			return 2
			;;
		*[!A-Za-z0-9._-]*)
			echo "dev-just: invalid test name '$_dvtn_name'" >&2
			return 2
			;;
	esac
	if [ -f "$root/tests/$_dvtn_name.sh" ]; then
		echo "dev-just: diagnostic recipes run compiled test executables; '$_dvtn_name' is shell-backed (tests/$_dvtn_name.sh)" >&2
		return 2
	fi
	return 0
}

diagnostic_compiler()
{
	_dc_cc=${CC:-}
	if [ -n "$_dc_cc" ]; then
		# shellcheck disable=SC2086
		set -- $_dc_cc
		while [ "$#" -gt 0 ]; do
			case $1 in
				ccache) shift ;;
				*)
					printf '%s\n' "$1"
					return 0
					;;
			esac
		done
	fi
	dev_meson_detect_compiler
}

diagnostic_tsan_available()
{
	_dta_cc=$(diagnostic_compiler 2>/dev/null) || return 1
	command -v "$_dta_cc" >/dev/null 2>&1 || return 1
	_dta_dir=$(mktemp -d "${TMPDIR:-/tmp}/xmms-tsan-probe.XXXXXX") || return 1
	cat >"$_dta_dir/probe.c" <<'PROBE'
int main(void)
{
	return 0;
}
PROBE
	if "$_dta_cc" -fsanitize=thread -o "$_dta_dir/probe" \
		"$_dta_dir/probe.c" >/dev/null 2>&1 &&
		"$_dta_dir/probe" >/dev/null 2>&1; then
		rm -rf "$_dta_dir"
		return 0
	fi
	rm -rf "$_dta_dir"
	return 1
}

run_just_recipe()
{
	_rjr_profile=$1
	shift
	if ! command -v just >/dev/null 2>&1; then
		echo "dev-just: the Just command runner is required to compose gate recipes" >&2
		return 127
	fi
	if [ -n "$_rjr_profile" ]; then
		XMMS_PROFILE=$_rjr_profile just --justfile "$root/Justfile" \
			--working-directory "$root" "$@"
	else
		just --justfile "$root/Justfile" --working-directory "$root" "$@"
	fi
}

gate_step()
{
	_gate_num=$1
	_gate_label=$2
	shift 2
	echo "dev-just: $gate_name: step $_gate_num/$gate_total: $_gate_label"
	_gate_status=0
	"$@" || _gate_status=$?
	if [ "$_gate_status" -ne 0 ]; then
		echo "dev-just: $gate_name failed at step $_gate_num/$gate_total: $_gate_label (exit $_gate_status)" >&2
		return "$_gate_status"
	fi
	echo "dev-just: $gate_name: step $_gate_num/$gate_total passed: $_gate_label"
	return 0
}

cmd_check()
{
	if [ "$#" -ne 0 ]; then
		echo "dev-just: check takes no arguments" >&2
		exit 2
	fi
	gate_name=check
	gate_total=3
	gate_step 1 'build (debug profile)' \
		run_just_recipe debug build debug || exit $?
	gate_step 2 'lint (Cppcheck and changed-code checks)' \
		run_just_recipe '' lint || exit $?
	gate_step 3 'smoke suite (debug profile)' \
		run_just_recipe debug smoke || exit $?
	echo "dev-just: check passed"
}

cmd_deep_check()
{
	if [ "$#" -ne 0 ]; then
		echo "dev-just: deep-check takes no arguments" >&2
		exit 2
	fi
	gate_name=deep-check
	gate_total=6
	gate_step 1 'AddressSanitizer smoke suite' \
		run_just_recipe '' asan || exit $?
	gate_step 2 'UndefinedBehaviorSanitizer smoke suite' \
		run_just_recipe '' ubsan || exit $?
	gate_step 3 'coverage unit suite and reports' \
		run_just_recipe '' coverage || exit $?
	gate_step 4 'controlled warning policy (GCC and Clang)' \
		run_just_recipe '' warning-policy || exit $?
	gate_step 5 'ThreadSanitizer smoke suite (skips if unsupported)' \
		run_just_recipe '' tsan || exit $?
	gate_step 6 'Valgrind memcheck smoke suite (skips if unavailable)' \
		run_just_recipe '' valgrind || exit $?
	echo "dev-just: deep-check passed"
}

cmd_warning_policy()
{
	if ! command -v python3 >/dev/null 2>&1; then
		echo "dev-just: warning-policy needs python3; nothing was installed" >&2
		exit 127
	fi
	prepare_worktree_profile
	trap release_build_state EXIT
	trap 'exit 130' INT
	trap 'exit 143' TERM
	_log=$(make_unique_log_path warning-policy '') || exit 1
	acquire_worktree_state "just-warning-policy:$id" 1 || exit $?
	_jobs=$(build_jobs)
	_op='controlled warning policy builds'
	if bounded_log "$XMMS_NATIVE_BUILD_SECS" "$_op" "$_log" \
		python3 "$here/check-warning-policy.py" --jobs "$_jobs" "$@"; then
		sched_release native
		release_worktree_lock
		cat "$_log"
		echo "dev-just: $_op passed (log: $_log)"
	else
		_rc=$?
		sched_release native
		release_worktree_lock
		cat "$_log" >&2
		report_operation_failure "$_op" "$_log" "$_rc" \
			"$XMMS_NATIVE_BUILD_SECS"
		exit 1
	fi
}

cmd_sanitizer()
{
	_san_profile=$1
	shift
	for _san_name in "$@"; do
		diagnostic_validate_test_name "$_san_name" || exit $?
	done
	prepare_worktree_profile
	if [ "$#" -gt 0 ]; then
		build_profile_targets "$_san_profile" "just-$_san_profile" "$@"
	else
		# shellcheck disable=SC2086
		build_profile_targets "$_san_profile" "just-$_san_profile" \
			$diagnostic_smoke_tests
	fi
	case $_san_profile in
		asan)
			ASAN_OPTIONS="abort_on_error=1:detect_leaks=1:suppressions=$root/tools/asan-suppressions.txt"
			LSAN_OPTIONS="suppressions=$root/tools/lsan-suppressions.txt:report_objects=0"
			export ASAN_OPTIONS LSAN_OPTIONS
			;;
		ubsan)
			UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1:suppressions=$root/tools/ubsan-suppressions.txt"
			export UBSAN_OPTIONS
			;;
		tsan)
			TSAN_OPTIONS="halt_on_error=1:second_deadlock_stack=1:suppressions=$root/tools/tsan-suppressions.txt"
			export TSAN_OPTIONS
			;;
	esac
	if [ "$#" -gt 0 ]; then
		run_profile_tests "$_san_profile" 'just-'"$_san_profile" \
			"focused $_san_profile tests" "$@"
	else
		set -f
		# shellcheck disable=SC2086
		set -- $diagnostic_smoke_tests
		set +f
		run_profile_tests "$_san_profile" 'just-'"$_san_profile" \
			"$_san_profile smoke suite" "$@"
	fi
}

cmd_asan()
{
	cmd_sanitizer asan "$@"
}

cmd_ubsan()
{
	cmd_sanitizer ubsan "$@"
}

cmd_tsan()
{
	if ! diagnostic_tsan_available; then
		echo "dev-just: skip tsan: the ThreadSanitizer runtime is unavailable or unsupported with the current C compiler; nothing was installed" >&2
		exit 0
	fi
	cmd_sanitizer tsan "$@"
}

cmd_valgrind()
{
	for _vg_name in "$@"; do
		diagnostic_validate_test_name "$_vg_name" || exit $?
	done
	_vg_bin=${XMMS_VALGRIND:-valgrind}
	if ! command -v "$_vg_bin" >/dev/null 2>&1 ||
		! "$_vg_bin" --version >/dev/null 2>&1; then
		echo "dev-just: skip valgrind: valgrind is unavailable or unsupported (Ubuntu: sudo apt install valgrind); nothing was installed" >&2
		exit 0
	fi
	prepare_worktree_profile
	if [ "$#" -gt 0 ]; then
		build_profile_targets debug just-valgrind "$@"
	else
		# shellcheck disable=SC2086
		build_profile_targets debug just-valgrind $diagnostic_smoke_tests
		# shellcheck disable=SC2086
		set -- $diagnostic_smoke_tests
	fi
	_vg_log=$(make_unique_log_path valgrind '') || exit 1
	_vg_op='valgrind memcheck (debug profile)'
	if bounded_log "$XMMS_FOCUSED_RUN_SECS" "$_vg_op" "$_vg_log" \
		"$here/run-valgrind.sh" "$root" debug "$XMMS_TEST_EXEC_SECS" "$@"; then
		cat "$_vg_log"
		echo "dev-just: $_vg_op passed (log: $_vg_log; per-test logs: build/valgrind)"
	else
		_vg_rc=$?
		cat "$_vg_log" >&2
		report_operation_failure "$_vg_op" "$_vg_log" "$_vg_rc" \
			"$XMMS_FOCUSED_RUN_SECS"
		exit 1
	fi
}

cmd_coverage()
{
	for _cov_name in "$@"; do
		diagnostic_validate_test_name "$_cov_name" || exit $?
	done
	if ! command -v gcovr >/dev/null 2>&1; then
		echo "dev-just: coverage needs gcovr for HTML and machine-readable reports (Ubuntu: sudo apt install gcovr); nothing was installed" >&2
		exit 127
	fi
	if ! command -v python3 >/dev/null 2>&1; then
		echo "dev-just: coverage needs python3 for report generation; nothing was installed" >&2
		exit 127
	fi
	prepare_worktree_profile
	if [ "$#" -gt 0 ]; then
		build_profile_targets coverage just-coverage "$@"
	else
		build_profile_targets coverage just-coverage
	fi
	find "$root/build/coverage" -name '*.gcda' -type f -delete 2>/dev/null || :
	if [ "$#" -gt 0 ]; then
		run_profile_tests coverage just-coverage 'coverage focused tests' "$@"
	else
		run_profile_tests coverage just-coverage \
			'coverage unit suite' --suite unit
	fi
	_cov_log=$(make_unique_log_path coverage '') || exit 1
	_cov_op='coverage reports'
	if bounded_log "$XMMS_FOCUSED_RUN_SECS" "$_cov_op" "$_cov_log" \
		python3 "$here/coverage-report.py" --root "$root" \
		--build-dir "$root/build/coverage" \
		--output-dir "$root/build/coverage/reports" --gcovr gcovr; then
		cat "$_cov_log"
		echo "dev-just: coverage reports written under build/coverage/reports (log: $_cov_log)"
	else
		_cov_rc=$?
		cat "$_cov_log" >&2
		report_operation_failure "$_cov_op" "$_cov_log" "$_cov_rc" \
			"$XMMS_FOCUSED_RUN_SECS"
		exit 1
	fi
}

cmd_bench_build()
{
	prepare_worktree_profile
	mkdir -p "$root/build/bench-build" || exit 1
	_log=$(make_unique_log_path bench-build '') || exit 1
	_jobs=$(build_jobs)
	_op='bench-build'
	if bounded_log "$XMMS_FOCUSED_RUN_SECS" "$_op" "$_log" \
		python3 "$here/bench-meson.py" \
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
	prepare_mcp_profile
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
	prepare_mcp_profile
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
	printf '%s\n' "$$" > "$active_file" || {
		echo "dev-just: cannot record the active MCP session in $active_file; refusing to launch" >&2
		exit 1
	}
	exec env -u XMMS_SOCKET_ABSTRACT -u XMMS_CONFIG \
		XMMS_USER_DIR="$user_dir" \
		TMPDIR="$tmp_dir" \
		"$_player" "$@"
}

cmd_reset_mcp()
{
	if [ "$#" -ne 0 ]; then
		echo "dev-just: reset-mcp takes no arguments" >&2
		exit 2
	fi
	if ! "$here/worktree-profile.sh" mcp-reset; then
		echo "dev-just: reset-mcp failed; the MCP profile was left unchanged" >&2
		exit 1
	fi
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
	test-audio-library) shift; cmd_test_audio_library "$@" ;;
	smoke) shift; cmd_smoke "$@" ;;
	check)
		shift
		cmd_check "$@"
		;;
	deep-check)
		shift
		cmd_deep_check "$@"
		;;
	asan)
		shift
		cmd_asan "$@"
		;;
	ubsan)
		shift
		cmd_ubsan "$@"
		;;
	tsan)
		shift
		cmd_tsan "$@"
		;;
	valgrind)
		shift
		cmd_valgrind "$@"
		;;
	coverage)
		shift
		cmd_coverage "$@"
		;;
	warning-policy)
		shift
		cmd_warning_policy "$@"
		;;
	bench-build) shift; cmd_bench_build "$@" ;;
	debug) shift; cmd_debug "$@" ;;
	debug-prefs) shift; cmd_debug_prefs "$@" ;;
	debug-vis) shift; cmd_debug_vis "$@" ;;
	debug-test) shift; cmd_debug_test "$@" ;;
	clangd) shift; cmd_clangd "$@" ;;
	setup-mcp) shift; cmd_setup_mcp "$@" ;;
	run-mcp) shift; cmd_run_mcp "$@" ;;
	reset-mcp) shift; cmd_reset_mcp "$@" ;;
	*)
		echo "usage: dev-just.sh doctor|setup|build|run|clean|distclean|test|test-suite|test-audio-library|smoke|check|deep-check|asan|ubsan|tsan|valgrind|coverage|warning-policy|bench-build|debug|debug-prefs|debug-vis|debug-test|clangd|setup-mcp|run-mcp|reset-mcp ..." >&2
		exit 2
		;;
esac
