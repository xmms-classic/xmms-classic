#!/bin/sh
# Provision and validate the worktree-local uv pytest environment.
#
# Usage:
#   tools/provision-pytest-env.sh             sync .venv from uv.lock
#   tools/provision-pytest-env.sh --offline   sync without network access
#   tools/provision-pytest-env.sh --check     validate only, change nothing
#   tools/provision-pytest-env.sh --quiet     suppress progress output
#
# Environment:
#   XMMS_PYTEST_VENV_DIR  environment directory (default: <root>/.venv)
#
# Guarantees required by xmms-classic-tzkp:
#   - Missing uv, a missing or stale environment, or a wrong interpreter fails
#     with an actionable message and a non-zero status.
#   - Never falls back to a global pytest.
#   - Warm runs (`--offline` after one provisioned environment) do not download
#     Python or packages and do not modify uv.lock.
set -u

quiet=0
check_only=0
offline=0
while [ "$#" -gt 0 ]; do
	case "$1" in
	--check) check_only=1 ;;
	--offline) offline=1 ;;
	--quiet) quiet=1 ;;
	-*)
		echo "provision-pytest-env.sh: unknown option: $1" >&2
		exit 2
		;;
	*)
		echo "provision-pytest-env.sh: unexpected argument: $1" >&2
		exit 2
		;;
	esac
	shift
done

say()
{
	[ "$quiet" -eq 1 ] || printf '%s\n' "$1"
}

die()
{
	printf 'provision-pytest-env.sh: %s\n' "$1" >&2
	exit 1
}

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd) ||
	die "cannot locate the repository root"
root=$(dirname "$script_dir")
lock_file=$root/uv.lock
pyproject_file=$root/pyproject.toml
runner_file=$root/tests/pytest/tap_runner.py

[ -f "$lock_file" ] || die "uv.lock is missing at $lock_file; restore it from git, do not run tests without a locked environment"
[ -f "$pyproject_file" ] || die "pyproject.toml is missing at $pyproject_file; restore it from git"
[ -f "$runner_file" ] || die "tests/pytest/tap_runner.py is missing at $runner_file; restore it from git"

if ! command -v uv >/dev/null 2>&1; then
	die "uv is not installed or not on PATH; install it (see https://docs.astral.sh/uv/getting-started/installation/) or run tests with tools/dev-meson.sh after provisioning; this runner never falls back to a global pytest"
fi

venv_dir=${XMMS_PYTEST_VENV_DIR:-$root/.venv}
case "$venv_dir" in
/*) ;;
*) venv_dir=$root/$venv_dir ;;
esac
stamp_file=$venv_dir/xmms-pytest.stamp

# The fingerprint covers everything the environment depends on: the locked
# package set, the required interpreter range and the runner that must be
# present inside the environment.
fingerprint=$( {
	printf 'lock:%s\n' "$(sha256sum "$lock_file" | cut -d' ' -f1)"
	sed -n 's/^requires-python = "\(.*\)"$/py:\1/p' "$pyproject_file"
	printf 'runner:%s\n' "$(sha256sum "$runner_file" | cut -d' ' -f1)"
} | sha256sum | cut -d' ' -f1) ||
	die "cannot fingerprint uv.lock"

env_is_fresh()
{
	[ -x "$venv_dir/bin/pytest" ] || return 1
	[ -f "$stamp_file" ] || return 1
	[ "$(cat "$stamp_file" 2>/dev/null)" = "$fingerprint" ] || return 1
	"$venv_dir/bin/python" -c 'import sys; import pytest; assert sys.version_info >= (3, 11)' >/dev/null 2>&1
}

env_is_usable()
{
	[ -x "$1/bin/pytest" ] || return 1
	"$1/bin/python" -c 'import sys; import pytest; assert sys.version_info >= (3, 11)' >/dev/null 2>&1
}

if [ "$check_only" -eq 1 ]; then
	if [ ! -d "$venv_dir" ]; then
		die "no pytest environment at $venv_dir; run tools/provision-pytest-env.sh first"
	fi
	if ! env_is_fresh; then
		die "pytest environment at $venv_dir is missing pytest, was built for a different interpreter, or is stale against uv.lock; run tools/provision-pytest-env.sh to re-provision it"
	fi
	say "pytest environment at $venv_dir is fresh"
	exit 0
fi

# Serialize provisioning so parallel test runners do not build the same
# environment at once or observe it before the stamp is written. The lock
# lives next to the environment, not in TMPDIR: the Meson runner gives every
# test a private TMPDIR, and a shared environment path must share one lock.
mkdir -p "$(dirname -- "$venv_dir")" ||
	die "cannot create the parent directory for $venv_dir"
lock_path=${venv_dir}.lock
exec 9>>"$lock_path" || die "cannot open provisioning lock at $lock_path"
flock -w 600 9 ||
	die "timed out waiting for provisioning lock at $lock_path"

if env_is_fresh; then
	say "pytest environment at $venv_dir is fresh"
	exit 0
fi

sync_args=--frozen
[ "$offline" -eq 1 ] && sync_args="$sync_args --offline"
# Sync directly into the final path: renaming a temporary venv would leave
# the pyvenv.cfg and console-script shebangs pointing at the deleted name.
# Readers reject the environment until the stamp is written below.
UV_NO_PROGRESS=1 UV_PROJECT_ENVIRONMENT=$venv_dir \
	uv sync --project "$root" $sync_args ||
	die "uv sync failed (args: $sync_args); fix the message above or provision with network access once via tools/provision-pytest-env.sh; never fall back to a global pytest"

env_is_usable "$venv_dir" ||
	die "environment at $venv_dir did not validate after sync; remove $venv_dir and run tools/provision-pytest-env.sh again"
"$venv_dir/bin/pytest" --version >/dev/null 2>&1 ||
	die "environment at $venv_dir has a broken pytest entry point; remove $venv_dir and run tools/provision-pytest-env.sh again"

printf '%s\n' "$fingerprint" >"$stamp_file" ||
	die "cannot write the environment stamp at $stamp_file"
say "provisioned pytest environment at $venv_dir"
