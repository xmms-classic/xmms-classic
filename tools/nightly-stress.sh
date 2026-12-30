#!/bin/sh
# Run bounded nightly stress checks: the compiled smoke suite under AddressSanitizer
# and UndefinedBehaviorSanitizer. Extended audio corruption, repetition and
# leak matrices are coordinated with xmms-classic-tqz.34.
set -u

script_dir=$(CDPATH='' cd -- "$(dirname "$0")" && pwd -P)
root=$(CDPATH='' cd -- "$script_dir/.." && pwd -P)
out_dir=${1:-$root/nightly-stress}
mkdir -p "$out_dir" || exit 1
log=$out_dir/stress.log
: > "$log" || exit 1

status=0
for check in asan ubsan; do
	echo "== nightly stress: $check ==" >> "$log"
	if sh "$root/tools/dev-just.sh" "$check" >> "$log" 2>&1; then
		echo "nightly-stress: $check passed" | tee -a "$log"
	else
		echo "nightly-stress: $check failed" | tee -a "$log" >&2
		status=1
	fi
done

if [ "$status" -eq 0 ]; then
	echo "nightly-stress: bounded sanitizer smoke passed (extended audio stress tracked in xmms-classic-tqz.34)"
fi
exit "$status"
