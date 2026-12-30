#!/bin/sh
# Development profile for one worktree: a persistent per-worktree ID, a
# private XMMS_USER_DIR and a short private TMPDIR for filesystem control
# sockets. The ID is stored in the worktree's Git admin area, outside the
# checkout, so a fresh checkout at a reused path mints a fresh ID while the
# profile data itself survives worktree removal until explicitly deleted.
#
# Usage:
#   worktree-profile.sh ensure          set up (idempotent) and print key=value
#   worktree-profile.sh path <user|tmp|logs|cache|id>
#                                       print one path for this worktree
#   worktree-profile.sh mcp-ensure      set up the separate MCP profile
#   worktree-profile.sh mcp-path <user|tmp|logs|cache|id>
#                                       print one MCP profile path
#   worktree-profile.sh mcp-reset       reset only this worktree's MCP profile
#   worktree-profile.sh list            list retained profiles by ID and path
#   worktree-profile.sh delete <id>     delete a profile and its cache
#   worktree-profile.sh prune-cache <id|path>
#                                       drop only the container build cache
set -u

data_root=${XDG_DATA_HOME:-$HOME/.local/share}/xmms-classic/worktree-profiles
cache_root=${XDG_CACHE_HOME:-$HOME/.cache}/xmms-classic/worktree-profiles

fail()
{
	echo "worktree-profile: $1" >&2
	exit 1
}

usage()
{
	echo "usage: worktree-profile.sh ensure|path <name>|mcp-ensure|mcp-path <name>|mcp-reset|list|delete <id>|prune-cache <id|path>" >&2
	exit 2
}

# The admin area Git keeps for this worktree lives outside the checkout:
# <main-repo>/.git/worktrees/<name>. git worktree remove deletes it, and a
# fresh checkout at a reused path creates a new one, so an ID stored there
# is per registration, exactly the lifetime the design asks for.

mint_id()
{
	od -An -N 8 -tx1 /dev/urandom | tr -d ' \n'
}

write_meta()
{
	_meta_dir=$1
	_meta_registered=$(sed -n 's/^registered=//p' "$_meta_dir/meta.conf" 2>/dev/null)
	[ -n "$_meta_registered" ] || _meta_registered=$(date -u +%Y-%m-%dT%H:%M:%SZ)
	{
		echo "path=$(pwd -P)"
		echo "registered=$_meta_registered"
		echo "branch=$(git rev-parse --abbrev-ref HEAD 2>/dev/null || echo unknown)"
		echo "last_used=$(date -u +%Y-%m-%dT%H:%M:%SZ)"
	} > "$_meta_dir/meta.conf.$$" || \
		fail "cannot write $_meta_dir/meta.conf"
	mv "$_meta_dir/meta.conf.$$" "$_meta_dir/meta.conf" || \
		fail "cannot replace $_meta_dir/meta.conf"
}

register()
{
	id=$1
	dir=$data_root/$id
	mkdir -p "$dir/user" "$dir/tmp" "$dir/logs" "$dir/runs" "$cache_root/$id" || \
		fail "cannot create profile directories under $data_root (check XDG_DATA_HOME and XDG_CACHE_HOME)"
	[ ! -L "$dir" ] && [ ! -L "$dir/user" ] && [ ! -L "$dir/tmp" ] &&
		[ -d "$dir/user" ] && [ -d "$dir/tmp" ] &&
		[ -w "$dir/user" ] && [ -w "$dir/tmp" ] || \
		fail "profile directories are not usable: $dir"
	_user_real=$(cd -P -- "$dir/user" 2>/dev/null && pwd -P) || \
		fail "profile directories are not usable: $dir"
	_tmp_real=$(cd -P -- "$dir/tmp" 2>/dev/null && pwd -P) || \
		fail "profile directories are not usable: $dir"
	[ -n "$_user_real" ] && [ -n "$_tmp_real" ] &&
		[ "$_user_real" != "$_tmp_real" ] || \
		fail "profile directories overlap: $dir"
	# Keep the original registration date; everything else reflects the
	# last seen state of this registration. Atomic replace, so concurrent
	# ensure calls (just run and test together) cannot corrupt it.
	write_meta "$dir"
}

