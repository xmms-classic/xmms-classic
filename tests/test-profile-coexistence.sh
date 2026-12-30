#!/bin/sh
# Reproducible coexistence scenario: simulated installed profile, two
# disposable worktree profiles, a separate MCP profile and the automated
# test profile run real players concurrently on the test's private display
# with generated silent audio. It checks per-profile preferences,
# playlists, control sockets, restarts, MCP reset, isolation failure while
# another player is active, sentinel profile safety and cleanup.
set -eu

phase=setup
failures=0
base=
pid_dir=
logs=
wt_a=
wt_b=
wt_a_id=
wt_b_id=
wt_a_user=
wt_a_tmp=
wt_b_user=
wt_b_tmp=
mcp_user=
mcp_tmp=
mcp_profile_dir=
installed_home=
installed_user=
installed_tmp=
test_user=
test_tmp=

ok()
{
	echo "ok - $1"
}

fail()
{
	failures=$((failures + 1))
	echo "not ok - $1" >&2
	exit 1
}

cleanup_players()
{
	[ -n "${pid_dir:-}" ] && [ -d "$pid_dir" ] || return 0
	for f in "$pid_dir"/*.pid; do
		[ -f "$f" ] || continue
		pid=$(cat "$f" 2>/dev/null || :)
		case $pid in
			''|*[!0-9]*) continue ;;
		esac
		kill "$pid" 2>/dev/null || :
	done
	sleep 0.2
	for f in "$pid_dir"/*.pid; do
		[ -f "$f" ] || continue
		pid=$(cat "$f" 2>/dev/null || :)
		case $pid in
			''|*[!0-9]*) continue ;;
		esac
		kill -9 "$pid" 2>/dev/null || :
	done
}

on_exit()
{
	status=$?
	trap - EXIT HUP INT TERM
	if [ "$status" -ne 0 ] && [ -n "${base:-}" ] &&
		[ -d "$logs" ]; then
		echo "test-profile-coexistence: status=$status phase=$phase failures=$failures" >&2
		for log in "$logs"/*.log; do
			[ -f "$log" ] || continue
			echo "--- $log" >&2
			tail -n 30 "$log" >&2 || :
		done
	fi
	cleanup_players
	if [ -n "${base:-}" ]; then
		rm -rf "$base" 2>/dev/null || :
	fi
	exit "$status"
}

trap on_exit EXIT
trap 'exit 129' HUP
trap 'exit 130' INT
trap 'exit 143' TERM

source_root=$(cd "${1:?usage: test-profile-coexistence.sh <source_root> <build_root> <client>}" && pwd -P)
build_root=$(cd "${2:?missing build root}" && pwd -P)
client=$(cd "$(dirname "${3:?missing profile client}")" && pwd -P)/$(basename "$3")
xmms_bin=$build_root/xmms/xmms-classic
lib_dir=$build_root/libxmms

[ -x "$xmms_bin" ] || fail "missing built player $xmms_bin"
[ -x "$client" ] || fail "missing profile client $client"
if ! command -v git >/dev/null 2>&1; then
	echo "SKIP: git is not available" >&2
	exit 77
fi
if [ -z "${DISPLAY:-}" ]; then
	fail "DISPLAY is not set; run through the test runner with --xvfb"
fi

runner_home=$HOME
runner_tmpdir=$TMPDIR
base=$(mktemp -d "${TMPDIR%/}/p.XXXXXX") || fail "cannot create scenario directory"
pid_dir=$base/pids
logs=$base/logs
fixtures=$base/f
xdg_data=$base/d
xdg_cache=$base/h
fakebin=$base/bin
mkdir -p "$pid_dir" "$logs" "$fixtures" "$xdg_data" "$xdg_cache" "$fakebin" \
	"$base/r/i" "$base/r/a" "$base/r/b" "$base/r/m" "$base/r/t" \
	"$base/ha" "$base/hb" "$base/hm" "$base/sentinel/home/.xmms" \
	"$base/sentinel/tmp"

sentinel_snapshot()
{
	(
		cd "$base/sentinel"
		find . -print | LC_ALL=C sort
		find . -type f -exec cksum {} + | LC_ALL=C sort
	)
}
printf 'sentinel config\n' > "$base/sentinel/home/.xmms/config"
printf 'sentinel playlist\n' > "$base/sentinel/home/.xmms/xmms.m3u"
printf 'sentinel socket\n' > "$base/sentinel/tmp/xmms_$(id -un).0"
sentinel_before=$(sentinel_snapshot)

alsa=$base/alsa-null.conf
cat > "$alsa" <<'EOF'
pcm.!default {
	type null
}
ctl.!default {
	type null
}
EOF

make_wav()
{
	{
		printf '\122\111\106\106\244\070\001\000\127\101\126\105\146\155\164\040\020\000\000\000\001\000\001\000\100\037\000\000\100\037\000\000\001\000\010\000\144\141\164\141\200\070\001\000'
		dd if=/dev/zero bs=80000 count=1 2>/dev/null
	} > "$1"
}
make_wav "$fixtures/seed.wav"
for p in installed wt_a wt_b mcp test; do
	make_wav "$fixtures/changed-$p.wav"
done

cat > "$fakebin/meson" <<'EOF'
#!/bin/sh
exit 0
EOF
cat > "$fakebin/ninja" <<'EOF'
#!/bin/sh
printf '1.13.2\n'
EOF
chmod +x "$fakebin/meson" "$fakebin/ninja"

repo=$base/repo
mkdir -p "$repo"
git init -q -b main "$repo"
cp "$source_root/Justfile" "$repo/Justfile"
ln -s "$source_root/tools" "$repo/tools"
git -C "$repo" add Justfile tools
git -C "$repo" -c user.name=Test -c user.email=test@example.com \
	commit -q -m initial
wt_a=$base/a
wt_b=$base/b
git -C "$repo" worktree add -q -b profile-a "$wt_a"
git -C "$repo" worktree add -q -b profile-b "$wt_b"
for wt in "$wt_a" "$wt_b"; do
	mkdir -p "$wt/build/debug/xmms"
	cp "$xmms_bin" "$wt/build/debug/xmms/xmms-classic"
	chmod +x "$wt/build/debug/xmms/xmms-classic"
	printf '/* #undef HAVE_GTK_MCP */\n' > "$wt/build/debug/config.h"
	: > "$wt/build/debug/build.ninja"
done

install_stage=$base/install/bin
mkdir -p "$install_stage"
cp "$xmms_bin" "$install_stage/xmms-classic"
chmod +x "$install_stage/xmms-classic"
stage_bin=$install_stage/xmms-classic
installed_home=$base/i/home
installed_user=$installed_home/.xmms
installed_tmp=$base/i/t
mkdir -p "$installed_user" "$installed_tmp"
test_user=$runner_home/.xmms
test_tmp=$runner_tmpdir
mkdir -p "$test_user"

write_config()
{
	mkdir -p "$1"
	cat > "$1/config" <<'EOF'
[xmms]
allow_multiple_instances=TRUE
save_window_positions=FALSE
player_visible=TRUE
playlist_visible=FALSE
equalizer_visible=FALSE
skin_autoscale=FALSE
snap_windows=FALSE
snap_distance=10
get_info_on_demand=FALSE
no_playlist_advance=TRUE
repeat=TRUE
[coverviewerxp]
coverviewerxp_default_applied=TRUE
EOF
}
write_playlist()
{
	mkdir -p "$1"
	printf '%s\n' "$fixtures/seed.wav" > "$1/xmms.m3u"
}

write_config "$installed_user"
write_playlist "$installed_user"
write_config "$test_user"
write_playlist "$test_user"

profile_out=$(cd "$wt_a" && XDG_DATA_HOME="$xdg_data" \
	XDG_CACHE_HOME="$xdg_cache" HOME="$runner_home" \
	sh tools/worktree-profile.sh ensure)
eval "$profile_out"
wt_a_id=$id
wt_a_user=$user_dir
wt_a_tmp=$tmp_dir
profile_out=$(cd "$wt_b" && XDG_DATA_HOME="$xdg_data" \
	XDG_CACHE_HOME="$xdg_cache" HOME="$runner_home" \
	sh tools/worktree-profile.sh ensure)
eval "$profile_out"
wt_b_id=$id
wt_b_user=$user_dir
wt_b_tmp=$tmp_dir
profile_out=$(cd "$wt_a" && XDG_DATA_HOME="$xdg_data" \
	XDG_CACHE_HOME="$xdg_cache" HOME="$runner_home" \
	sh tools/worktree-profile.sh mcp-ensure)
eval "$profile_out"
mcp_user=$user_dir
mcp_tmp=$tmp_dir
mcp_profile_dir=$mcp_dir
[ -n "$wt_a_id" ] && [ "$wt_a_id" != "$wt_b_id" ] ||
	fail "disposable worktrees received the same profile ID"
write_config "$wt_a_user"
write_playlist "$wt_a_user"
write_config "$wt_b_user"
write_playlist "$wt_b_user"
write_config "$mcp_user"
write_playlist "$mcp_user"

mcp_bin=$xmms_bin
mcp_ld=$lib_dir
mcp_prefix=
mcp_enabled=0
if [ -n "${XMMS_GTK_MCP_PREFIX:-}" ] &&
	[ -f "$XMMS_GTK_MCP_PREFIX/include/gtk-mcp-agent.h" ] &&
	[ -e "$XMMS_GTK_MCP_PREFIX/lib/libgtk_mcp_agent_capi.so" ]; then
	mcp_prefix=$XMMS_GTK_MCP_PREFIX
elif command -v pkg-config >/dev/null 2>&1 &&
	pkg-config --exists 'gtk-mcp-agent >= 0.3.1' 2>/dev/null; then
	_p=$(pkg-config --variable=prefix gtk-mcp-agent 2>/dev/null || :)
	_l=$(pkg-config --variable=libdir gtk-mcp-agent 2>/dev/null || :)
	if [ -n "$_p" ] && [ -f "$_p/include/gtk-mcp-agent.h" ] &&
		[ -e "$_l/libgtk_mcp_agent_capi.so" ]; then
		mcp_prefix=$_p
	fi
fi
mcp_build=$(dirname "$build_root")/mcp
if [ -n "$mcp_prefix" ] && [ -x "$mcp_build/xmms/xmms-classic" ] &&
	grep -q '^#define HAVE_GTK_MCP 1' "$mcp_build/config.h" 2>/dev/null; then
	mcp_bin=$mcp_build/xmms/xmms-classic
	mcp_ld=$mcp_prefix/lib:$lib_dir
	mcp_enabled=1
	mkdir -p "$wt_a/build/mcp/xmms"
	cp "$mcp_bin" "$wt_a/build/mcp/xmms/xmms-classic"
	chmod +x "$wt_a/build/mcp/xmms/xmms-classic"
	printf '#define HAVE_GTK_MCP 1\n' > "$wt_a/build/mcp/config.h"
	: > "$wt_a/build/mcp/build.ninja"
fi

profile_home()
{
	case $1 in
		installed) echo "$installed_home" ;;
		wt_a) echo "$base/ha" ;;
		wt_b) echo "$base/hb" ;;
		mcp) echo "$base/hm" ;;
		test) echo "$runner_home" ;;
	esac
}
profile_user()
{
	case $1 in
		installed) echo "$installed_user" ;;
		wt_a) echo "$wt_a_user" ;;
		wt_b) echo "$wt_b_user" ;;
		mcp) echo "$mcp_user" ;;
		test) echo "$test_user" ;;
	esac
}
profile_tmp()
{
	case $1 in
		installed) echo "$installed_tmp" ;;
		wt_a) echo "$wt_a_tmp" ;;
		wt_b) echo "$wt_b_tmp" ;;
		mcp) echo "$mcp_tmp" ;;
		test) echo "$test_tmp" ;;
	esac
}
profile_value()
{
	case $1 in
		installed) echo 11 ;;
		wt_a) echo 22 ;;
		wt_b) echo 33 ;;
		mcp) echo 44 ;;
		test) echo 55 ;;
	esac
}

