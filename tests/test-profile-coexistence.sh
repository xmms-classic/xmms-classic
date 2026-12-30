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
mcp_b_user=
mcp_b_tmp=
mcp_b_profile_dir=
installed_home=
installed_user=
installed_tmp=
test_user=
test_tmp=
direct_home=
direct_user=
direct_tmp=
direct_data=
direct_cache=
direct_inherited_tmp=
temp_build_link=
temp_build_dir=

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
	if [ -n "${temp_build_link:-}" ]; then
		rm -f "$temp_build_link" 2>/dev/null || :
	fi
	if [ -n "${temp_build_dir:-}" ]; then
		rmdir "$temp_build_dir" 2>/dev/null || :
	fi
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
	"$base/r/i" "$base/r/a" "$base/r/b" "$base/r/m" "$base/r/m2" \
	"$base/r/t" "$base/r/d" \
	"$base/ha" "$base/hb" "$base/hm" "$base/hm2" \
	"$base/sentinel/home/.xmms" "$base/sentinel/tmp"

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
for p in installed wt_a wt_b mcp mcp_b test direct; do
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
wt_a="$base/wt a"
wt_b="$base/wt b"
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
profile_out=$(cd "$wt_b" && XDG_DATA_HOME="$xdg_data" \
	XDG_CACHE_HOME="$xdg_cache" HOME="$runner_home" \
	sh tools/worktree-profile.sh mcp-ensure)
eval "$profile_out"
mcp_b_user=$user_dir
mcp_b_tmp=$tmp_dir
mcp_b_profile_dir=$mcp_dir
[ -n "$wt_a_id" ] && [ "$wt_a_id" != "$wt_b_id" ] &&
	[ -n "$mcp_user" ] && [ -n "$mcp_b_user" ] &&
	[ "$mcp_user" != "$mcp_b_user" ] &&
	[ "$mcp_tmp" != "$mcp_b_tmp" ] &&
	[ "$mcp_profile_dir" != "$mcp_b_profile_dir" ] ||
	fail "disposable worktrees received the same profile ID or MCP paths"
write_config "$wt_a_user"
write_playlist "$wt_a_user"
write_config "$wt_b_user"
write_playlist "$wt_b_user"
write_config "$mcp_user"
write_playlist "$mcp_user"
write_config "$mcp_b_user"
write_playlist "$mcp_b_user"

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
	for wt in "$wt_a" "$wt_b"; do
		mkdir -p "$wt/build/mcp/xmms"
		cp "$mcp_bin" "$wt/build/mcp/xmms/xmms-classic"
		chmod +x "$wt/build/mcp/xmms/xmms-classic"
		printf '#define HAVE_GTK_MCP 1\n' > "$wt/build/mcp/config.h"
		: > "$wt/build/mcp/build.ninja"
	done
fi

