#!/bin/sh
set -u

baseline_dir=${1:-baselines}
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

manifest="$baseline_dir/SHA256SUMS"
if [ ! -f "$manifest" ]; then
	not_ok "committed baseline manifest $manifest exists"
	echo "1 baseline check failed" >&2
	exit 1
fi

manifest_count=$(awk 'END { print NR }' "$manifest")
if [ "$manifest_count" -eq 18 ]; then
	ok "baseline manifest lists 18 committed PNGs"
else
	not_ok "baseline manifest lists $manifest_count PNGs, expected 18"
fi

if checksum_output=$(cd "$baseline_dir" && sha256sum -c SHA256SUMS 2>&1); then
	ok "all committed pixel baseline checksums match"
else
	not_ok "pixel baseline checksum mismatch: $checksum_output"
fi

expected=$(sed 's/^[0-9a-f][0-9a-f]*  //' "$manifest" | LC_ALL=C sort)
actual=$(cd "$baseline_dir" && for png in *.png; do
	[ -f "$png" ] && printf '%s\n' "$png"
done | LC_ALL=C sort)
if [ "$expected" = "$actual" ]; then
	ok "baseline directory contains exactly the expected PNGs"
else
	not_ok "baseline directory PNG set differs from SHA256SUMS"
fi

if [ "$failures" -ne 0 ]; then
	echo "$failures pixel baseline checks failed" >&2
	exit 1
fi
