#!/bin/sh
# Contract tests for tools/ci-wait.sh, the compact GitHub Actions run waiter
# (xmms-classic-633c). Static wiring checks always run; dynamic scenarios
# stub `gh` on PATH and cover all-success completion, a failing run, compact
# output shape, the timeout and no-runs paths, and transient gh failure
# retries with permanent-failure passthrough.
set -eu

srcdir=$(CDPATH='' cd -- "${1:-.}" && pwd -P)
tools=$srcdir/tools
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

require_file()
{
	if test -f "$srcdir/$1"; then
		ok "includes $1"
	else
		not_ok "includes $1"
	fi
}

require_text()
{
	file=$1
	text=$2
	description=$3
	if test -f "$srcdir/$file" &&
		grep -F -- "$text" "$srcdir/$file" >/dev/null; then
		ok "$description"
	else
		not_ok "$description"
	fi
}

require_log()
{
	if grep -F -- "$1" "$STUB_LOG" >/dev/null; then
		ok "$2"
	else
		not_ok "$2 (missing in stub log: $1)"
	fi
}

require_no_log()
{
	if grep -F -- "$1" "$STUB_LOG" >/dev/null; then
		not_ok "$2 (unexpected in stub log: $1)"
	else
		ok "$2"
	fi
}

for file in \
	tools/ci-wait.sh \
	tests/test-ci-wait.sh \
	tests/expected-inventory.json \
	tests/meson.build \
	docs/agents/verification-reports.md; do
	require_file "$file"
done
require_text tests/meson.build "'test-ci-wait'" \
	'registers the CI wait contract test with Meson'
require_text tests/meson.build 'test-ci-wait.sh' \
	'runs the CI wait contract test from Meson'
require_text tests/expected-inventory.json '"test-ci-wait"' \
	'records the CI wait contract test in the expected inventory'
require_text docs/agents/verification-reports.md 'tools/ci-wait.sh' \
	'documents the CI wait helper in the agent workflow docs'

dir=$(mktemp -d "${TMPDIR:-/tmp}/xmms-ci-wait-test.XXXXXX")
trap 'rm -rf "$dir"' EXIT HUP INT TERM
stubbin=$dir/stubbin
mkdir -p "$stubbin"
STUB_LOG="$dir/stub.log"
export STUB_LOG
STUB_SLEEP_LOG="$dir/sleep.log"
export STUB_SLEEP_LOG
STUB_DIR="$dir"
export STUB_DIR

cat >"$stubbin/gh" <<'EOF'
#!/bin/sh
printf 'gh %s\n' "$*" >>"$STUB_LOG"
maybe_fail()
{
	fail_file=$STUB_DIR/fail_$1
	test -f "$fail_file" || return 0
	fail_spec=$(cat "$fail_file")
	fail_left=${fail_spec%% *}
	fail_kind=${fail_spec#* }
	test "$fail_left" -gt 0 || return 0
	printf '%s %s\n' "$((fail_left - 1))" "$fail_kind" >"$fail_file"
	case $fail_kind in
	transient)
		printf 'Post "https://api.github.com/graphql": net/http: TLS handshake timeout\n' >&2
		;;
	transient-http)
		printf 'gh: HTTP 503: Service Unavailable\n' >&2
		;;
	statuslike)
		printf 'gh: HTTP 404: Not Found for https://api.github.com/repos/x/commits/status/503\n' >&2
		;;
	*)
		printf 'gh: HTTP 404: Not Found\n' >&2
		;;
	esac
	exit 1
}
command=$1
shift
case $command in
api | pr)
	maybe_fail "$command"
	printf '%s\n' "0123456789abcdef0123456789abcdef01234567"
	;;
