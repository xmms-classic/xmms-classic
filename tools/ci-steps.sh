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
	sh tests/test-result-report.sh "$root"
	sh tests/test-verification-metrics.sh "$root"
	sh tests/test-nightly-report.sh "$root"
	sh tests/test-nightly-workflow.sh "$root"
	python3 -m unittest tools/opencode/test_session_report.py
}

cmd_lint()
{
	sh tools/run-c-lint.sh || exit $?
	XMMS_C_LINT_BASELINE_DONE=1 sh tests/test-c-lint.sh "$root"
}

record_phase()
{
	_rec_dir=$1
	_rec_phase=$2
	_rec_status=$3
	_rec_elapsed=$4
	mkdir -p "$_rec_dir" 2>/dev/null || :
	printf '%s phase=%s status=%s elapsed=%ss\n' \
		"$(date -u +%Y-%m-%dT%H:%M:%SZ)" \
		"$_rec_phase" "$_rec_status" "$_rec_elapsed" \
		>> "$_rec_dir/phases.log" 2>/dev/null || :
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
	_started=$(date +%s)
	printf 'ci-steps: phase=setup status=start dir=%s\n' "$_mdir"
	_status=0
	if [ -f "$_mdir/build.ninja" ]; then
		if [ -n "$_mcc" ]; then
			CC=$_mcc meson setup "$_mdir" --reconfigure "$@" ||
				_status=$?
		else
			meson setup "$_mdir" --reconfigure "$@" || _status=$?
		fi
	elif [ -n "$_mcc" ]; then
		CC=$_mcc meson setup "$_mdir" "$@" || _status=$?
	else
		meson setup "$_mdir" "$@" || _status=$?
	fi
	_elapsed=$(($(date +%s) - _started))
	if [ "$_status" -eq 0 ]; then
		printf 'ci-steps: phase=setup status=done elapsed=%ss\n' "$_elapsed"
		record_phase "$_mdir/verification-logs" setup done "$_elapsed"
	else
		printf 'ci-steps: phase=setup status=failed elapsed=%ss repro="sh tools/ci-steps.sh meson-setup %s"\n' \
			"$_elapsed" "$_mdir"
		record_phase "$_mdir/verification-logs" setup failed "$_elapsed"
	fi
	return "$_status"
}

