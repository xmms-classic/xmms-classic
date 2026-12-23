#!/bin/sh
set -eu

mode=${1:-gdb}
case "$mode" in
gdb|strace)
	;;
*)
	echo "usage: $0 [gdb|strace]" >&2
	exit 2
	;;
esac

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
out=${XMMS_DIAG_DIR:-$(mktemp -d "${TMPDIR:-/tmp}/xmms-cvr-diag.XXXXXX")}
mkdir -p "$out"
bin=
for candidate in "$root/build/debug/xmms/xmms-classic" \
	"$root/build/ci/xmms/xmms-classic" \
	"$root/xmms/xmms-classic"; do
	if [ -x "$candidate" ]; then
		bin=$candidate
		break
	fi
done
if [ -z "$bin" ]; then
	echo "xmms-classic binary not found under $root; run just build first" >&2
	exit 1
fi

start=$(date +%s)
{
	date -Is
	uname -a
	printf 'mode=%s\n' "$mode"
	printf 'binary=%s\n' "$bin"
	printf 'DISPLAY=%s WAYLAND_DISPLAY=%s XDG_SESSION_TYPE=%s\n' \
		"${DISPLAY:-}" "${WAYLAND_DISPLAY:-}" "${XDG_SESSION_TYPE:-}"
	git -C "$root" rev-parse HEAD 2>/dev/null || true
	git -C "$root" status --short 2>/dev/null || true
	free -h 2>/dev/null || true
} >"$out/system.txt" 2>&1
[ -f "$HOME/.xmms/config" ] && cp "$HOME/.xmms/config" "$out/config.txt"
[ -f "$HOME/.xmms/xmms.m3u" ] && cp "$HOME/.xmms/xmms.m3u" "$out/xmms.m3u"

monitor_pid_file="$out/inferior.pid"
: >"$out/memory.log"
monitor_loop()
{
	parent=$1
	seen=""
	while kill -0 "$parent" 2>/dev/null; do
		if [ -z "$seen" ]; then
			for child in $(pgrep -P "$parent" 2>/dev/null || true); do
				if grep -qa 'xmms' "/proc/$child/cmdline" 2>/dev/null; then
					seen=$child
					printf '%s\n' "$seen" >"$monitor_pid_file"
					break
				fi
			done
		fi
		if [ -n "$seen" ] && [ -r "/proc/$seen/status" ]; then
			now=$(date +%s)
			{
				printf 't=%s pid=%s ' "$((now - start))" "$seen"
				awk '/VmPeak|VmSize|VmRSS|Threads/ {printf "%s=%s%s ", $1, $2, $3}' \
					"/proc/$seen/status"
				printf 'fds=%s oom_score=%s\n' \
					"$(find "/proc/$seen/fd" -mindepth 1 -maxdepth 1 2>/dev/null | wc -l)" \
					"$(cat "/proc/$seen/oom_score" 2>/dev/null || echo '?')"
			} >>"$out/memory.log"
		fi
		sleep 0.5
	done
}

printf 'Diagnostics directory: %s\n' "$out"
printf 'Reproduce the crash in xmms-classic now.\n'
case "$mode" in
gdb)
	grep -q '^CoreDumpFilter' /proc/self/status 2>/dev/null || true
	ulimit -c unlimited 2>/dev/null || true
	cat >"$out/gdb.cmds" <<'EOF'
set pagination off
set confirm off
set width 0
set height 0
set print thread-events off
set logging file gdb.log
set logging overwrite on
set logging enabled on
handle SIGPIPE nostop noprint pass
handle SIGUSR1 nostop noprint pass
handle SIGUSR2 nostop noprint pass
run
echo \n=== inferior stopped or exited ===\n
info program
info threads
thread apply all bt full
info registers
generate-core-file coverviewerxp.core
quit
EOF
	(
		cd "$out"
		exec gdb -batch -x gdb.cmds --args "$bin"
	) >"$out/gdb-console.log" 2>&1 &
	tool_pid=$!
	;;
strace)
	(
		cd "$out"
		exec strace -f -tt -T -o strace.log "$bin"
	) >"$out/program.log" 2>&1 &
	tool_pid=$!
	;;
esac

trap 'kill "$tool_pid" 2>/dev/null || true' INT TERM HUP
monitor_loop "$tool_pid" &
monitor_pid=$!
set +e
wait "$tool_pid"
tool_status=$?
set -e
kill "$monitor_pid" 2>/dev/null || true
wait "$monitor_pid" 2>/dev/null || true

{
	printf 'tool_status=%s\n' "$tool_status"
	journalctl -k --since "@$start" --no-pager 2>/dev/null || true
	dmesg 2>/dev/null | tail -50 || true
} >"$out/kernel.log" 2>&1

printf 'Run finished with tool status %s.\n' "$tool_status"
printf 'Send the contents of this directory:\n  %s\n' "$out"
ls -la "$out"