run)
	subcommand=$1
	shift
	case $subcommand in
	list)
		maybe_fail list
		count=0
		test ! -f "$STUB_DIR/count" || count=$(cat "$STUB_DIR/count")
		count=$((count + 1))
		printf '%s\n' "$count" >"$STUB_DIR/count"
		mode=$(cat "$STUB_DIR/mode")
		case $mode in
		done)
			printf '101\tcompleted\tsuccess\tCI\n'
			;;
		success)
			if test "$count" -lt 3; then
				printf '101\tin_progress\t-\tCI\n'
			else
				printf '101\tcompleted\tsuccess\tCI\n'
			fi
			;;
		failure)
			printf '101\tcompleted\tfailure\tCI\n'
			printf '102\tcompleted\tsuccess\tRelease gates\n'
			;;
		pending)
			printf '101\tin_progress\t-\tCI\n'
			;;
		empty)
			;;
		*)
			printf 'gh stub: unknown mode %s\n' "$mode" >&2
			exit 1
			;;
		esac
		;;
	view)
		maybe_fail jobs
		run_id=$1
		jobs_mode=ok
		test ! -f "$STUB_DIR/jobs_mode" ||
			jobs_mode=$(cat "$STUB_DIR/jobs_mode")
		case $jobs_mode in
		ok)
			if test "$run_id" = 101; then
				printf '501\tfailure\tBuild and test\n'
				printf '502\tfailure\tC lint\n'
			fi
			;;
		error)
			printf 'gh stub: job query failed\n' >&2
			exit 1
			;;
		*)
			printf 'gh stub: unknown jobs mode %s\n' "$jobs_mode" >&2
			exit 1
			;;
		esac
		;;
	*)
		printf 'gh stub: unknown run subcommand %s\n' "$subcommand" >&2
		exit 1
		;;
	esac
	;;
*)
	printf 'gh stub: unknown command %s\n' "$command" >&2
	exit 1
	;;
esac
EOF
cat >"$stubbin/sleep" <<'EOF'
#!/bin/sh
printf 'sleep %s\n' "$*" >>"$STUB_SLEEP_LOG"
case ${1:-} in
'' | *[!0-9]*) ;;
*)
	if [ -n "${STUB_SLEEP_REAL_MAX:-}" ] &&
		[ "$1" -gt 0 ] && [ "$1" -le "$STUB_SLEEP_REAL_MAX" ]; then
		/bin/sleep "$1"
	fi
	;;
esac
exit 0
EOF
chmod +x "$stubbin/gh" "$stubbin/sleep"
realbin=$PATH

set_mode()
{
	printf '%s\n' "$1" >"$dir/mode"
	rm -f "$dir/count" "$dir/jobs_mode" "$dir"/fail_*
}

set_jobs_mode()
{
	printf '%s\n' "$1" >"$dir/jobs_mode"
}

set_fail()
{
	printf '%s %s\n' "$2" "$3" >"$dir/fail_$1"
}

require_log_count()
{
	actual=$(grep -c -F -- "$1" "$STUB_LOG" || true)
	if test "$actual" -eq "$2"; then
		ok "$3"
	else
		not_ok "$3 (expected $2 calls, saw $actual)"
	fi
}

require_sleep_seen()
{
	if grep -Fx -- "sleep $1" "$STUB_SLEEP_LOG" >/dev/null; then
		ok "$2"
	else
		not_ok "$2 (sleep log lacks sleep $1)"
	fi
}

require_no_sleep_over()
{
	if awk -v max="$1" '$1 == "sleep" && $2 > max { found = 1 }
		END { exit !found }' "$STUB_SLEEP_LOG"; then
		not_ok "$2"
	else
		ok "$2"
	fi
}

require_status()
{
	if test "$wait_status" -eq "$1"; then
		ok "$2"
	else
		not_ok "$2 (status $wait_status)"
	fi
}

run_waiter()
{
	# Sets wait_out and wait_status; the waiter must never hang the test.
	wait_out=$(PATH="$stubbin:$realbin" \
		"$tools/ci-wait.sh" --interval 0 --timeout 4 "$@" 2>&1) &&
		wait_status=0 || wait_status=$?
}

require_out()
{
	if printf '%s\n' "$wait_out" | grep -F -- "$1" >/dev/null; then
		ok "$2"
	else
		not_ok "$2 (missing output: $1)"
	fi
}

require_no_out()
{
	if printf '%s\n' "$wait_out" | grep -F -- "$1" >/dev/null; then
		not_ok "$2 (unexpected output: $1)"
	else
		ok "$2"
	fi
}

# All-success completion: three polls, one printed state change.
set_mode success
run_waiter main
if test "$wait_status" -eq 0; then
	ok "exits zero when every run succeeds"
else
	not_ok "exits zero when every run succeeds (status $wait_status)"
