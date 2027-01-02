#!/bin/sh
# Report the changed-path scope against a base ref and print the matching
# local checks. Uses the shared classifier rules from tools/classify-changes.sh.
# Usage: tools/check-scope.sh [BASE_REF]
set -eu

case $0 in
	*/*) script_dir=${0%/*} ;;
	*) script_dir=. ;;
esac
script_dir=$(CDPATH='' cd -- "$script_dir" && pwd -P) || exit 1
root=$(git rev-parse --show-toplevel 2>/dev/null) || {
	echo "check-scope: not inside a git worktree" >&2
	exit 2
}
base=${1:-${XMMS_CHECK_SCOPE_BASE:-origin/main}}
base_ok=true
if ! git -C "$root" rev-parse --verify --quiet "$base^{commit}" >/dev/null; then
	if [ "$base" = origin/main ] &&
		git -C "$root" rev-parse --verify --quiet 'main^{commit}' >/dev/null; then
		base=main
	else
		echo "check-scope: warning: base ref '$base' not found; using conservative player fallback" >&2
		base_ok=false
	fi
fi

if [ "$base_ok" = true ]; then
	if ! merge_base=$(git -C "$root" merge-base "$base" HEAD 2>/dev/null); then
		echo "check-scope: warning: cannot find a merge base against '$base'; using conservative player fallback" >&2
		base_ok=false
	fi
fi
changed=
if [ "$base_ok" = true ]; then
	tracked=$(git -C "$root" diff --name-only --no-renames "$merge_base" --)
	untracked=$(git -C "$root" ls-files --others --exclude-standard)
	if [ -z "$tracked$untracked" ]; then
		printf 'check-scope: no changed files against %s\n' "$base"
		exit 0
	fi
	changed=$(printf '%s\n' "$tracked" "$untracked" | sed '/^$/d')
fi

if [ -n "$changed" ]; then
	explain=$(printf '%s\n' "$changed" |
		sh "$script_dir/classify-changes.sh" --explain pull_request)
else
	explain=$(sh "$script_dir/classify-changes.sh" --explain pull_request </dev/null)
fi
scope=$(printf '%s\n' "$explain" | sed -n 's/^scope: //p')
areas=$(printf '%s\n' "$explain" | sed -n 's/^areas: //p')
printf 'Scope: %s\n' "$scope"

print_area_explain()
{
	printf '%s\n' "$explain" | while IFS= read -r line; do
		case $line in
			areas:*)
				printf 'Affected areas: %s\n' "${line#areas: }"
				;;
			reason:*)
				_reason=${line#reason: }
				case $_reason in
					docs:* | agent-tooling:*) ;;
					*) printf '  %s\n' "$_reason" ;;
				esac
				;;
			fallback:*)
				printf 'Fallback: %s (conservative: all areas)\n' "${line#fallback: }"
				;;
		esac
	done
}

print_selection_plan()
{
	if [ -z "$areas" ] ||
		[ ! -f "$script_dir/meson-test-selection.sh" ] ||
		[ ! -f "$root/tests/expected-inventory.json" ]; then
		return 0
	fi
	_plan_rc=0
	_plan=$(sh "$script_dir/meson-test-selection.sh" --plan "$areas" 2>&1) ||
		_plan_rc=$?
	if [ "$_plan_rc" -eq 0 ]; then
		printf 'Matching local and CI test selection (XMMS_CHANGE_AREAS=%s):\n' "$areas"
		printf '%s\n' "$_plan" | sed 's/^/  /'
	else
		echo "check-scope: warning: area selection plan failed; showing fallback guidance" >&2
	fi
}

tooling_checks=
add_tooling_check()
{
	case "
$tooling_checks
" in
		*"
$1
"*) ;;
		*) tooling_checks="${tooling_checks}${tooling_checks:+
}$1" ;;
	esac
}

map_tooling_path()
{
	case $1 in
		.opencode/* | tools/opencode/*)
			add_tooling_check "python3 tools/opencode/replay.py"
			add_tooling_check "python3 -m unittest tools/opencode/test_session_report.py"
			;;
		Justfile)
			add_tooling_check "sh tests/test-dev-just.sh ."
			add_tooling_check "sh tests/test-quality-tools.sh ."
			add_tooling_check "sh tests/test-verification-gates.sh ."
			add_tooling_check "sh tests/test-dual-ci.sh ."
			;;
		tools/dev-just.sh | tools/dev-meson.sh | tools/dev-doctor.sh | \
			tools/dev-pinned.sh | tools/test-skip-hints.py | \
			tools/worktree-profile.sh | tests/test-dev-just.sh)
			add_tooling_check "sh tests/test-dev-just.sh ."
			;;
		tools/dev-scheduler.sh | tools/dev-bounds.sh | \
			tests/test-dev-scheduler.sh)
			add_tooling_check "sh tests/test-dev-scheduler.sh ."
			;;
		tools/dev-ci.sh)
			add_tooling_check "sh tests/test-dual-ci.sh ."
			;;
		tools/run-quality.py | tools/check-scope.sh | \
			tools/find-test-targets.py | tests/test-quality-tools.sh)
			add_tooling_check "sh tests/test-quality-tools.sh ."
			;;
		tools/ci-wait.sh | tests/test-ci-wait.sh)
			add_tooling_check "sh tests/test-ci-wait.sh ."
			;;
		tools/preflight.sh | tests/test-preflight.sh)
			add_tooling_check "sh tests/test-preflight.sh ."
			;;
		tools/test-report.py | tests/test-result-report.sh)
			add_tooling_check "sh tests/test-result-report.sh ."
			;;
		tools/verification-metrics.py | tests/test-verification-metrics.sh)
			add_tooling_check "sh tests/test-verification-metrics.sh ."
			;;
		tools/nightly-report.py | tests/test-nightly-report.sh)
			add_tooling_check "sh tests/test-nightly-report.sh ."
			;;
		tools/nightly-status.sh | tools/nightly-stress.sh | \
			tools/nightly-audio-stress.py | \
			tools/prune-actions-caches.py | \
			tests/test-nightly-workflow.sh)
			add_tooling_check "sh tests/test-nightly-workflow.sh ."
			;;
		tests/test-verification-gates.sh)
			add_tooling_check "sh tests/test-verification-gates.sh ."
			;;
	esac
}

case $scope in
	docs)
		cat <<'CHECKS'
Changed files are docs or agent instructions; player build gates stay off.
Recommended local checks:
  sh tools/ci-steps.sh encoding-guard
  sh tools/ci-steps.sh history-page
  sh tools/ci-steps.sh architecture-page
  git diff --check
Proofread the changed text.
CHECKS
		;;
	agent-tooling)
		tooling_checks=
		while IFS= read -r changed_path; do
			[ -n "$changed_path" ] || continue
			map_tooling_path "$changed_path"
		done <<EOF
$changed
EOF
		cat <<'CHECKS'
Changed files are agent tooling; player build gates and whole-tree lint stay off.
Recommended local checks:
  sh tools/ci-steps.sh encoding-guard
  git diff --check
CHECKS
		if [ -n "$tooling_checks" ]; then
			printf '%s\n' "$tooling_checks" | sed 's/^/  /'
		else
			printf '  Run the standalone tests for the changed tooling (see tests/ and docs/dev-profiles.md).\n'
		fi
		;;
	player)
		print_area_explain
		print_selection_plan
		targets=
		shared=
		if command -v python3 >/dev/null 2>&1 &&
			[ -f "$script_dir/find-test-targets.py" ]; then
			if mapped=$(printf '%s\n' "$changed" |
				python3 "$script_dir/find-test-targets.py" --root "$root" --separate); then
				targets=$(printf '%s\n' "$mapped" | sed -n 's/^direct: //p')
				shared=$(printf '%s\n' "$mapped" | sed -n 's/^shared: //p')
			else
				echo "check-scope: warning: test target mapping failed; showing fallback guidance" >&2
				targets=
				shared=
			fi
		fi
		cat <<'CHECKS'
Player or release files changed.
Recommended local checks:
CHECKS
		if [ -n "$targets" ]; then
			printf '  just test %s\n' "$targets"
		elif [ -n "$shared" ]; then
			printf '  No direct test target matched; shared-file targets need manual selection.\n'
		else
			printf '  just test <name> (or just smoke when no focused test fits)\n'
		fi
		if [ -n "$shared" ]; then
			shared_count=$(
				printf '%s\n' "$shared" | awk '{count += NF} END {print count + 0}'
			)
			if [ "$shared_count" -le 8 ]; then
				printf '  Shared-file targets (choose relevant tests or run `just smoke`):\n'
				printf '    %s\n' "$shared"
			else
				printf '  Shared-file targets: %s tests (choose relevant tests with `just test <name>` or run `just smoke`)\n' \
					"$shared_count"
			fi
		fi
		cat <<'CHECKS'
  just lint (includes Cppcheck when C sources or headers change)
  just pinned lint (authoritative Cppcheck 2.13 profile before pushing C changes)
  sh tools/ci-steps.sh encoding-guard
  sh tools/ci-steps.sh architecture-guard
CHECKS
		;;
esac