profile_home()
{
	case $1 in
		installed) echo "$installed_home" ;;
		wt_a) echo "$base/ha" ;;
		wt_b) echo "$base/hb" ;;
		mcp) echo "$base/hm" ;;
		mcp_b) echo "$base/hm2" ;;
		test) echo "$runner_home" ;;
		direct) echo "$direct_home" ;;
	esac
}
profile_user()
{
	case $1 in
		installed) echo "$installed_user" ;;
		wt_a) echo "$wt_a_user" ;;
		wt_b) echo "$wt_b_user" ;;
		mcp) echo "$mcp_user" ;;
		mcp_b) echo "$mcp_b_user" ;;
		test) echo "$test_user" ;;
		direct) echo "$direct_user" ;;
	esac
}
profile_tmp()
{
	case $1 in
		installed) echo "$installed_tmp" ;;
		wt_a) echo "$wt_a_tmp" ;;
		wt_b) echo "$wt_b_tmp" ;;
		mcp) echo "$mcp_tmp" ;;
		mcp_b) echo "$mcp_b_tmp" ;;
		test) echo "$test_tmp" ;;
		direct) echo "$direct_tmp" ;;
	esac
}
profile_value()
{
	case $1 in
		installed) echo 11 ;;
		wt_a) echo 22 ;;
		wt_b) echo 33 ;;
		mcp) echo 44 ;;
		mcp_b) echo 46 ;;
		test) echo 55 ;;
		direct) echo 66 ;;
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
	_name=$1
	_wt=$2
	_user=$3
	_tmp=$4
	_home=$5
	_runtime=$6
	if [ "$mcp_enabled" -eq 1 ]; then
		(
			cd "$_wt" && exec env -u XMMS_USER_DIR -u XMMS_CONFIG \
				-u XMMS_SOCKET_ABSTRACT -u SNAP_INSTANCE_NAME \
				HOME="$_home" TMPDIR="$runner_tmpdir" \
				XDG_RUNTIME_DIR="$_runtime" \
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
		) > "$logs/$_name.log" 2>&1 &
	else
		env -u XMMS_TEST_ISOLATION -u XMMS_USER_DIR -u XMMS_CONFIG \
			-u XMMS_SOCKET_ABSTRACT -u SNAP_INSTANCE_NAME \
			-u XDG_CONFIG_HOME -u XDG_STATE_HOME \
			HOME="$_home" TMPDIR="$_tmp" \
			XDG_DATA_HOME="$xdg_data" XDG_CACHE_HOME="$xdg_cache" \
			XMMS_USER_DIR="$_user" \
			XDG_RUNTIME_DIR="$_runtime" DISPLAY="$DISPLAY" \
			GDK_BACKEND=x11 GSK_RENDERER=cairo GTK_USE_PORTAL=0 \
			GDK_DEBUG=no-portals LIBGL_ALWAYS_SOFTWARE=1 \
			ALSA_CONFIG_PATH="$alsa" LD_LIBRARY_PATH="$mcp_ld" \
			"$mcp_bin" > "$logs/$_name.log" 2>&1 &
	fi
	printf '%s\n' "$!" > "$pid_dir/$_name.pid"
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
launch_mcp mcp "$wt_a" "$mcp_user" "$mcp_tmp" "$base/hm" "$base/r/m"
launch_mcp mcp_b "$wt_b" "$mcp_b_user" "$mcp_b_tmp" "$base/hm2" "$base/r/m2"
launch_test_profile
for p in installed wt_a wt_b mcp mcp_b test; do
	wait_running "$p"
done
for p in installed wt_a wt_b mcp mcp_b test; do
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
	check_exe mcp_b "$wt_b/build/mcp/xmms/xmms-classic"
	for _mcp_p in mcp mcp_b; do
		_mcp_pid=$(cat "$pid_dir/$_mcp_p.pid")
		grep -q 'libgtk_mcp_agent_capi' "/proc/$_mcp_pid/maps" ||
			fail "MCP-enabled player $_mcp_p did not load the gtk-mcp agent library"
	done
	ok "MCP-enabled inspection players launched with their isolated profiles"
else
	echo "ok - MCP-enabled binary check (skipped: build/mcp or gtk-mcp unavailable)"
fi
check_exe test "$xmms_bin"
for p in installed wt_a wt_b mcp mcp_b test; do
	_sock="$(profile_tmp "$p")/xmms_$(id -un).0"
	[ -S "$_sock" ] || fail "missing private control socket for $p: $_sock"
done
ok "six profiles ran concurrently on the private display with silent audio"

phase=isolation
for p in installed wt_a wt_b mcp mcp_b test; do
	profile_ctl "$p" config-set xmms snap_distance "$(profile_value "$p")" ||
		fail "preference change failed for $p"
	profile_ctl "$p" playlist-set "$fixtures/changed-$p.wav" ||
		fail "playlist change failed for $p"
done
for p in installed wt_a wt_b mcp mcp_b test; do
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
	for other in installed wt_a wt_b mcp mcp_b test; do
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
for p in installed wt_b mcp mcp_b test; do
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
for p in installed wt_b mcp mcp_b test; do
	profile_ctl "$p" is-running || fail "$p stopped during wt_a relaunch"
done
for _m in mcp mcp_b; do
	case $_m in
		mcp) _wt=$wt_a; _home=$base/hm; _rt=$base/r/m ;;
		mcp_b) _wt=$wt_b; _home=$base/hm2; _rt=$base/r/m2 ;;
	esac
	_user=$(profile_user "$_m")
	quit_player "$_m"
	wait_file_contains "$_user/config" "snap_distance=$(profile_value $_m)"
	wait_file_contains "$_user/xmms.m3u" "changed-$_m.wav"
	for p in installed wt_a wt_b mcp mcp_b test; do
		[ "$p" = "$_m" ] && continue
		profile_ctl "$p" is-running || fail "$p stopped during $_m restart"
		_got=$(profile_ctl "$p" config-get xmms snap_distance)
		[ "$_got" = "$(profile_value "$p")" ] ||
			fail "$p preference changed during $_m restart"
	done
	launch_mcp "$_m" "$_wt" "$_user" "$(profile_tmp "$_m")" "$_home" "$_rt"
	wait_running "$_m"
	wait_config_value "$_m" "$(profile_value "$_m")"
	_len=$(profile_ctl "$_m" playlist-length)
	_file=$(profile_ctl "$_m" playlist-file 0)
	[ "$_len" = 1 ] && [ "$_file" = "$fixtures/changed-$_m.wav" ] ||
		fail "$_m did not retain its playlist after restart"
