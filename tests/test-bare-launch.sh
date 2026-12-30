#!/bin/sh
# Bare dev launch contract: ./xmms/xmms-classic must start from the build tree
# with no LD_LIBRARY_PATH and no GDK_BACKEND prefix, come up with its
# windows on the X server, and resolve the in-tree libxmms rather than
# the stale system copy.
#
# Both launches point HOME at a temp dir so the probes cannot touch the
# real config.
#
# WAYLAND_DISPLAY is deliberately left alone: the ambient Wayland
# signals of a dev session are exactly what the X11 backend default in
# main.c exists to override. Scrubbing them here would hide the startup
# segfault the default prevents. On an X11-only host (CI, xvfb) GTK
# would pick X11 with or without that default, so there this check
# guards the bare-launch contract while the backend default itself is
# discriminated only on a Wayland session.
set -eu

failures=0
phase=setup
failed_phase=
home=
child=

ok()
{
	echo "ok - $1"
}

not_ok()
{
	if test "$failures" -eq 0; then
		failed_phase=$phase
	fi
	echo "not ok - $1" >&2
	failures=$((failures + 1))
}

cleanup()
{
	if test -n "$child"; then
		kill "$child" 2>/dev/null || :
	fi
	if test -n "$home"; then
		rm -rf "$home" 2>/dev/null || :
	fi
}

on_exit()
{
	status=$?
	if test "$status" -ne 0; then
		if test -n "$failed_phase"; then
			phase=$failed_phase
		fi
		echo "test-bare-launch: exit status=$status phase=$phase failures=$failures child=${child:-none}" >&2
		if test -n "$home"; then
			for log in "$home"/renderer-*/renderer.log; do
				if test -f "$log"; then
					echo "test-bare-launch: $log:" >&2
					cat "$log" >&2 2>/dev/null || :
				fi
			done
		fi
	fi
	cleanup
}
trap on_exit EXIT
trap 'exit 129' HUP
trap 'exit 130' INT
trap 'exit 143' TERM

# Captured stderr keeps a shell trace so an unexpected exit names the
# failing command. Interactive terminal runs stay quiet unless asked.
if test ! -t 2 || test "${XMMS_BARE_LAUNCH_TRACE:-0}" = 1; then
	PS4='+ '
	set -x
fi

top_builddir=$(cd "${1:?usage: test-bare-launch.sh <top_builddir>}" && pwd -P)
xmms=$top_builddir/xmms/xmms-classic
home=$(mktemp -d)

# 1. --version with no environment prefixes: the wrapper must find its
# libraries and run without any help from LD_LIBRARY_PATH.
phase=version
if version=$(env -u LD_LIBRARY_PATH -u GDK_BACKEND HOME="$home" TMPDIR="$home" \
	"$xmms" --version 2>&1) &&
	printf '%s\n' "$version" | grep '^xmms-classic ' >/dev/null; then
	ok "bare --version runs and prints the version"
else
	not_ok "bare --version runs and prints the version: $version"
fi

# 2. Full launch with the ambient session environment: the app must
# stay alive, map its windows on the X server, and load the build
# tree's libxmms. Without the X11 backend default a Wayland session
# segfaults here and no window ever appears; without the wrapper's
# RUNPATH the process loads the system's stale, GTK2-era libxmms.
phase=launch
if test -z "${DISPLAY:-}"; then
	not_ok "DISPLAY is set (run just test under Xvfb)"
elif ! command -v xwininfo >/dev/null 2>&1; then
	not_ok "xwininfo is installed (package x11-utils)"
