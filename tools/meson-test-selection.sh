#!/bin/sh
# Run the reviewed pull-request selection or the unrestricted full suite.
set -eu

usage()
{
	echo "usage: meson-test-selection.sh <build-dir> <pr|full> [meson-test args ...]" >&2
	exit 2
}

dump_failed_logs()
{
	log_json=$1
	test -f "$log_json" || return 0
	python3 - "$log_json" <<'PY' || :
import json
import sys

with open(sys.argv[1], encoding="utf-8", errors="replace") as stream:
    entries = []
    for line in stream:
        try:
            entries.append(json.loads(line))
        except ValueError:
            continue
def entry_failed(entry):
    if "is_fail" in entry:
        return bool(entry["is_fail"])
    return str(entry.get("result", "")).upper() in {
        "FAIL", "TIMEOUT", "INTERRUPT", "UNEXPECTEDPASS", "ERROR"}
failed = [entry for entry in entries if entry_failed(entry)]
if not failed:
    print("meson-test-selection: no failed entry in %s" % sys.argv[1],
          file=sys.stderr)
for entry in failed:
    print("meson-test-selection: full log for failed test %s (%s)" %
          (entry.get("name", "<unknown>"), entry.get("result", "FAIL")),
          file=sys.stderr)
    for label in ("stdout", "stderr"):
        text = entry.get(label) or ""
        if text:
            print("--- %s ---" % label, file=sys.stderr)
            sys.stderr.write(text)
            if not text.endswith("\n"):
                sys.stderr.write("\n")
PY
}

run_selection()
{
	log_json=$1
	shift
	if meson test -C "$build_dir" "$@"; then
		return 0
	else
		status=$?
		dump_failed_logs "$log_json"
		return "$status"
	fi
}

[ "$#" -ge 2 ] || usage
build_dir=$1
selection=$2
shift 2

case $selection in
	pr)
		(
			set -- "$@" --no-suite audio
			# xmms-classic-9fbp.17: restore coverage automatically at expiry.
			if [ "$(date -u +%Y%m%d)" -lt 20270113 ]; then
				echo "meson-test-selection: pr-deferred until 2027-01-13 UTC: test-enlarge-wm-layout test-first-drag-e2e test-scale-seams test-scale-layout-restart"
				echo "Run affected cases locally: just test-suite pr-deferred"
				set -- "$@" --no-suite pr-deferred
			fi
			echo "meson-test-selection: pr non-audio ($*)"
			run_selection "$build_dir/meson-logs/pr-non-audio.json" \
				"$@" --print-errorlogs --logbase pr-non-audio
		)
		echo "meson-test-selection: pr audio-fast (--suite audio-fast)"
		run_selection "$build_dir/meson-logs/pr-audio-fast.json" \
			"$@" --suite audio-fast \
			--print-errorlogs --logbase pr-audio-fast
		;;
	full)
		echo "meson-test-selection: full"
		run_selection "$build_dir/meson-logs/testlog.json" \
			"$@" --print-errorlogs
		;;
	*)
		usage
		;;
esac
