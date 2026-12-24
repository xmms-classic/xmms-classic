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
# the player jobs.
set -eu

mode=ci
if [ "${1:-}" = --scope ]; then
	mode=scope
	shift
fi
event=${1:-pull_request}
if [ "$#" -gt 0 ]; then
	shift
fi

if [ "$event" != "pull_request" ]; then
	if [ "$mode" = scope ]; then
		echo player
	else
		echo true
	fi
	exit 0
fi

scope=docs
saw_path=false

classify_path()
{
	if [ "$saw_path" = false ]; then
		scope=docs
		saw_path=true
	fi
	case $1 in
		.opencode/* | tools/opencode/*)
			case $scope in
				player) ;;
				*) scope=agent-tooling ;;
			esac
			;;
		docs/* | site/* | *.md | .agents/*)
			;;
		*)
			scope=player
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
elif [ "$saw_path" = true ] && [ "$scope" != player ]; then
	echo false
else
	echo true
fi
