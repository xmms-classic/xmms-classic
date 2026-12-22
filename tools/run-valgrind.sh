#!/bin/sh
# Run compiled Meson test executables under Valgrind memcheck. Invoked by
# tools/dev-just.sh under the focused-run bound; each test also has its own
# executable bound. Logs stay under the ignored build/valgrind directory.
set -u

if [ "$#" -lt 4 ]; then
	echo "usage: run-valgrind.sh <root> <profile> <per-test-seconds> <test>..." >&2
	exit 2
fi

root=$1
profile=$2
per_test_secs=$3
shift 3

valgrind=${XMMS_VALGRIND:-valgrind}
output_dir=$root/build/valgrind
suppressions=$root/tools/valgrind-suppressions.supp
tests_dir=$root/build/$profile/tests

mkdir -p "$output_dir" || exit 1
fail=0

for name in "$@"; do
	case $name in
		'' | */* | . | ..)
			echo "run-valgrind: invalid test name '$name'" >&2
			fail=1
			continue
			;;
		*[!A-Za-z0-9._-]*)
			echo "run-valgrind: invalid test name '$name'" >&2
			fail=1
			continue
			;;
	esac
	if [ ! -x "$tests_dir/$name" ]; then
		echo "run-valgrind: missing compiled test $tests_dir/$name" >&2
		fail=1
		continue
	fi
	log=$output_dir/$name.log
	echo "== valgrind $name =="
	if (
		cd "$tests_dir" || exit 1
		GTK_A11Y=none MALLOC_PERTURB_=0 \
			timeout "$per_test_secs" "$valgrind" --quiet \
			--error-exitcode=99 --leak-check=full \
			--show-leak-kinds=definite,indirect \
			--errors-for-leak-kinds=definite,indirect \
			--track-origins=yes --suppressions="$suppressions" \
			"./$name"
	) >"$log" 2>&1; then
		echo "ok   $name"
	else
		rc=$?
		if [ "$rc" -eq 124 ]; then
			echo "TIMEOUT $name (${per_test_secs}s bound; log: $log)" >&2
		else
			echo "FAIL $name (exit $rc; log: $log)" >&2
		fi
		tail -n 40 "$log" >&2 || :
		fail=1
	fi
done

exit "$fail"
