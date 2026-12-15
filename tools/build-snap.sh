#!/bin/sh
set -eu

if [ "$#" -gt 2 ]; then
	echo "usage: $0 [PROJECT_ROOT [OUTPUT_DIRECTORY]]" >&2
	exit 2
fi

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=${1:-$(CDPATH= cd -- "$script_dir/.." && pwd)}
root=$(CDPATH= cd -- "$root" && pwd)
output=${2:-$root/snap-artifacts}
mkdir -p "$output"
output=$(CDPATH= cd -- "$output" && pwd)
case "$output" in
	"$root"|"$root"/*) ;;
	*)
		echo "error: snap output directory must be inside the project root" >&2
		exit 1
		;;
esac

rm -f "$output"/xmms-classic_*.snap

pack_log=$(mktemp)
trap 'rm -f "$pack_log"' EXIT HUP INT TERM

cd "$root"
if snapcraft pack --destructive-mode --output "$output" >"$pack_log" 2>&1; then
	cat "$pack_log"
elif grep -q "cannot be performed on this" "$pack_log"; then
	engine="$(command -v podman || command -v docker || true)"
	if [ -z "$engine" ]; then
		echo >&2 "error: this host cannot build core24 snaps destructively and no podman or docker was found"
		exit 1
	fi
	image=xmms-classic-snapcraft:24.04
	printf '%s\n' \
		'FROM ubuntu:24.04' \
		'ENV DEBIAN_FRONTEND=noninteractive' \
		'RUN apt-get update \' \
		' && apt-get install -y --no-install-recommends python3 python3-venv python3-pip python3-apt git ca-certificates squashfs-tools snapd jq binutils patchelf \' \
		' && rm -rf /var/lib/apt/lists/* \' \
		' && python3 -m venv --system-site-packages /opt/venv \' \
		' && /opt/venv/bin/pip install --no-input "snapcraft @ git+https://github.com/canonical/snapcraft.git@9.3.0"' \
		'ENV PATH=/opt/venv/bin:$PATH' |
		"$engine" build -q -t "$image" -
	output_rel=$(realpath --relative-to="$root" "$output")
	"$engine" run --rm -v "$root":/project -w /project "$image" \
		snapcraft pack --destructive-mode --output "/project/$output_rel"
elif grep -qE "Cannot install all requested build packages|Error installing snap|not running as superuser" "$pack_log" &&
	command -v sudo >/dev/null 2>&1; then
	sudo snapcraft pack --destructive-mode --output "$output"
else
	echo "error: snapcraft pack failed" >&2
	cat "$pack_log" >&2
	exit 1
fi

if ! rm -rf "$root/parts" "$root/prime" "$root/stage" 2>/dev/null; then
	if command -v sudo >/dev/null 2>&1; then
		sudo rm -rf "$root/parts" "$root/prime" "$root/stage"
	fi
fi
