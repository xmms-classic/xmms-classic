#!/bin/sh
# Contract tests for tools/cleanup-merged-worktree.py
# (xmms-classic-3xx.3). Static checks always run; dynamic scenarios use a
# temporary Git repository with a bare origin remote and a stub bd on PATH.
# Dynamic scenarios report themselves skipped when git or python3 is
# unavailable, as in the pinned CI image.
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

for file in \
	tools/cleanup-merged-worktree.py \
	tests/test-cleanup-merged.sh; do
	require_file "$file"
done

require_text tests/meson.build "'test-cleanup-merged'" \
	'registers the cleanup contract test with Meson'
require_text tests/meson.build 'test-cleanup-merged.sh' \
	'runs the cleanup contract test from Meson'
require_text tests/expected-inventory.json '"test-cleanup-merged"' \
	'records the cleanup contract test in the expected inventory'
require_text tools/cleanup-merged-worktree.py '["worktree", "remove"]' \
	'uses git worktree remove for linked worktrees'
require_text tools/cleanup-merged-worktree.py '--dry-run' \
	'implements a dry-run mode'
require_text AGENTS.md 'tools/cleanup-merged-worktree.py' \
	'documents the cleanup helper in AGENTS.md'
require_text AGENTS.md 'integration/xmms-classic-' \
	'documents integration-branch batches in AGENTS.md'
require_text docs/parallel-development.md 'tools/cleanup-merged-worktree.py' \
	'documents the cleanup helper in parallel-development.md'
require_text docs/parallel-development.md 'integration/xmms-classic-' \
	'documents integration-branch batches in parallel-development.md'
require_text docs/parallel-development.md 'bd dolt pull' \
	'documents parent-owned Beads mutations in parallel-development.md'
if [ -f "$srcdir/.agents/skills/implement-spec/SKILL.md" ]; then
	require_text .agents/skills/implement-spec/SKILL.md \
		'tools/cleanup-merged-worktree.py' \
		'documents the cleanup helper in the implement-spec skill'
else
	ok "documents the cleanup helper in the implement-spec skill (skipped: .agents not shipped)"
fi

if ! command -v git >/dev/null 2>&1 ||
	! command -v python3 >/dev/null 2>&1; then
	ok "dry run changes nothing and does not close beads (skipped: git or python3 not available)"
	ok "real run removes worktree, local and remote branches, and closes beads (skipped: git or python3 not available)"
	ok "already-cleaned branches are idempotent (skipped: git or python3 not available)"
	ok "already-missing linked worktrees are pruned idempotently (skipped: git or python3 not available)"
	ok "unmerged branches are refused unless forced (skipped: git or python3 not available)"
	ok "no-remote keeps the origin branch (skipped: git or python3 not available)"
	ok "the main worktree is never removed (skipped: git or python3 not available)"
	exit "$failures"
fi

python_bin=$(command -v python3)
helper=$tools/cleanup-merged-worktree.py
dir=$(mktemp -d "${TMPDIR:-/tmp}/xmms-cleanup-merged.XXXXXX")
trap 'rm -rf "$dir"' EXIT HUP INT TERM

fakebin=$dir/fakebin
mkdir -p "$fakebin"
STUB_LOG=$dir/bd.log
: > "$STUB_LOG"
export STUB_LOG
cat > "$fakebin/bd" <<'EOF'
#!/bin/sh
{
	printf 'bd'
	for arg in "$@"; do
		printf ' %s' "$arg"
	done
	printf '\n'
} >> "$STUB_LOG"
exit 0
EOF
chmod +x "$fakebin/bd"

remote=$dir/origin.git
repo=$dir/main
git init --bare -q "$remote"
git init -q -b main "$repo"
git -C "$repo" config user.name 'Cleanup Test'
git -C "$repo" config user.email cleanup@example.invalid
git -C "$repo" config commit.gpgsign false
printf 'initial\n' > "$repo/README"
git -C "$repo" add README
git -C "$repo" commit -q -m initial
git -C "$repo" remote add origin "$remote"
git -C "$repo" push -q -u origin main

