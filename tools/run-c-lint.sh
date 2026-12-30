#!/bin/sh
set -eu

if ! command -v cppcheck >/dev/null 2>&1; then
	echo "Cppcheck is required; install the cppcheck package." >&2
	exit 2
fi
if ! command -v python3 >/dev/null 2>&1; then
	echo "Python 3 is required to validate the Cppcheck suppression baseline." >&2
	exit 2
fi

script_dir=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
srcdir=$(CDPATH='' cd -- "$script_dir/.." && pwd)
suppressions="$srcdir/tools/cppcheck-suppressions.txt"
checker="$script_dir/check-cppcheck-suppressions.py"

python3 "$checker" --root "$srcdir" --suppressions "$suppressions"

version=$(cppcheck --version)
echo "Running $version" >&2
case $version in
	"Cppcheck 2.13.0") ;;
	"Cppcheck "*)
		echo "note: pinned Cppcheck is 2.13.0; run 'just pinned lint' before pushing C changes" >&2
		;;
esac

run_cppcheck()
{
	_suppressions=$1
	_error_exitcode=$2
	shift 2
	cppcheck \
		--quiet \
		--enable=warning,performance,portability \
		"$_error_exitcode" \
		--library=gnu \
		--library=gtk \
		--library=posix \
		'-DN_(String)=String' \
		'-D_(String)=String' \
		"--relative-paths=$srcdir" \
		"--suppressions-list=$_suppressions" \
		"$@"
}

set -- \
	"$srcdir/Effect" \
	"$srcdir/General" \
	"$srcdir/Input" \
	"$srcdir/Output" \
	"$srcdir/Visualization" \
	"$srcdir/libxmms" \
	"$srcdir/prefs" \
	"$srcdir/tests" \
	"$srcdir/vis" \
	"$srcdir/wmxmms" \
	"$srcdir/xmms"
for dir in "$srcdir"/vis/plugins/*/third_party "$srcdir"/Input/*/third_party; do
	if [ -d "$dir" ]; then
		set -- "$@" "-i$dir"
	fi
done

if [ "$version" = "Cppcheck 2.13.0" ]; then
	diagnostics=$(mktemp)
	trap 'rm -f "$diagnostics"' EXIT HUP INT TERM
	rc=0
	# One scan without suppressions feeds both the new-diagnostic gate and
	# the stale-suppression policy check in check-cppcheck-suppressions.py.
	run_cppcheck /dev/null --error-exitcode=0 "$@" \
		>"$diagnostics" 2>&1 || rc=$?
	if [ "$rc" -ne 0 ]; then
		cat "$diagnostics" >&2
		exit "$rc"
	fi
	python3 "$checker" --root "$srcdir" --suppressions "$suppressions" \
		--diagnostics "$diagnostics" --reject-unsuppressed
else
	rc=0
	run_cppcheck "$suppressions" --error-exitcode=1 "$@" || rc=$?
	if [ "$rc" -ne 0 ]; then
		exit "$rc"
	fi
fi
