#!/bin/sh
# Contract tests for the push-time comment ratio guard.
#
# tools/check-comment-ratio.py must accept clean files, reject files at or
# above 5% comments, exclude license headers and /* XPM */ markers from the
# count, ignore comment markers inside string literals, count // line
# comments, and pass the current HEAD tree. .beads/hooks/pre-push must run
# the checker from its own user-managed section, below the beads-managed
# block, and must block a C change whose tip contains a violating file.
#
# The hook cases write loose blob/tree objects (never refs) via git
# plumbing; git gc reclaims them.
#
# Run from just test or directly: tests/test-comment-guard.sh <top_srcdir>
set -eu

srcdir=$(cd "${1:?usage: test-comment-guard.sh <top_srcdir>}" && pwd -P)
checker=$srcdir/tools/check-comment-ratio.py
hook=$srcdir/.beads/hooks/pre-push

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
	if python3 "$checker" "$@" >/dev/null 2>&1; then
		ok "$desc"
	else
		not_ok "$desc"
	fi
}

expect_fail()
{
	desc=$1
	shift
	if python3 "$checker" "$@" >/dev/null 2>&1; then
		not_ok "$desc"
	else
		ok "$desc"
	fi
}

dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT INT TERM

cat > "$dir/clean.c" <<'EOF'
int a1 = 1;
int a2 = 2;
int a3 = 3;
int a4 = 4;
int a5 = 5;
int a6 = 6;
int a7 = 7;
int a8 = 8;
int a9 = 9;
int a10 = 10;
EOF

cat > "$dir/fat.c" <<'EOF'
/* describes the module in far too much detail for its size */
int a1 = 1;
int a2 = 2;
int a3 = 3;
int a4 = 4;
int a5 = 5;
int a6 = 6;
int a7 = 7;
int a8 = 8;
/* a trailing remark */
EOF

cat > "$dir/exact5.c" <<'EOF'
/* five percent boundary, one comment line in twenty */
int b1 = 1;
int b2 = 2;
int b3 = 3;
int b4 = 4;
int b5 = 5;
int b6 = 6;
int b7 = 7;
int b8 = 8;
int b9 = 9;
int b10 = 10;
int b11 = 11;
int b12 = 12;
int b13 = 13;
int b14 = 14;
int b15 = 15;
int b16 = 16;
int b17 = 17;
int b18 = 18;
int b19 = 19;
EOF

cat > "$dir/under5.c" <<'EOF'
/* just under the boundary, one comment line in twenty-one */
int c1 = 1;
int c2 = 2;
int c3 = 3;
int c4 = 4;
int c5 = 5;
int c6 = 6;
int c7 = 7;
int c8 = 8;
int c9 = 9;
int c10 = 10;
int c11 = 11;
int c12 = 12;
int c13 = 13;
int c14 = 14;
int c15 = 15;
int c16 = 16;
int c17 = 17;
int c18 = 18;
int c19 = 19;
int c20 = 20;
EOF

cat > "$dir/licensed.c" <<'EOF'
/*  Small widget - one widget
 *  Copyright (C) 2026 The XMMS Classic Authors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */
int d1 = 1;
int d2 = 2;
int d3 = 3;
EOF

cat > "$dir/string.c" <<'EOF'
#include <stdio.h>
int e1 = 1;
int e2 = 2;
int e3 = 3;
int e4 = 4;
int e5 = 5;
int e6 = 6;
int e7 = 7;
int e8 = 8;
int main(void)
{
	printf("/* literal, not a comment */\n");
	return 0;
}
EOF

cat > "$dir/linecomments.c" <<'EOF'
// a leading note
int f1 = 1;
int f2 = 2;
int f3 = 3;
int f4 = 4;
int f5 = 5;
int f6 = 6;
int f7 = 7;
int f8 = 8;
// a trailing note
EOF

mkdir -p "$dir/third_party/vendor"
cat > "$dir/third_party/vendor/heavy.h" <<'EOF'
/* vendored header with lots of commentary */
/* second comment line */
/* third comment line */
int vendor_value = 1;
EOF

cat > "$dir/xpm.c" <<'EOF'
/* XPM */
static char *g[] =
{
	"8 8 2 1",
	"  c None",
	".	c #000000"
};
EOF