profile_ctl()
{
	_p=$1
	shift
	env -u XMMS_SOCKET_ABSTRACT -u SNAP_INSTANCE_NAME \
		HOME="$(profile_home "$_p")" TMPDIR="$(profile_tmp "$_p")" \
		XMMS_USER_DIR="$(profile_user "$_p")" "$client" "$@"
}

launch_worktree()
{
	_name=$1
	_wt=$2
	_home=$3
	_runtime=$4
	(
		cd "$_wt" && exec env -u XMMS_USER_DIR -u XMMS_CONFIG \
			-u XMMS_SOCKET_ABSTRACT -u SNAP_INSTANCE_NAME \
			HOME="$_home" TMPDIR="$runner_tmpdir" \
			XDG_RUNTIME_DIR="$_runtime" \
			XDG_DATA_HOME="$xdg_data" XDG_CACHE_HOME="$xdg_cache" \
			PATH="$fakebin:$PATH" DISPLAY="$DISPLAY" \
			GDK_BACKEND=x11 GSK_RENDERER=cairo GTK_USE_PORTAL=0 \
			GDK_DEBUG=no-portals LIBGL_ALWAYS_SOFTWARE=1 \
			ALSA_CONFIG_PATH="$alsa" LD_LIBRARY_PATH="$lib_dir" \
			sh tools/dev-just.sh run
	) > "$logs/$_name.log" 2>&1 &
	printf '%s\n' "$!" > "$pid_dir/$_name.pid"
}

