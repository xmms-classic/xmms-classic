#!/bin/sh
# Run bounded nightly stress checks: the compiled smoke suite under AddressSanitizer
# and UndefinedBehaviorSanitizer, then the extended audio stress and sanitizer
# matrix from tools/nightly-audio-stress.py (xmms-classic-tqz.34, extended by
# xmms-classic-tqz.22).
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
		echo "nightly-stress: $check smoke passed" | tee -a "$log"
	else
		echo "nightly-stress: $check smoke failed" | tee -a "$log" >&2
		status=1
	fi
done

audio_out=$out_dir/audio
audio_log=$out_dir/audio-stress.log
if python3 "$root/tools/nightly-audio-stress.py" \
	--out-dir "$audio_out" > "$audio_log" 2>&1; then
	echo "nightly-stress: extended audio stress passed" | tee -a "$log"
else
	echo "nightly-stress: extended audio stress failed" | tee -a "$log" >&2
	status=1
fi
if [ -f "$audio_log" ]; then
	tail -n 20 "$audio_log" >> "$log"
fi

if [ "$status" -eq 0 ]; then
	echo "nightly-stress: bounded smoke and extended audio stress passed"
fi
exit "$status"