run_cleanup()
{
	_rc=0
	_out=$(
		cd "$repo" &&
			PATH="$fakebin:$PATH" "$python_bin" "$helper" "$@" 2>&1
	) || _rc=$?
	printf '%s\n' "$_out"
	return "$_rc"
}

branch_exists_local()
{
	git -C "$repo" show-ref --verify --quiet "refs/heads/$1"
}

branch_exists_remote()
{
	git --git-dir="$remote" show-ref --verify --quiet "refs/heads/$1"
}

worktree_listed()
{
	git -C "$repo" worktree list --porcelain | grep -F -- "worktree $1" >/dev/null
}

make_merged_branch()
{
	_branch=$1
	_wt=$2
	_file=$(printf '%s' "$_branch" | tr '/' '-')
	git -C "$repo" checkout -q -b "$_branch" main
	printf '%s\n' "$_branch" > "$repo/$_file.txt"
	git -C "$repo" add "$_file.txt"
	git -C "$repo" commit -q -m "$_branch"
	git -C "$repo" push -q -u origin "$_branch"
	git -C "$repo" checkout -q main
	git -C "$repo" merge -q --no-ff -m "merge $_branch" "$_branch"
	git -C "$repo" push -q origin main
	git -C "$repo" fetch -q origin
	git -C "$repo" worktree add -q "$_wt" "$_branch"
}

merged_wt=$dir/wt-merged
make_merged_branch task/merged "$merged_wt"

# Dry run reports the plan, leaves everything in place and never calls bd.
: > "$STUB_LOG"
rc=0
out=$(run_cleanup --dry-run --bead xmms-classic-dry task/merged) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -F 'would remove' >/dev/null &&
	printf '%s\n' "$out" | grep -F 'would delete' >/dev/null &&
	printf '%s\n' "$out" | grep -F 'would close xmms-classic-dry' >/dev/null &&
	[ -d "$merged_wt" ] &&
	branch_exists_local task/merged &&
	branch_exists_remote task/merged &&
	worktree_listed "$merged_wt" &&
	[ ! -s "$STUB_LOG" ]; then
	ok "dry run changes nothing and does not close beads"
else
	not_ok "dry run changes nothing and does not close beads (rc $rc)"
fi

# Real run removes the worktree, local and remote branches, then closes beads.
: > "$STUB_LOG"
rc=0
out=$(run_cleanup --bead xmms-classic-test --bead xmms-classic-second \
	--pr 'PR#99' task/merged) || rc=$?
if [ "$rc" -eq 0 ] &&
	[ ! -e "$merged_wt" ] &&
	! worktree_listed "$merged_wt" &&
	! branch_exists_local task/merged &&
	! branch_exists_remote task/merged &&
	[ -d "$repo" ] &&
	git -C "$repo" show-ref --verify --quiet refs/heads/main &&
	grep -F 'bd close xmms-classic-test --reason ' "$STUB_LOG" >/dev/null &&
	grep -F 'bd close xmms-classic-second --reason ' "$STUB_LOG" >/dev/null &&
	grep -F 'task/merged' "$STUB_LOG" >/dev/null &&
	grep -F 'PR#99' "$STUB_LOG" >/dev/null; then
	ok "real run removes worktree, local and remote branches, and closes beads"
else
	not_ok "real run removes worktree, local and remote branches, and closes beads (rc $rc)"
fi

# Re-running on an already-cleaned branch is a successful no-op, and still
# closes requested beads so a retry after a bead-close failure can finish.
: > "$STUB_LOG"
rc=0
out=$(run_cleanup task/merged) || rc=$?
rc_again=0
out_again=$(run_cleanup --bead xmms-classic-retry task/merged) || rc_again=$?
if [ "$rc" -eq 0 ] && [ "$rc_again" -eq 0 ] &&
	printf '%s\n' "$out" | grep -F 'is absent' >/dev/null &&
	grep -F 'bd close xmms-classic-retry --reason ' "$STUB_LOG" >/dev/null &&
	! grep -F 'xmms-classic-test' "$STUB_LOG" >/dev/null; then
	ok "already-cleaned branches are idempotent"
