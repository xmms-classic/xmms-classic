#!/bin/sh
set -eu

script_dir=$(CDPATH='' cd -- "$(dirname "$0")" && pwd -P)
runner=$script_dir/meson/run-test.sh
base=$(mktemp -d "${TMPDIR:-/tmp}/xmms-runner-temp-test.XXXXXX")
trap 'rm -rf "$base"' EXIT HUP INT TERM

check_private_dir()
{
	value=$1
	case $value in
		"$base"/xmms-test.*) ;;
		*)
			echo "runner temp dir escaped base: $value" >&2
			exit 1
			;;
	esac
	if [ -e "$value" ]; then
		echo "runner temp dir was not removed: $value" >&2
		exit 1
	fi
}

TMPDIR=$base "$runner" -- sh -c 'printf "%s\n" "$TMPDIR"' > "$base/one"
check_private_dir "$(cat "$base/one")"
TMPDIR=$base "$runner" sh -c 'printf "%s\n" "$TMPDIR"' > "$base/direct"
check_private_dir "$(cat "$base/direct")"

TMPDIR=$base "$runner" -- sh -c 'sleep 0.1; printf "%s\n" "$TMPDIR"' > "$base/two" &
pid_two=$!
TMPDIR=$base "$runner" -- sh -c 'sleep 0.1; printf "%s\n" "$TMPDIR"' > "$base/three" &
pid_three=$!
wait "$pid_two"
wait "$pid_three"
check_private_dir "$(cat "$base/two")"
check_private_dir "$(cat "$base/three")"
if [ "$(cat "$base/two")" = "$(cat "$base/three")" ]; then
	echo "parallel runner jobs shared a temp dir" >&2
	exit 1
fi

if TMPDIR=$base "$runner" -- sh -c 'printf "%s\n%s\n%s\n" \
	"$TMPDIR" "$HOME" "$XDG_RUNTIME_DIR" > "$1"; exit 7' \
	sh "$base/failed" >/dev/null 2>&1; then
	echo "failing command was reported as success" >&2
	exit 1
else
	status=$?
fi
if [ "$status" -ne 7 ]; then
	echo "runner changed failing status to $status" >&2
	exit 1
fi
while IFS= read -r path; do
	check_private_dir "$path"
done < "$base/failed"

echo "test-runner-temp: private temp dirs and cleanup verified"
