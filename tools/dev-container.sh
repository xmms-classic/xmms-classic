#!/bin/sh
# Disposable rootless-Podman checks on the same digest-pinned Ubuntu Noble
# image CI uses (see ci/Dockerfile and the IMAGE pin in
# .github/workflows/release-gates.yml). Two entry points:
#
#   dev-container.sh test-local [TESTS...]   make test-local TESTS=...
#       Resolve the names against the tests/Makefile inventory, reject
#       unknown names and empty selections, then build and run them in a
#       fresh container. With no TESTS, run the documented smoke suite.
#       Compilation reuses the per-worktree cache for focused runs only.
#
#   dev-container.sh gate                    make gate-local
#       The full CI gate (configure, build, check, lint, distcheck) in
#       clean containers, one per step, nothing carried across invocations.
#
# Container discipline: --init --rm --network=none as CI does; sources are
# snapshotted per run, including uncommitted edits and deletions, excluding
# build products, Git metadata and secrets; every run gets its own Xvfb
# display, session bus, HOME, runtime dir and TMPDIR; no audio devices and
# no ALSA null override, matching CI device isolation; runtime state stays
# out of the build cache; failure logs are kept per worktree and run;
# disposable state is removed on exit.
#
# Wall-clock bounds (approved epic numbers): 10 minutes for a focused
# container run including its image pull, 2 minutes per test executable,
# 45 minutes for the full gate. On timeout the owned process tree and any
# container are killed, logs naming the stalled operation are kept, and the
# command fails explicitly. Nothing retries.
set -u
# One collation for every sort/comm pair in this script (CI's containers
# keep their own LC_ALL=C.UTF-8, passed explicitly per container).
LC_ALL=C
export LC_ALL=C

root=$(git rev-parse --show-toplevel 2>/dev/null) || {
	echo "dev-container: not inside a Git worktree" >&2
	exit 1
}
cd "$root" || exit 1
here=$(dirname "$0")
# shellcheck disable=SC1090
. "$here/dev-bounds.sh"
# shellcheck disable=SC1090
. "$here/dev-scheduler.sh"

# The digest release-gates.yml pins; override with XMMS_CI_IMAGE only for
# deliberate local image rebuilds.
XMMS_CI_IMAGE=${XMMS_CI_IMAGE:-ghcr.io/xmms-classic/xmms-classic/ci-noble@sha256:7dc77834c54234b00e33c7ae78ce3d486748527ca25d9c6e8023c8526a96ad15}
# The host-wide background container slot (tools/dev-scheduler.sh) allows
# one container build at a time; four jobs under a four-CPU quota are the
# approved host limits. The job cap is hard: an override may lower it.
XMMS_FOCUSED_BUILD_JOBS=$(cap_jobs "${XMMS_FOCUSED_BUILD_JOBS:-$XMMS_CONTAINER_MAX_JOBS}" "$XMMS_CONTAINER_MAX_JOBS")

mode=${1:-}
shift || true

command -v podman >/dev/null 2>&1 || {
	echo "dev-container: podman is not installed; cannot run container checks" >&2
	exit 1
}

profile=$("$here/worktree-profile.sh" ensure) || exit 1
eval "$profile"

stamp=$(date -u +%Y%m%dT%H%M%SZ)
run_id=$stamp-$$
run_dir=$runs_dir/$run_id
log_dir=$run_dir/logs
snapshot_dir=$run_dir/snapshot
state_dir=$run_dir/state
mkdir -p "$log_dir" "$state_dir"

current_leader=