fi
require_out 'ci-wait: run 101 CI: in_progress/-' \
	'prints the pending run with status and conclusion'
require_out 'ci-wait: run 101 CI: completed/success' \
	'prints the completed run with status and conclusion'
require_out 'ci-wait: all 1 runs completed successfully' \
	'prints the all-success summary'
if test "$(printf '%s\n' "$wait_out" |
	grep -c -F -- 'ci-wait: run 101 CI: in_progress/-')" -eq 1; then
	ok "repeats no line while the state is unchanged"
else
	not_ok "repeats no line while the state is unchanged"
fi
if printf '%s\n' "$wait_out" | grep -v '^ci-wait: ' >/dev/null; then
	not_ok "prints only compact ci-wait lines"
else
	ok "prints only compact ci-wait lines"
fi
require_no_out 'failed job' \
	'does not print failed job details when runs pass'
require_no_out 'logs:' \
	'does not print log hints when runs pass'
require_no_log 'gh run view ' \
	'does not query job details when runs pass'
require_log '--repo xmms-classic/xmms-classic --commit' \
	'defaults to the xmms-classic repository'

# Failing run: exit non-zero and name the failure.
set_mode failure
run_waiter main
if test "$wait_status" -eq 1; then
	ok "exits 1 when a run fails"
else
	not_ok "exits 1 when a run fails (status $wait_status)"
fi
require_out 'ci-wait: run 101 CI: completed/failure' \
	'prints the failed run conclusion'
require_out 'ci-wait: run 102 Release gates: completed/success' \
	'prints the passing run conclusion'
require_out 'ci-wait: 1 of 2 runs failed' \
	'prints the failure summary'
require_out 'ci-wait: failed job 501 Build and test: failure' \
	'prints the first failed job name, ID, and conclusion'
require_out 'ci-wait: failed job 502 C lint: failure' \
	'prints every failed job name, ID, and conclusion'
require_out 'ci-wait: logs: gh run view 101 --repo xmms-classic/xmms-classic --job 501 --log' \
	'prints a log-retrieval hint for each failed job'
require_log 'gh run view 101 --repo xmms-classic/xmms-classic --json jobs' \
	'queries failed jobs with gh run view --json jobs'
require_no_log 'gh run view 102' \
	'queries job details only for failed runs'

# Job query failure: keep the failure exit and fall back to a run-level hint.
set_mode failure
set_jobs_mode error
run_waiter main
if test "$wait_status" -eq 1; then
	ok "exits 1 when the failed-job query errors"
else
	not_ok "exits 1 when the failed-job query errors (status $wait_status)"
fi
require_out 'ci-wait: 1 of 2 runs failed' \
	'prints the failure summary after a job query error'
require_out 'ci-wait: could not list failed jobs for run 101' \
	'reports a failed job query'
require_out 'ci-wait: logs: gh run view 101 --repo xmms-classic/xmms-classic --log' \
	'falls back to a run-level log hint after a job query error'
require_no_out 'ci-wait: failed job' \
	'prints no failed job details after a job query error'

# No runs: fail clearly instead of waiting forever.
set_mode empty
run_waiter --timeout 1 main
if test "$wait_status" -eq 2; then
	ok "exits 2 when no runs appear before the timeout"
else
	not_ok "exits 2 when no runs appear before the timeout (status $wait_status)"
fi
require_out 'ci-wait: no runs found' \
	'prints the no-runs message'

# Runs that never finish: fail clearly on the timeout.
set_mode pending
run_waiter --timeout 1 main
if test "$wait_status" -eq 2; then
	ok "exits 2 when runs stay in progress past the timeout"
else
	not_ok "exits 2 when runs stay in progress past the timeout (status $wait_status)"
fi
require_out 'timed out' \
	'prints the timeout message'

# Filters and repository defaults reach gh.
: >"$STUB_LOG"
set_mode done
run_waiter v0.2.0 --repo other/repo --event workflow_dispatch \
	--workflow release-linux-packages.yml
require_log 'gh api repos/other/repo/commits/v0.2.0' \
	'resolves the ref in the selected repository'
require_log '--repo other/repo --commit 0123456789abcdef0123456789abcdef01234567' \
	'lists runs of the target commit in the selected repository'
