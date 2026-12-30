#!/bin/sh
# Shared verification steps between `just ci` and GitHub Actions
# (xmms-classic-9bj.9.3). The required CI paths run these commands, so a
# local run and the workflows cannot drift apart:
#
#   ci-steps.sh encoding-guard             # ci.yml text encoding guard
#   ci-steps.sh history-page               # pages.yml generated history page
#   ci-steps.sh architecture-page          # pages.yml generated architecture page
#   ci-steps.sh comment-ratio-guard [TREE] # ci.yml comment ratio guard
#   ci-steps.sh file-length-guard [TREE]   # ci.yml file length guard
#   ci-steps.sh architecture-guard         # ci.yml architecture guard
#   ci-steps.sh tooling-tests              # agent-tooling contract tests
#   ci-steps.sh lint                       # pinned-image C lint
#   ci-steps.sh meson-setup <dir> [CC]     # release-gates/ci.yml Meson test
#   ci-steps.sh meson-build <dir> [JOBS]
#   ci-steps.sh meson-rebuild <dir>        # no-op, then one TU rebuild
#   ci-steps.sh meson-test <dir> [suite|pr|full]
#   ci-steps.sh ffmpeg-enabled <dir> [6.1|8]
#   ci-steps.sh ffmpeg-minimal <dir>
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
  history-page
  architecture-page
  comment-ratio-guard [TREE]
  file-length-guard [TREE]
  architecture-guard
  tooling-tests
  lint
  meson-setup <dir> [CC]
  meson-build <dir> [JOBS]
  meson-rebuild <dir>
  meson-test <dir> [suite|pr|full]
  ffmpeg-enabled <dir> [6.1|8]
  ffmpeg-minimal <dir>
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

cmd_encoding_guard()
{
	python3 tools/check-encodings.py
	python3 tests/test-encodings.py
}

cmd_history_page()
{
	python3 tools/build-history-page.py --check
}

cmd_architecture_page()
{
	python3 tools/build-architecture-page.py --check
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

cmd_architecture_guard()
{
	[ "$#" -eq 0 ] || usage
	python3 tools/check-architecture.py --quiet
	python3 tests/test-architecture-guard.py "$root"
}

cmd_tooling_tests()
{
	[ "$#" -eq 0 ] || usage
	sh tests/test-dev-just.sh "$root"
	sh tests/test-dev-scheduler.sh "$root"
	sh tests/test-verification-gates.sh "$root"
	sh tests/test-quality-tools.sh "$root"
	sh tests/test-ci-wait.sh "$root"
	sh tests/test-dual-ci.sh "$root"
	python3 -m unittest tools/opencode/test_session_report.py
}

cmd_lint()
{
	sh tools/run-c-lint.sh
}

cmd_meson_setup()
{
	[ "$#" -ge 1 ] && [ "$#" -le 2 ] || usage
	_mdir=$1
	_mcc=${2:-}
	if [ -n "$_mcc" ] && [ "${XMMS_CI_CCACHE:-0}" = 1 ] &&
		command -v ccache >/dev/null 2>&1; then
		_mcc="ccache $_mcc"
	fi
	# Offline setup with the options both workflows used inline; a
	# rerun reconfigures the same tree with the same compiler instead
	# of failing on an already-configured directory.
	set -- -Dgtk-mcp=disabled -Daac=enabled -Dffaudio=enabled \
		--buildtype=debugoptimized --wrap-mode=nodownload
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
	_selection=${2:-full}
	case $_selection in
		pr)
			sh tools/meson-test-selection.sh "$1" pr
			python3 tools/check-ffmpeg-results.py enabled \
				--results "$1/meson-logs/pr-audio-fast.json" \
				--require-suite audio-fast
			;;
		full)
			sh tools/meson-test-selection.sh "$1" full
			;;
		audio-fast)
			meson test -C "$1" --suite audio-fast --print-errorlogs \
				--logbase ci-audio-fast
			python3 tools/check-ffmpeg-results.py enabled \
				--results "$1/meson-logs/ci-audio-fast.json" \
				--require-suite audio-fast
			;;
		*)
			meson test -C "$1" --suite "$_selection" --print-errorlogs
			;;
	esac
}

cmd_ffmpeg_enabled()
{
	[ "$#" -ge 1 ] && [ "$#" -le 2 ] || usage
	sh tools/ffmpeg-build-check.sh enabled "$@"
}

cmd_ffmpeg_minimal()
{
	[ "$#" -eq 1 ] || usage
	sh tools/ffmpeg-build-check.sh minimal "$1"
}

step=${1:-}
[ "$#" -gt 0 ] && shift
case $step in
	encoding-guard)
		cmd_encoding_guard "$@"
		;;
	history-page)
		cmd_history_page "$@"
		;;
	architecture-page)
		cmd_architecture_page "$@"
		;;
	comment-ratio-guard)
		cmd_comment_ratio_guard "$@"
		;;
	file-length-guard)
		cmd_file_length_guard "$@"
		;;
	architecture-guard)
		cmd_architecture_guard "$@"
		;;
	tooling-tests)
		cmd_tooling_tests "$@"
		;;
	lint)
		cmd_lint "$@"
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
	ffmpeg-enabled)
		cmd_ffmpeg_enabled "$@"
		;;
	ffmpeg-minimal)
		cmd_ffmpeg_minimal "$@"
		;;
	'' | -h | --help | help)
		usage
		;;
	*)
		echo "ci-steps: unknown step '$step'" >&2
		usage
		;;
esac
