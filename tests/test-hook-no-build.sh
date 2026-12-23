#!/bin/sh
# Contract test for the hook-build retirement (xmms-classic-bli.3): the
# Git hooks must no longer rebuild the tree. Builds are owned by the Just
# commands and the bounded Meson helpers (tools/dev-run.sh and
# tools/dev-build.sh), which are the freshness gates; the hooks keep only
# the beads tracker sections. This guards against the rebuild behavior
# quietly coming back.
#
# Run from just test or directly: tests/test-hook-no-build.sh <top_srcdir>
set -eu

srcdir=$(cd "${1:?usage: tests/test-hook-no-build.sh <top_srcdir>}" && pwd -P)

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

# The hooks that used to rebuild must not rebuild anymore. post-merge and
# post-checkout keep their tracker sections; post-rewrite existed only for
# the rebuild and is retired outright.
# The distribution tarball does not ship .beads, so the hook contracts
# apply only in git checkouts; everything below the guard still asserts
# what a tarball must contain.
if [ -d "$srcdir/.beads/hooks" ]; then
	for hook in post-merge post-checkout; do
		path=$srcdir/.beads/hooks/$hook
		if [ -f "$path" ]; then
			ok "$hook exists"
		else
			not_ok "$hook exists"
			continue
		fi
		if [ -x "$path" ]; then
			ok "$hook is executable"
		else
			not_ok "$hook is executable"
		fi
		if grep -q 'BEGIN BEADS INTEGRATION' "$path" &&
			grep -q 'END BEADS INTEGRATION' "$path"; then
			ok "$hook preserves the tracker section"
		else
			not_ok "$hook preserves the tracker section"
		fi
		if grep -q 'XMMS BUILD FRESHNESS' "$path" ||
			grep -q 'ensure-build' "$path"; then
			not_ok "$hook no longer rebuilds the tree"
		else
			ok "$hook no longer rebuilds the tree"
		fi
	done
	if [ -e "$srcdir/.beads/hooks/post-rewrite" ]; then
		not_ok "post-rewrite is retired with the hook builds"
	else
		ok "post-rewrite is retired with the hook builds"
	fi
else
	ok "hooks are not shipped in this tree (tarball); hook contracts skipped"
fi

# The retired helper is gone from the tree and from the distribution list.
if [ -e "$srcdir/tools/ensure-build.sh" ]; then
	not_ok "tools/ensure-build.sh is retired"
else
	ok "tools/ensure-build.sh is retired"
fi
if test -e "$srcdir/Makefile.am" ||
	grep -q 'ensure-build' "$srcdir/meson.build"; then
	not_ok "Meson definitions do not ship ensure-build.sh"
else
	ok "Meson definitions do not ship ensure-build.sh"
fi

# The runner, not a hook, is the freshness gate: the bounded build before
# launch must still exist.
for tool in dev-run.sh dev-build.sh; do
	if [ -x "$srcdir/tools/$tool" ]; then
		ok "tools/$tool is in place"
	else
		not_ok "tools/$tool is in place"
	fi
done
for lib in dev-bounds.sh dev-scheduler.sh; do
	if [ -f "$srcdir/tools/$lib" ]; then
		ok "tools/$lib is in place"
	else
		not_ok "tools/$lib is in place"
	fi
done

if [ "$failures" -eq 0 ]; then
	echo "PASS test-hook-no-build"
	exit 0
fi
echo "FAIL test-hook-no-build ($failures)" >&2
exit 1
