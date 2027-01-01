#!/bin/sh
# Contract tests for the GHCR authentication package prerequisite check
# (xmms-classic-usto). Static wiring checks always run; dynamic checks drive
# tools/check-ghcr-auth.sh and the tools/package.sh wiring with stub container
# engines and throwaway homes so they never touch host auth state.
set -u

srcdir=$(CDPATH='' cd -- "${1:?usage: tests/test-package-prereqs.sh <top_srcdir>}" && pwd -P)
tools=$srcdir/tools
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

require_file()
{
	if test -f "$srcdir/$1"; then
		ok "includes $1"
	else
		not_ok "includes $1"
	fi
}

require_text()
{
	file=$1
	text=$2
	description=$3
	if test -f "$srcdir/$file" &&
		grep -F -- "$text" "$srcdir/$file" >/dev/null; then
		ok "$description"
	else
		not_ok "$description"
	fi
}

require_absent_text()
{
	file=$1
	text=$2
	description=$3
	if test -f "$srcdir/$file" &&
		grep -F -- "$text" "$srcdir/$file" >/dev/null; then
		not_ok "$description"
	else
		ok "$description"
	fi
}

for file in \
	tools/check-ghcr-auth.sh \
	tools/package.sh \
	docs/PACKAGING.md \
	tests/meson.build \
	tests/expected-inventory.json
do
	require_file "$file"
done

require_text tools/check-ghcr-auth.sh 'login --get-login' \
	'asks the container engine for stored GHCR credentials'
require_text tools/check-ghcr-auth.sh 'GHCR authentication missing for ghcr.io' \
	'reports missing GHCR authentication'
require_text tools/check-ghcr-auth.sh 'gh auth token |' \
	'prints the gh token half of the login command'
require_text tools/check-ghcr-auth.sh 'login ghcr.io -u ' \
	'prints the registry login half of the login command'
require_text tools/check-ghcr-auth.sh '--password-stdin' \
	'feeds the login password through stdin'
require_text tools/check-ghcr-auth.sh '<github-user>' \
	'clearly indicates the user placeholder when it cannot resolve one'
require_text tools/check-ghcr-auth.sh 'is already present locally' \
	'accepts a locally present image without demanding a login'
require_text tools/check-ghcr-auth.sh 'cannot determine GHCR authentication' \
	'distinguishes an indeterminate auth state from a missing one'
require_text tools/package.sh 'tools/check-ghcr-auth.sh' \
	'wires the GHCR auth check into the package prerequisite checks'
require_text tools/package.sh 'XMMS_DEB_IMAGE' \
	'checks the effective DEB image, honoring the documented override'
require_text tools/package.sh \
	'ghcr.io/xmms-classic/xmms-classic/ci-noble@sha256:7dc77834c54234b00e33c7ae78ce3d486748527ca25d9c6e8023c8526a96ad15' \
	'pins the same CI image the DEB container build uses'
require_text tools/package.sh 'XMMS_DEB_IN_CONTAINER' \
	'skips the GHCR check when the caller is already inside the build container'
require_text docs/PACKAGING.md 'gh auth token | podman login ghcr.io' \
	'documents the exact GHCR login command for containerized builds'
require_text docs/PACKAGING.md 'containerized DEB' \
	'documents the authentication requirement for containerized DEB builds'
require_text docs/PACKAGING.md 'snap' \
	'documents authentication for containerized snap builds'
require_text tests/meson.build "'test-package-prereqs'" \
	'registers the packaging prerequisite test with Meson'
require_text tests/meson.build 'test-package-prereqs.sh' \
	'runs the packaging prerequisite test from Meson'
require_text tests/expected-inventory.json '"test-package-prereqs"' \
	'records the packaging prerequisite test in the expected inventory'

dir=$(mktemp -d "${TMPDIR:-/tmp}/xmms-package-prereqs.XXXXXX")
trap 'rm -rf "$dir"' EXIT HUP INT TERM

fixture_home=$dir/home
mkdir -p "$fixture_home"

