#!/bin/sh
# Provision the uv-managed pytest environment for CI (xmms-classic-tzkp.3.3).
#
# Usage: tools/ci-provision-pytest.sh
#
# Run this in the network-enabled provisioning phase, before any offline or
# network-disabled test phase. It:
#   1. installs a pinned uv release when the image does not ship one,
#   2. syncs the locked environment from uv.lock (`--frozen`, uv.lock
#      untouched),
#   3. proves the warm cache can re-provision fully offline by deleting the
#      environment and syncing again with `--offline`,
#   4. validates the final environment with tools/provision-pytest-env.sh
#      --check, which rejects a stale or missing environment and never
#      falls back to a global pytest.
#
# Environment:
#   UV_CACHE_DIR          uv wheel cache (default: <workspace>/.uv-cache;
#                         point the CI cache action at this path)
#   UV_PYTHON_INSTALL_DIR uv-managed interpreter cache (default: kept inside
#                         UV_CACHE_DIR so one cache entry covers both)
set -eu

uv_version=0.13.10

script_dir=$(CDPATH='' cd -- "$(dirname "$0")" && pwd -P)
root=$(dirname "$script_dir")

die()
{
	printf 'ci-provision-pytest: %s\n' "$1" >&2
	exit 1
}

export UV_CACHE_DIR=${UV_CACHE_DIR:-$PWD/.uv-cache}
export UV_PYTHON_INSTALL_DIR=${UV_PYTHON_INSTALL_DIR:-$UV_CACHE_DIR/python}
export UV_NO_PROGRESS=1
export UV_PROJECT_ENVIRONMENT=${UV_PROJECT_ENVIRONMENT:-$root/.venv}

if ! command -v uv >/dev/null 2>&1; then
	echo "ci-provision-pytest: installing pinned uv $uv_version" >&2
	curl -LsSf "https://astral.sh/uv/$uv_version/install.sh" | sh -s -- --no-modify-path ||
		die "cannot install uv $uv_version; install it manually (https://docs.astral.sh/uv/getting-started/installation/)"
	export PATH="$HOME/.local/bin:$PATH"
	command -v uv >/dev/null 2>&1 ||
		die "uv is still not on PATH after installation"
fi

printf 'ci-provision-pytest: uv %s cache=%s\n' \
	"$(uv --version | awk '{print $2}')" "$UV_CACHE_DIR"

# Seed the uv-managed interpreter while the network is available, so later
# offline provisioning (archive verification, --offline sync) does not need
# to download CPython.
uv python install ||
	die "cannot install the uv-managed Python interpreter"

sh "$script_dir/provision-pytest-env.sh" ||
	die "online provision of the locked pytest environment failed"

# Offline proof: rebuild the environment from the warm cache alone. A cold
# cache fails here loudly instead of skipping pytest tests in a later
# network-disabled phase.
venv_dir=$UV_PROJECT_ENVIRONMENT
rm -rf "$venv_dir"
sh "$script_dir/provision-pytest-env.sh" --offline --quiet ||
	die "offline provisioning from the uv cache failed; the cache is cold or incomplete"

sh "$script_dir/provision-pytest-env.sh" --check ||
	die "provisioned pytest environment failed validation"

printf 'ci-provision-pytest: locked pytest environment provisioned and verified offline at %s\n' \
	"$venv_dir"