require_log '--workflow release-linux-packages.yml' \
	'forwards the workflow filter'
require_log '--event workflow_dispatch' \
	'forwards the event filter'

# Pull request mode resolves the head commit and defaults to pull_request.
: >"$STUB_LOG"
set_mode done
run_waiter --pr 123
require_log 'gh pr view 123' \
	'resolves the pull request head commit'
require_no_log 'gh api ' \
	'does not resolve a ref in pull request mode'
require_log '--event pull_request' \
	'defaults pull request runs to the pull_request event'

# Transient TLS failures retry and recover without losing CI status.
: >"$STUB_LOG"
set_mode done
set_fail pr 2 transient
run_waiter --pr 123 --retries 2 --retry-delay 0
require_status 0 "recovers from transient PR resolution failures"
require_out 'resolve pull request 123: transient error, retry 1/2 in 0s' \
	'reports the first transient PR resolution retry'
require_out 'resolve pull request 123: transient error, retry 2/2 in 0s' \
	'reports the second transient PR resolution retry'
require_out 'ci-wait: all 1 runs completed successfully' \
	'completes after a transient PR resolution failure'
require_log_count 'gh pr view 123' 3 \
	'retries pull request resolution until it succeeds'

: >"$STUB_LOG"
set_mode done
set_fail api 1 transient
run_waiter main --retries 1 --retry-delay 0
require_status 0 "recovers from a transient ref resolution failure"
require_out 'resolve ref main: transient error, retry 1/1 in 0s' \
	'reports a transient ref resolution retry'
require_log_count 'gh api repos/xmms-classic/xmms-classic/commits/main' 2 \
	'retries ref resolution until it succeeds'

: >"$STUB_LOG"
set_mode done
set_fail list 2 transient
run_waiter main --retries 2 --retry-delay 0
require_status 0 "recovers from transient run list failures"
require_out 'gh run list: transient error, retry 2/2 in 0s' \
	'reports a transient run list retry'
require_out 'ci-wait: run 101 CI: completed/success' \
	'prints the CI status after run list recovery'
require_log_count 'gh run list --repo' 3 \
	'retries gh run list until it succeeds'

: >"$STUB_LOG"
set_mode failure
set_fail jobs 1 transient
run_waiter main --retries 1 --retry-delay 0
require_status 1 "keeps the failure exit after a transient job query retry"
require_out 'list failed jobs for run 101: transient error, retry 1/1 in 0s' \
	'reports a transient job query retry'
require_out 'ci-wait: failed job 501 Build and test: failure' \
	'still prints failed jobs after transient job query recovery'
require_log_count 'gh run view 101 --repo xmms-classic/xmms-classic --json jobs' 2 \
	'retries failed job listing until it succeeds'

# Exhausted transient retries fail with a clear diagnostic and exit 2.
: >"$STUB_LOG"
set_mode done
set_fail list 9 transient
run_waiter main --retries 2 --retry-delay 0
require_status 2 "exits 2 when transient run list failures exhaust retries"
require_out 'gh run list failed after 2 retries: Post "https://api.github.com/graphql": net/http: TLS handshake timeout' \
	'reports the exhausted retry diagnostic with the TLS error'
require_out 'ci-wait: gh run list failed' \
	'keeps the run list failure diagnostic'
require_log_count 'gh run list --repo' 3 \
	'stops transient run list retries at the configured bound'

: >"$STUB_LOG"
set_mode done
set_fail pr 9 transient
run_waiter --pr 123 --retries 1 --retry-delay 0
require_status 2 "exits 2 when transient PR resolution failures exhaust retries"
require_out 'resolve pull request 123 failed after 1 retries: Post "https://api.github.com/graphql": net/http: TLS handshake timeout' \
	'reports the exhausted PR resolution diagnostic'
require_log_count 'gh pr view 123' 2 \
	'stops transient PR resolution retries at the configured bound'

# Genuine HTTP transient statuses still retry and recover.
: >"$STUB_LOG"
set_mode done
set_fail api 1 transient-http
run_waiter main --retries 1 --retry-delay 0
require_status 0 "recovers from a transient HTTP 503 failure"
require_out 'resolve ref main: transient error, retry 1/1 in 0s' \
	'reports the HTTP 503 retry'
