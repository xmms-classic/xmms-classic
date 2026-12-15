#!/bin/sh
# Contract tests for tools/ensure-build.sh and the git hooks that call it.
# The helper must skip an up-to-date build, rebuild a stale one, recreate
# Makefiles from config.status, leave an unconfigured tree alone, fail
# loudly, and honour XMMS_SKIP_BUILD_HOOK.
#
# Run from make check or directly: tests/test-ensure-build.sh <top_srcdir>
set -eu

srcdir=$(cd "${1:?usage: tests/test-ensure-build.sh <top_srcdir>}" && pwd -P)
helper=$srcdir/tools/ensure-build.sh
post_merge=$srcdir/.beads/hooks/post-merge
post_checkout=$srcdir/.beads/hooks/post-checkout
post_rewrite=$srcdir/.beads/hooks/post-rewrite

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

dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT INT TERM

have_git=0
if command -v git >/dev/null 2>&1; then
	have_git=1
fi

skip_without_git()
{
	if [ "$have_git" -eq 1 ]; then
		return 1
	fi
	ok "$1 (skipped: git not available)"
	return 0
}

mkdir -p "$dir/bin"
cat > "$dir/bin/make" <<'EOF'
#!/bin/sh
printf '%s\n' "$*" >> "$MAKE_LOG"
case " $* " in
	*" -q "*) exit "${MAKE_Q_STATUS:-0}" ;;
esac
exit "${MAKE_STATUS:-0}"
EOF
chmod +x "$dir/bin/make"

MAKE_Q_STATUS=0
MAKE_STATUS=0
CONFIGURE_STATUS=0
XMMS_SKIP_BUILD_HOOK=
export MAKE_Q_STATUS MAKE_STATUS CONFIGURE_STATUS XMMS_SKIP_BUILD_HOOK

run_helper()
{
	(
		cd "$1" || exit 99
		MAKE_LOG=$2
		CONFIGURE_LOG=$3
		export MAKE_LOG CONFIGURE_LOG
		export GIT_CEILING_DIRECTORIES=$dir
		export PATH="$dir/bin:$PATH"
		sh "$helper"
	)
}

write_config_status()
{
	cat > "$1/config.status" <<'EOF'
#!/bin/sh
printf 'config.status\n' >> "$CONFIGURE_LOG"
exit "${CONFIGURE_STATUS:-0}"
EOF
	chmod +x "$1/config.status"
}

new_build_case()
{
	case_dir=$dir/$1
	mkdir -p "$case_dir"
	if [ "$have_git" -eq 1 ]; then
		git -C "$case_dir" init -q
	fi
	: > "$case_dir/configure"
	: > "$case_dir/Makefile"
	echo "$case_dir"
}

has_line()
{
	grep -qx -- "$2" "$1" 2>/dev/null
}

has_pattern()
{
	grep -q -- "$2" "$1" 2>/dev/null
}

expect_logs()
{
	desc=$1
	make_log=$2
	conf_log=$3
	if [ -n "$conf_log" ] && ! has_line "$conf_log" "config.status"; then
		not_ok "$desc"
		return
	fi
	if has_line "$make_log" "-q"; then
		ok "$desc"
	else
		not_ok "$desc"
	fi
}

test_up_to_date_skips_build()
{
	if skip_without_git "up-to-date tree only runs make -q"; then
		return
	fi
	case_dir=$(new_build_case uptodate)
	make_log=$dir/uptodate.make
	conf_log=$dir/uptodate.conf
	MAKE_Q_STATUS=0
	MAKE_STATUS=0
	CONFIGURE_STATUS=0

	if run_helper "$case_dir" "$make_log" "$conf_log"; then
		if has_line "$make_log" "-q" && ! has_pattern "$make_log" "^-j"; then
			ok "up-to-date tree only runs make -q"
		else
			not_ok "up-to-date tree only runs make -q"
		fi
	else
		not_ok "up-to-date tree only runs make -q"
	fi
}

test_stale_tree_rebuilds()
{
	if skip_without_git "stale tree runs make -q and then make -j"; then
		return
	fi
	case_dir=$(new_build_case stale)
	make_log=$dir/stale.make
	conf_log=$dir/stale.conf
	MAKE_Q_STATUS=1
	MAKE_STATUS=0
	CONFIGURE_STATUS=0

	if run_helper "$case_dir" "$make_log" "$conf_log"; then
		if has_line "$make_log" "-q" && has_pattern "$make_log" "^-j"; then
			ok "stale tree runs make -q and then make -j"
		else
			not_ok "stale tree runs make -q and then make -j"
		fi
	else
		not_ok "stale tree runs make -q and then make -j"
	fi
}