else
	not_ok "already-cleaned branches are idempotent (rc $rc/$rc_again)"
fi

# Stale linked worktree metadata whose directory vanished is pruned.
stale_wt=$dir/wt-stale
make_merged_branch task/stale "$stale_wt"
rm -rf "$stale_wt"
: > "$STUB_LOG"
rc=0
out=$(run_cleanup task/stale) || rc=$?
if [ "$rc" -eq 0 ] &&
	[ ! -e "$stale_wt" ] &&
	! worktree_listed "$stale_wt" &&
	! branch_exists_local task/stale &&
	! branch_exists_remote task/stale; then
	ok "already-missing linked worktrees are pruned idempotently"
else
	not_ok "already-missing linked worktrees are pruned idempotently (rc $rc)"
fi

# Unmerged branches are refused without --force, including their remote ref.
unmerged_wt=$dir/wt-unmerged
git -C "$repo" checkout -q -b task/unmerged main
printf 'unmerged\n' > "$repo/unmerged.txt"
git -C "$repo" add unmerged.txt
git -C "$repo" commit -q -m unmerged
git -C "$repo" push -q -u origin task/unmerged
git -C "$repo" checkout -q main
git -C "$repo" fetch -q origin
git -C "$repo" worktree add -q "$unmerged_wt" task/unmerged
: > "$STUB_LOG"
rc=0
out=$(run_cleanup --bead xmms-classic-unmerged task/unmerged) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -F 'not merged' >/dev/null &&
	[ -d "$unmerged_wt" ] &&
	worktree_listed "$unmerged_wt" &&
	branch_exists_local task/unmerged &&
	branch_exists_remote task/unmerged &&
	[ ! -s "$STUB_LOG" ]; then
	ok "unmerged branches are refused unless forced"
else
	not_ok "unmerged branches are refused unless forced (rc $rc)"
fi

# --force allows removing an unmerged branch whose worktree has an untracked
# file, which also proves worktree removal passes --force only when requested.
printf 'dirty\n' > "$unmerged_wt/untracked.txt"
: > "$STUB_LOG"
rc=0
out=$(run_cleanup --force --bead xmms-classic-forced task/unmerged) || rc=$?
if [ "$rc" -eq 0 ] &&
	[ ! -e "$unmerged_wt" ] &&
	! branch_exists_local task/unmerged &&
	! branch_exists_remote task/unmerged &&
	grep -F 'bd close xmms-classic-forced --reason ' "$STUB_LOG" >/dev/null; then
	ok "--force removes unmerged branches and dirty worktrees safely"
else
	not_ok "--force removes unmerged branches and dirty worktrees safely (rc $rc)"
fi

# --no-remote removes local state but leaves the branch on origin untouched.
no_remote_wt=$dir/wt-no-remote
make_merged_branch task/no-remote "$no_remote_wt"
: > "$STUB_LOG"
rc=0
out=$(run_cleanup --no-remote task/no-remote) || rc=$?
if [ "$rc" -eq 0 ] &&
	[ ! -e "$no_remote_wt" ] &&
	! branch_exists_local task/no-remote &&
	branch_exists_remote task/no-remote &&
	[ ! -s "$STUB_LOG" ]; then
	ok "no-remote keeps the origin branch"
else
	not_ok "no-remote keeps the origin branch (rc $rc)"
fi

# The main worktree is never removed, even with --force.
: > "$STUB_LOG"
rc=0
out=$(run_cleanup --force main) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -F 'main worktree' >/dev/null &&
	[ -d "$repo" ] &&
	git -C "$repo" show-ref --verify --quiet refs/heads/main &&
	[ ! -s "$STUB_LOG" ]; then
	ok "the main worktree is never removed"
else
	not_ok "the main worktree is never removed (rc $rc)"
fi

if [ "$failures" -ne 0 ]; then
	echo "$failures cleanup helper checks failed" >&2
	exit 1
fi