expect_pass "clean file passes" "$dir/clean.c"
expect_fail "file with 20% comments fails" "$dir/fat.c"
expect_fail "exactly 5% comments fails" "$dir/exact5.c"
expect_pass "just under 5% comments passes" "$dir/under5.c"
expect_pass "license header does not count" "$dir/licensed.c"
expect_pass "comment markers inside strings do not count" "$dir/string.c"
expect_fail "line comments count" "$dir/linecomments.c"
expect_pass "XPM format marker does not count" "$dir/xpm.c"
expect_pass "third_party vendored sources are out of scope" \
	"$dir/third_party/vendor/heavy.h"

git_repo=false
if [ "$(git -C "$srcdir" rev-parse --show-toplevel 2>/dev/null || true)" = "$srcdir" ]; then
	git_repo=true
	tree_args="--tree HEAD"
else
	tree_args=""
fi
if (cd "$srcdir" && python3 tools/check-comment-ratio.py --quiet $tree_args); then
	ok "current HEAD tree passes"
else
	not_ok "current HEAD tree passes"
fi

if [ ! -f "$hook" ]; then
	echo "ok - hook checks skipped (no .beads/hooks/pre-push)"
elif [ "$git_repo" != true ]; then
	echo "ok - hook checks skipped (not a git checkout)"
else
if grep -q 'check-comment-ratio\.py' "$hook" \
	&& grep -q 'BEGIN PUSH GUARDRAILS' "$hook"; then
	ok "hook references the ratio checker"
else
	not_ok "hook references the ratio checker"
fi

beads_end=$(grep -n 'END BEADS INTEGRATION' "$hook" | head -1 | cut -d: -f1)
guard_begin=$(grep -n 'BEGIN PUSH GUARDRAILS' "$hook" | head -1 | cut -d: -f1)
if [ -n "$beads_end" ] && [ -n "$guard_begin" ] \
	&& [ "$beads_end" -lt "$guard_begin" ]; then
	ok "guard sits outside the beads-managed section"
else
	not_ok "guard sits outside the beads-managed section"
fi

bad_blob=$(printf '/* heavy */\nint a = 1;\n' \
	| git -C "$srcdir" hash-object -w --stdin)
bad_tree=$(printf '100644 blob %s\tviolate.c\n' "$bad_blob" \
	| git -C "$srcdir" mktree)
empty_tree=$(git -C "$srcdir" mktree </dev/null)
docs_tree=$(printf '100644 blob %s\tviolate.c\n100644 blob %s\tnote.md\n' \
	"$bad_blob" "$bad_blob" | git -C "$srcdir" mktree)
if (cd "$srcdir" && printf 'refs/heads/x %s refs/heads/x %s\n' \
		"$docs_tree" "$bad_tree" | sh .beads/hooks/pre-push) >/dev/null 2>&1; then
	ok "hook skips unchanged C files for a docs-only delta"
else
	not_ok "hook skips unchanged C files for a docs-only delta"
fi
if (cd "$srcdir" && printf 'refs/heads/%s %s refs/heads/%s %s\n' \
		x "$docs_tree" x "$bad_tree" y "$docs_tree" y "$empty_tree" |
		sh .beads/hooks/pre-push) >/dev/null 2>&1; then
	not_ok "hook checks a second ref with C changes to the same tip"
else
	ok "hook checks a second ref with C changes to the same tip"
fi
if (cd "$srcdir" && printf 'refs/heads/x %s refs/heads/x %s\n' \
		"$bad_tree" missing-remote-object | sh .beads/hooks/pre-push) >/dev/null 2>&1; then
	not_ok "hook checks the tip when the remote object is missing"
else
	ok "hook checks the tip when the remote object is missing"
fi
if (cd "$srcdir" && printf 'refs/heads/x %s refs/heads/x %s\n' \
		"$bad_tree" "$bad_tree" | sh .beads/hooks/pre-push) >/dev/null 2>&1; then
	not_ok "hook blocks a tip tree carrying a 50% comment file"
else
	ok "hook blocks a tip tree carrying a 50% comment file"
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
	echo "$failures comment ratio guard checks failed" >&2
	exit 1
fi
