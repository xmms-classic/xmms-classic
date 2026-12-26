#!/bin/sh
# Contract tests for the push-time and CI file length guard.
#
# tools/check-file-length.py must accept files at the 500-line boundary,
# reject files beyond it, honor the reviewed baseline as a growth cap for
# grandfathered files, fail on stale baseline entries (file compliant or
# gone), and stay out of intl/. Baseline keys are repo-relative, so the
# fixture cases run from the fixture directory with relative paths, the
# same shape a manual audit from a repo root would use. The --tree and
# hook cases cover the committed paths directly.
#
# .beads/hooks/pre-push must run the checker from the PUSH GUARDRAILS
# section, below the beads-managed block, and must block a push whose tip
# tree carries a file over its limit. The hook cases write loose
# blob/tree objects (never refs) via git plumbing; git gc reclaims them.
#
# Run from just test or directly: tests/test-file-length-guard.sh <top_srcdir>
set -eu

srcdir=$(cd "${1:?usage: test-file-length-guard.sh <top_srcdir>}" && pwd -P)
checker=$srcdir/tools/check-file-length.py
hook=$srcdir/.beads/hooks/pre-push
baseline=$srcdir/tools/file-length-baseline.txt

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

expect_pass()
{
	desc=$1
	shift
	if (cd "$dir" && python3 "$checker" "$@") >/dev/null 2>&1; then
		ok "$desc"
	else
		not_ok "$desc"
	fi
}

expect_fail()
{
	desc=$1
	shift
	if (cd "$dir" && python3 "$checker" "$@") >/dev/null 2>&1; then
		not_ok "$desc"
	else
		ok "$desc"
	fi
}

expect_fail_message()
{
	desc=$1
	shift
	expected=$1
	shift
	out=$( (cd "$dir" && python3 "$checker" "$@") 2>&1 ) && rc=0 || rc=$?
	if [ "$rc" -ne 0 ] &&
		printf '%s\n' "$out" | grep -F -- "$expected" >/dev/null; then
		ok "$desc"
	else
		not_ok "$desc"
	fi
}

dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT INT TERM

mkdir -p "$dir/intl" "$dir/third_party/vendor"

awk 'BEGIN { for (i = 1; i <= 500; i++) printf "int v%d = %d;\n", i, i }' \
	> "$dir/at-limit.c"
awk 'BEGIN { for (i = 1; i <= 501; i++) printf "int v%d = %d;\n", i, i }' \
	> "$dir/over-limit.c"
awk 'BEGIN { for (i = 1; i <= 600; i++) printf "int w%d = %d;\n", i, i }' \
	> "$dir/grandfathered.c"
awk 'BEGIN { for (i = 1; i <= 601; i++) printf "int w%d = %d;\n", i, i }' \
	> "$dir/grandfathered-grown.c"
awk 'BEGIN { for (i = 1; i <= 300; i++) printf "int s%d = %d;\n", i, i }' \
	> "$dir/shrunk.c"
awk 'BEGIN { for (i = 1; i <= 701; i++) printf "int x%d = %d;\n", i, i }' \
	> "$dir/intl/big.c"

awk 'BEGIN { for (i = 1; i <= 700; i++) printf "int t%d = %d;\n", i, i }' \
	> "$dir/third_party/vendor/big.h"
printf 'grandfathered.c\t600\n' > "$dir/base-ok.tsv"
printf 'grandfathered-grown.c\t600\n' > "$dir/base-cap.tsv"
printf 'over-limit.c\t500\n' > "$dir/base-limit.tsv"
printf 'shrunk.c\t700\n' > "$dir/base-stale.tsv"

expect_pass "file at exactly the 500-line limit passes" \
	--baseline base-ok.tsv at-limit.c
expect_fail "501-line file without a baseline entry fails" \
	--baseline base-ok.tsv over-limit.c
expect_fail_message "over-limit error reports the remaining budget" \
	'over by 1; remove at least 1 line' \
	--baseline base-ok.tsv over-limit.c
expect_pass "grandfathered file at its admitted size passes" \
	--baseline base-ok.tsv grandfathered.c
expect_fail "grandfathered file grown past its admitted size fails" \
	--baseline base-cap.tsv grandfathered-grown.c
expect_fail_message "growth-cap error reports the remaining budget" \
	'over the growth cap by 1; remove at least 1 line' \
	--baseline base-cap.tsv grandfathered-grown.c