create_mcp_dirs()
{
	id=$1
	base_dir=$data_root/$id
	mcp_dir=$base_dir/mcp
	mkdir -p "$mcp_dir/user" "$mcp_dir/tmp" "$mcp_dir/logs" "$mcp_dir/runs" || \
		fail "cannot create MCP profile directories under $mcp_dir"
	[ ! -L "$base_dir" ] && [ ! -L "$mcp_dir" ] &&
		[ ! -L "$mcp_dir/user" ] && [ ! -L "$mcp_dir/tmp" ] &&
		[ ! -L "$mcp_dir/logs" ] && [ ! -L "$mcp_dir/runs" ] &&
		[ -d "$mcp_dir/user" ] && [ -d "$mcp_dir/tmp" ] &&
		[ -w "$mcp_dir/user" ] && [ -w "$mcp_dir/tmp" ] || \
		fail "MCP profile directories are not usable: $mcp_dir"
	_base_user_real=$(cd -P -- "$base_dir/user" 2>/dev/null && pwd -P) || \
		fail "MCP profile base directories are not usable: $base_dir"
	_base_tmp_real=$(cd -P -- "$base_dir/tmp" 2>/dev/null && pwd -P) || \
		fail "MCP profile base directories are not usable: $base_dir"
	_mcp_user_real=$(cd -P -- "$mcp_dir/user" 2>/dev/null && pwd -P) || \
		fail "MCP profile directories are not usable: $mcp_dir"
	_mcp_tmp_real=$(cd -P -- "$mcp_dir/tmp" 2>/dev/null && pwd -P) || \
		fail "MCP profile directories are not usable: $mcp_dir"
	[ -n "$_base_user_real" ] && [ -n "$_base_tmp_real" ] &&
		[ -n "$_mcp_user_real" ] && [ -n "$_mcp_tmp_real" ] &&
		[ "$_mcp_user_real" != "$_base_user_real" ] &&
		[ "$_mcp_user_real" != "$_base_tmp_real" ] &&
		[ "$_mcp_tmp_real" != "$_base_user_real" ] &&
		[ "$_mcp_tmp_real" != "$_base_tmp_real" ] &&
		[ "$_mcp_user_real" != "$_mcp_tmp_real" ] || \
		fail "MCP profile directories overlap the development profile: $mcp_dir"
	write_meta "$mcp_dir"
}

acquire_profile_id()
{
	_id_file=$1
	_id=
	if [ -f "$_id_file" ]; then
		read -r _id < "$_id_file" || :
	fi
	if [ -n "$_id" ]; then
		printf '%s\n' "$_id"
		return 0
	fi
	_new=$(mint_id)
	[ -n "$_new" ] || fail "cannot mint a worktree profile ID"
	_tmp="$_id_file.$$"
	(umask 077; printf '%s\n' "$_new" > "$_tmp") || {
		rm -f "$_tmp"
		fail "cannot store worktree profile ID in $_id_file"
	}
	if ln "$_tmp" "$_id_file" 2>/dev/null; then
		rm -f "$_tmp"
		printf '%s\n' "$_new"
		return 0
	fi
	rm -f "$_tmp"
	_n=0
	while [ "$_n" -lt 100 ]; do
		_id=
		if [ -f "$_id_file" ]; then
			read -r _id < "$_id_file" || :
		fi
		if [ -n "$_id" ]; then
			printf '%s\n' "$_id"
			return 0
		fi
		_n=$((_n + 1))
		sleep 0.05
	done
	fail "cannot read worktree profile ID from $_id_file"
}

ensure_worktree_profile()
{
	git rev-parse --git-dir >/dev/null 2>&1 || \
		fail "not inside a Git worktree"
	admin=$(git rev-parse --git-dir 2>/dev/null) || \
		fail "cannot determine the Git admin directory"
	id_file=$admin/xmms-profile-id
	id=$(acquire_profile_id "$id_file") || \
		fail "cannot acquire worktree profile ID"
	[ -n "$id" ] || fail "worktree profile ID is empty"
	register "$id"
	user_dir=$data_root/$id/user
	tmp_dir=$data_root/$id/tmp
	logs_dir=$data_root/$id/logs
	runs_dir=$data_root/$id/runs
	cache_dir=$cache_root/$id
	mcp_dir=$data_root/$id/mcp
	mcp_user_dir=$mcp_dir/user
	mcp_tmp_dir=$mcp_dir/tmp
	mcp_logs_dir=$mcp_dir/logs
	mcp_runs_dir=$mcp_dir/runs
}