make_restricted_bin()
{
	bin=$1
	mkdir -p "$bin"
	for tool in mkdir mktemp rm sed grep tr; do
		ln -s "$(command -v "$tool")" "$bin/$tool"
	done
}

make_podman_stub()
{
	bin=$1
	cat > "$bin/podman" <<'EOF'
#!/bin/sh
case "${1:-} ${2:-}" in
	'image inspect')
		exit "${PODMAN_IMAGE_PRESENT:-1}"
		;;
	'login --get-login')
		if [ "${PODMAN_GHCR_LOGIN:-0}" = 1 ]; then
			printf '%s\n' "${PODMAN_GHCR_USER:-octocat}"
			exit 0
		fi
		printf 'Error: %s\n' "${PODMAN_GHCR_LOGIN_ERROR:-not logged into ghcr.io}" >&2
		exit 125
		;;
esac
printf 'podman-stub: unexpected call: %s\n' "$*" >&2
exit 2
EOF
	chmod +x "$bin/podman"
}

make_docker_stub()
{
	bin=$1
	cat > "$bin/docker" <<'EOF'
#!/bin/sh
case "${1:-} ${2:-}" in
	'image inspect')
		exit "${DOCKER_IMAGE_PRESENT:-1}"
		;;
esac
printf 'docker-stub: unexpected call: %s\n' "$*" >&2
exit 2
EOF
	chmod +x "$bin/docker"
}

write_gh_hosts()
{
	config_dir=$1
	user=$2
	mkdir -p "$config_dir"
	cat > "$config_dir/hosts.yml" <<EOF
github.com:
    users:
        $user:
            oauth_token: gho_fixture
    oauth_token: gho_fixture
    user: $user
    git_protocol: https
EOF
}

pinned_image=ghcr.io/xmms-classic/xmms-classic/ci-noble@sha256:7dc77834c54234b00e33c7ae78ce3d486748527ca25d9c6e8023c8526a96ad15

podman_bin=$dir/podman-bin
make_restricted_bin "$podman_bin"
make_podman_stub "$podman_bin"

