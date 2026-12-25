#!/bin/sh
# Bounded apt fetches for GitHub Actions (xmms-classic-tyg). Run
# 51744828544 hung for more than 19 minutes inside plain `apt-get
# update`: with no transfer timeout, one stuck archive mirror keeps the
# step in_progress until the job-level timeout-minutes cap kills the
# whole job. This wrapper drops an apt.conf with Acquire timeouts and
# retries first, so a hung mirror fails the step in minutes and a
# rerun on a fresh runner succeeds.
#
# Lives next to ci-steps.sh rather than inside it: ci-steps.sh stays
# install-free for local parity, and only Actions reaches this file.
set -eu

usage()
{
	cat >&2 <<'EOF'
usage: tools/ci-apt.sh install <package>...
Runs `apt-get update`, then installs the packages with
--no-install-recommends under Acquire timeouts and retries.
EOF
	exit 2
}

[ "${1:-}" = install ] || usage
shift
[ $# -gt 0 ] || usage

# Container jobs (release-linux-packages) run as root without sudo;
# hosted runners run as a user with sudo.
as_root()
{
	if [ "$(id -u)" = 0 ]; then
		"$@"
	else
		sudo "$@"
	fi
}

conf=/etc/apt/apt.conf.d/99-ci-acquire-timeout
printf 'Acquire::http::Timeout "30";\nAcquire::https::Timeout "30";\nAcquire::Retries "3";\n' \
	| as_root tee "$conf" >/dev/null

as_root apt-get update
as_root apt-get install -y --no-install-recommends "$@"