done
for p in installed wt_a wt_b test; do
	profile_ctl "$p" is-running || fail "$p stopped during MCP relaunch"
done
ok "restart retained profile state while other players stayed active"

phase=mcp-reset
for _m in mcp mcp_b; do
	case $_m in
		mcp) _wt=$wt_a; _home=$base/ha ;;
		mcp_b) _wt=$wt_b; _home=$base/hb ;;
	esac
	rc=0
	out=$(cd "$_wt" && env HOME="$_home" TMPDIR="$runner_tmpdir" \
		XDG_DATA_HOME="$xdg_data" XDG_CACHE_HOME="$xdg_cache" \
		sh tools/dev-just.sh reset-mcp 2>&1) || rc=$?
	if [ "$rc" -eq 0 ]; then
		fail "MCP reset succeeded while $_m inspection player was active"
	fi
	printf '%s\n' "$out" | grep -q 'active' ||
		fail "active $_m reset refusal lacked an active diagnostic"
	wait_config_value "$_m" "$(profile_value "$_m")"
	_len=$(profile_ctl "$_m" playlist-length)
	_file=$(profile_ctl "$_m" playlist-file 0)
	[ "$_len" = 1 ] && [ "$_file" = "$fixtures/changed-$_m.wav" ] ||
		fail "active $_m reset refusal changed the MCP playlist"
done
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
for p in installed wt_a wt_b mcp_b test; do
	profile_ctl "$p" is-running || fail "$p stopped during MCP reset"
done
wait_config_value mcp_b "$(profile_value mcp_b)"
_len=$(profile_ctl mcp_b playlist-length)
_file=$(profile_ctl mcp_b playlist-file 0)
[ "$_len" = 1 ] && [ "$_file" = "$fixtures/changed-mcp_b.wav" ] ||
	fail "other worktree MCP profile changed during wt_a reset"
launch_mcp mcp "$wt_a" "$mcp_user" "$mcp_tmp" "$base/hm" "$base/r/m"
wait_running mcp
_len=$(profile_ctl mcp playlist-length)
[ "$_len" = 0 ] || fail "fresh MCP profile loaded $_len old playlist entries"
_fresh=$(profile_ctl mcp config-get xmms snap_distance 2>/dev/null || echo __absent__)
[ "$_fresh" != "$(profile_value mcp)" ] ||
	fail "fresh MCP profile retained the old preference"
for p in installed wt_a wt_b mcp_b test; do
	_got=$(profile_ctl "$p" config-get xmms snap_distance)
	[ "$_got" = "$(profile_value "$p")" ] ||
		fail "$p preference changed during wt_a MCP reset"
done
quit_player mcp_b
rc=0
out=$(cd "$wt_b" && env HOME="$base/hb" TMPDIR="$runner_tmpdir" \
	XDG_DATA_HOME="$xdg_data" XDG_CACHE_HOME="$xdg_cache" \
	sh tools/dev-just.sh reset-mcp 2>&1) || rc=$?
[ "$rc" -eq 0 ] || fail "second worktree MCP reset failed"
printf '%s\n' "$out" | grep -q 'reset' ||
	fail "second worktree MCP reset printed no confirmation"
[ ! -e "$mcp_b_user/config" ] && [ ! -e "$mcp_b_user/xmms.m3u" ] ||
	fail "second worktree MCP reset left old settings or playlist behind"
for p in installed wt_a wt_b mcp test; do
	profile_ctl "$p" is-running || fail "$p stopped during wt_b MCP reset"
done
launch_mcp mcp_b "$wt_b" "$mcp_b_user" "$mcp_b_tmp" "$base/hm2" "$base/r/m2"
wait_running mcp_b
_len=$(profile_ctl mcp_b playlist-length)
[ "$_len" = 0 ] || fail "fresh second MCP profile loaded $_len old entries"
_fresh=$(profile_ctl mcp_b config-get xmms snap_distance 2>/dev/null || echo __absent__)
[ "$_fresh" != "$(profile_value mcp_b)" ] ||
	fail "fresh second MCP profile retained the old preference"
for p in installed wt_a wt_b test; do
	_got=$(profile_ctl "$p" config-get xmms snap_distance)
	[ "$_got" = "$(profile_value "$p")" ] ||
		fail "$p preference changed during wt_b MCP reset"
