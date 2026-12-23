#!/bin/sh
# Hang regression test for the shared build scheduler and the bounded
# runners (xmms-classic-bli.3). Every scenario uses deliberately hanging
# commands with shortened wall-clock bounds and an isolated scheduler
# state directory, so it cannot touch a real build slot.
#
# The scheduler scenarios run anywhere flock and timeout exist. The
# runner scenario stages throwaway Git repositories as worktrees, so it
# needs git; where git is unavailable (the pinned CI container ships
# none) its assertions are reported as skipped and the test still
# passes, matching the house skip convention.
#
# It must demonstrate that:
#   - the owned process tree of a hanging build dies at the bound,
#   - a hanging container is removed and nothing leaks,
#   - diagnostics naming the stalled operation survive,
#   - a slot held by a crashed or cancelled owner is released,
#   - a queued second worktree proceeds once the slot frees,
#   - an interactive request outranks a queued background request.
#
# Container scenarios skip cleanly where podman or the pinned image is
# unavailable (CI containers). Run from just test or directly:
# tests/test-dev-scheduler.sh <top_srcdir>
set -eu

srcdir=$(cd "${1:?usage: tests/test-dev-scheduler.sh <top_srcdir>}" && pwd -P)
tools=$srcdir/tools

have_git=0
if command -v git >/dev/null 2>&1; then
	have_git=1
fi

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

# still_running 'sleep 3141[5]': the bracket keeps the greps in this
# pipeline from matching themselves.
still_running()
{
	ps -e -o args= 2>/dev/null | grep "$1" | grep -v grep >/dev/null
}

dir=$(mktemp -d "${TMPDIR:-/tmp}/xmms-sched-test.XXXXXX")
trap 'rm -rf "$dir"' EXIT INT TERM

# Isolated scheduler state and shortened, still real, bounds. These are
# the production code paths; only the numbers shrink.
export XMMS_SCHED_DIR=$dir/scheduler
XMMS_SLOT_WAIT_SECS=10
XMMS_KILL_GRACE_SECS=2
XMMS_SCHED_POLL_SECS=0.1
export XMMS_SLOT_WAIT_SECS XMMS_KILL_GRACE_SECS XMMS_SCHED_POLL_SECS

# Each sched_lib call is its own shell: holders must sleep inside the
# shell that acquired the slot, or the kernel drops the flock at exit.
sched_lib()
{
	(
		# shellcheck disable=SC1090
		. "$tools/dev-bounds.sh"
		. "$tools/dev-scheduler.sh"
		"$@"
	)
}

# --- 1. acquire notes the holder; release clears it ----------------------
scenario_roundtrip()
{
	sched_acquire native interactive t1 || return 1
	[ -f "$XMMS_SCHED_DIR/native.holder" ] || return 2
	sched_release native || return 3
	[ ! -e "$XMMS_SCHED_DIR/native.holder" ] || return 4
}
if sched_lib scenario_roundtrip; then
	ok "acquire and release round-trip"
else
	not_ok "acquire and release round-trip"
fi

# --- 2. bounded contention: second requester times out, then proceeds ---
(
	# shellcheck disable=SC1090
	. "$tools/dev-bounds.sh"
	. "$tools/dev-scheduler.sh"
	sched_acquire native interactive holder-2 || exit 90
	sleep 5
	sched_release native
) &
holder=$!
sleep 0.5
rc=0
sched_lib sched_acquire native interactive waiter-2 2 || rc=$?
if [ "$rc" -eq 124 ]; then
	ok "bounded slot wait times out (rc 124)"
else
	not_ok "bounded slot wait times out (rc $rc, expected 124)"
fi
kill "$holder" 2>/dev/null || true
wait "$holder" 2>/dev/null || true
rc=0
sched_lib sched_acquire native interactive waiter-2b 5 || rc=$?
if [ "$rc" -eq 0 ]; then
	ok "slot free after holder release"
	sched_lib sched_release native || true
else
	not_ok "slot free after holder release (rc $rc)"
fi

# --- 3. crash releases the slot; stale markers are pruned ----------------
(
	# shellcheck disable=SC1090
	. "$tools/dev-bounds.sh"
	. "$tools/dev-scheduler.sh"
	sched_acquire native interactive crasher || exit 90
	# Leave a marker behind as a killed waiter would. The pid must be
	# one that is already dead, so the liveness check sees it as stale.
	m=$XMMS_SCHED_DIR/queue/native/interactive.999.$$
	mkdir "$m"
	dead=$(sh -c 'echo $$')
	echo "pid=$dead" > "$m/pid"
	echo "owner=crasher" > "$m/owner"
	sleep 30
) &
crasher=$!
sleep 0.5
# SIGKILL: no traps, no cleanup — the kernel must drop the flock.
kill -KILL "$crasher" 2>/dev/null || true
wait "$crasher" 2>/dev/null || true
rc=0
sched_lib sched_acquire native interactive after-crash 5 || rc=$?
if [ "$rc" -eq 0 ]; then
	ok "slot released after a SIGKILL crash"
	sched_lib sched_release native || true