test_failed_build_fails_loudly()
{
	if skip_without_git "failed build returns a nonzero status"; then
		return
	fi
	case_dir=$(new_build_case failing)
	make_log=$dir/failing.make
	conf_log=$dir/failing.conf
	MAKE_Q_STATUS=1
	MAKE_STATUS=1
	CONFIGURE_STATUS=0

	if run_helper "$case_dir" "$make_log" "$conf_log" 2>/dev/null; then
		not_ok "failed build returns a nonzero status"
	elif has_pattern "$make_log" "^-j"; then
		ok "failed build returns a nonzero status"
	else
		not_ok "failed build returns a nonzero status"
	fi
}

test_missing_makefile_runs_config_status()
{
	if skip_without_git "missing Makefile reuses config.status"; then
		return
	fi
	case_dir=$dir/recreate
	mkdir -p "$case_dir"
	if [ "$have_git" -eq 1 ]; then
		git -C "$case_dir" init -q
	fi
	: > "$case_dir/configure"
	write_config_status "$case_dir"
	make_log=$dir/recreate.make
	conf_log=$dir/recreate.conf
	MAKE_Q_STATUS=0
	MAKE_STATUS=0
	CONFIGURE_STATUS=0

	if run_helper "$case_dir" "$make_log" "$conf_log"; then
		expect_logs "missing Makefile reuses config.status" "$make_log" "$conf_log"
	else
		not_ok "missing Makefile reuses config.status"
	fi
}

test_failed_config_status_fails_loudly()
{
	if skip_without_git "failed config.status returns a nonzero status"; then
		return
	fi
	case_dir=$dir/recreate-fails
	mkdir -p "$case_dir"
	if [ "$have_git" -eq 1 ]; then
		git -C "$case_dir" init -q
	fi
	: > "$case_dir/configure"
	write_config_status "$case_dir"
	make_log=$dir/recreate-fails.make
	conf_log=$dir/recreate-fails.conf
	MAKE_Q_STATUS=0
	MAKE_STATUS=0
	CONFIGURE_STATUS=1

	if run_helper "$case_dir" "$make_log" "$conf_log" 2>/dev/null; then
		not_ok "failed config.status returns a nonzero status"
	elif [ ! -e "$make_log" ]; then
		ok "failed config.status returns a nonzero status"
	else
		not_ok "failed config.status returns a nonzero status"
	fi
}

test_unconfigured_tree_is_left_alone()
{
	if skip_without_git "unconfigured tree asks for an explicit ./configure"; then
		return
	fi
	case_dir=$dir/unconfigured
	mkdir -p "$case_dir"
	if [ "$have_git" -eq 1 ]; then
		git -C "$case_dir" init -q
	fi
	: > "$case_dir/configure"
	make_log=$dir/unconfigured.make
	conf_log=$dir/unconfigured.conf
	MAKE_Q_STATUS=0
	MAKE_STATUS=0
	CONFIGURE_STATUS=0

	if run_helper "$case_dir" "$make_log" "$conf_log" 2>"$dir/unconfigured.err"; then
		if [ ! -e "$make_log" ] && [ ! -e "$conf_log" ] &&
			has_pattern "$dir/unconfigured.err" "run ./configure"; then
			ok "unconfigured tree asks for an explicit ./configure"
		else
			not_ok "unconfigured tree asks for an explicit ./configure"
		fi
	else
		not_ok "unconfigured tree asks for an explicit ./configure"
	fi
}

test_skip_environment()
{
	if skip_without_git "XMMS_SKIP_BUILD_HOOK bypasses the rebuild"; then
		return
	fi
	case_dir=$(new_build_case skipped)
	make_log=$dir/skipped.make
	conf_log=$dir/skipped.conf
	MAKE_Q_STATUS=1
	MAKE_STATUS=0
	CONFIGURE_STATUS=0
	XMMS_SKIP_BUILD_HOOK=1

	if run_helper "$case_dir" "$make_log" "$conf_log"; then
		if [ ! -e "$make_log" ] && [ ! -e "$conf_log" ]; then
			ok "XMMS_SKIP_BUILD_HOOK bypasses the rebuild"
		else
			not_ok "XMMS_SKIP_BUILD_HOOK bypasses the rebuild"
		fi
	else
		not_ok "XMMS_SKIP_BUILD_HOOK bypasses the rebuild"
	fi

	rm -f "$make_log"
	XMMS_SKIP_BUILD_HOOK=0
	if run_helper "$case_dir" "$make_log" "$conf_log" &&
		has_pattern "$make_log" "^-j"; then
		ok "XMMS_SKIP_BUILD_HOOK=0 still rebuilds"
	else
		not_ok "XMMS_SKIP_BUILD_HOOK=0 still rebuilds"
	fi
	XMMS_SKIP_BUILD_HOOK=
}