cleanup()
{
	rc=$?
	set +e
	# Drop any shared build slot this run still holds.
	sched_release_all
	if [ -n "$current_leader" ] && kill -0 "$current_leader" 2>/dev/null; then
		kill -TERM "$current_leader" 2>/dev/null
		sleep 2
		kill -KILL "$current_leader" 2>/dev/null
	fi
	# Kill every container this run started, even leaked ones.
	containers=$(podman ps -aq --filter label=xmms-dev-run="$run_id" 2>/dev/null)
	if [ -n "$containers" ]; then
		# shellcheck disable=SC2086
		podman rm -f $containers >/dev/null 2>&1
	fi
	# Build products are reproducible; snapshots and scratch state are
	# disposable. Failure logs stay under $run_dir/logs.
	[ -d "$snapshot_dir" ] && rm -rf "$snapshot_dir"
	[ -d "$state_dir" ] && rm -rf "$state_dir"
	if [ "$rc" -eq 0 ] && [ -d "$run_dir" ]; then
		rm -rf "$run_dir"
	else
		echo "dev-container: failure logs kept in $log_dir" >&2
	fi
	exit "$rc"
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

# One newline-per-path list of tracked and untracked-but-not-ignored files
# that exist on disk. Deleted tracked files drop out, build products and
# Git metadata are excluded by the ignore rules, and .beads local state is
# never included.
source_list()
{
	git ls-files --cached --others --exclude-standard | while IFS= read -r f; do
		[ -f "$f" ] && echo "$f"
	done
	# The loop's status reflects the last match, not the listing; a
	# deleted tracked file at the end must not read as an error.
	return 0
}

# Sorted with LC_ALL=C so the manifest diff (comm) compares the same
# collation on every run.
sorted_source_list()
{
	source_list | LC_ALL=C sort
}

snapshot_sources()
{
	before=$(git status --porcelain | sort | md5sum)
	sorted_source_list > "$run_dir/sources.new" || return 1
	# Newline-separated paths: refuse anything a newline would split.
	if grep -q '^$' "$run_dir/sources.new"; then
		echo "dev-container: source paths contain newlines; refusing to snapshot" >&2
		return 1
	fi
	mkdir -p "$snapshot_dir"
	tar -C "$root" -T "$run_dir/sources.new" -cf - | tar -C "$snapshot_dir" -xf - || return 1
	after=$(git status --porcelain | sort | md5sum)
	if [ "$before" != "$after" ]; then
		echo "dev-container: sources changed during capture; failing this run (rerun to retry)" >&2
		return 1
	fi
	return 0
}

ensure_image()
{
	if podman image exists "$XMMS_CI_IMAGE" 2>/dev/null; then
		echo "image present: $XMMS_CI_IMAGE"
		return 0
	fi
	# Pull before starting an offline run; a failed pull stops the run.
	echo "pulling $XMMS_CI_IMAGE"
	if bounded_log "$XMMS_IMAGE_PULL_SECS" "image pull" \
		"$log_dir/pull.log" \
		podman pull "$XMMS_CI_IMAGE"
	then
		return 0
	fi
	echo "dev-container: pulling the pinned image failed; not starting an offline run; see $log_dir/pull.log" >&2
	exit 1
}

# podman_run <name> <src_mount> <timeout_secs> <inner script...>
# One disposable container: no network, no host session sockets, no audio
# devices, no host home. /state carries per-run HOME, XDG_RUNTIME_DIR and
# TMPDIR plus the run's logs. $run_dir/container.env, when present, is
# injected so the inner script needs no host-side interpolation.
podman_run()
{
	name=$1
	src=$2
	secs=$3
	shift 3
	env_opt=
	[ -f "$run_dir/container.env" ] && env_opt="--env-file=$run_dir/container.env"
	bounded_log "$secs" "$name" "$log_dir/$name.log" \
		podman run --init --rm --network=none \
		--label xmms-dev-run="$run_id" \
		--cpus="$XMMS_CONTAINER_CPUS" \
		-e LC_ALL=C.UTF-8 \
		-e HOME=/state/home \
		-e XDG_RUNTIME_DIR=/state/run \
		-e TMPDIR=/state/tmp \
		$env_opt \
		-v "$src":/src \
		-v "$state_dir":/state \
		-w /src \
		"$XMMS_CI_IMAGE" bash -ec "$*"
}

cmd_test_local()
{
	# Any argument, including an empty one, is an explicit selection;
	# no argument at all selects the documented smoke suite.
	if [ $# -gt 0 ]; then
		requested=$*
	else
		requested=
	fi
	# Resolve the selection against the inventory in tests/Makefile.
	inventory=$(make -s -C tests -f "$root/tests/Makefile" \
		srcdir="$root/tests" top_srcdir="$root" top_builddir="$root" inventory) || {
		echo "dev-container: cannot read the test inventory" >&2
		exit 1
	}
	if [ $# -gt 0 ]; then
		names=$(printf '%s\n' "$requested" | tr ',\n\t' '   ' | tr -s ' ' '\n' |
			sed 's/^ //;s/ $//' | grep -v '^$' || true)
		if [ -z "$names" ]; then
			echo "dev-container: empty TESTS selection; name tests or omit TESTS for the smoke suite" >&2
			exit 2
		fi
		# The inventory echoes a single line of space-separated names;
		# split it into lines for exact matching.
		known=$(printf '%s\n' $inventory)
		for name in $names; do
			printf '%s\n' "$known" | grep -qx "$name" || {
				echo "dev-container: unknown test '$name'; it is not in the tests/Makefile inventory" >&2
				exit 2
			}
		done
	else
		names=$(make -s -C tests -f "$root/tests/Makefile" \
			srcdir="$root/tests" top_srcdir="$root" top_builddir="$root" inventory-smoke) || {
			echo "dev-container: cannot read the smoke suite" >&2
			exit 1
		}
		echo "smoke suite (no TESTS given):"
		printf '  %s\n' $names
	fi

	ensure_image || exit 1

	# Serialize every write to this worktree's focused build copy — the
	# snapshot sync below included, not just the container run.
	exec 9>> "$cache_dir/focused.lock"
	flock -w "$XMMS_SLOT_WAIT_SECS" 9 || {
		echo "dev-container: timed out after ${XMMS_SLOT_WAIT_SECS}s waiting for the focused cache lock" >&2
		exit 1
	}

	cache=$cache_dir/focused
	# An interrupted earlier build leaves outputs make cannot distrust on
	# its own; wipe once, then rebuild from the current sources.
	if [ -f "$cache/.build-interrupted" ]; then
		echo "previous focused build was interrupted; invalidating the build cache"
		rm -rf "$cache"
	fi
	mkdir -p "$cache"

	if ! snapshot_sources; then
		exit 1
	fi
	# Sync the snapshot into the persistent build copy: updated files are
	# copied over, deleted files are removed by manifest diff, build
	# products are untouched, and runtime state never enters the cache.
	# The old manifest may predate the sorting rule; sort it before comm.
	if [ -f "$cache/.xmms-src-manifest" ]; then
		LC_ALL=C sort "$cache/.xmms-src-manifest" > "$run_dir/manifest.old"
		comm -23 "$run_dir/manifest.old" "$run_dir/sources.new" |
			while IFS= read -r f; do
				rm -rf -- "$cache/$f"
			done
	fi
	rsync -a "$snapshot_dir/" "$cache/"
	cp "$run_dir/sources.new" "$cache/.xmms-src-manifest"

	# Podman reads one assignment per line. Explicit selections use one name per line.
	targets=$(printf '%s' "$names" | tr '\n' ' ')

	# The build runs in the same bounded container run as the tests, with
	# one session bus per run and one Xvfb display per test. Parameters
	# ride in container.env so the inner script stays single-quoted.
	cat > "$run_dir/container.env" <<EOF
TARGETS=$targets
TEST_EXEC_SECS=$XMMS_TEST_EXEC_SECS
FOCUSED_BUILD_JOBS=$XMMS_FOCUSED_BUILD_JOBS
EOF

	# Host-side interrupted stamp: removed only when the build inside
	# finishes, so a timeout or kill invalidates the cache for next time.
	# The stamp lives in the cache (mounted at /src for this run).
	: > "$cache/.build-interrupted"

	# The whole focused run — build and tests in one container — holds
	# the host-wide background container slot. The slot wait is bounded;
	# the run keeps its own 10-minute wall-clock bound.
	prio=${XMMS_BUILD_PRIORITY:-interactive}
	if sched_acquire container "$prio" "test-local:$id"; then
		:
	else
		rc=$?
		if [ "$rc" -eq 124 ]; then
			echo "dev-container: timed out after ${XMMS_SLOT_WAIT_SECS}s waiting for the container build slot; see $XMMS_SCHED_DIR/events.log" >&2
		else
			echo "dev-container: cannot request the container build slot (priority '$prio' is interactive or background)" >&2
		fi
		exit "$rc"
	fi

	focus_script=$(cat <<'EOF'
cd /src
# CI refreshes the tracked generated files so autotools never tries to
# regenerate them in the offline container (release-gates.yml does the
# same before ./configure).
touch aclocal.m4 configure config.h.in Makefile.in xmms/i18n.h.in \
	libxmms/aclocal.m4 libxmms/configure libxmms/config.h.in \
	libxmms/Makefile.in
if [ ! -e config.status ] || [ -n "$(find configure Makefile.in config.h.in -newer config.status -print -quit 2>/dev/null)" ]; then
	./configure || exit 1
fi
make -j"$FOCUSED_BUILD_JOBS" || exit 1
# Binary test targets are not part of the recursive build; script-backed
# ones run through their make target later. Build only the binaries here
# so the make target never runs a script outside its own bound.
for t in $TARGETS; do
	[ -f "tests/$t.sh" ] || make -C tests "$t" || exit 1
done
rm -f .build-interrupted || exit 1
mkdir -p /state/home /state/run /state/tmp /state/logs
dbus-run-session -- bash -ec '
fail=0
: > /state/logs/summary.txt
for t in $TARGETS; do
	if [ -f "tests/$t.sh" ]; then
		if timeout "$TEST_EXEC_SECS" make -C tests "$t" \
			> "/state/logs/$t.log" 2>&1; then
			echo "ok   $t" | tee -a /state/logs/summary.txt
			continue
		fi
	else
		if ( cd tests && timeout "$TEST_EXEC_SECS" xvfb-run -a "./$t" ) \
			> "/state/logs/$t.log" 2>&1; then
			echo "ok   $t" | tee -a /state/logs/summary.txt
			continue
		fi
	fi
	rc=$?
	if [ "$rc" -ge 124 ]; then
		echo "TIMEOUT $t (${TEST_EXEC_SECS}s bound)" | tee -a /state/logs/summary.txt
	else
		echo "FAIL $t (exit $rc)" | tee -a /state/logs/summary.txt
	fi
	fail=1
done
exit $fail
'
EOF
)

	if podman_run "focused container run" "$cache" "$XMMS_FOCUSED_RUN_SECS" "$focus_script"; then
		sched_release container
		rm -f "$cache/.build-interrupted"
		[ -f "$state_dir/logs/summary.txt" ] && cat "$state_dir/logs/summary.txt"
	else
		rc=$?
		sched_release container
		if [ "$rc" -eq 124 ]; then
			# Keep the interrupted stamp: the next focused run wipes
			# the cache instead of trusting truncated outputs.
			echo "dev-container: focused run exceeded ${XMMS_FOCUSED_RUN_SECS}s; killed; build cache invalidated; see $log_dir/focused-container-run.log" >&2
		else
			echo "dev-container: focused container run failed (exit $rc); see $log_dir/focused-container-run.log" >&2
		fi
		exit "$rc"
	fi
}

cmd_gate()
{
	ensure_image || exit 1
	if ! snapshot_sources; then
		exit 1
	fi
	mkdir -p "$state_dir/home" "$state_dir/run" "$state_dir/tmp"

	deadline=$(( $(date +%s) + XMMS_GATE_SECS ))
	remaining()
	{
		left=$(( deadline - $(date +%s) ))
		# Zero or negative hands a fully elapsed bound to the watchdog,
		# which then kills the step immediately.
		[ "$left" -lt 0 ] && left=0
		echo "$left"
	}

	# CI's step sequence, one clean container per step (release-gates.yml).
	# The touch list refreshes tracked generated files so autotools never
	# tries to regenerate them in the offline container.
	touch_step='touch aclocal.m4 configure config.h.in Makefile.in xmms/i18n.h.in \
		libxmms/aclocal.m4 libxmms/configure libxmms/config.h.in \
		libxmms/Makefile.in'
	configure_step="$touch_step"' && ./configure'
	build_step='make -j"$CONTAINER_BUILD_JOBS"'
	check_step='dbus-run-session -- xvfb-run --auto-servernum make check'
	lint_step='make lint'
	distcheck_step='dbus-run-session -- xvfb-run --auto-servernum make distcheck'

	# The gate's container build jobs are capped by the approved host
	# limit, same as a focused run (the quota comes from podman_run).
	cat > "$run_dir/container.env" <<EOF
CONTAINER_BUILD_JOBS=$XMMS_CONTAINER_MAX_JOBS
EOF

	# One gated step: hold the shared background container slot only for
	# the step itself, so a focused test-local from another worktree can
	# interleave between steps instead of waiting out the whole gate.
	# The slot wait is bounded by the smaller of the approved slot wait
	# and the remaining overall budget; the step itself runs against the
	# remaining overall budget, and neither is retried.
	prio=${XMMS_BUILD_PRIORITY:-interactive}
	gated_step()
	{
		label=$1
		inner=$2
		run_secs=$3
		slot_secs=$4
		if sched_acquire container "$prio" "gate-local:$id:$label" "$slot_secs"; then
			:
		else
			return $?
		fi
		rc=0
		podman_run "$label" "$snapshot_dir" "$run_secs" "$inner" || rc=$?
		sched_release container
		return "$rc"
	}

	slot_budget()
	{
		left=$(remaining)
		if [ "$left" -gt "$XMMS_SLOT_WAIT_SECS" ]; then
			echo "$XMMS_SLOT_WAIT_SECS"
		else
			echo "$left"
		fi
	}

	if gated_step gate-configure "$configure_step" "$(remaining)" "$(slot_budget)" &&
		gated_step gate-build "$build_step" "$(remaining)" "$(slot_budget)" &&
		gated_step gate-check "$check_step" "$(remaining)" "$(slot_budget)" &&
		gated_step gate-lint "$lint_step" "$(remaining)" "$(slot_budget)" &&
		gated_step gate-distcheck "$distcheck_step" "$(remaining)" "$(slot_budget)"
	then
		echo "gate-local: all steps green"
	else
		rc=$?
		if [ "$rc" -eq 124 ]; then
			echo "dev-container: gate-local hit a wall-clock bound; killed; see $log_dir" >&2
		else
			echo "dev-container: gate-local failed (exit $rc); see $log_dir" >&2
		fi
		exit "$rc"
	fi
}

case $mode in
	test-local)
		cmd_test_local "$@"
		;;
	gate)
		[ $# -eq 0 ] || {
			echo "usage: dev-container.sh gate" >&2
			exit 2
		}
		cmd_gate
		;;
	*)
		echo "usage: dev-container.sh test-local [TESTS...] | gate" >&2
		exit 2
		;;
esac