rc=0
out=$(HOME=$fixture_home GH_CONFIG_DIR=$fixture_home/no-gh \
	PATH="$podman_bin" PODMAN_IMAGE_PRESENT=1 PODMAN_GHCR_LOGIN=0 \
	/bin/sh "$tools/check-ghcr-auth.sh" "$pinned_image" 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'GHCR authentication missing for ghcr.io' &&
	printf '%s\n' "$out" | grep -qF 'gh auth token | podman login ghcr.io -u <github-user> --password-stdin' &&
	printf '%s\n' "$out" | grep -q 'replace <github-user> with your GitHub username'; then
	ok "missing GHCR auth prints the exact login command with a clear user placeholder"
else
	not_ok "missing GHCR auth prints the exact login command with a clear user placeholder (rc $rc)"
	printf '%s\n' "$out" >&2
fi

gh_config=$fixture_home/gh-config
write_gh_hosts "$gh_config" octocat
rc=0
out=$(HOME=$fixture_home GH_CONFIG_DIR=$gh_config \
	PATH="$podman_bin" PODMAN_IMAGE_PRESENT=1 PODMAN_GHCR_LOGIN=0 \
	/bin/sh "$tools/check-ghcr-auth.sh" "$pinned_image" 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -qF 'gh auth token | podman login ghcr.io -u octocat --password-stdin' &&
	! printf '%s\n' "$out" | grep -q 'replace <github-user>'; then
	ok "missing GHCR auth substitutes the GitHub user known to gh"
else
	not_ok "missing GHCR auth substitutes the GitHub user known to gh (rc $rc)"
	printf '%s\n' "$out" >&2
fi

rc=0
out=$(HOME=$fixture_home GH_CONFIG_DIR=$fixture_home/no-gh \
	PATH="$podman_bin" PODMAN_IMAGE_PRESENT=0 PODMAN_GHCR_LOGIN=0 \
	/bin/sh "$tools/check-ghcr-auth.sh" "$pinned_image" 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'is already present locally' &&
	! printf '%s\n' "$out" | grep -q 'GHCR authentication missing' &&
	! printf '%s\n' "$out" | grep -q 'login ghcr.io'; then
	ok "a locally present image needs no GHCR login"
else
	not_ok "a locally present image needs no GHCR login (rc $rc)"
	printf '%s\n' "$out" >&2
fi

rc=0
out=$(HOME=$fixture_home GH_CONFIG_DIR=$fixture_home/no-gh \
	PATH="$podman_bin" PODMAN_IMAGE_PRESENT=1 PODMAN_GHCR_LOGIN=1 \
	PODMAN_GHCR_USER=octocat \
	/bin/sh "$tools/check-ghcr-auth.sh" "$pinned_image" 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'GHCR authentication present for ghcr.io' &&
	printf '%s\n' "$out" | grep -q 'logged in as octocat'; then
	ok "stored GHCR credentials are reported with the login user"
else
	not_ok "stored GHCR credentials are reported with the login user (rc $rc)"
	printf '%s\n' "$out" >&2
fi

rc=0
out=$(HOME=$fixture_home GH_CONFIG_DIR=$fixture_home/no-gh \
	PATH="$podman_bin" PODMAN_IMAGE_PRESENT=1 PODMAN_GHCR_LOGIN=0 \
	PODMAN_GHCR_LOGIN_ERROR='unknown flag: --get-login' \
	/bin/sh "$tools/check-ghcr-auth.sh" "$pinned_image" 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'cannot determine GHCR authentication' &&
	printf '%s\n' "$out" | grep -qF 'gh auth token | podman login ghcr.io'; then
	ok "an indeterminate auth state is reported without failing and keeps the login hint"
else
	not_ok "an indeterminate auth state is reported without failing and keeps the login hint (rc $rc)"
	printf '%s\n' "$out" >&2
fi

rc=0
out=$(HOME=$fixture_home GH_CONFIG_DIR=$fixture_home/no-gh \
	PATH="$podman_bin" PODMAN_IMAGE_PRESENT=1 PODMAN_GHCR_LOGIN=0 \
	/bin/sh "$tools/check-ghcr-auth.sh" "docker.io/library/ubuntu:24.04" 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'not hosted on ghcr.io'; then
	ok "images from other registries skip the GHCR check"
else
	not_ok "images from other registries skip the GHCR check (rc $rc)"
	printf '%s\n' "$out" >&2
fi

docker_bin=$dir/docker-bin
make_restricted_bin "$docker_bin"
make_docker_stub "$docker_bin"

docker_home=$dir/docker-home
mkdir -p "$docker_home/.docker"
cat > "$docker_home/.docker/config.json" <<'EOF'
{
	"auths": {
		"ghcr.io": {
			"auth": "ZmFrZTpmYWtl"
		}
	}
}
EOF
rc=0
out=$(HOME=$docker_home GH_CONFIG_DIR=$docker_home/no-gh \
	PATH="$docker_bin" DOCKER_IMAGE_PRESENT=1 \
	/bin/sh "$tools/check-ghcr-auth.sh" "$pinned_image" 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'GHCR authentication present for ghcr.io'; then
	ok "stored docker credentials for ghcr.io are reported as present"
else
	not_ok "stored docker credentials for ghcr.io are reported as present (rc $rc)"
	printf '%s\n' "$out" >&2
fi

docker_empty_home=$dir/docker-empty-home
mkdir -p "$docker_empty_home/.docker"
printf '{\n\t"auths": {}\n}\n' > "$docker_empty_home/.docker/config.json"
rc=0
out=$(HOME=$docker_empty_home GH_CONFIG_DIR=$docker_empty_home/no-gh \
	PATH="$docker_bin" DOCKER_IMAGE_PRESENT=1 \
	/bin/sh "$tools/check-ghcr-auth.sh" "$pinned_image" 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -qF 'gh auth token | docker login ghcr.io -u <github-user> --password-stdin'; then
	ok "missing docker credentials print the docker login command"
else
	not_ok "missing docker credentials print the docker login command (rc $rc)"
	printf '%s\n' "$out" >&2
fi

docker_helper_home=$dir/docker-helper-home
mkdir -p "$docker_helper_home/.docker"
printf '{\n\t"credsStore": "desktop"\n}\n' > "$docker_helper_home/.docker/config.json"
rc=0
out=$(HOME=$docker_helper_home GH_CONFIG_DIR=$docker_helper_home/no-gh \
	PATH="$docker_bin" DOCKER_IMAGE_PRESENT=1 \
	/bin/sh "$tools/check-ghcr-auth.sh" "$pinned_image" 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'cannot determine GHCR authentication' &&
	printf '%s\n' "$out" | grep -q 'credential helper'; then
	ok "a docker credential helper is reported as indeterminate, not missing"
else
	not_ok "a docker credential helper is reported as indeterminate, not missing (rc $rc)"
	printf '%s\n' "$out" >&2
fi

fixture_repo=$dir/repo
mkdir -p "$fixture_repo"
cp "$srcdir/VERSION" "$fixture_repo/VERSION"
cp "$srcdir/.gitignore" "$fixture_repo/.gitignore"
ln -s "$tools" "$fixture_repo/tools"

deb_bin=$dir/deb-bin
make_restricted_bin "$deb_bin"
make_podman_stub "$deb_bin"
for tool in cc dpkg dpkg-architecture dpkg-buildpackage dpkg-deb \
	dpkg-query ldd lintian meson ninja pkg-config python3 readelf tar timeout \
	unzip xvfb-run; do
	cat > "$deb_bin/$tool" <<'EOF'
#!/bin/sh
exit 0
EOF
	chmod +x "$deb_bin/$tool"
done

rc=0
out=$(HOME=$fixture_home GH_CONFIG_DIR=$fixture_home/no-gh \
	PATH="$deb_bin" XMMS_DEB_IN_CONTAINER=1 \
	XMMS_PACKAGE_ROOT="$fixture_repo" \
	/bin/sh "$tools/package.sh" check deb 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'required tools for deb are present' &&
	! printf '%s\n' "$out" | grep -q 'ghcr-auth'; then
	ok "package-check skips the GHCR check inside the build container"
else
	not_ok "package-check skips the GHCR check inside the build container (rc $rc)"
	printf '%s\n' "$out" >&2
fi

host_builds_debs_directly()
{
	[ -r /etc/os-release ] || return 1
	# shellcheck disable=SC1091
	. /etc/os-release
	[ "${ID:-}" = ubuntu ] && [ "${VERSION_ID:-}" = 24.04 ]
}

if host_builds_debs_directly; then
	ok "package-check reports the GHCR auth state for containerized hosts (skipped: host builds DEBs directly)"
else
	rc=0
	out=$(HOME=$fixture_home GH_CONFIG_DIR=$fixture_home/no-gh \
		PATH="$deb_bin" PODMAN_IMAGE_PRESENT=1 PODMAN_GHCR_LOGIN=0 \
		XMMS_PACKAGE_ROOT="$fixture_repo" \
		/bin/sh "$tools/package.sh" check deb 2>&1) || rc=$?
	if [ "$rc" -ne 0 ] &&
		printf '%s\n' "$out" | grep -q 'GHCR authentication missing for ghcr.io' &&
		printf '%s\n' "$out" | grep -qF 'gh auth token | podman login ghcr.io -u <github-user> --password-stdin' &&
		printf '%s\n' "$out" | grep -q 'nothing was installed'; then
		ok "package-check reports the GHCR auth state for containerized hosts"
	else
		not_ok "package-check reports the GHCR auth state for containerized hosts (rc $rc)"
		printf '%s\n' "$out" >&2
	fi
fi

if test "$failures" -ne 0; then
	echo "$failures packaging prerequisite checks failed" >&2
	exit 1
fi