else
	# Launched directly instead of through run_bare: under dash a
	# backgrounded function leaves $! at the wrapper subshell, and the
	# maps check below would then read the wrong process.
	env -u LD_LIBRARY_PATH -u GDK_BACKEND HOME="$home" TMPDIR="$home" "$xmms" &
	child=$!
	wins=0
	deadline=30
	while test "$deadline" -gt 0; do
		if ! kill -0 "$child" 2>/dev/null; then
			break
		fi
		wins=$(xwininfo -root -children 2>/dev/null |
			grep -ci 'xmms\|playlist\|equalizer' || :)
		if test "$wins" -gt 0; then
			break
		fi
		sleep 1
		deadline=$((deadline - 1))
	done
	if test "$wins" -gt 0; then
		ok "bare launch maps its windows on the X server"
	else
		not_ok "bare launch maps its windows on the X server (windows=$wins)"
	fi
	if kill -0 "$child" 2>/dev/null; then
		ok "bare launch process stays alive"
		if grep -F "$top_builddir/libxmms/libxmms.so" \
			"/proc/$child/maps" >/dev/null 2>&1; then
			ok "running process resolved the in-tree libxmms"
		else
			not_ok "running process resolved the in-tree libxmms"
		fi
	else
		child_status=0
		wait "$child" 2>/dev/null || child_status=$?
		child=
		not_ok "bare launch process stays alive (exit status=$child_status)"
	fi
	if test -n "$child"; then
		kill "$child" 2>/dev/null || :
		wait "$child" 2>/dev/null || :
		child=
	fi
fi

# 3. Main player defaults GSK_RENDERER to cairo (like the Snap and AppImage
# launchers, avoiding GL/Vulkan black bands on async X11 resize), while an
# explicit GSK_RENDERER from the caller still wins.
renderer_probe()
{
	slug=$1
	label=$2
	expected=$3
	renderer_env=$4
	phase=renderer-$slug
	probe_home="$home/renderer-$slug"
	log="$probe_home/renderer.log"
	mkdir -p "$probe_home"

	if test "$renderer_env" = unset; then
		env -u GSK_RENDERER -u LD_LIBRARY_PATH -u GDK_BACKEND \
			GSK_DEBUG=renderer LIBGL_ALWAYS_SOFTWARE=1 \
			HOME="$probe_home" TMPDIR="$probe_home" "$xmms" >"$log" 2>&1 &
	else
		env -u LD_LIBRARY_PATH -u GDK_BACKEND \
			GSK_RENDERER="$renderer_env" \
			GSK_DEBUG=renderer LIBGL_ALWAYS_SOFTWARE=1 \
			HOME="$probe_home" TMPDIR="$probe_home" "$xmms" >"$log" 2>&1 &
	fi
	child=$!

	tries=100
	while test "$tries" -gt 0; do
		if grep -q 'Using renderer' "$log" 2>/dev/null ||
			! kill -0 "$child" 2>/dev/null; then
			break
		fi
		sleep 0.1
		tries=$((tries - 1))
	done

	if grep 'Using renderer' "$log" 2>/dev/null |
		grep -Fq "'$expected'"; then
		ok "GSK renderer with $label is $expected"
	else
		not_ok "GSK renderer with $label is $expected"
		grep 'Using renderer' "$log" >&2 2>/dev/null || :
	fi

	kill "$child" 2>/dev/null || :
	wait "$child" 2>/dev/null || :
	child=
}

renderer_probe unset "GSK_RENDERER unset" "GskCairoRenderer" "unset"
renderer_probe gl-override "GSK_RENDERER=gl" "GskGLRenderer" "gl"

