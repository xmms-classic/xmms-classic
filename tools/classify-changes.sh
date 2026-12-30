#!/bin/sh
# Classify a pull request's changed paths for the CI fast path and local
# check selection.
# Usage:
#   tools/classify-changes.sh [--scope] <event-name> [path...]
# Reads one changed path per line from stdin when no paths are given on
# the command line. The default output is "true" for the player/release tier
# and "false" for the docs or agent-tooling fast tier. With --scope it prints
# "docs", "agent-tooling", or "player" (the highest scope present).
# Non-pull_request events always take the player tier, and an empty or blank
# path list stays heavy so only positively identified non-player changes skip
# the player jobs. Agent tooling is an explicit list of local developer and
# agent commands and their contract tests; shared CI, guard, release and
# packaging scripts stay on the player tier. With --packages it prints true
# when a PR changes build, installation, packaging or archive inputs.
set -eu

mode=ci
if [ "${1:-}" = --scope ]; then
	mode=scope
	shift
elif [ "${1:-}" = --packages ]; then
	mode=packages
	shift
fi
event=${1:-pull_request}
if [ "$#" -gt 0 ]; then
	shift
fi

if [ "$event" != "pull_request" ]; then
	case $mode in
		scope) echo player ;;
		*) echo true ;;
	esac
	exit 0
fi

scope=docs
saw_path=false
packaging=false

is_packaging()
{
	case $1 in
		packaging/* | snap/* | meson.build | */meson.build | */*/meson.build | \
			meson_options.txt | .github/workflows/*.yml | \
			tools/build-*.sh | tools/check-appimage.sh | tools/check-snap.sh | \
			tools/package*.sh | tools/source-archive.sh | tools/ci-*.sh | \
			tools/classify-changes.sh | tools/meson-test-selection.sh | \
			tests/test-source-archive.sh | tests/test-package-*.sh | \
			tests/test-dual-ci.sh | tests/test-verification-gates.sh | \
			tests/meson.build)
			return 0
			;;
	esac
	return 1
}

is_agent_tooling()
{
	case $1 in
		.opencode/* | tools/opencode/* | Justfile)
			return 0
			;;
		tools/dev-*.sh | tools/worktree-profile.sh)
			return 0
			;;
		tools/run-quality.py | tools/check-scope.sh | \
			tools/find-test-targets.py | tools/ci-wait.sh | \
			tools/test-skip-hints.py | tools/preflight*.sh)
			return 0
			;;
		tests/test-dev-*.sh | tests/test-quality-tools.sh | \
			tests/test-ci-wait.sh | tests/test-verification-gates.sh | \
			tests/test-preflight*.sh | tests/test-result-report.sh)
			return 0
			;;
	esac
	return 1
}

classify_path()
{
	if [ "$saw_path" = false ]; then
		scope=docs
		saw_path=true
	fi
	if is_packaging "$1"; then
		packaging=true
	fi
	case $1 in
		docs/* | site/* | *.md | .agents/*)
			;;
		*)
			if is_agent_tooling "$1"; then
				case $scope in
					player) ;;
					*) scope=agent-tooling ;;
				esac
			else
				scope=player
			fi
			;;
	esac
}

if [ "$#" -gt 0 ]; then
	for path do
		classify_path "$path"
	done
else
	while IFS= read -r path; do
		classify_path "$path"
	done
fi

if [ "$mode" = scope ]; then
	if [ "$saw_path" = false ]; then
		echo player
	else
		printf '%s\n' "$scope"
	fi
elif [ "$mode" = packages ]; then
	printf '%s\n' "$packaging"
elif [ "$saw_path" = true ] && [ "$scope" != player ]; then
	echo false
else
	echo true
fi
