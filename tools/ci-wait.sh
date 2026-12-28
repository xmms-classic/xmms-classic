#!/bin/sh
# Compact waiter for GitHub Actions workflow runs (xmms-classic-633c).
# Polls `gh run list` and prints one line per run whenever a status or
# conclusion changes, instead of streaming `gh run watch`'s repeated job
# tree. Exits 0 when every run for the target commit completed successfully,
# non-zero otherwise. Uses only gh flags available in gh 2.46.
set -u

usage()
{
	cat <<'EOF'
Usage: tools/ci-wait.sh [options] <ref>
       tools/ci-wait.sh --pr <number> [options]

Wait for the GitHub Actions workflow runs of a target commit and print one
compact line per run whenever its status or conclusion changes.

<ref> is a branch, tag, or commit SHA; runs are matched by the commit it
resolves to, so only runs of the current head are considered. --pr waits for
the head commit of pull request <number> instead and defaults --event to
pull_request.

Options:
  -w, --workflow NAME   Only runs of workflow NAME (file or workflow name)
  -e, --event EVENT     Only runs triggered by EVENT (push, pull_request,
                        workflow_dispatch, ...)
      --pr NUMBER       Wait for the head commit of pull request NUMBER
      --timeout SEC     Give up after SEC seconds (default 3600)
      --interval SEC    Poll every SEC seconds (default 30)
      --repo OWNER/REPO Repository to query
                        (default $GH_REPO or xmms-classic/xmms-classic)
      --gh COMMAND      gh command to run (default $XMMS_CI_WAIT_GH or gh)
  -h, --help            Show this help

A run passes on conclusion success, neutral, or skipped; every other
conclusion counts as a failure. Exit status is 0 when all runs pass, 1 when
any run fails, and 2 on no runs before the timeout, a timeout with runs still
in progress, or an error.
EOF
}

die()
{
	printf 'ci-wait: %s\n' "$1" >&2
	exit 2
}

die_usage()
{
	printf 'ci-wait: %s\n' "$1" >&2
	usage >&2
	exit 2
}

print_failed_job_logs()
{
	run_id=$1
	jobs_jq='.jobs[] | select(.conclusion != "success" and .conclusion != "neutral" and .conclusion != "skipped") | [.databaseId, (.conclusion // "-"), .name] | @tsv'
	if ! jobs_raw=$("$gh_cmd" run view "$run_id" --repo "$repo" \
		--json jobs --jq "$jobs_jq" 2>/dev/null); then
		printf 'ci-wait: could not list failed jobs for run %s\n' "$run_id"
		printf 'ci-wait: logs: gh run view %s --repo %s --log\n' \
			"$run_id" "$repo"
		return 0
	fi
	found=false
	while IFS=$tab read -r job_id job_conclusion job_name; do
		[ -n "$job_id" ] || continue
		found=true
		printf 'ci-wait: failed job %s %s: %s\n' \
			"$job_id" "$job_name" "$job_conclusion"
		printf 'ci-wait: logs: gh run view %s --repo %s --job %s --log\n' \
			"$run_id" "$repo" "$job_id"
	done <<EOF
$jobs_raw
EOF
	if [ "$found" = false ]; then
		printf 'ci-wait: logs: gh run view %s --repo %s --log\n' \
			"$run_id" "$repo"
	fi
}

repo=${GH_REPO:-xmms-classic/xmms-classic}
gh_cmd=${XMMS_CI_WAIT_GH:-gh}
tab=$(printf '\t')
workflow=
event=
pr=
timeout=3600
interval=30
ref=

while [ "$#" -gt 0 ]; do
	case $1 in
	-w | --workflow)
		[ "$#" -ge 2 ] || die_usage "missing argument for $1"
		workflow=$2
		shift 2
		;;
	-e | --event)
		[ "$#" -ge 2 ] || die_usage "missing argument for $1"
		event=$2
		shift 2
		;;
	--pr)
		[ "$#" -ge 2 ] || die_usage "missing argument for $1"
		pr=$2
		shift 2
		;;
	--timeout)
		[ "$#" -ge 2 ] || die_usage "missing argument for $1"
		timeout=$2
		shift 2
		;;
	--interval)
		[ "$#" -ge 2 ] || die_usage "missing argument for $1"
		interval=$2
		shift 2
		;;
	--repo)
		[ "$#" -ge 2 ] || die_usage "missing argument for $1"
		repo=$2
		shift 2
		;;
	--gh)
		[ "$#" -ge 2 ] || die_usage "missing argument for $1"
		gh_cmd=$2
		shift 2
		;;
	-h | --help)
		usage
		exit 0
		;;
	--)
		shift
		break
		;;
	-*)
		die_usage "unknown option: $1"
		;;
	*)
		[ -z "$ref" ] || die_usage "unexpected argument: $1"
		ref=$1
		shift
		;;
	esac
