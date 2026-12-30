#!/bin/sh
# Regression tests for run-test.sh's default private test profile:
# inherited profile, home, XDG and socket overrides are replaced by fresh
# per-run paths, concurrent runs stay distinct, the sentinel ordinary
# profile is untouched, tests can create and share subprofiles, and a
# failed isolation setup stops before running the command.
set -eu

script_dir=$(CDPATH='' cd -- "$(dirname "$0")" && pwd -P)
runner=$script_dir/meson/run-test.sh
base=$(mktemp -d "${TMPDIR:-/tmp}/xmms-runner-env-test.XXXXXX")
trap 'rm -rf "$base"' EXIT HUP INT TERM

hostile=$base/hostile
sentinel=$base/sentinel
mkdir -p "$hostile/config" "$hostile/data" "$hostile/plugins" \
	"$hostile/locale" "$sentinel/user" "$sentinel/home/.xmms" \
	"$sentinel/config" "$sentinel/data" "$sentinel/cache" \
	"$sentinel/state" "$sentinel/runtime"
printf 'sentinel user config\n' > "$sentinel/user/config"
printf 'sentinel user playlist\n' > "$sentinel/user/xmms.m3u"
printf 'sentinel home config\n' > "$sentinel/home/.xmms/config"
printf 'sentinel config\n' > "$sentinel/config/config"
printf 'sentinel data\n' > "$sentinel/data/data"
printf 'sentinel cache\n' > "$sentinel/cache/cache"
printf 'sentinel state\n' > "$sentinel/state/state"
printf 'sentinel runtime\n' > "$sentinel/runtime/runtime"

snapshot_tree()
{
	(
		cd "$1"
		find . -print | LC_ALL=C sort
		find . -type f -exec cksum {} + | LC_ALL=C sort
	)
}

sentinel_before=$(snapshot_tree "$sentinel")

# The probe records what a test process actually sees and writes into
# its private settings and socket directory.
cat > "$base/probe.sh" <<'EOF'
#!/bin/sh
set -eu
out=$1
{
	for name in HOME TMPDIR XDG_RUNTIME_DIR XMMS_USER_DIR XMMS_CONFIG \
		XMMS_DATA_DIR XMMS_PLUGIN_DIR XMMS_LOCALE_DIR \
		XMMS_SOCKET_ABSTRACT SNAP_INSTANCE_NAME XDG_CONFIG_HOME \
		XDG_DATA_HOME XDG_CACHE_HOME XDG_STATE_HOME; do
		eval "present=\${$name+x}"
		if [ "$present" = x ]; then
			eval "value=\$$name"
			printf '%s=%s\n' "$name" "$value"
		else
			printf '%s=unset\n' "$name"
		fi
	done
	printf 'XMMS_TEST_CANARY=%s\n' "${XMMS_TEST_CANARY:-unset}"
	printf 'SETTINGS=%s\n' "$HOME/.xmms"
	if [ -d "$HOME" ]; then
		printf 'HOME_EXISTS=yes\n'
	else
		printf 'HOME_EXISTS=no\n'
	fi
	if [ -d "$HOME/.xmms" ]; then
		printf 'SETTINGS_EXISTS=yes\n'
	else
		printf 'SETTINGS_EXISTS=no\n'
	fi
	if [ -n "${XDG_RUNTIME_DIR:-}" ] && [ -d "$XDG_RUNTIME_DIR" ]; then
		printf 'RUNTIME_EXISTS=yes\n'
	else
		printf 'RUNTIME_EXISTS=no\n'
	fi
	printf 'SOCKET=%s/xmms_%s.0\n' "$TMPDIR" "$(id -un)"
} > "$out"
printf 'probe settings\n' > "$HOME/.xmms/config"
printf 'probe socket\n' > "$TMPDIR/socket-marker"
EOF