expect_fail "baseline entry at the limit does not exempt growth" \
	--baseline base-limit.tsv over-limit.c
expect_fail "baseline entry for a file that shrank below the limit is stale" \
	--baseline base-stale.tsv shrunk.c
expect_pass "intl/ sources are out of scope" \
	--baseline base-ok.tsv intl/big.c
expect_pass "third_party vendored sources are out of scope" \
	--baseline base-ok.tsv third_party/vendor/big.h
expect_pass "a missing baseline file leaves every file on its own" \
	--baseline missing.tsv at-limit.c

git_repo=false
if [ "$(git -C "$srcdir" rev-parse --show-toplevel 2>/dev/null || true)" = "$srcdir" ]; then
	git_repo=true
	tree_args="--tree HEAD"
else
	tree_args=""
fi
if (cd "$srcdir" && python3 tools/check-file-length.py --quiet $tree_args \
		--baseline tools/file-length-baseline.txt); then
	ok "current HEAD tree passes with the committed baseline"
else
	not_ok "current HEAD tree passes with the committed baseline"
fi

if [ "$git_repo" = true ]; then
	clean_blob=$(awk 'BEGIN { for (i = 1; i <= 500; i++) printf "int v%d = %d;\n", i, i }' \
		| git -C "$srcdir" hash-object -w --stdin)
	only_tree=$(printf '100644 blob %s\tclean.c\n' "$clean_blob" \
		| git -C "$srcdir" mktree)
	printf 'gone.c\t700\n' > "$dir/base-gone.tsv"
	if python3 "$checker" --tree "$only_tree" \
			--baseline "$dir/base-gone.tsv" >/dev/null 2>&1; then
		not_ok "a baseline entry for a file missing from the tree is stale"
	else
		ok "a baseline entry for a file missing from the tree is stale"
	fi
else
	echo "ok - git tree baseline check skipped (not a git checkout)"
fi

if [ ! -f "$hook" ]; then
	echo "ok - hook checks skipped (no .beads/hooks/pre-push)"
elif [ "$git_repo" != true ]; then
	echo "ok - hook checks skipped (not a git checkout)"
else
if grep -q 'check-comment-ratio\.py' "$hook" \
	&& grep -q 'check-file-length\.py' "$hook" \
	&& grep -q 'BEGIN PUSH GUARDRAILS' "$hook"; then
	ok "hook runs both guardrails"
else
	not_ok "hook runs both guardrails"
fi

beads_end=$(grep -n 'END BEADS INTEGRATION' "$hook" | head -1 | cut -d: -f1)
guard_begin=$(grep -n 'BEGIN PUSH GUARDRAILS' "$hook" | head -1 | cut -d: -f1)
if [ -n "$beads_end" ] && [ -n "$guard_begin" ] \
	&& [ "$beads_end" -lt "$guard_begin" ]; then
	ok "guardrails sit outside the beads-managed section"
else
	not_ok "guardrails sit outside the beads-managed section"
fi

bad_blob=$(awk 'BEGIN { for (i = 1; i <= 501; i++) printf "int v%d = %d;\n", i, i }' \
	| git -C "$srcdir" hash-object -w --stdin)
bad_tree=$(printf '100644 blob %s\tviolate.c\n' "$bad_blob" \
	| git -C "$srcdir" mktree)
empty_tree=$(git -C "$srcdir" mktree </dev/null)
if (cd "$srcdir" && printf 'refs/heads/x %s refs/heads/x %s\n' \
		"$bad_tree" "$empty_tree" | sh .beads/hooks/pre-push) >/dev/null 2>&1; then
	not_ok "hook blocks a tip tree carrying a 501-line file"
else
	ok "hook blocks a tip tree carrying a 501-line file"
fi

clean_tree=$(git -C "$srcdir" rev-parse HEAD^{tree})
if (cd "$srcdir" && printf 'refs/heads/x %s refs/heads/x %s\n' \
		"$clean_tree" "$clean_tree" | sh .beads/hooks/pre-push) >/dev/null 2>&1; then
	ok "hook allows a push of the current tree"
else
	not_ok "hook allows a push of the current tree"
fi
fi

if test "$failures" -ne 0; then
	echo "$failures file length guard checks failed" >&2
	exit 1
fi