done
[ "$#" -eq 0 ] || die_usage "unexpected argument: $1"

for number in "$timeout" "$interval"; do
	case $number in
	'' | *[!0-9]*) die_usage "expected a number, got: $number" ;;
	esac
done
if [ -n "$pr" ]; then
	case $pr in
	*[!0-9]*) die_usage "expected a pull request number, got: $pr" ;;
	esac
	[ -z "$ref" ] || die_usage "--pr takes no <ref> argument"
	[ -n "$event" ] || event=pull_request
elif [ -z "$ref" ]; then
	die_usage "give a <ref> or --pr NUMBER"
fi

# Resolve the target commit so only runs of the current head are awaited.
if [ -n "$pr" ]; then
	sha=$("$gh_cmd" pr view "$pr" --repo "$repo" \
		--json headRefOid --jq .headRefOid) ||
		die "cannot resolve pull request $pr in $repo"
else
	sha=$("$gh_cmd" api "repos/$repo/commits/$ref" --jq .sha) ||
		die "cannot resolve ref $ref in $repo"
fi
[ -n "$sha" ] || die "target commit resolved empty"

printf 'ci-wait: %s in %s\n' "$sha" "$repo"
[ -z "$workflow" ] || printf 'ci-wait: workflow %s\n' "$workflow"
[ -z "$event" ] || printf 'ci-wait: event %s\n' "$event"

start=$(date +%s)
prev=
announced_empty=false
while :; do
	set -- run list --repo "$repo" --commit "$sha" --limit 100 \
		--json databaseId,name,status,conclusion \
		--jq 'sort_by(.databaseId)[] | [.databaseId, .status, (.conclusion // "-"), .name] | @tsv'
	[ -z "$workflow" ] || set -- "$@" --workflow "$workflow"
	[ -z "$event" ] || set -- "$@" --event "$event"
	raw=$("$gh_cmd" "$@") || die "gh run list failed"

	block=
	pending=0
	failed=0
	failed_ids=
	count=0
	while IFS=$tab read -r rid rstatus rconclusion rname; do
		[ -n "$rid" ] || continue
		count=$((count + 1))
		block="${block}ci-wait: run $rid $rname: $rstatus/$rconclusion
"
		if [ "$rstatus" = completed ]; then
			case $rconclusion in
			success | neutral | skipped) ;;
			*)
				failed=$((failed + 1))
				failed_ids="$failed_ids $rid"
				;;
			esac
		else
			pending=$((pending + 1))
		fi
	done <<EOF
$raw
EOF

	if [ "$block" != "$prev" ]; then
		printf '%s' "$block"
		prev=$block
	fi

	if [ "$count" -eq 0 ]; then
		if [ "$announced_empty" = false ]; then
			printf 'ci-wait: no runs yet for %s\n' "$sha"
			announced_empty=true
		fi
	elif [ "$pending" -eq 0 ]; then
		if [ "$failed" -eq 0 ]; then
			printf 'ci-wait: all %d runs completed successfully\n' "$count"
			exit 0
		fi
		printf 'ci-wait: %d of %d runs failed\n' "$failed" "$count"
		for failed_run in $failed_ids; do
			print_failed_job_logs "$failed_run"
		done
		exit 1
	fi

	elapsed=$(($(date +%s) - start))
	if [ "$elapsed" -ge "$timeout" ]; then
		if [ "$count" -eq 0 ]; then
			printf 'ci-wait: no runs found for %s after %ds\n' \
				"$sha" "$elapsed" >&2
		else
			printf 'ci-wait: timed out after %ds with %d of %d runs still in progress\n' \
				"$elapsed" "$pending" "$count" >&2
		fi
		exit 2
	fi
	sleep "$interval"
done