run_probe()
{
	out=$1
	XMMS_USER_DIR=$sentinel/user \
	XMMS_CONFIG=$hostile/config \
	XMMS_DATA_DIR=$hostile/data \
	XMMS_PLUGIN_DIR=$hostile/plugins \
	XMMS_LOCALE_DIR=$hostile/locale \
	XMMS_SOCKET_ABSTRACT=1 \
	SNAP_INSTANCE_NAME=hostile-instance \
	XDG_CONFIG_HOME=$sentinel/config \
	XDG_DATA_HOME=$sentinel/data \
	XDG_CACHE_HOME=$sentinel/cache \
	XDG_STATE_HOME=$sentinel/state \
	XDG_RUNTIME_DIR=$sentinel/runtime \
	XMMS_TEST_CANARY=keep-me \
	HOME=$sentinel/home \
	TMPDIR=$base \
		"$runner" -- sh "$base/probe.sh" "$out"
}

run_probe "$base/seen-one" &
pid_one=$!
run_probe "$base/seen-two" &
pid_two=$!
wait "$pid_one"
wait "$pid_two"

expect_line()
{
	if ! grep -qxF "$2" "$1"; then
		echo "test-runner-env: expected '$2' in $1:" >&2
		cat "$1" >&2
		exit 1
	fi
}

value_of()
{
	sed -n "s/^$2=//p" "$1"
}

expect_private_path()
{
	case $2 in
		"$base"/xmms-test.*) ;;
		*)
			echo "test-runner-env: $1 escaped the private test profile: $2" >&2
			exit 1
			;;
	esac
}

check_cleaned()
{
	if [ -e "$1" ]; then
		echo "test-runner-env: private path was not removed: $1" >&2
		exit 1
	fi
}

for seen in "$base/seen-one" "$base/seen-two"; do
	if [ ! -s "$seen" ]; then
		echo "test-runner-env: probe produced no output: $seen" >&2
		exit 1
	fi
	expect_line "$seen" 'XMMS_USER_DIR=unset'
	expect_line "$seen" 'XMMS_CONFIG=unset'
	expect_line "$seen" 'XMMS_DATA_DIR=unset'
	expect_line "$seen" 'XMMS_PLUGIN_DIR=unset'
	expect_line "$seen" 'XMMS_LOCALE_DIR=unset'
	expect_line "$seen" 'XMMS_SOCKET_ABSTRACT=unset'
	expect_line "$seen" 'SNAP_INSTANCE_NAME=unset'
	expect_line "$seen" 'XDG_CONFIG_HOME=unset'
	expect_line "$seen" 'XDG_DATA_HOME=unset'
	expect_line "$seen" 'XDG_CACHE_HOME=unset'
	expect_line "$seen" 'XDG_STATE_HOME=unset'
	expect_line "$seen" 'XMMS_TEST_CANARY=keep-me'
	expect_line "$seen" 'HOME_EXISTS=yes'
	expect_line "$seen" 'SETTINGS_EXISTS=yes'
	expect_line "$seen" 'RUNTIME_EXISTS=yes'

	home=$(value_of "$seen" HOME)
	tmpdir=$(value_of "$seen" TMPDIR)
	runtime=$(value_of "$seen" XDG_RUNTIME_DIR)
	settings=$(value_of "$seen" SETTINGS)
	socket=$(value_of "$seen" SOCKET)
	expect_private_path HOME "$home"
	expect_private_path TMPDIR "$tmpdir"
	expect_private_path XDG_RUNTIME_DIR "$runtime"
	expect_private_path SETTINGS "$settings"
	expect_private_path SOCKET "$socket"
	case $socket in
		"$tmpdir"/xmms_*) ;;
		*)
			echo "test-runner-env: socket path did not use private TMPDIR: $socket" >&2
			exit 1
			;;
	esac
	if [ "$home" = "$sentinel/home" ] ||
		[ "$tmpdir" = "$sentinel/runtime" ] ||
		[ "$settings" = "$sentinel/user" ]; then
		echo "test-runner-env: probe inherited the sentinel profile" >&2
		exit 1
	fi
	check_cleaned "$home"
	check_cleaned "$tmpdir"
	check_cleaned "$runtime"
	check_cleaned "$settings"