done
ok "active MCP reset refusals and resets produced fresh state across worktrees"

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

phase=direct-vs-wrapper
select_wrapper_profile()
{
	_build_parent=$(dirname "$build_root")
	_build_name=$(basename "$build_root")
	case $_build_name in
		debug|release|debugoptimized|asan|ubsan|tsan|coverage|ci)
			if [ "$_build_parent" = "$source_root/build" ]; then
				wrapper_profile=$_build_name
				return 0
			fi
			;;
	esac
	for _p in debug release ci coverage asan ubsan tsan debugoptimized; do
		if [ ! -e "$source_root/build/$_p" ]; then
			if [ ! -d "$source_root/build" ]; then
				mkdir -p "$source_root/build" || return 1
				temp_build_dir=$source_root/build
			fi
			ln -s "$build_root" "$source_root/build/$_p" || return 1
			temp_build_link=$source_root/build/$_p
			wrapper_profile=$_p
			return 0
		fi
	done
	return 1
}
launch_direct()
{
	(
		cd "$source_root" && exec env -u XMMS_TEST_ISOLATION \
			-u XMMS_USER_DIR -u XMMS_CONFIG -u XMMS_SOCKET_ABSTRACT \
			-u SNAP_INSTANCE_NAME -u XDG_CONFIG_HOME -u XDG_STATE_HOME \
			HOME="$direct_home" TMPDIR="$direct_inherited_tmp" \
			XDG_RUNTIME_DIR="$base/r/d" XDG_DATA_HOME="$direct_data" \
			XDG_CACHE_HOME="$direct_cache" PATH="$fakebin:$PATH" \
			DISPLAY="$DISPLAY" GDK_BACKEND=x11 \
			GSK_RENDERER=cairo GTK_USE_PORTAL=0 \
			GDK_DEBUG=no-portals LIBGL_ALWAYS_SOFTWARE=1 \
			ALSA_CONFIG_PATH="$alsa" LD_LIBRARY_PATH="$lib_dir" \
			"$xmms_bin" "$@"
	) > "$logs/direct.log" 2>&1 &
	printf '%s\n' "$!" > "$pid_dir/direct.pid"
}
launch_direct_wrapper()
{
	(
		cd "$source_root" && exec env -u XMMS_TEST_ISOLATION \
			-u XMMS_USER_DIR -u XMMS_CONFIG -u XMMS_SOCKET_ABSTRACT \
			-u SNAP_INSTANCE_NAME -u XDG_CONFIG_HOME -u XDG_STATE_HOME \
			HOME="$direct_home" TMPDIR="$direct_inherited_tmp" \
			XDG_RUNTIME_DIR="$base/r/d" XDG_DATA_HOME="$direct_data" \
			XDG_CACHE_HOME="$direct_cache" PATH="$fakebin:$PATH" \
			XMMS_CCACHE=0 XMMS_SCHED_DIR="$base/ds" \
			DISPLAY="$DISPLAY" GDK_BACKEND=x11 \
			GSK_RENDERER=cairo GTK_USE_PORTAL=0 \
			GDK_DEBUG=no-portals LIBGL_ALWAYS_SOFTWARE=1 \
			ALSA_CONFIG_PATH="$alsa" LD_LIBRARY_PATH="$lib_dir" \
			sh tools/dev-just.sh run "$wrapper_profile"
	) > "$logs/direct.log" 2>&1 &
	printf '%s\n' "$!" > "$pid_dir/direct.pid"
}
if [ -e "$source_root/.git" ] || [ -f "$source_root/.git" ]; then
	select_wrapper_profile ||
		fail "cannot prepare a build profile symlink for the direct/launcher check"
	direct_home=$base/dh
	direct_data=$base/dd
	direct_cache=$base/dc
	direct_inherited_tmp=$base/dt
	mkdir -p "$direct_home/.xmms" "$direct_data" "$direct_cache" \
		"$direct_inherited_tmp" "$base/ds"
	printf 'sentinel config\n' > "$direct_home/.xmms/config"
	printf 'sentinel playlist\n' > "$direct_home/.xmms/xmms.m3u"
	printf 'sentinel socket\n' > "$direct_inherited_tmp/xmms_$(id -un).0"
	direct_sentinel_sum=$(cksum "$direct_home/.xmms/config" \
		"$direct_home/.xmms/xmms.m3u" \
		"$direct_inherited_tmp/xmms_$(id -un).0")
	profile_out=$(cd "$source_root" && env -u XMMS_TEST_ISOLATION \
		-u XMMS_USER_DIR -u XMMS_CONFIG -u XMMS_SOCKET_ABSTRACT \
		HOME="$direct_home" TMPDIR="$direct_inherited_tmp" \
		XDG_DATA_HOME="$direct_data" XDG_CACHE_HOME="$direct_cache" \
		sh tools/worktree-profile.sh ensure)
	eval "$profile_out"
	direct_user=$user_dir
	direct_tmp=$tmp_dir
	direct_id=$id
	write_config "$direct_user"
	write_playlist "$direct_user"
	launch_direct
	wait_running direct
	check_exe direct "$xmms_bin"
	profile_ctl direct config-set xmms snap_distance \
		"$(profile_value direct)" || fail "direct preference change failed"
	profile_ctl direct playlist-set "$fixtures/changed-direct.wav" ||
		fail "direct playlist change failed"
	wait_config_value direct "$(profile_value direct)"
	_len=$(profile_ctl direct playlist-length)
	_file=$(profile_ctl direct playlist-file 0)
	[ "$_len" = 1 ] && [ "$_file" = "$fixtures/changed-direct.wav" ] ||
		fail "direct playlist state mismatch"
	quit_player direct
	wait_file_contains "$direct_user/config" \
		"snap_distance=$(profile_value direct)"
	wait_file_contains "$direct_user/xmms.m3u" "changed-direct.wav"
	launch_direct_wrapper
	wait_running direct
	wait_config_value direct "$(profile_value direct)"
	_len=$(profile_ctl direct playlist-length)
	_file=$(profile_ctl direct playlist-file 0)
	[ "$_len" = 1 ] && [ "$_file" = "$fixtures/changed-direct.wav" ] ||
		fail "launcher start did not share direct profile settings and playlist"
	profile_ctl direct config-set xmms snap_distance 67 ||
		fail "launcher preference change failed"
	wait_config_value direct 67
	quit_player direct
	wait_file_contains "$direct_user/config" "snap_distance=67"
	launch_direct
	wait_running direct
	wait_config_value direct 67
	_len=$(profile_ctl direct playlist-length)
	_file=$(profile_ctl direct playlist-file 0)
	[ "$_len" = 1 ] && [ "$_file" = "$fixtures/changed-direct.wav" ] ||
		fail "direct relaunch after rebuild lost profile state"
	quit_player direct
	_profile_count=0
	for d in "$direct_data"/xmms-classic/worktree-profiles/*/; do
		[ -d "$d" ] && _profile_count=$((_profile_count + 1))
	done
	[ "$_profile_count" -eq 1 ] ||
		fail "direct and launcher starts used $_profile_count worktree profiles"
	[ "$direct_sentinel_sum" = "$(cksum "$direct_home/.xmms/config" \
		"$direct_home/.xmms/xmms.m3u" \
		"$direct_inherited_tmp/xmms_$(id -un).0")" ] ||
		fail "direct or launcher start modified the sentinel profile or socket"
	ok "direct and launcher starts agree on profile settings, playlist, routing and rebuild identity"
else
	echo "ok - direct and launcher comparison (skipped: source is not a Git worktree)"
fi

phase=cleanup
for p in installed wt_b mcp mcp_b test wt_a; do
	quit_player "$p"
done
for p in installed wt_a wt_b mcp mcp_b test; do
	if profile_ctl "$p" is-running; then
		fail "$p still responds after quit"
	fi
done
for p in installed wt_a wt_b test; do
	_dir=$(profile_user "$p")
	wait_file_contains "$_dir/config" "snap_distance=$(profile_value "$p")"
	wait_file_contains "$_dir/xmms.m3u" "changed-$p.wav"
	for other in installed wt_a wt_b mcp mcp_b test; do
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
for _m in mcp mcp_b; do
	_user=$(profile_user "$_m")
	if grep -Fq -- "snap_distance=$(profile_value "$_m")" \
		"$_user/config" 2>/dev/null; then
		fail "reset $_m profile regained its old preference"
	fi
	if [ -f "$_user/xmms.m3u" ] &&
		grep -Fq -- "changed-$_m.wav" "$_user/xmms.m3u" 2>/dev/null; then
		fail "reset $_m profile regained its old playlist"
	fi
done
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
for _mdir in "$mcp_profile_dir" "$mcp_b_profile_dir"; do
	[ -n "$_mdir" ] && [ ! -e "$_mdir" ] ||
		fail "MCP profile directory remained after worktree profile deletion"
done
ok "state, sentinel profile and disposable profiles were cleaned up"

echo "test-profile-coexistence: all checks passed"
