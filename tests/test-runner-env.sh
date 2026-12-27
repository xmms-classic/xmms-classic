#!/bin/sh
# Regression tests for run-test.sh's environment isolation: inherited
# user-path overrides that tests manage themselves must not reach the
# test process, while HOME passes through unchanged and the private
# TMPDIR isolation keeps working.
set -eu

script_dir=$(CDPATH='' cd -- "$(dirname "$0")" && pwd -P)
runner=$script_dir/meson/run-test.sh
base=$(mktemp -d "${TMPDIR:-/tmp}/xmms-runner-env-test.XXXXXX")
trap 'rm -rf "$base"' EXIT HUP INT TERM

hostile=$base/hostile
fake_home=$base/fake-home
mkdir -p "$hostile" "$fake_home"

# The probe records what a test process actually sees. The five path
# overrides must be absent so paths resolve beneath the test's own HOME.
cat > "$base/probe.sh" <<'EOF'
#!/bin/sh
set -eu
out=$1
{
	for name in XMMS_USER_DIR XMMS_CONFIG XDG_CONFIG_HOME XDG_DATA_HOME \
		XDG_CACHE_HOME; do
		eval "present=\${$name+x}"
		if [ "$present" = x ]; then
			eval "value=\$$name"
			printf '%s=%s\n' "$name" "$value"
		else
			printf '%s=unset\n' "$name"
		fi
	done
	printf 'XMMS_TEST_CANARY=%s\n' "${XMMS_TEST_CANARY:-unset}"
	printf 'HOME=%s\n' "$HOME"
	if [ -n "${XDG_CONFIG_HOME:-}" ]; then
		printf 'config-root=%s\n' "$XDG_CONFIG_HOME"
	else
		printf 'config-root=%s\n' "$HOME/.config"
	fi
	printf 'TMPDIR=%s\n' "$TMPDIR"
} > "$out"
EOF

XMMS_USER_DIR=$hostile/user \
XMMS_CONFIG=$hostile/config \
XDG_CONFIG_HOME=$hostile/xdg-config \
XDG_DATA_HOME=$hostile/xdg-data \
XDG_CACHE_HOME=$hostile/xdg-cache \
XMMS_TEST_CANARY=keep-me \
HOME=$fake_home \
TMPDIR=$base \
	"$runner" -- sh "$base/probe.sh" "$base/seen"

seen=$base/seen
if [ ! -s "$seen" ]; then
	echo "test-runner-env: probe produced no output" >&2
	exit 1
fi

expect_line()
{
	if ! grep -qxF "$1" "$seen"; then
		echo "test-runner-env: expected '$1' in probe output:" >&2
		cat "$seen" >&2
		exit 1
	fi
}

# Hostile inherited path overrides must not reach the test process.
expect_line 'XMMS_USER_DIR=unset'
expect_line 'XMMS_CONFIG=unset'
expect_line 'XDG_CONFIG_HOME=unset'
expect_line 'XDG_DATA_HOME=unset'
expect_line 'XDG_CACHE_HOME=unset'
# Clearing is selective: unrelated environment still passes through.
expect_line 'XMMS_TEST_CANARY=keep-me'
# HOME stays with the test, and paths resolve beneath it.
expect_line "HOME=$fake_home"
expect_line "config-root=$fake_home/.config"

# TMPDIR isolation stays: a private directory beneath the caller's
# TMPDIR, removed after the run.
tmpdir_line=$(sed -n 's/^TMPDIR=//p' "$seen")
case $tmpdir_line in
	"$base"/xmms-test.*) ;;
	*)
		echo "test-runner-env: TMPDIR escaped the caller TMPDIR: $tmpdir_line" >&2
		exit 1
		;;
esac
if [ -e "$tmpdir_line" ]; then
	echo "test-runner-env: runner temp dir was not removed: $tmpdir_line" >&2
	exit 1
fi

echo "test-runner-env: inherited path overrides cleared, HOME/TMPDIR isolation kept"