# 4. A direct uninstalled launch resolves the same worktree profile as
# just run before reading settings or opening the control socket. A
# simulated installation keeps default profile forwarding. A broken
# profile stops before touching a sentinel profile or its player socket.
phase=worktree-profile
source_root=$(git -C "$top_builddir" rev-parse --show-toplevel 2>/dev/null || :)
if test -n "$source_root" && test -f "$source_root/tools/worktree-profile.sh"; then
	profile_base="$home/profile-contract"
	profile_sentinel="$profile_base/sentinel-home"
	profile_tmp="$profile_base/sentinel-tmp"
	mkdir -p "$profile_sentinel/.xmms" "$profile_tmp"
	printf 'sentinel config\n' > "$profile_sentinel/.xmms/config"
	printf 'sentinel playlist\n' > "$profile_sentinel/.xmms/xmms.m3u"
	sentinel_sum=$(cksum "$profile_sentinel/.xmms/config" \
		"$profile_sentinel/.xmms/xmms.m3u")
	profile_data="$profile_base/data"
	profile_cache="$profile_base/cache"
	expected_id=$(cd "$source_root" &&
		XDG_DATA_HOME="$profile_data" XDG_CACHE_HOME="$profile_cache" \
		sh tools/worktree-profile.sh ensure |
		sed -n 's/^id=//p')
	rm -rf "$profile_data"
	if version=$(env -u XMMS_TEST_ISOLATION -u XMMS_USER_DIR \
		-u XMMS_CONFIG HOME="$profile_sentinel" TMPDIR="$profile_tmp" \
		XDG_DATA_HOME="$profile_data" XDG_CACHE_HOME="$profile_cache" \
		XMMS_SOCKET_ABSTRACT=1 "$xmms" --version 2>&1) &&
		printf '%s\n' "$version" | grep '^xmms-classic ' >/dev/null &&
		test -n "$expected_id" &&
		test -d "$profile_data/xmms-classic/worktree-profiles/$expected_id/user" &&
		test -d "$profile_data/xmms-classic/worktree-profiles/$expected_id/tmp" &&
		test "$sentinel_sum" = "$(cksum "$profile_sentinel/.xmms/config" \
			"$profile_sentinel/.xmms/xmms.m3u")"; then
		ok "direct launch resolves the worktree profile and leaves the user profile untouched"
	else
		not_ok "direct launch resolves the worktree profile and leaves the user profile untouched"
	fi

	link_dir="$profile_base/link dir"
	mkdir -p "$link_dir"
	ln -s "$xmms" "$link_dir/xmms-classic"
	link_data="$profile_base/link-data"
	if version=$(env -u XMMS_TEST_ISOLATION -u XMMS_USER_DIR \
		-u XMMS_CONFIG -u XMMS_SOCKET_ABSTRACT \
		HOME="$profile_sentinel" TMPDIR="$profile_tmp" \
		XDG_DATA_HOME="$link_data" XDG_CACHE_HOME="$profile_cache" \
		"$link_dir/xmms-classic" --version 2>&1) &&
		printf '%s\n' "$version" | grep '^xmms-classic ' >/dev/null &&
		test -n "$expected_id" &&
		test -d "$link_data/xmms-classic/worktree-profiles/$expected_id/user" &&
		test -d "$link_data/xmms-classic/worktree-profiles/$expected_id/tmp" &&
		test "$sentinel_sum" = "$(cksum "$profile_sentinel/.xmms/config" \
			"$profile_sentinel/.xmms/xmms.m3u")"; then
		ok "symlinked direct launch resolves the real build executable profile"
	else
		not_ok "symlinked direct launch resolves the real build executable profile"
	fi

	config_data="$profile_base/config-data"
	sentinel_config="$profile_base/sentinel-config"
	printf 'sentinel config override\n' > "$sentinel_config"
	config_sum=$(cksum "$sentinel_config" "$profile_sentinel/.xmms/config" \
		"$profile_sentinel/.xmms/xmms.m3u")
	if version=$(env -u XMMS_TEST_ISOLATION -u XMMS_USER_DIR \
		-u XMMS_SOCKET_ABSTRACT XMMS_CONFIG="$sentinel_config" \
		HOME="$profile_sentinel" TMPDIR="$profile_tmp" \
		XDG_DATA_HOME="$config_data" XDG_CACHE_HOME="$profile_cache" \
		"$xmms" --version 2>&1) &&
		printf '%s\n' "$version" | grep '^xmms-classic ' >/dev/null &&
		test -n "$expected_id" &&
		test -d "$config_data/xmms-classic/worktree-profiles/$expected_id/user" &&
		test -d "$config_data/xmms-classic/worktree-profiles/$expected_id/tmp" &&
		test "$config_sum" = "$(cksum "$sentinel_config" \
			"$profile_sentinel/.xmms/config" \
			"$profile_sentinel/.xmms/xmms.m3u")"; then
		ok "XMMS_CONFIG does not skip worktree settings and socket isolation"
	else
		not_ok "XMMS_CONFIG does not skip worktree settings and socket isolation"
	fi

	override_data="$profile_base/override-data"
	if version=$(env -u XMMS_TEST_ISOLATION -u XMMS_CONFIG \
		-u XMMS_SOCKET_ABSTRACT \
		XMMS_USER_DIR="$profile_sentinel/.xmms" \
		HOME="$profile_sentinel" TMPDIR="$profile_tmp" \
		XDG_DATA_HOME="$override_data" XDG_CACHE_HOME="$profile_cache" \
		"$xmms" --version 2>&1) &&
		printf '%s\n' "$version" | grep '^xmms-classic ' >/dev/null &&
		test -n "$expected_id" &&
		test -d "$override_data/xmms-classic/worktree-profiles/$expected_id/user" &&
		test -d "$override_data/xmms-classic/worktree-profiles/$expected_id/tmp" &&
		test "$sentinel_sum" = "$(cksum "$profile_sentinel/.xmms/config" \
			"$profile_sentinel/.xmms/xmms.m3u")"; then
		ok "XMMS_USER_DIR override preserves settings while resolving isolated worktree tmp"
	else
		not_ok "XMMS_USER_DIR override preserves settings while resolving isolated worktree tmp"
	fi

	install_stage="$profile_base/stage/bin"
	install_data="$profile_base/install-data"
	install_tmp="$profile_base/install-tmp"
	mkdir -p "$install_stage" "$install_tmp"
	cp "$xmms" "$install_stage/xmms-classic"
	if version=$(env -u XMMS_TEST_ISOLATION -u XMMS_USER_DIR \
		-u XMMS_CONFIG -u XMMS_SOCKET_ABSTRACT \
		HOME="$profile_sentinel" TMPDIR="$install_tmp" \
		XDG_DATA_HOME="$install_data" XDG_CACHE_HOME="$profile_cache" \
		LD_LIBRARY_PATH="$top_builddir/libxmms${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
		"$install_stage/xmms-classic" --version 2>&1) &&
		printf '%s\n' "$version" | grep '^xmms-classic ' >/dev/null &&
		test ! -e "$install_data/xmms-classic/worktree-profiles" &&
		test "$sentinel_sum" = "$(cksum "$profile_sentinel/.xmms/config" \
			"$profile_sentinel/.xmms/xmms.m3u")"; then
		ok "simulated installation retains the default profile"
	else
		not_ok "simulated installation retains the default profile"
	fi

	broken_data="$profile_base/broken-data"
	: > "$broken_data"
	sentinel_socket="$profile_tmp/xmms_$(id -un).0"
	printf 'sentinel socket\n' > "$sentinel_socket"
	rc=0
	out=$(env -u XMMS_TEST_ISOLATION -u XMMS_USER_DIR -u XMMS_CONFIG \
		-u XMMS_SOCKET_ABSTRACT HOME="$profile_sentinel" \
		TMPDIR="$profile_tmp" XDG_DATA_HOME="$broken_data" \
		XDG_CACHE_HOME="$profile_cache" "$xmms" --quit 2>&1) || rc=$?
	if test "$rc" -ne 0 &&
		printf '%s\n' "$out" | grep -q 'worktree profile' &&
		test "$sentinel_sum" = "$(cksum "$profile_sentinel/.xmms/config" \
			"$profile_sentinel/.xmms/xmms.m3u")" &&
		test -f "$sentinel_socket" &&
		test "$(cat "$sentinel_socket")" = 'sentinel socket'; then
		ok "broken profile stops before touching the sentinel profile or socket"
	else
		not_ok "broken profile stops before touching the sentinel profile or socket (rc $rc): $out"
	fi
else
	ok "direct worktree profile checks skipped outside a Git worktree"
	ok "symlinked direct launch check skipped outside a Git worktree"
	ok "XMMS_CONFIG override check skipped outside a Git worktree"
	ok "XMMS_USER_DIR override check skipped outside a Git worktree"
	ok "simulated installation profile check skipped outside a Git worktree"
	ok "broken profile isolation check skipped outside a Git worktree"
fi

if test "$failures" -ne 0; then
	echo "$failures bare launch checks failed" >&2
	exit 1
fi
