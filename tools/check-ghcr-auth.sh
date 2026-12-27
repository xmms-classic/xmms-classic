#!/bin/sh
# Report the GHCR authentication state for a container image before a build
# pulls it (xmms-classic-usto). The pinned ci-noble image is a private GHCR
# package, so a containerized build that must pull it fails obscurely without
# a prior registry login. This check is read-only. It never logs in, never
# pulls, and never changes host auth state.
# Usage: tools/check-ghcr-auth.sh IMAGE
set -eu

if [ "$#" -ne 1 ]; then
	echo "usage: tools/check-ghcr-auth.sh IMAGE" >&2
	exit 2
fi
image=$1
registry=${image%%/*}
if [ "$registry" != ghcr.io ]; then
	printf 'ghcr-auth: %s is not hosted on ghcr.io; no GHCR authentication check needed\n' "$image"
	exit 0
fi

engine=$(command -v podman || command -v docker || true)
if [ -z "$engine" ]; then
	printf 'ghcr-auth: cannot determine GHCR authentication: neither podman nor docker is available\n'
	exit 0
fi
engine_name=${engine##*/}

if "$engine" image inspect "$image" >/dev/null 2>&1; then
	printf 'ghcr-auth: %s is already present locally; no pull and no GHCR login needed\n' "$image"
	exit 0
fi

gh_user()
{
	if [ -n "${GH_CONFIG_DIR:-}" ]; then
		_gh_cfg=$GH_CONFIG_DIR/hosts.yml
	else
		_gh_cfg=${XDG_CONFIG_HOME:-${HOME:-/nonexistent}/.config}/gh/hosts.yml
	fi
	[ -f "$_gh_cfg" ] || return 0
	sed -n '/^github\.com:/,/^[^[:space:]]/p' "$_gh_cfg" |
		sed -n 's/^[[:space:]][[:space:]]*user:[[:space:]][[:space:]]*//p' |
		sed -n '1p'
}

login_line()
{
	_ll_user=$(gh_user)
	if [ -n "$_ll_user" ]; then
		printf 'gh auth token | %s login ghcr.io -u %s --password-stdin\n' \
			"$engine_name" "$_ll_user"
	else
		printf 'gh auth token | %s login ghcr.io -u <github-user> --password-stdin\n' \
			"$engine_name"
	fi
}

missing_auth()
{
	printf 'ghcr-auth: GHCR authentication missing for ghcr.io\n' >&2
	printf 'ghcr-auth: %s is private and not present locally, so %s must pull it\n' \
		"$image" "$engine_name" >&2
	printf 'ghcr-auth: log in with: %s' "$(login_line)" >&2
	if [ -z "$(gh_user)" ]; then
		printf 'ghcr-auth: replace <github-user> with your GitHub username (for example: gh api user --jq .login)\n' >&2
	fi
	exit 1
}

indeterminate()
{
	printf 'ghcr-auth: cannot determine GHCR authentication for ghcr.io with %s (%s)\n' \
		"$engine_name" "$1" >&2
	printf 'ghcr-auth: if the pull fails, log in with: %s' "$(login_line)" >&2
	exit 0
}

case $engine_name in
	podman)
		_probe=$(podman login --get-login ghcr.io 2>&1) && _probe_rc=0 ||
			_probe_rc=$?
		if [ "$_probe_rc" -eq 0 ]; then
			_probe_user=$(printf '%s\n' "$_probe" | sed -n '1p')
			if [ -n "$_probe_user" ]; then
				printf 'ghcr-auth: GHCR authentication present for ghcr.io (logged in as %s)\n' \
					"$_probe_user"
			else
				printf 'ghcr-auth: GHCR authentication present for ghcr.io (stored credentials found)\n'
			fi
			exit 0
		fi
		if printf '%s\n' "$_probe" | grep -qi 'not logged\|no credentials'; then
			missing_auth
		fi
		indeterminate "$_probe"
		;;
	docker)
		_cfg=${DOCKER_CONFIG:-${HOME:-/nonexistent}/.docker}/config.json
		if [ -f "$_cfg" ] && grep -q 'ghcr\.io' "$_cfg"; then
			printf 'ghcr-auth: GHCR authentication present for ghcr.io (stored docker credentials found)\n'
			exit 0
		fi
		if [ -f "$_cfg" ] && grep -q '"credsStore"' "$_cfg"; then
			indeterminate 'a credential helper may hold the credentials'
		fi
		missing_auth
		;;
esac