cmd_ensure()
{
	ensure_worktree_profile
	# sun_path holds $TMPDIR/xmms_<user>.<session> in 108 bytes; warn while
	# there is still room for the socket name.
	if [ ${#tmp_dir} -gt 80 ]; then
		echo "worktree-profile: TMPDIR $tmp_dir is long; control sockets may not fit sun_path" >&2
	fi
	echo "id=$id"
	echo "user_dir=$user_dir"
	echo "tmp_dir=$tmp_dir"
	echo "logs_dir=$logs_dir"
	echo "runs_dir=$runs_dir"
	echo "cache_dir=$cache_dir"
}

cmd_mcp_ensure()
{
	ensure_worktree_profile
	create_mcp_dirs "$id"
	if [ ${#mcp_tmp_dir} -gt 80 ]; then
		echo "worktree-profile: MCP TMPDIR $mcp_tmp_dir is long; control sockets may not fit sun_path" >&2
	fi
	echo "id=$id"
	echo "user_dir=$mcp_user_dir"
	echo "tmp_dir=$mcp_tmp_dir"
	echo "logs_dir=$mcp_logs_dir"
	echo "runs_dir=$mcp_runs_dir"
	echo "cache_dir=$cache_dir"
	echo "base_user_dir=$user_dir"
	echo "base_tmp_dir=$tmp_dir"
	echo "mcp_dir=$mcp_dir"
	echo "active_file=$mcp_dir/active.pid"
}

active_pid_reason()
{
	_ap_dir=$1
	_ap_file=$_ap_dir/active.pid
	[ -f "$_ap_file" ] || return 1
	_ap_pid=$(sed -n '1p' "$_ap_file" 2>/dev/null)
	case $_ap_pid in
		''|*[!0-9]*) return 1 ;;
	esac
	kill -0 "$_ap_pid" 2>/dev/null || return 1
	printf 'player process %s' "$_ap_pid"
	return 0
}

socket_is_live()
{
	_sl_path=$1
	[ -S "$_sl_path" ] || return 1
	if command -v python3 >/dev/null 2>&1; then
		python3 - "$_sl_path" >/dev/null 2>&1 <<'PY'
import socket
import sys

s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
s.settimeout(0.2)
try:
    s.connect(sys.argv[1])
except OSError:
    sys.exit(1)
sys.exit(0)
PY
		return $?
	fi
	[ -r /proc/net/unix ] || return 0
	grep -F -q -- " $_sl_path" /proc/net/unix
}

active_socket_reason()
{
	_as_tmp=$1
	[ -d "$_as_tmp" ] || return 1
	for _as_socket in "$_as_tmp"/xmms_*; do
		socket_is_live "$_as_socket" || continue
		printf 'control socket %s' "$_as_socket"
		return 0
	done
	return 1
}

mcp_active_reason()
{
	_ma_root=$1
	if _ma_reason=$(active_pid_reason "$_ma_root"); then
		printf 'MCP %s' "$_ma_reason"
		return 0
	fi
	if _ma_reason=$(active_socket_reason "$_ma_root/tmp"); then
		printf 'MCP %s' "$_ma_reason"
		return 0
	fi
	return 1
}

profile_active_reason()
{
	_pa_root=$1
	if _pa_reason=$(active_pid_reason "$_pa_root"); then
		printf 'development %s' "$_pa_reason"
		return 0
	fi
	if _pa_reason=$(active_socket_reason "$_pa_root/tmp"); then
		printf 'development %s' "$_pa_reason"
		return 0
	fi
	if _pa_reason=$(mcp_active_reason "$_pa_root/mcp"); then
		printf '%s' "$_pa_reason"
		return 0
	fi
	return 1
}

cmd_path()
{
	name=$1
	eval "$(cmd_ensure)"
	case $name in
		id) echo "$id" ;;
		user) echo "$user_dir" ;;
		tmp) echo "$tmp_dir" ;;
		logs) echo "$logs_dir" ;;
		runs) echo "$runs_dir" ;;
		cache) echo "$cache_dir" ;;
		*) usage ;;
	esac
}

