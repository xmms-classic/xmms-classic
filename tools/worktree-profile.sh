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
	echo "usage: worktree-profile.sh ensure|path <name>|list|delete <id>|prune-cache <id|path>" >&2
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

register()
{
	id=$1
	dir=$data_root/$id
	mkdir -p "$dir/user" "$dir/tmp" "$dir/logs" "$dir/runs" "$cache_root/$id"
	{
		echo "path=$(pwd -P)"
		echo "registered=$(date -u +%Y-%m-%dT%H:%M:%SZ)"
		echo "branch=$(git rev-parse --abbrev-ref HEAD 2>/dev/null || echo unknown)"
	} > "$dir/meta.conf.new"
	mv "$dir/meta.conf.new" "$dir/meta.conf"
}

mark_used()
{
	id=$1
	[ -f "$data_root/$id/meta.conf" ] || return 0
	sed "s|^last_used=.*|last_used=$(date -u +%Y-%m-%dT%H:%M:%SZ)|; \
		s|^path=.*|path=$(pwd -P)|" "$data_root/$id/meta.conf" \
		> "$data_root/$id/meta.conf.new" 2>/dev/null || return 0
	grep -q '^last_used=' "$data_root/$id/meta.conf.new" || \
		echo "last_used=$(date -u +%Y-%m-%dT%H:%M:%SZ)" \
		>> "$data_root/$id/meta.conf.new"
	mv "$data_root/$id/meta.conf.new" "$data_root/$id/meta.conf"
}

cmd_ensure()
{
	git rev-parse --git-dir >/dev/null 2>&1 || \
		fail "not inside a Git worktree"
	admin=$(git rev-parse --git-dir 2>/dev/null)
	id_file=$admin/xmms-profile-id
	id=
	if [ -f "$id_file" ]; then
		read -r id < "$id_file"
	fi
	# An existing ID file means the same Git registration came back; a
	# fresh checkout at a reused path starts with no file and mints anew.
	if [ -z "$id" ]; then
		id=$(mint_id)
		echo "$id" > "$id_file"
	fi
	register "$id"
	mark_used "$id"
	tmpdir=$data_root/$id/tmp
	# sun_path holds $TMPDIR/xmms_<user>.<session> in 108 bytes; warn while
	# there is still room for the socket name.
	if [ ${#tmpdir} -gt 80 ]; then
		echo "worktree-profile: TMPDIR $tmpdir is long; control sockets may not fit sun_path" >&2
	fi
	echo "id=$id"
	echo "user_dir=$data_root/$id/user"
	echo "tmp_dir=$tmpdir"
	echo "logs_dir=$data_root/$id/logs"
	echo "runs_dir=$data_root/$id/runs"
	echo "cache_dir=$cache_root/$id"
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
	rm -rf "$dir" "$cache_root/$(basename "$dir")"
	echo "deleted $(basename "$dir")"
}

cmd_prune_cache()
{
	dir=$(find_profile_dir "$1") || fail "no profile for '$1'"
	rm -rf "$cache_root/$(basename "$dir")"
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