launch_installed()
{
	env -u XMMS_TEST_ISOLATION -u XMMS_USER_DIR -u XMMS_CONFIG \
		-u XMMS_SOCKET_ABSTRACT -u SNAP_INSTANCE_NAME \
		-u XDG_CONFIG_HOME -u XDG_DATA_HOME -u XDG_CACHE_HOME \
		-u XDG_STATE_HOME HOME="$installed_home" TMPDIR="$installed_tmp" \
		XDG_RUNTIME_DIR="$base/r/i" DISPLAY="$DISPLAY" \
		GDK_BACKEND=x11 GSK_RENDERER=cairo GTK_USE_PORTAL=0 \
		GDK_DEBUG=no-portals LIBGL_ALWAYS_SOFTWARE=1 \
		ALSA_CONFIG_PATH="$alsa" LD_LIBRARY_PATH="$lib_dir" \
		"$stage_bin" > "$logs/installed.log" 2>&1 &
	printf '%s\n' "$!" > "$pid_dir/installed.pid"
}

launch_mcp()
{
	if [ "$mcp_enabled" -eq 1 ]; then
		(
			cd "$wt_a" && exec env -u XMMS_USER_DIR -u XMMS_CONFIG \
				-u XMMS_SOCKET_ABSTRACT -u SNAP_INSTANCE_NAME \
				HOME="$base/hm" TMPDIR="$runner_tmpdir" \
				XDG_RUNTIME_DIR="$base/r/m" \
				XDG_DATA_HOME="$xdg_data" \
				XDG_CACHE_HOME="$xdg_cache" \
				PATH="$fakebin:$PATH" \
				XMMS_GTK_MCP_PREFIX="$mcp_prefix" \
				DISPLAY="$DISPLAY" GDK_BACKEND=x11 \
				GSK_RENDERER=cairo GTK_USE_PORTAL=0 \
				GDK_DEBUG=no-portals LIBGL_ALWAYS_SOFTWARE=1 \
				ALSA_CONFIG_PATH="$alsa" \
				LD_LIBRARY_PATH="$lib_dir" \
				sh tools/dev-just.sh run-mcp
		) > "$logs/mcp.log" 2>&1 &
	else
		env -u XMMS_TEST_ISOLATION -u XMMS_USER_DIR -u XMMS_CONFIG \
			-u XMMS_SOCKET_ABSTRACT -u SNAP_INSTANCE_NAME \
			-u XDG_CONFIG_HOME -u XDG_DATA_HOME -u XDG_CACHE_HOME \
			-u XDG_STATE_HOME HOME="$base/hm" TMPDIR="$mcp_tmp" \
			XMMS_USER_DIR="$mcp_user" \
			XDG_RUNTIME_DIR="$base/r/m" DISPLAY="$DISPLAY" \
			GDK_BACKEND=x11 GSK_RENDERER=cairo GTK_USE_PORTAL=0 \
			GDK_DEBUG=no-portals LIBGL_ALWAYS_SOFTWARE=1 \
			ALSA_CONFIG_PATH="$alsa" LD_LIBRARY_PATH="$mcp_ld" \
			"$mcp_bin" > "$logs/mcp.log" 2>&1 &
	fi
	printf '%s\n' "$!" > "$pid_dir/mcp.pid"
}