else
	not_ok "slot released after a SIGKILL crash (rc $rc)"
fi
left=$(ls "$XMMS_SCHED_DIR/queue/native" 2>/dev/null | wc -l)
if [ "$left" -eq 0 ]; then
	ok "stale queue markers are pruned"
else
	not_ok "stale queue markers are pruned ($left left)"
fi

# --- 4. interactive priority over a queued background request -----------
(
	# shellcheck disable=SC1090
	. "$tools/dev-bounds.sh"
	. "$tools/dev-scheduler.sh"
	sched_acquire container background bg-holder || exit 90
	sleep 4
	sched_release container
) &
bg=$!
sleep 0.5
(
	# shellcheck disable=SC1090
	. "$tools/dev-bounds.sh"
	. "$tools/dev-scheduler.sh"
	# The background waiter must step aside while the interactive
	# request is queued, and time out under its shortened budget.
	sched_acquire container background bg-waiter 3
) &
bgwait=$!
sleep 0.3
(
	# shellcheck disable=SC1090
	. "$tools/dev-bounds.sh"
	. "$tools/dev-scheduler.sh"
	sched_acquire container interactive prio-waiter || exit 0
	echo done > "$dir/prio-won"
	sleep 3
	sched_release container
) &
priowait=$!
# Free the slot; the interactive waiter must win it.
sleep 1.5
kill "$bg" 2>/dev/null || true
wait "$bg" 2>/dev/null || true
for _ in 1 2 3 4 5 6 7 8 9 10; do
	[ -f "$dir/prio-won" ] && break
	sleep 0.5
done
if [ -f "$dir/prio-won" ]; then
	ok "interactive request outranks queued background request"
else
	not_ok "interactive request outranks queued background request"
fi
rc=0
wait "$bgwait" || rc=$?
if [ "$rc" -eq 124 ]; then
	ok "background waiter stayed queued and hit its own bound"
else
	not_ok "background waiter stayed queued and hit its own bound (rc $rc)"
fi
sched_lib sched_release container || true

# --- 5. hanging process tree dies at the bound; diagnostics survive -----
hang_log=$dir/hang.log
rc=0
sched_lib bounded_log 2 "hung native build" "$hang_log" \
	sh -c 'sleep 31415 & wait' || rc=$?
if [ "$rc" -eq 124 ]; then
	ok "hanging build killed at its bound"
else
	not_ok "hanging build killed at its bound (rc $rc)"
fi
if still_running 'sleep 3141[5]'; then
	not_ok "nothing leaks after the kill"
else
	ok "nothing leaks after the kill"
fi
if [ -f "$hang_log" ] &&
	grep -q 'start: hung native build' "$hang_log" &&
	grep -q 'TIMEOUT after 2s: hung native build' "$hang_log"; then
	ok "diagnostics name the stalled operation"
else
	not_ok "diagnostics name the stalled operation"
fi

# --- 6. hanging container is removed ------------------------------------
have_container=0
if command -v podman >/dev/null 2>&1 &&
	podman image exists ghcr.io/xmms-classic/xmms-classic/ci-noble@sha256:7dc77834c54234b00e33c7ae78ce3d486748527ca25d9c6e8023c8526a96ad15 2>/dev/null; then
	have_container=1
fi
if [ "$have_container" -eq 1 ]; then
	label=sched-hang-$-$(date +%s)
	clog=$dir/container.log
	rc=0
	sched_lib bounded_log 3 "hung container" "$clog" \
		podman run --init --rm --network=none \
		--label "xmms-dev-run=$label" \
		ghcr.io/xmms-classic/xmms-classic/ci-noble@sha256:7dc77834c54234b00e33c7ae78ce3d486748527ca25d9c6e8023c8526a96ad15 \
		sleep 60 || rc=$?
	if [ "$rc" -eq 124 ]; then
		ok "hanging container killed at its bound"
	else
		not_ok "hanging container killed at its bound (rc $rc)"
	fi
	gone=
	for _ in 1 2 3 4 5 6 7 8 9 10; do
		left=$(podman ps -aq --filter "label=xmms-dev-run=$label" 2>/dev/null)
		if [ -z "$left" ]; then
			gone=1
			break
		fi
		sleep 1
	done
	# The runner's cleanup sweeps by label; end with nothing leaked
	# either way, and fail if the sweep was needed.
	leftover=$(podman ps -aq --filter "label=xmms-dev-run=$label" 2>/dev/null)
	if [ -n "$leftover" ]; then
		# shellcheck disable=SC2086
		podman rm -f $leftover >/dev/null 2>&1 || true
	fi
	if [ "$gone" = 1 ] && [ -z "$leftover" ]; then
		ok "no container leaks after the kill"
	else
		not_ok "no container leaks after the kill"
	fi