done

for key in HOME TMPDIR XDG_RUNTIME_DIR SETTINGS SOCKET; do
	one=$(value_of "$base/seen-one" "$key")
	two=$(value_of "$base/seen-two" "$key")
	if [ "$one" = "$two" ]; then
		echo "test-runner-env: simultaneous probes shared $key: $one" >&2
		exit 1
	fi
done

if [ "$sentinel_before" != "$(snapshot_tree "$sentinel")" ]; then
	echo "test-runner-env: sentinel profile changed during probes" >&2
	exit 1
fi

# A test can make its own subprofile and share it between two children
# while its default runner profile stays empty.
cat > "$base/subprofile.sh" <<'EOF'
#!/bin/sh
set -eu
out=$1
subprofile=$HOME/subprofile
subtmp=$HOME/sub-tmp
mkdir -p "$subprofile" "$subtmp"
(
	XMMS_USER_DIR=$subprofile TMPDIR=$subtmp \
		sh -c 'printf "first\n" >> "$XMMS_USER_DIR/shared"; printf "%s\n" "$TMPDIR" > "$1"' \
		sh "$out.a"
) &
pid_a=$!
(
	XMMS_USER_DIR=$subprofile TMPDIR=$subtmp \
		sh -c 'printf "second\n" >> "$XMMS_USER_DIR/shared"; printf "%s\n" "$TMPDIR" > "$1"' \
		sh "$out.b"
) &
pid_b=$!
wait "$pid_a"
wait "$pid_b"
grep -qx first "$subprofile/shared"
grep -qx second "$subprofile/shared"
if [ "$(cat "$out.a")" != "$subtmp" ] ||
	[ "$(cat "$out.b")" != "$subtmp" ]; then
	echo "test-runner-env: shared children disagreed on TMPDIR" >&2
	exit 1
fi
if [ -e "$HOME/.xmms/config" ]; then
	echo "test-runner-env: subprofile wrote to the default profile" >&2
	exit 1
fi
printf 'HOME=%s\nSUBPROFILE=%s\nSUBTMP=%s\n' \
	"$HOME" "$subprofile" "$subtmp" > "$out"
EOF

TMPDIR=$base "$runner" -- sh "$base/subprofile.sh" "$base/subprofile-seen"
sub_home=$(value_of "$base/subprofile-seen" HOME)
sub_profile=$(value_of "$base/subprofile-seen" SUBPROFILE)
sub_tmp=$(value_of "$base/subprofile-seen" SUBTMP)
expect_private_path HOME "$sub_home"
expect_private_path SUBPROFILE "$sub_profile"
expect_private_path SUBTMP "$sub_tmp"
check_cleaned "$sub_home"
check_cleaned "$sub_profile"
check_cleaned "$sub_tmp"

# An isolation setup failure must stop with a diagnostic and must not
# fall back to inherited paths or run the test command.
not_a_dir=$base/not-a-dir
printf 'not a directory\n' > "$not_a_dir"
marker=$base/should-not-run
status=0
err=$(TMPDIR=$not_a_dir HOME=$sentinel/home \
	XMMS_USER_DIR=$sentinel/user "$runner" -- \
	sh -c 'printf ran > "$1"' sh "$marker" 2>&1) || status=$?
if [ "$status" -eq 0 ]; then
	echo "test-runner-env: isolation failure was reported as success" >&2
	exit 1
fi
case $err in
	*"run-test.sh: cannot establish isolated test environment"*) ;;
	*)
		echo "test-runner-env: isolation failure lacked diagnostic:" >&2
		printf '%s\n' "$err" >&2
		exit 1
		;;
esac
if [ -e "$marker" ]; then
	echo "test-runner-env: command ran after isolation failure" >&2
	exit 1
fi

echo "test-runner-env: private profiles, sharing, cleanup and failure verified"
