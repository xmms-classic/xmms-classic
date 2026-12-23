#!/bin/sh
# Classify a pull request's changed paths for the CI fast path.
# Usage:
#   tools/classify-changes.sh <event-name> [path...]
# Reads one changed path per line from stdin when no paths are given on
# the command line. Prints "true" for the heavy/code tier and "false" for
# the docs-only fast tier. Non-pull_request events always take the heavy
# tier, and an empty or blank path list stays heavy so only positively
# identified docs/site-only changes skip the heavy jobs.
set -eu

event=${1:-pull_request}
if [ "$#" -gt 0 ]; then
	shift
fi

if [ "$event" != "pull_request" ]; then
	echo true
	exit 0
fi

code=true
saw_path=false

classify_path()
{
	if [ "$saw_path" = false ]; then
		code=false
		saw_path=true
	fi
	case $1 in
		docs/*|site/*|*.md)
			;;
		*)
			code=true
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

printf '%s\n' "$code"