else
	ok "hanging container killed at its bound (skipped: no podman or pinned image)"
	ok "no container leaks after the kill (skipped: no podman or pinned image)"
fi

# --- 7. runner path: hanging build, queued second worktree proceeds -----
bin=$dir/bin
mkdir -p "$bin"
cat > "$bin/meson" <<'EOF'
#!/bin/sh
echo "stub-meson $*" >> "$STUB_LOG"
case " $* " in
	*" compile "*) exec sleep 31416 ;;
esac
exit 0
EOF
chmod +x "$bin/meson"

if [ "$have_git" -eq 0 ]; then
	ok "queued second build proceeded after the hang (skipped: git not available)"
	ok "the second worktree queued on the shared slot (skipped: git not available)"
	ok "wt-a diagnostics survive with the stalled operation named (skipped: git not available)"
	ok "wt-b diagnostics survive with the stalled operation named (skipped: git not available)"
	ok "runner-level hang leaves no process behind (skipped: git not available)"
	ok "no run hit the slot-wait bound (skipped: git not available)"
	skip_to_verdict=1
fi

if [ "${skip_to_verdict:-0}" -eq 0 ]; then
# Two throwaway Git repositories stand in for two worktrees, each with
# its own development profile home, so the second build genuinely queues
# on the shared slot instead of a per-worktree lock.
for wt in wt-a wt-b; do
	git init -q -b main "$dir/$wt"
	mkdir -p "$dir/$wt-home"
done
export STUB_LOG=$dir/stub-make.log

run_dev_run()
{
	wt=$1
	(
		export PATH="$bin:$PATH"
		export XDG_DATA_HOME="$dir/$wt-home/data"
		export XDG_CACHE_HOME="$dir/$wt-home/cache"
		export XMMS_SCHED_DIR=$dir/scheduler
		export XMMS_NATIVE_BUILD_SECS=3
		cd "$dir/$wt"
		sh "$tools/dev-run.sh"
	) > "$dir/$wt.out" 2>&1
}

# The first worktree hangs on the slot; the second queues behind it and
# must proceed once the hung build is killed and the slot is released.
run_dev_run wt-a &
a=$!
sleep 0.7
run_dev_run wt-b &
b=$!
wait "$a" 2>/dev/null || true
wait "$b" 2>/dev/null || true

acquires=0
[ -f "$XMMS_SCHED_DIR/events.log" ] &&
	acquires=$(grep 'acquire native' "$XMMS_SCHED_DIR/events.log" |
		grep -c 'owner=dev-run:') || acquires=0
if [ "${acquires:-0}" -ge 2 ]; then
	ok "queued second build proceeded after the hang (acquires: $acquires)"
else
	not_ok "queued second build proceeded after the hang (acquires: ${acquires:-0})"
fi
queued=0
[ -f "$XMMS_SCHED_DIR/events.log" ] &&
	queued=$(grep 'acquire native' "$XMMS_SCHED_DIR/events.log" |
		grep 'owner=dev-run:' |
		grep -c 'waited=[1-9]') || queued=0
if [ "${queued:-0}" -ge 1 ]; then
	ok "the second worktree queued on the shared slot"
else
	not_ok "the second worktree queued on the shared slot"
fi
for wt in wt-a wt-b; do
	if grep -q 'TIMEOUT after 3s: native incremental build' \
		"$dir/$wt-home/data/xmms-classic/worktree-profiles"/*/logs/*-build.log 2>/dev/null; then
		ok "$wt diagnostics survive with the stalled operation named"
	else
		not_ok "$wt diagnostics survive with the stalled operation named"
	fi
done
if still_running 'sleep 3141[6]'; then
	not_ok "runner-level hang leaves no process behind"
else
	ok "runner-level hang leaves no process behind"
fi
if grep -q 'waiting for the native build slot' "$dir"/wt-*.out 2>/dev/null; then
	not_ok "no run hit the slot-wait bound"
else
	ok "no run hit the slot-wait bound"
fi
fi

# --- verdict -------------------------------------------------------------
if [ "$failures" -eq 0 ]; then
	echo "PASS test-dev-scheduler"
	exit 0
fi
echo "FAIL test-dev-scheduler ($failures)" >&2
exit 1
