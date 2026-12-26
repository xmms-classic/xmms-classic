#!/bin/sh
# Run lint or a build in the pinned ci-noble image with podman.
# Usage: tools/dev-pinned.sh [lint|build]
set -eu

case $0 in
	*/*) script_dir=${0%/*} ;;
	*) script_dir=. ;;
esac
script_dir=$(CDPATH='' cd -- "$script_dir" && pwd -P) || exit 1
root=$(CDPATH='' cd -- "$script_dir/.." && pwd -P) || exit 1
image=ghcr.io/xmms-classic/xmms-classic/ci-noble@sha256:7dc77834c54234b00e33c7ae78ce3d486748527ca25d9c6e8023c8526a96ad15

step=${1:-lint}
if [ "$#" -gt 0 ]; then
	shift
fi
if [ "$#" -ne 0 ]; then
	echo "usage: tools/dev-pinned.sh [lint|build]" >&2
	exit 2
fi

if ! command -v podman >/dev/null 2>&1; then
	echo "dev-pinned: podman is required to run the pinned CI image; install it first (Ubuntu: sudo apt install podman); nothing was installed" >&2
	exit 127
fi

case $step in
	lint)
		exec podman run --init --rm --network=none \
			-e LC_ALL=C.UTF-8 \
			-v "$root:/src" -w /src \
			"$image" bash -ec 'sh tools/ci-steps.sh lint'
		;;
	build)
		exec podman run --init --rm --network=none \
			-e LC_ALL=C.UTF-8 \
			-v "$root:/src" -w /src \
			"$image" bash -ec \
			'sh tools/ci-steps.sh meson-setup /tmp/xmms-build && sh tools/ci-steps.sh meson-build /tmp/xmms-build'
		;;
	*)
		echo "dev-pinned: unknown step '$step'; expected lint or build" >&2
		exit 2
		;;
esac