require_log_count 'gh api repos/xmms-classic/xmms-classic/commits/main' 2 \
	'retries a genuine HTTP 503 response'

# Status-like numbers in a permanent error do not trigger retries.
: >"$STUB_LOG"
set_mode done
set_fail api 9 statuslike
run_waiter main --retries 2 --retry-delay 0
require_status 2 "does not retry a permanent error with status/503 in its URL"
require_out 'resolve ref main failed (not retrying):' \
	'reports the permanent status-like error without retrying'
require_no_out 'transient error' \
	'does not treat a URL path containing 503 as transient'
require_log_count 'gh api repos/xmms-classic/xmms-classic/commits/main' 1 \
	'attempts a status-like permanent error once'

# Retry delays above the documented cap are rejected.
: >"$STUB_LOG"
set_mode done
run_waiter main --retries 1 --retry-delay 31
require_status 2 "rejects an initial retry delay above 30 seconds"
require_out 'retry delay must be between 0 and 30 seconds' \
	'explains the retry delay bound'

# Backoff doubles up to but not past 30 seconds.
: >"$STUB_LOG"
: >"$STUB_SLEEP_LOG"
set_mode done
set_fail list 2 transient
run_waiter main --retries 2 --retry-delay 20 --timeout 60
require_status 0 "recovers with capped backoff"
require_sleep_seen 20 "sleeps the initial 20-second retry delay"
require_sleep_seen 30 "caps the doubled retry delay at 30 seconds"
require_no_sleep_over 30 "never sleeps longer than the backoff cap"

# Retry sleeps stay within the remaining timeout budget.
: >"$STUB_LOG"
: >"$STUB_SLEEP_LOG"
set_mode done
set_fail pr 9 transient
STUB_SLEEP_REAL_MAX=1
export STUB_SLEEP_REAL_MAX
run_waiter --pr 123 --retries 5 --retry-delay 30 --timeout 1
unset STUB_SLEEP_REAL_MAX
require_status 2 "exits 2 when the retry timeout budget is exhausted"
require_out 'timeout budget exhausted' \
	'reports the exhausted retry timeout budget'
require_log_count 'gh pr view 123' 1 \
	'stops before another request after the timeout budget is spent'
require_no_sleep_over 1 "bounds retry sleeps by the remaining timeout"
sleep_calls=$(grep -c '^sleep ' "$STUB_SLEEP_LOG" || true)
if [ "$sleep_calls" -le 1 ]; then
	ok "stops retrying once the timeout budget is spent"
else
	not_ok "stops retrying once the timeout budget is spent (saw $sleep_calls sleeps)"
fi

# Permanent failures fail immediately without retrying.
: >"$STUB_LOG"
set_mode done
set_fail list 9 permanent
run_waiter main --retries 2 --retry-delay 0
require_status 2 "exits 2 on permanent run list failures"
require_out 'gh run list failed (not retrying): gh: HTTP 404: Not Found' \
	'reports a permanent run list failure without retrying'
require_no_out 'transient error' \
	'does not retry a permanent run list failure'
require_log_count 'gh run list --repo' 1 \
	'makes only one attempt for a permanent run list failure'

: >"$STUB_LOG"
set_mode done
set_fail pr 9 permanent
run_waiter --pr 123 --retries 2 --retry-delay 0
require_status 2 "exits 2 on permanent PR resolution failures"
require_out 'resolve pull request 123 failed (not retrying): gh: HTTP 404: Not Found' \
	'reports a permanent PR resolution failure without retrying'
require_log_count 'gh pr view 123' 1 \
	'makes only one attempt for a permanent PR resolution failure'

: >"$STUB_LOG"
set_mode failure
set_fail jobs 9 permanent
run_waiter main --retries 2 --retry-delay 0
require_status 1 "keeps the failure exit on a permanent job query failure"
require_out 'list failed jobs for run 101 failed (not retrying): gh: HTTP 404: Not Found' \
	'reports a permanent job query failure without retrying'
require_log_count 'gh run view 101 --repo xmms-classic/xmms-classic --json jobs' 1 \
	'makes only one attempt for a permanent job query failure'

if test "$failures" -eq 0; then
	echo "all ci-wait contract tests passed"
	exit 0
fi
echo "$failures ci-wait contract tests failed" >&2
exit 1