launch_test_profile()
{
	env -u XMMS_USER_DIR -u XMMS_CONFIG -u XMMS_SOCKET_ABSTRACT \
		-u SNAP_INSTANCE_NAME HOME="$runner_home" \
		TMPDIR="$runner_tmpdir" XDG_RUNTIME_DIR="$base/r/t" \
		XMMS_TEST_ISOLATION=1 DISPLAY="$DISPLAY" GDK_BACKEND=x11 \
		GSK_RENDERER=cairo GTK_USE_PORTAL=0 GDK_DEBUG=no-portals \
		LIBGL_ALWAYS_SOFTWARE=1 ALSA_CONFIG_PATH="$alsa" \
		LD_LIBRARY_PATH="$lib_dir" "$xmms_bin" \
		> "$logs/test.log" 2>&1 &
	printf '%s\n' "$!" > "$pid_dir/test.pid"
}

wait_running()
{
	_p=$1
	_n=0
	while ! profile_ctl "$_p" is-running; do
		if [ -f "$pid_dir/$_p.pid" ]; then
			_pid=$(cat "$pid_dir/$_p.pid" 2>/dev/null || :)
			if [ -n "$_pid" ] && ! kill -0 "$_pid" 2>/dev/null; then
				fail "$_p exited before becoming ready"
			fi
		fi
		_n=$((_n + 1))
		[ "$_n" -lt 400 ] || fail "$_p did not become ready"
		sleep 0.1
	done
}