cmd_mcp_path()
{
	name=$1
	eval "$(cmd_mcp_ensure)"
	case $name in
		id) echo "$id" ;;
		user) echo "$user_dir" ;;
		tmp) echo "$tmp_dir" ;;
		logs) echo "$logs_dir" ;;
		runs) echo "$runs_dir" ;;
		cache) echo "$cache_dir" ;;
		dir) echo "$mcp_dir" ;;
		*) usage ;;
	esac
}

cmd_mcp_reset()
{
	ensure_worktree_profile
	if [ -d "$mcp_dir" ]; then
		if _mr_reason=$(mcp_active_reason "$mcp_dir"); then
			fail "MCP profile '$id' is active ($_mr_reason); close the inspection player before resetting it"
		fi
		rm -rf "$mcp_dir" || fail "cannot remove MCP profile $mcp_dir"
	fi
	create_mcp_dirs "$id"
	echo "reset MCP profile for $id"
	echo "id=$id"
	echo "user_dir=$mcp_user_dir"
	echo "tmp_dir=$mcp_tmp_dir"
	echo "logs_dir=$mcp_logs_dir"
	echo "runs_dir=$mcp_runs_dir"
}

cmd_list()
{
	[ -d "$data_root" ] || return 0
	for dir in "$data_root"/*/; do
		[ -d "$dir" ] || continue
		id=$(basename "$dir")
		path=$(sed -n 's/^path=//p' "$dir/meta.conf" 2>/dev/null)
		used=$(sed -n 's/^last_used=//p' "$dir/meta.conf" 2>/dev/null)
		registered=$(sed -n 's/^registered=//p' "$dir/meta.conf" 2>/dev/null)
		echo "$id	path=${path:-?}	last_used=${used:-never}	registered=${registered:-?}"
	done
}

find_profile_dir()
{
	# Accept an ID or a worktree path.
	if [ -d "$data_root/$1" ]; then
		echo "$data_root/$1"
		return 0
	fi
	for dir in "$data_root"/*/; do
		[ -d "$dir" ] || continue
		path=$(sed -n 's|^path=||p' "$dir/meta.conf" 2>/dev/null)
		if [ "$path" = "$1" ]; then
			echo "${dir%/}"
			return 0
		fi
	done
	return 1
}

cmd_delete()
{
	dir=$(find_profile_dir "$1") || fail "no profile for '$1'"
	if _del_reason=$(profile_active_reason "$dir"); then
		fail "profile '$(basename "$dir")' is active ($_del_reason); close the player before deleting it"
	fi
	rm -rf "$dir" "$cache_root/$(basename "$dir")" || \
		fail "cannot delete profile '$(basename "$dir")'"
	echo "deleted $(basename "$dir")"
}

cmd_prune_cache()
{
	dir=$(find_profile_dir "$1") || fail "no profile for '$1'"
	if _pc_reason=$(profile_active_reason "$dir"); then
		fail "profile '$(basename "$dir")' is active ($_pc_reason); close the player before pruning its cache"
	fi
	rm -rf "$cache_root/$(basename "$dir")" || \
		fail "cannot prune cache for '$(basename "$dir")'"
	echo "pruned cache for $(basename "$dir")"
}

case ${1:-} in
	ensure)
		cmd_ensure
		;;
	path)
		[ $# -eq 2 ] || usage
		cmd_path "$2"
		;;
	mcp-ensure)
		[ $# -eq 1 ] || usage
		cmd_mcp_ensure
		;;
	mcp-path)
		[ $# -eq 2 ] || usage
		cmd_mcp_path "$2"
		;;
	mcp-reset)
		[ $# -eq 1 ] || usage
		cmd_mcp_reset
		;;
	list)
		cmd_list
		;;
	delete)
		[ $# -eq 2 ] || usage
		cmd_delete "$2"
		;;
	prune-cache)
		[ $# -eq 2 ] || usage
		cmd_prune_cache "$2"
		;;
	*)
		usage
		;;
esac
