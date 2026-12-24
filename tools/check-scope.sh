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
if ! git -C "$root" rev-parse --verify --quiet "$base^{commit}" >/dev/null; then
	if [ "$base" = origin/main ] &&
		git -C "$root" rev-parse --verify --quiet 'main^{commit}' >/dev/null; then
		base=main
	else
		echo "check-scope: base ref '$base' not found" >&2
		exit 2
	fi
fi

changed=$(
	{
		git -C "$root" diff --name-only "$base" --
		git -C "$root" ls-files --others --exclude-standard
	} | sed '/^[[:space:]]*$/d'
)
if [ -z "$changed" ]; then
	printf 'check-scope: no changed files against %s\n' "$base"
	exit 0
fi

scope=$(printf '%s\n' "$changed" |
	sh "$script_dir/classify-changes.sh" --scope pull_request)
printf 'Scope: %s\n' "$scope"
case $scope in
	docs)
		cat <<'CHECKS'
Changed files are docs or agent instructions; player build gates stay off.
Recommended local checks:
  sh tools/ci-steps.sh encoding-guard
  git diff --check
Proofread the changed text.
CHECKS
		;;
	agent-tooling)
		cat <<'CHECKS'
Changed files are agent tooling; player build gates and whole-tree lint stay off.
Recommended local checks:
  sh tools/ci-steps.sh encoding-guard
  git diff --check
  python3 tools/opencode/replay.py
  python3 -m unittest tools/opencode/test_session_report.py
Run the standalone tests for the agent tooling you touched.
CHECKS
		;;
	player)
		cat <<'CHECKS'
Player or release files changed.
Recommended local checks:
  just test <name> (or just smoke when no focused test fits)
  just lint (Cppcheck plus changed-code checks) when code changed
  sh tools/ci-steps.sh encoding-guard
CHECKS
		;;
esac