cmd_meson_build()
{
	[ "$#" -ge 1 ] && [ "$#" -le 2 ] || usage
	_started=$(date +%s)
	printf 'ci-steps: phase=build status=start dir=%s\n' "$1"
	_status=0
	meson compile -C "$1" -j"$(jobs_for "${2:-}")" || _status=$?
	_elapsed=$(($(date +%s) - _started))
	if [ "$_status" -eq 0 ]; then
		printf 'ci-steps: phase=build status=done elapsed=%ss\n' "$_elapsed"
		record_phase "$1/verification-logs" build done "$_elapsed"
	else
		printf 'ci-steps: phase=build status=failed elapsed=%ss repro="sh tools/ci-steps.sh meson-build %s"\n' \
			"$_elapsed" "$1"
		record_phase "$1/verification-logs" build failed "$_elapsed"
	fi
	return "$_status"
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

report_test_results()
{
	_rep_build=$1
	_rep_selection=$2
	_rep_logdir=$3
	shift 3
	_rep_rc=0
	mkdir -p "$_rep_logdir" 2>/dev/null || :
	python3 tools/test-report.py \
		--label "test selection $_rep_selection" \
		--build-dir "$_rep_build" \
		--phase tests \
		--evidence "$_rep_logdir" \
		--repro "sh tools/ci-steps.sh meson-test $_rep_build $_rep_selection" \
		--previous-results-dir "$_rep_logdir/failures" \
		--json-output "$_rep_logdir/report.json" \
		"$@" > "$_rep_logdir/report.txt" 2>&1 || _rep_rc=$?
	cat "$_rep_logdir/report.txt" 2>/dev/null || :
	return "$_rep_rc"
}

write_metrics_summary()
{
	_met_logdir=$1
	[ -f "$root/tools/verification-metrics.py" ] || return 0
	python3 "$root/tools/verification-metrics.py" \
		--local-dir "$_met_logdir" \
		--format markdown > "$_met_logdir/summary.md" 2>&1 || :
	if [ -n "${GITHUB_STEP_SUMMARY:-}" ] &&
		[ -s "$_met_logdir/summary.md" ]; then
		cat "$_met_logdir/summary.md" >> "$GITHUB_STEP_SUMMARY" 2>/dev/null || :
	fi
}

preserve_result_logs()
{
	_pre_logdir=$1
	shift
	mkdir -p "$_pre_logdir/results" 2>/dev/null || :
	for _pre_file in "$@"; do
		[ -f "$_pre_file" ] || continue
		cp "$_pre_file" "$_pre_logdir/results/$(basename "$_pre_file")" \
			2>/dev/null || :
	done
}

save_failed_results()
{
	_save_logdir=$1
	shift
	_save_stamp=$(date -u +%Y%m%dT%H%M%SZ)-$$
	mkdir -p "$_save_logdir/failures" 2>/dev/null || :
	for _save_file in "$@"; do
		[ -f "$_save_file" ] || continue
		cp "$_save_file" \
			"$_save_logdir/failures/$_save_stamp-$(basename "$_save_file")" \
			2>/dev/null || :
	done
	if [ -f "$_save_logdir/report.txt" ]; then
		cp "$_save_logdir/report.txt" \
			"$_save_logdir/failures/$_save_stamp-report.txt" \
			2>/dev/null || :
	fi
}

cmd_meson_test()
{
	[ "$#" -ge 1 ] && [ "$#" -le 2 ] || usage
	_mdir=$1
	_selection=${2:-full}
	_logdir=$_mdir/verification-logs
	_started=$(date +%s)
	printf 'ci-steps: phase=tests status=start selection=%s dir=%s\n' \
		"$_selection" "$_mdir"
	_status=0
	export XMMS_TEST_EVIDENCE_DIR="$_logdir/runner"
	case $_selection in
		pr)
			sh tools/meson-test-selection.sh "$_mdir" pr || _status=$?
			if [ "$_status" -eq 0 ]; then
				python3 tools/check-ffmpeg-results.py enabled \
					--results "$_mdir/meson-logs/pr-audio-fast.json" \
					--require-suite audio-fast || _status=$?
			fi
			_report_rc=0
			report_test_results "$_mdir" "$_selection" "$_logdir" \
				--results "core=$_mdir/meson-logs/pr-core.json" \
				--results "audio-fast=$_mdir/meson-logs/pr-audio-fast.json" \
				|| _report_rc=$?
			_current_logs="$_mdir/meson-logs/pr-core.json $_mdir/meson-logs/pr-audio-fast.json"
			;;
		full)
			sh tools/meson-test-selection.sh "$_mdir" full || _status=$?
			_report_rc=0
			report_test_results "$_mdir" "$_selection" "$_logdir" \
				--results "full=$_mdir/meson-logs/testlog.json" \
				|| _report_rc=$?
			_current_logs="$_mdir/meson-logs/testlog.json"
			;;
		audio-fast)
			meson test -C "$_mdir" --suite audio-fast --print-errorlogs \
				--logbase ci-audio-fast || _status=$?
			if [ "$_status" -eq 0 ]; then
				python3 tools/check-ffmpeg-results.py enabled \
					--results "$_mdir/meson-logs/ci-audio-fast.json" \
					--require-suite audio-fast || _status=$?
			fi
			_report_rc=0
			report_test_results "$_mdir" "$_selection" "$_logdir" \
				--results "audio-fast=$_mdir/meson-logs/ci-audio-fast.json" \
				|| _report_rc=$?
			_current_logs="$_mdir/meson-logs/ci-audio-fast.json"
			;;
		*)
			meson test -C "$_mdir" --suite "$_selection" --print-errorlogs \
				|| _status=$?
			_report_rc=0
			report_test_results "$_mdir" "$_selection" "$_logdir" \
				--results "suite=$_mdir/meson-logs/testlog.json" \
				|| _report_rc=$?
			_current_logs="$_mdir/meson-logs/testlog.json"
			;;
	esac
	if [ "$_status" -eq 0 ] && [ "$_report_rc" -ne 0 ]; then
		_status=$_report_rc
	fi
	_elapsed=$(($(date +%s) - _started))
	if [ "$_status" -eq 0 ]; then
		printf 'ci-steps: phase=tests status=done elapsed=%ss selection=%s\n' \
			"$_elapsed" "$_selection"
		record_phase "$_logdir" tests done "$_elapsed"
	else
		printf 'ci-steps: phase=tests status=failed elapsed=%ss selection=%s repro="sh tools/ci-steps.sh meson-test %s %s" evidence=%s\n' \
			"$_elapsed" "$_selection" "$_mdir" "$_selection" "$_logdir/report.txt"
		record_phase "$_logdir" tests failed "$_elapsed"
		# shellcheck disable=SC2086
		save_failed_results "$_logdir" $_current_logs
	fi
	# shellcheck disable=SC2086
	preserve_result_logs "$_logdir" $_current_logs
	write_metrics_summary "$_logdir"
	return "$_status"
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
