#!/bin/sh
# Shared verification steps between `just ci` and GitHub Actions
# (xmms-classic-9bj.9.3). The required CI paths run these commands, so a
# local run and the workflows cannot drift apart:
#
#   ci-steps.sh encoding-guard             # ci.yml text encoding guard
#   ci-steps.sh comment-ratio-guard [TREE] # ci.yml comment ratio guard
#   ci-steps.sh file-length-guard [TREE]   # ci.yml file length guard
#   ci-steps.sh autotools-configure        # release-gates build-test
#   ci-steps.sh autotools-build [JOBS]
#   ci-steps.sh autotools-check
#   ci-steps.sh autotools-lint
#   ci-steps.sh meson-setup <dir> [CC]     # release-gates/ci.yml Meson
#   ci-steps.sh meson-build <dir> [JOBS]
#   ci-steps.sh meson-rebuild <dir>        # no-op, then one TU rebuild
#   ci-steps.sh meson-test <dir> [suite]
#
# TREE defaults to GITHUB_SHA (the commit Actions tests) and to the
# working tree locally, matching the pre-push hook. JOBS defaults to
# XMMS_CI_JOBS, then nproc. GUI steps start Xvfb exactly as the
# workflows do: no session bus, because a session bus makes rootless
# crun try a systemd sd-bus call and fail the podman scenarios in
# test-dev-scheduler. Credentials, artifact uploads and publishing stay
# in the workflows: nothing here reads a token or installs anything.
set -eu

case $0 in
	*/*) script_dir=${0%/*} ;;
	*) script_dir=. ;;
esac
script_dir=$(CDPATH='' cd -- "$script_dir" && pwd -P) || exit 1
root=$(CDPATH='' cd -- "$script_dir/.." && pwd -P) || exit 1
cd "$root" || exit 1

usage()
{
	cat >&2 <<'EOF'
usage: tools/ci-steps.sh <step> [args]
steps:
  encoding-guard
  comment-ratio-guard [TREE]
  file-length-guard [TREE]
  autotools-configure
  autotools-build [JOBS]
  autotools-check
  autotools-lint
  meson-setup <dir> [CC]
  meson-build <dir> [JOBS]
  meson-rebuild <dir>
  meson-test <dir> [suite]
EOF
	exit 2
}

# jobs_for [requested]: an explicit count wins, then XMMS_CI_JOBS (the
# slot's approved cap set by the caller), then nproc as CI used inline.
jobs_for()
{
	if [ $# -ge 1 ] && [ -n "$1" ]; then
		printf '%s\n' "$1"
	elif [ -n "${XMMS_CI_JOBS:-}" ]; then
		printf '%s\n' "$XMMS_CI_JOBS"
	else
		nproc
	fi
}

# guard_tree [TREE]: the commit under test on Actions, empty locally so
# the checkers scan the working tree like the pre-push hook does.
guard_tree()
{
	if [ $# -ge 1 ] && [ -n "$1" ]; then
		printf '%s\n' "$1"
	elif [ -n "${GITHUB_SHA:-}" ]; then
		printf '%s\n' "$GITHUB_SHA"
	fi
}

# headless <cmd...>: one Xvfb display, the same wrapper the workflows
# used inline before xmms-classic-9bj.9.3. Deliberately no
# dbus-run-session: with a session bus rootless crun attempts a systemd
# sd-bus call and fails the podman scenarios in test-dev-scheduler.
headless()
{
	exec xvfb-run --auto-servernum "$@"
}

cmd_encoding_guard()
{
	python3 tools/check-encodings.py
	python3 tests/test-encodings.py
}

cmd_comment_ratio_guard()
{
	tree=$(guard_tree "$@")
	if [ -n "$tree" ]; then
		python3 tools/check-comment-ratio.py --quiet --tree "$tree"
	else
		python3 tools/check-comment-ratio.py --quiet
	fi
	tests/test-comment-guard.sh "$root"
}

cmd_file_length_guard()
{
	tree=$(guard_tree "$@")
	if [ -n "$tree" ]; then
		python3 tools/check-file-length.py --quiet --tree "$tree" \
			--baseline tools/file-length-baseline.txt
	else
		python3 tools/check-file-length.py --quiet \
			--baseline tools/file-length-baseline.txt
	fi
	tests/test-file-length-guard.sh "$root"
}

cmd_autotools_configure()
{
	# Refresh the tracked generated files so autotools never tries to
	# regenerate them offline (the same touch list release-gates.yml
	# and the container gate used inline before xmms-classic-9bj.9.3).
	touch aclocal.m4 configure config.h.in Makefile.in xmms/i18n.h.in \
		libxmms/aclocal.m4 libxmms/configure libxmms/config.h.in \
		libxmms/Makefile.in
	./configure
}

cmd_autotools_build()
{
	make -j"$(jobs_for "${1:-}")"
}

cmd_autotools_check()
{
	headless make check
}

cmd_autotools_lint()
{
	make lint
}

cmd_meson_setup()
{
	[ "$#" -ge 1 ] && [ "$#" -le 2 ] || usage
	_mdir=$1
	_mcc=${2:-}
	# Offline setup with the options both workflows used inline; a
	# rerun reconfigures the same tree with the same compiler instead
	# of failing on an already-configured directory.
	set -- -Dgtk-mcp=disabled --buildtype=debugoptimized \
		--wrap-mode=nodownload
	if [ -f "$_mdir/build.ninja" ]; then
		if [ -n "$_mcc" ]; then
			CC=$_mcc meson setup "$_mdir" --reconfigure "$@"
		else
			meson setup "$_mdir" --reconfigure "$@"
		fi
	elif [ -n "$_mcc" ]; then
		CC=$_mcc meson setup "$_mdir" "$@"
	else
		meson setup "$_mdir" "$@"
	fi
}

cmd_meson_build()
{
	[ "$#" -ge 1 ] && [ "$#" -le 2 ] || usage
	meson compile -C "$1" -j"$(jobs_for "${2:-}")"
}

cmd_meson_rebuild()
{
	[ "$#" -eq 1 ] || usage
	# A no-op build must see an up-to-date tree, then one changed
	# translation unit must rebuild and relink, not the whole tree.
	meson compile -C "$1"
	touch xmms/main.c
	meson compile -C "$1"
}

cmd_meson_test()
{
	[ "$#" -ge 1 ] && [ "$#" -le 2 ] || usage
	if [ "$#" -eq 2 ]; then
		headless meson test -C "$1" --suite "$2" --print-errorlogs
	else
		headless meson test -C "$1" --print-errorlogs
	fi
}

step=${1:-}
[ "$#" -gt 0 ] && shift
case $step in
	encoding-guard)
		cmd_encoding_guard "$@"
		;;
	comment-ratio-guard)
		cmd_comment_ratio_guard "$@"
		;;
	file-length-guard)
		cmd_file_length_guard "$@"
		;;
	autotools-configure)
		cmd_autotools_configure "$@"
		;;
	autotools-build)
		cmd_autotools_build "$@"
		;;
	autotools-check)
		cmd_autotools_check "$@"
		;;
	autotools-lint)
		cmd_autotools_lint "$@"
		;;
	meson-setup)
		cmd_meson_setup "$@"
		;;
	meson-build)
		cmd_meson_build "$@"
		;;
	meson-rebuild)
		cmd_meson_rebuild "$@"
		;;
	meson-test)
		cmd_meson_test "$@"
		;;
	'' | -h | --help | help)
		usage
		;;
	*)
		echo "ci-steps: unknown step '$step'" >&2
		usage
		;;
esac