wait_not_running()
{
	_p=$1
	_n=0
	while profile_ctl "$_p" is-running; do
		_n=$((_n + 1))
		[ "$_n" -lt 200 ] || fail "$_p did not stop"
		sleep 0.1
	done
}

wait_playing()
{
	_p=$1
	_n=0
	while ! profile_ctl "$_p" is-playing; do
		_n=$((_n + 1))
		[ "$_n" -lt 200 ] || fail "$_p did not start playing"
		sleep 0.1
	done
}

wait_not_playing()
{
	_p=$1
	_n=0
	while profile_ctl "$_p" is-playing; do
		_n=$((_n + 1))
		[ "$_n" -lt 200 ] || fail "$_p did not stop playing"
		sleep 0.1
	done
}

wait_config_value()
{
	_p=$1
	_want=$2
	_n=0
	while :; do
		_got=$(profile_ctl "$_p" config-get xmms snap_distance 2>/dev/null || :)
		[ "$_got" = "$_want" ] && return 0
		_n=$((_n + 1))
		[ "$_n" -lt 200 ] || fail "$_p preference became '$_got', expected '$_want'"
		sleep 0.1
	done
}

wait_file_contains()
{
	_file=$1
	_text=$2
	_n=0
	while ! grep -Fq -- "$_text" "$_file" 2>/dev/null; do
		_n=$((_n + 1))
		[ "$_n" -lt 200 ] || fail "$_file did not contain '$_text'"
		sleep 0.1
	done
}

quit_player()
{
	_p=$1
	profile_ctl "$_p" quit || fail "quit command failed for $_p"
	wait_not_running "$_p"
	_pid=$(cat "$pid_dir/$_p.pid")
	_rc=0
	wait "$_pid" 2>/dev/null || _rc=$?
	[ "$_rc" -eq 0 ] || fail "$_p exited with status $_rc"
	rm -f "$pid_dir/$_p.pid"
}

phase=launch
launch_installed
launch_worktree wt_a "$wt_a" "$base/ha" "$base/r/a"
launch_worktree wt_b "$wt_b" "$base/hb" "$base/r/b"
launch_mcp
launch_test_profile
for p in installed wt_a wt_b mcp test; do
	wait_running "$p"
done
for p in installed wt_a wt_b mcp test; do
	_pid=$(cat "$pid_dir/$p.pid")
	kill -0 "$_pid" 2>/dev/null || fail "$p player is not alive"
