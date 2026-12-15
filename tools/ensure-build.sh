#!/bin/sh
# Bring the in-tree build up to date after a merge, pull or branch switch.
# Called from the user-managed section of .beads/hooks/post-merge,
# post-checkout and post-rewrite. Set XMMS_SKIP_BUILD_HOOK to skip it.
set -u

case ${XMMS_SKIP_BUILD_HOOK:-} in
	""|0|false|no)
		;;
	*)
		exit 0
		;;
esac

root=$(git rev-parse --show-toplevel 2>/dev/null) || exit 0
cd "$root" || exit 0

[ -f configure ] || exit 0

if ! command -v make >/dev/null 2>&1; then
	echo "xmms-classic: make not found; not rebuilding" >&2
	exit 0
fi

if [ ! -f Makefile ]; then
	if [ -f config.status ]; then
		echo "xmms-classic: recreating Makefiles with saved configure options"
		if ! ./config.status; then
			echo "xmms-classic: ./config.status failed" >&2
			exit 1
		fi
	else
		echo "xmms-classic: no configured build; run ./configure with your options, then make" >&2
		exit 0
	fi
fi

if make -q >/dev/null 2>&1; then
	exit 0
fi

jobs=$(getconf _NPROCESSORS_ONLN 2>/dev/null || true)
case $jobs in
	''|*[!0-9]*)
		jobs=$(nproc 2>/dev/null || true)
		;;
esac
case $jobs in
	''|*[!0-9]*)
		jobs=1
		;;
esac
echo "xmms-classic: rebuilding the in-tree build"
if ! make -j"$jobs"; then
	echo "xmms-classic: build failed; fix the errors above before running ./xmms/xmms-classic" >&2
	exit 1
fi
