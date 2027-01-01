#!/bin/sh
# Launch registered pytest cases through the TAP runner (xmms-classic-tzkp.1.4).
#
# Meson registrations in tests/meson.build invoke this wrapper through
# tests/meson/run-test.sh, which keeps ownership of profiles, displays,
# deadlines and cleanup. The wrapper only selects the provisioned uv
# environment; tap_runner.py validates the stamp against uv.lock and fails
# with an actionable message for a missing or stale environment. There is
# deliberately no fallback to a global pytest.
set -eu

here=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd -P)
root=$(CDPATH='' cd -- "$here/../.." && pwd -P)
venv_dir=${XMMS_PYTEST_VENV_DIR:-$root/.venv}

if [ ! -x "$venv_dir/bin/python" ]; then
	echo "run-cases.sh: no pytest environment at $venv_dir; run tools/provision-pytest-env.sh first" >&2
	exit 1
fi

exec "$venv_dir/bin/python" "$root/tests/pytest/tap_runner.py" "$@"