done
check_exe()
{
	_p=$1
	_want=$2
	_pid=$(cat "$pid_dir/$_p.pid")
	_got=$(readlink -f "/proc/$_pid/exe" 2>/dev/null || :)
	_want=$(readlink -f "$_want" 2>/dev/null || :)
	[ -n "$_got" ] && [ "$_got" = "$_want" ] ||
		fail "$_p launched $_got instead of $_want"
}
check_exe installed "$stage_bin"
check_exe wt_a "$wt_a/build/debug/xmms/xmms-classic"
check_exe wt_b "$wt_b/build/debug/xmms/xmms-classic"
if [ "$mcp_enabled" -eq 1 ]; then
	check_exe mcp "$wt_a/build/mcp/xmms/xmms-classic"
	_mcp_pid=$(cat "$pid_dir/mcp.pid")
	grep -q 'libgtk_mcp_agent_capi' "/proc/$_mcp_pid/maps" ||
		fail "MCP-enabled player did not load the gtk-mcp agent library"
	ok "MCP-enabled inspection player launched with the isolated profile"
else
	echo "ok - MCP-enabled binary check (skipped: build/mcp or gtk-mcp unavailable)"
fi
check_exe test "$xmms_bin"
for p in installed wt_a wt_b mcp test; do
	_sock="$(profile_tmp "$p")/xmms_$(id -un).0"
	[ -S "$_sock" ] || fail "missing private control socket for $p: $_sock"
done
ok "five profiles ran concurrently on the private display with silent audio"

phase=isolation
for p in installed wt_a wt_b mcp test; do
	profile_ctl "$p" config-set xmms snap_distance "$(profile_value "$p")" ||
		fail "preference change failed for $p"
	profile_ctl "$p" playlist-set "$fixtures/changed-$p.wav" ||
		fail "playlist change failed for $p"
done
for p in installed wt_a wt_b mcp test; do
	wait_config_value "$p" "$(profile_value "$p")"
	_len=$(profile_ctl "$p" playlist-length)
	[ "$_len" = 1 ] || fail "$p playlist length is $_len after change"
	_file=$(profile_ctl "$p" playlist-file 0)
	[ "$_file" = "$fixtures/changed-$p.wav" ] ||
		fail "$p playlist file is '$_file'"
done
[ "$installed_tmp" != "$wt_a_tmp" ] && [ "$wt_a_tmp" != "$wt_b_tmp" ] &&
	[ "$wt_b_tmp" != "$mcp_tmp" ] && [ "$mcp_tmp" != "$test_tmp" ] ||
	fail "profiles shared a control socket directory"
_installed_file=$(profile_ctl installed playlist-file 0)
_wt_a_file=$(profile_ctl wt_a playlist-file 0)
[ "$_installed_file" != "$_wt_a_file" ] ||
	fail "distinct profiles reported the same playlist file"
_installed_pref=$(profile_ctl installed config-get xmms snap_distance)
_wt_a_pref=$(profile_ctl wt_a config-get xmms snap_distance)
[ "$_installed_pref" != "$_wt_a_pref" ] ||
	fail "distinct profiles reported the same preference"
ok "per-profile preferences and playlists changed independently"

phase=socket-isolation
_cross=$(env -u XMMS_SOCKET_ABSTRACT -u SNAP_INSTANCE_NAME \
	HOME="$installed_home" TMPDIR="$wt_a_tmp" \
	XMMS_USER_DIR="$installed_user" "$client" config-get xmms snap_distance)
[ "$_cross" = "$(profile_value wt_a)" ] ||
	fail "socket routing did not follow TMPDIR independently of XMMS_USER_DIR (got '$_cross')"
_cross=$(env -u XMMS_SOCKET_ABSTRACT -u SNAP_INSTANCE_NAME \
	HOME="$wt_b" TMPDIR="$installed_tmp" XMMS_USER_DIR="$wt_b_user" \
	"$client" config-get xmms snap_distance)
[ "$_cross" = "$(profile_value installed)" ] ||
	fail "installed settings directory changed control-socket routing (got '$_cross')"
_wrong_tmp=$base/wrong-tmp
mkdir -p "$_wrong_tmp"
if env -u XMMS_SOCKET_ABSTRACT -u SNAP_INSTANCE_NAME \
	HOME="$HOME" TMPDIR="$_wrong_tmp" XMMS_USER_DIR="$installed_user" \
	"$client" is-running; then
	fail "a control client with an unrelated TMPDIR reached a player"