run_helper_without_git()
{
	(
		cd "$1" || exit 99
		MAKE_LOG=$2
		CONFIGURE_LOG=$3
		export MAKE_LOG CONFIGURE_LOG
		export GIT_CEILING_DIRECTORIES=$dir
		export PATH="$dir/no-git-bin"
		/bin/sh "$helper"
	)
}

test_helper_without_git()
{
	case_dir=$dir/no-git
	mkdir -p "$case_dir" "$dir/no-git-bin"
	: > "$case_dir/configure"
	: > "$case_dir/Makefile"
	make_log=$dir/no-git.make
	conf_log=$dir/no-git.conf
	MAKE_Q_STATUS=0
	MAKE_STATUS=0
	CONFIGURE_STATUS=0

	if run_helper_without_git "$case_dir" "$make_log" "$conf_log"; then
		if [ ! -e "$make_log" ] && [ ! -e "$conf_log" ]; then
			ok "source tarball without git is left alone"
		else
			not_ok "source tarball without git is left alone"
		fi
	else
		not_ok "source tarball without git is left alone"
	fi
}

test_outside_git_repo()
{
	case_dir=$dir/plain
	mkdir -p "$case_dir"
	: > "$case_dir/configure"
	: > "$case_dir/Makefile"
	make_log=$dir/plain.make
	conf_log=$dir/plain.conf
	MAKE_Q_STATUS=0
	MAKE_STATUS=0
	CONFIGURE_STATUS=0

	if run_helper "$case_dir" "$make_log" "$conf_log"; then
		if [ ! -e "$make_log" ]; then
			ok "non-repository directory is left alone"
		else
			not_ok "non-repository directory is left alone"
		fi
	else
		not_ok "non-repository directory is left alone"
	fi
}

section_after_beads()
{
	beads_end=$(grep -n 'END BEADS INTEGRATION' "$1" | cut -d: -f1)
	build_begin=$(grep -n 'BEGIN XMMS BUILD FRESHNESS' "$1" | cut -d: -f1)

	[ -n "$beads_end" ] && [ -n "$build_begin" ] &&
		[ "$build_begin" -gt "$beads_end" ]
}

test_hooks_are_wired()
{
	if [ ! -f "$post_merge" ] || [ ! -f "$post_checkout" ] ||
		[ ! -f "$post_rewrite" ]; then
		ok "hook checks skipped (git hooks not distributed)"
		return
	fi
	if grep -q 'tools/ensure-build.sh' "$post_merge" &&
		grep -q 'tools/ensure-build.sh' "$post_checkout" &&
		grep -q 'tools/ensure-build.sh' "$post_rewrite"; then
		ok "merge, checkout and rewrite hooks call the helper"
	else
		not_ok "merge, checkout and rewrite hooks call the helper"
	fi
	if section_after_beads "$post_merge" &&
		section_after_beads "$post_checkout"; then
		ok "build sections sit below the beads-managed block"
	else
		not_ok "build sections sit below the beads-managed block"
	fi
	if grep -q '3:-0' "$post_checkout"; then
		ok "checkout hook ignores file-only checkouts"
	else
		not_ok "checkout hook ignores file-only checkouts"
	fi
	if sh -n "$post_merge" && sh -n "$post_checkout" &&
		sh -n "$post_rewrite" && sh -n "$helper"; then
		ok "hook scripts parse as POSIX shell"
	else
		not_ok "hook scripts parse as POSIX shell"
	fi
}

test_up_to_date_skips_build
test_stale_tree_rebuilds
test_failed_build_fails_loudly
test_missing_makefile_runs_config_status
test_failed_config_status_fails_loudly
test_unconfigured_tree_is_left_alone
test_skip_environment
test_helper_without_git
test_outside_git_repo
test_hooks_are_wired

if [ "$failures" -ne 0 ]; then
	echo "$failures test(s) failed" >&2
	exit 1
fi