fi
for p in installed wt_b; do
	profile_ctl "$p" play || fail "play command failed for $p"
	wait_playing "$p"
	for other in installed wt_a wt_b mcp test; do
		[ "$other" = "$p" ] && continue
		if profile_ctl "$other" is-playing; then
			fail "play command for $p affected $other"
		fi
	done
	profile_ctl "$p" stop || fail "stop command failed for $p"
	wait_not_playing "$p"
done
ok "control commands reached only their intended socket and settings remained isolated"

phase=restart
quit_player wt_a
wait_file_contains "$wt_a_user/config" "snap_distance=$(profile_value wt_a)"
wait_file_contains "$wt_a_user/xmms.m3u" "changed-wt_a.wav"
for p in installed wt_b mcp test; do
	profile_ctl "$p" is-running || fail "$p stopped during wt_a restart"
	_got=$(profile_ctl "$p" config-get xmms snap_distance)
	[ "$_got" = "$(profile_value "$p")" ] ||
		fail "$p preference changed during wt_a restart"
done
launch_worktree wt_a "$wt_a" "$base/ha" "$base/r/a"
wait_running wt_a
wait_config_value wt_a "$(profile_value wt_a)"
_len=$(profile_ctl wt_a playlist-length)
_file=$(profile_ctl wt_a playlist-file 0)
[ "$_len" = 1 ] && [ "$_file" = "$fixtures/changed-wt_a.wav" ] ||
	fail "wt_a did not retain its playlist after restart"
for p in installed wt_b mcp test; do
	profile_ctl "$p" is-running || fail "$p stopped during wt_a relaunch"
done
ok "restart retained profile state while other players stayed active"

phase=mcp-reset
rc=0
out=$(cd "$wt_a" && env HOME="$base/ha" TMPDIR="$runner_tmpdir" \
	XDG_DATA_HOME="$xdg_data" XDG_CACHE_HOME="$xdg_cache" \
	sh tools/dev-just.sh reset-mcp 2>&1) || rc=$?
if [ "$rc" -eq 0 ]; then
	fail "MCP reset succeeded while the inspection player was active"
fi
printf '%s\n' "$out" | grep -q 'active' ||
	fail "active MCP reset refusal lacked an active diagnostic"
wait_config_value mcp "$(profile_value mcp)"
_len=$(profile_ctl mcp playlist-length)
_file=$(profile_ctl mcp playlist-file 0)
[ "$_len" = 1 ] && [ "$_file" = "$fixtures/changed-mcp.wav" ] ||
	fail "active MCP reset refusal changed the MCP playlist"
for p in installed wt_a wt_b test; do
	profile_ctl "$p" is-running || fail "$p stopped during refused MCP reset"
done
quit_player mcp
rc=0
out=$(cd "$wt_a" && env HOME="$base/ha" TMPDIR="$runner_tmpdir" \
	XDG_DATA_HOME="$xdg_data" XDG_CACHE_HOME="$xdg_cache" \
	sh tools/dev-just.sh reset-mcp 2>&1) || rc=$?
[ "$rc" -eq 0 ] || fail "MCP reset failed while other players were active"
printf '%s\n' "$out" | grep -q 'reset' || fail "MCP reset printed no confirmation"
[ ! -e "$mcp_user/config" ] && [ ! -e "$mcp_user/xmms.m3u" ] ||
	fail "MCP reset left old settings or playlist behind"
for p in installed wt_a wt_b test; do
	profile_ctl "$p" is-running || fail "$p stopped during MCP reset"
done
launch_mcp
wait_running mcp
_len=$(profile_ctl mcp playlist-length)
[ "$_len" = 0 ] || fail "fresh MCP profile loaded $_len old playlist entries"
_fresh=$(profile_ctl mcp config-get xmms snap_distance 2>/dev/null || echo __absent__)
[ "$_fresh" != "$(profile_value mcp)" ] ||
	fail "fresh MCP profile retained the old preference"
for p in installed wt_a wt_b test; do
	_got=$(profile_ctl "$p" config-get xmms snap_distance)
	[ "$_got" = "$(profile_value "$p")" ] ||
		fail "$p preference changed during MCP reset"
done
ok "active MCP reset was refused and reset produced fresh state only for MCP"

phase=isolation-failure
: > "$base/broken-data"
rc=0
out=$(cd "$wt_b" && env -u XMMS_USER_DIR -u XMMS_CONFIG \
	-u XMMS_SOCKET_ABSTRACT -u SNAP_INSTANCE_NAME \
	HOME="$base/sentinel/home" TMPDIR="$installed_tmp" \
	XDG_RUNTIME_DIR="$base/r/i" XDG_DATA_HOME="$base/broken-data" \
	XDG_CACHE_HOME="$xdg_cache" PATH="$fakebin:$PATH" \
	DISPLAY="$DISPLAY" GDK_BACKEND=x11 GSK_RENDERER=cairo \
	GTK_USE_PORTAL=0 GDK_DEBUG=no-portals LIBGL_ALWAYS_SOFTWARE=1 \
	ALSA_CONFIG_PATH="$alsa" LD_LIBRARY_PATH="$lib_dir" \
	sh tools/dev-just.sh run --quit 2>&1) || rc=$?
[ "$rc" -ne 0 ] || fail "broken profile root did not stop the wrapper launch"
printf '%s\n' "$out" | grep -q 'cannot create profile directories\|cannot establish' ||
	fail "broken profile launch lacked an isolation diagnostic"
if ! profile_ctl installed is-running; then
	fail "failed isolation launch reached the active installed player"
fi
[ "$(profile_ctl installed config-get xmms snap_distance)" = "$(profile_value installed)" ] ||
	fail "failed isolation launch changed the active installed player"
[ "$sentinel_before" = "$(sentinel_snapshot)" ] ||
	fail "failed isolation launch modified the sentinel profile"
ok "isolation failure stopped safely while another player stayed active"

phase=cleanup
for p in installed wt_b mcp test wt_a; do
	quit_player "$p"
done
for p in installed wt_a wt_b mcp test; do
	if profile_ctl "$p" is-running; then
		fail "$p still responds after quit"
	fi
done
for p in installed wt_a wt_b test; do
	_dir=$(profile_user "$p")
	wait_file_contains "$_dir/config" "snap_distance=$(profile_value "$p")"
	wait_file_contains "$_dir/xmms.m3u" "changed-$p.wav"
	for other in installed wt_a wt_b mcp test; do
		[ "$other" = "$p" ] && continue
		if grep -Fq -- "snap_distance=$(profile_value "$other")" \
			"$_dir/config" 2>/dev/null; then
			fail "$p config contained $other preference"
		fi
		if [ "$other" != mcp ] &&
			grep -Fq -- "changed-$other.wav" "$_dir/xmms.m3u" \
				2>/dev/null; then
			fail "$p playlist contained $other entry"
		fi
	done
done
if grep -Fq -- "snap_distance=$(profile_value mcp)" \
	"$mcp_user/config" 2>/dev/null; then
	fail "reset MCP profile regained its old preference"
fi
if [ -f "$mcp_user/xmms.m3u" ] &&
	grep -Fq -- 'changed-mcp.wav' "$mcp_user/xmms.m3u" 2>/dev/null; then
	fail "reset MCP profile regained its old playlist"
fi
[ "$sentinel_before" = "$(sentinel_snapshot)" ] ||
	fail "sentinel profile changed during the scenario"
for pair in "wt_a:$wt_a_id" "wt_b:$wt_b_id"; do
	_p=${pair%%:*}
	_id=${pair#*:}
	case $_p in
		wt_a) _wt=$wt_a ;;
		wt_b) _wt=$wt_b ;;
	esac
	(cd "$_wt" && XDG_DATA_HOME="$xdg_data" XDG_CACHE_HOME="$xdg_cache" \
		HOME="$runner_home" \
		sh tools/worktree-profile.sh delete "$_id") ||
		fail "could not delete $_p profile"
	[ ! -e "$xdg_data/xmms-classic/worktree-profiles/$_id" ] ||
		fail "$_p profile directory was not removed"
	[ ! -e "$xdg_cache/xmms-classic/worktree-profiles/$_id" ] ||
		fail "$_p profile cache was not removed"
done
[ -n "$mcp_profile_dir" ] && [ ! -e "$mcp_profile_dir" ] ||
	fail "MCP profile directory remained after worktree profile deletion"
ok "state, sentinel profile and disposable profiles were cleaned up"

echo "test-profile-coexistence: all checks passed"
