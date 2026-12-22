#!/bin/sh
# Contract tests for the optional Just developer commands
# (xmms-classic-9bj.6.1): static Justfile/helper wiring, doctor
# required/optional reporting, profile setup/build/run, shared scheduler
# serialization, per-worktree locking, ccache configuration and cleanup
# isolation. Doctor scenarios use only shell-builtin utilities plus stubs,
# so they run in the pinned CI image. Dynamic just scenarios are reported
# as skipped there because the image has no just, meson, ninja or git.
#
# Run from make check or directly: tests/test-dev-just.sh <top_srcdir>
set -eu

srcdir=$(cd "${1:?usage: tests/test-dev-just.sh <top_srcdir>}" && pwd -P)
tools=$srcdir/tools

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

require_file()
{
	if test -f "$srcdir/$1"; then
		ok "includes $1"
	else
		not_ok "includes $1"
	fi
}

require_text()
{
	file=$1
	text=$2
	description=$3
	if test -f "$srcdir/$file" && grep -F -- "$text" "$srcdir/$file" >/dev/null; then
		ok "$description"
	else
		not_ok "$description"
	fi
}

for file in \
	Justfile \
	tools/dev-doctor.sh \
	tools/dev-just.sh \
	tools/dev-meson.sh
do
	require_file "$file"
done

require_text Justfile 'doctor:' 'exposes doctor in the Justfile'
require_text Justfile 'setup profile="debug":' 'exposes setup in the Justfile'
require_text Justfile 'build profile="debug":' 'exposes build in the Justfile'
require_text Justfile 'run *args:' 'exposes run in the Justfile'
require_text Justfile 'clean profile="debug":' 'exposes clean in the Justfile'
require_text Justfile 'distclean:' 'exposes distclean in the Justfile'
require_text Justfile '@just --list' 'lists commands when just runs without arguments'

require_text tools/dev-just.sh 'dev-scheduler.sh' \
	'routes just operations through the shared scheduler helper'
require_text tools/dev-just.sh 'dev-bounds.sh' \
	'uses the shared ten-minute bounds'
require_text tools/dev-just.sh 'worktree-profile.sh' \
	'preserves the worktree development profile'
require_text tools/dev-just.sh 'cap_jobs' \
	'applies the approved hard job cap'
require_text tools/dev-just.sh 'native-build.lock' \
	'serializes writes per worktree build directory'
require_text tools/dev-just.sh 'bounded_log' \
	'runs builds and cleanup through bounded logs'
require_text tools/dev-just.sh 'XMMS_USER_DIR=' \
	'launches the player with the worktree user directory'
require_text tools/dev-just.sh 'XMMS_SOCKET_ABSTRACT' \
	'clears the abstract control socket flag for launches'
require_text tools/dev-meson.sh 'debug release debugoptimized asan ubsan coverage ci' \
	'supports the documented Meson build profiles'
require_text tools/dev-meson.sh 'CCACHE_BASEDIR' \
	'sets the shared ccache basedir'
require_text tools/dev-doctor.sh '1.3.2' \
	'requires Meson 1.3.2 or newer'
require_text tools/dev-doctor.sh 'sudo apt install' \
	'prints Ubuntu install suggestions without installing'
require_text Makefile.am 'Justfile' 'distributes the Justfile'
require_text Makefile.am 'tools/dev-just.sh' 'distributes the Just helper'
require_text Makefile.am 'tools/dev-doctor.sh' 'distributes the doctor helper'
require_text Makefile.am 'tools/dev-meson.sh' 'distributes the Meson profile helper'
require_text Makefile.am 'tests/test-dev-just.sh' 'distributes the Just contract test'
require_text Makefile.in 'Justfile' 'ships the Justfile in the generated distribution list'
require_text Makefile.in 'tools/dev-just.sh' 'ships the Just helper in the generated distribution list'
require_text Makefile.in 'tools/dev-doctor.sh' 'ships the doctor helper in the generated distribution list'
require_text Makefile.in 'tools/dev-meson.sh' 'ships the Meson profile helper in the generated distribution list'
require_text Makefile.in 'tests/test-dev-just.sh' 'ships the Just contract test in the generated distribution list'

dir=$(mktemp -d "${TMPDIR:-/tmp}/xmms-just-test.XXXXXX")
trap 'rm -rf "$dir"' EXIT INT TERM

# --- doctor contract scenarios ------------------------------------------
doctor_bin=$dir/doctor-bin
mkdir -p "$doctor_bin"

cat > "$doctor_bin/meson" <<'EOF'
#!/bin/sh
if [ "${1:-}" = --version ]; then
	printf '1.10.1\n'
	exit 0
fi
exit 1
EOF
cat > "$doctor_bin/ninja" <<'EOF'
#!/bin/sh
if [ "${1:-}" = --version ]; then
	printf '1.13.2\n'
	exit 0
fi
exit 1
EOF
cat > "$doctor_bin/cc" <<'EOF'
#!/bin/sh
exit 0
EOF
cat > "$doctor_bin/pkg-config" <<'EOF'
#!/bin/sh
case ${1:-} in
	--modversion)
		case ${2:-} in
			gtk4) printf '4.24.1\n' ;;
			glib-2.0|gmodule-2.0) printf '2.90.0\n' ;;
			epoxy) printf '1.5.10\n' ;;
			x11) printf '1.8.13\n' ;;
			xext) printf '1.3.4\n' ;;
			zlib) printf '1.3.2\n' ;;
			*) exit 1 ;;
		esac
		;;
	--atleast-version=*)
		case ${2:-} in
			gtk4|glib-2.0) exit 0 ;;
			*) exit 1 ;;
		esac
		;;
	--exists)
		case ${2:-} in
			gtk4|glib-2.0|gmodule-2.0|epoxy|x11|xext|zlib) exit 0 ;;
			*) exit 1 ;;
		esac
		;;
	*) exit 1 ;;
esac
EOF
chmod +x "$doctor_bin/meson" "$doctor_bin/ninja" "$doctor_bin/cc" "$doctor_bin/pkg-config"

rc=0
out=$(PATH="$doctor_bin" /bin/sh "$tools/dev-just.sh" doctor 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'meson 1.10.1 (>= 1.3.2)' &&
	printf '%s\n' "$out" | grep -q 'gtk4 4.24.1 (>= 4.10)' &&
	printf '%s\n' "$out" | grep -q 'missing optional: ccache' &&
	printf '%s\n' "$out" | grep -q 'missing optional: clangd' &&
	printf '%s\n' "$out" | grep -q 'Ubuntu install suggestion for optional items: sudo apt install'; then
	ok "doctor exits 0 with optional tools absent and reports suggestions"
else
	not_ok "doctor exits 0 with optional tools absent and reports suggestions (rc $rc)"
fi

empty_bin=$dir/empty-bin
mkdir -p "$empty_bin"
rc=0
out=$(PATH="$empty_bin" /bin/sh "$tools/dev-just.sh" doctor 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'MISSING required: meson' &&
	printf '%s\n' "$out" | grep -q 'MISSING required: ninja' &&
	printf '%s\n' "$out" | grep -q 'MISSING required: C compiler' &&
	printf '%s\n' "$out" | grep -q 'MISSING required: pkg-config' &&
	printf '%s\n' "$out" | grep -q 'sudo apt install'; then
	ok "doctor exits nonzero when required tools are missing"
else
	not_ok "doctor exits nonzero when required tools are missing (rc $rc)"
fi

old_bin=$dir/old-bin
cp -R "$doctor_bin" "$old_bin"
cat > "$old_bin/meson" <<'EOF'
#!/bin/sh
if [ "${1:-}" = --version ]; then
	printf '1.2.0\n'
	exit 0
fi
exit 1
EOF
chmod +x "$old_bin/meson"
rc=0
out=$(PATH="$old_bin" /bin/sh "$tools/dev-just.sh" doctor 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'meson 1.2.0 (need >= 1.3.2)'; then
	ok "doctor rejects Meson older than 1.3.2"
else
	not_ok "doctor rejects Meson older than 1.3.2 (rc $rc)"
fi

# --- dynamic just scenarios ---------------------------------------------
have_just=0
if command -v just >/dev/null 2>&1 &&
	command -v git >/dev/null 2>&1 &&
	command -v flock >/dev/null 2>&1 &&
	command -v timeout >/dev/null 2>&1; then
	have_just=1
fi

if [ "$have_just" -eq 0 ]; then
	ok "just lists commands (skipped: just or required host tools not available)"
	ok "just build auto-configures a missing profile (skipped: just or required host tools not available)"
	ok "second just build skips setup and is incremental (skipped: just or required host tools not available)"
	ok "just build caps jobs at the native slot limit (skipped: just or required host tools not available)"
	ok "just profile selection preserves the worktree development profile (skipped: just or required host tools not available)"
	ok "just run launches with the worktree profile and releases the slot (skipped: just or required host tools not available)"
	ok "just clean only runs meson clean for the selected profile (skipped: just or required host tools not available)"
	ok "just distclean removes only known profile directories (skipped: just or required host tools not available)"
	ok "just build uses shared ccache when installed and uncached otherwise (skipped: just or required host tools not available)"
	ok "concurrent just builds serialize on the shared native slot (skipped: just or required host tools not available)"
	ok "concurrent just builds on one worktree wait for the build lock (skipped: just or required host tools not available)"
else
	fakebin=$dir/fakebin
	ccache_bin=$dir/ccache-bin
	mkdir -p "$fakebin" "$ccache_bin"

	cat > "$fakebin/ninja" <<'EOF'
#!/bin/sh
printf '1.13.2\n'
EOF

	cat > "$fakebin/meson" <<'EOF'
#!/bin/sh
{
	printf 'meson'
	for a in "$@"; do printf ' %s' "$a"; done
	printf '\n'
	printf 'env CC=%s CCACHE_DIR=%s CCACHE_BASEDIR=%s CCACHE_DISABLE=%s\n' \
		"${CC:-}" "${CCACHE_DIR:-}" "${CCACHE_BASEDIR:-}" "${CCACHE_DISABLE:-}"
} >> "$STUB_LOG"
case ${1:-} in
	setup)
		shift
		case ${1:-} in
			--reconfigure) shift ;;
		esac
		bdir=$1
		mkdir -p "$bdir/xmms"
		: > "$bdir/build.ninja"
		cat > "$bdir/xmms/xmms-classic" <<'PLAYER'
#!/bin/sh
printf 'args=%s\n' "$*"
printf 'XMMS_USER_DIR=%s\n' "${XMMS_USER_DIR:-}"
printf 'TMPDIR=%s\n' "${TMPDIR:-}"
if [ "${XMMS_SOCKET_ABSTRACT+x}" = x ]; then
	printf 'XMMS_SOCKET_ABSTRACT=%s\n' "$XMMS_SOCKET_ABSTRACT"
else
	printf 'XMMS_SOCKET_ABSTRACT=unset\n'
fi
if [ -e "${XMMS_SCHED_DIR:-/nonexistent}/native.holder" ]; then
	printf 'slot=held\n'
else
	printf 'slot=released\n'
fi
exit 0
PLAYER
		chmod +x "$bdir/xmms/xmms-classic"
		;;
	compile)
		clean=0
		for a in "$@"; do
			[ "$a" = --clean ] && clean=1
		done
		if [ "$clean" -eq 1 ]; then
			exit 0
		fi
		if [ -n "${STUB_SLEEP:-}" ]; then
			if [ -n "${XMMS_SCHED_DIR:-}" ] &&
				! mkdir "$XMMS_SCHED_DIR/stub-active" 2>/dev/null; then
				printf 'OVERLAP\n' >> "$STUB_LOG"
			fi
			sleep "$STUB_SLEEP"
			if [ -n "${XMMS_SCHED_DIR:-}" ]; then
				rmdir "$XMMS_SCHED_DIR/stub-active" 2>/dev/null || :
			fi
		fi
		;;
esac
exit 0
EOF
	cp "$fakebin/meson" "$fakebin/ninja" "$ccache_bin/"
	cat > "$ccache_bin/ccache" <<'EOF'
#!/bin/sh
exec "$@"
EOF
	chmod +x "$fakebin/meson" "$fakebin/ninja" \
		"$ccache_bin/meson" "$ccache_bin/ninja" "$ccache_bin/ccache"

	# Helpers copy the Justfile and symlink the source tools into throwaway
	# Git repositories, exactly as a checkout would expose them.
	make_repo()
	{
		_repo=$1
		mkdir -p "$_repo"
		git init -q -b main "$_repo"
		cp "$srcdir/Justfile" "$_repo/Justfile"
		ln -s "$tools" "$_repo/tools"
	}

	STUB_LOG=$dir/stub.log
	: > "$STUB_LOG"
	export STUB_LOG
	unset XMMS_BUILD_JOBS CCACHE_DISABLE CCACHE_DIR CCACHE_BASEDIR CC 2>/dev/null || :
	# Force the deterministic uncached path without depending on whether the
	# host has ccache installed; the ccache scenarios below enable it.
	export XMMS_CCACHE=0

	run_just_in()
	{
		_r=$1
		_f=$2
		_d=$3
		_c=$4
		_s=$5
		shift 5
		(
			cd "$_r" || exit 1
			unset CCACHE_DISABLE CCACHE_DIR CCACHE_BASEDIR CC 2>/dev/null || :
			PATH="$_f:$PATH" \
			XDG_DATA_HOME="$_d" \
			XDG_CACHE_HOME="$_c" \
			XMMS_SCHED_DIR="$_s" \
			just "$@"
		)
	}

	# Listing contract.
	repo_a=$dir/repo-a
	make_repo "$repo_a"
	data_a=$dir/data-a
	cache_a=$dir/cache-a
	sched_a=$dir/sched-a
	rc=0
	out=$(run_just_in "$repo_a" "$fakebin" "$data_a" "$cache_a" "$sched_a" 2>&1) || rc=$?
	if [ "$rc" -eq 0 ] &&
		printf '%s\n' "$out" | grep -q 'doctor' &&
		printf '%s\n' "$out" | grep -q 'distclean'; then
		ok "just lists commands"
	else
		not_ok "just lists commands (rc $rc)"
	fi

	# First build auto-configures missing build/debug.
	rc=0
	run_just_in "$repo_a" "$fakebin" "$data_a" "$cache_a" "$sched_a" \
		build debug > "$dir/build1.out" 2>&1 || rc=$?
	setup_count1=$(grep -c '^meson setup ' "$STUB_LOG" || :)
	compile_count1=$(grep -c '^meson compile ' "$STUB_LOG" || :)
	if [ "$rc" -eq 0 ] &&
		[ -f "$repo_a/build/debug/build.ninja" ] &&
		[ "$setup_count1" -eq 1 ] &&
		[ "$compile_count1" -eq 1 ] &&
		grep -q 'env CC=cc .*CCACHE_DISABLE=1' "$STUB_LOG"; then
		ok "just build auto-configures a missing profile"
	else
		not_ok "just build auto-configures a missing profile (rc $rc, setup $setup_count1, compile $compile_count1)"
	fi

	found_log=
	for f in "$data_a"/xmms-classic/worktree-profiles/*/logs/*-meson-debug-build.log; do
		if [ -f "$f" ]; then
			found_log=1
		fi
	done
	if [ "$found_log" = 1 ] &&
		grep -q 'start: meson build (debug)' "$data_a"/xmms-classic/worktree-profiles/*/logs/*-meson-debug-build.log; then
		ok "just build keeps bounded diagnostic logs in the worktree profile"
	else
		not_ok "just build keeps bounded diagnostic logs in the worktree profile"
	fi

	# Second build is a no-change compile without re-running setup.
	rc=0
	run_just_in "$repo_a" "$fakebin" "$data_a" "$cache_a" "$sched_a" \
		build debug > "$dir/build2.out" 2>&1 || rc=$?
	setup_count2=$(grep -c '^meson setup ' "$STUB_LOG" || :)
	compile_count2=$(grep -c '^meson compile ' "$STUB_LOG" || :)
	if [ "$rc" -eq 0 ] &&
		[ "$setup_count2" -eq "$setup_count1" ] &&
		[ "$compile_count2" -eq $((compile_count1 + 1)) ] &&
		grep -q 'build is up to date' "$dir/build2.out"; then
		ok "second just build skips setup and is incremental"
	else
		not_ok "second just build skips setup and is incremental (rc $rc, setup $setup_count2, compile $compile_count2)"
	fi

	# Jobs cap: an override may lower the approved six-job native limit,
	# never raise it.
	: > "$STUB_LOG"
	export XMMS_BUILD_JOBS=99
	rc=0
	run_just_in "$repo_a" "$fakebin" "$data_a" "$cache_a" "$sched_a" \
		build debug > "$dir/build-jobs.out" 2>&1 || rc=$?
	unset XMMS_BUILD_JOBS
	jobs_six=0
	if grep -q '^meson compile .* -j 6$' "$STUB_LOG"; then
		jobs_six=1
	fi
	: > "$STUB_LOG"
	export XMMS_BUILD_JOBS=2
	rc2=0
	run_just_in "$repo_a" "$fakebin" "$data_a" "$cache_a" "$sched_a" \
		build debug > "$dir/build-jobs2.out" 2>&1 || rc2=$?
	unset XMMS_BUILD_JOBS
	jobs_two=0
	if grep -q '^meson compile .* -j 2$' "$STUB_LOG"; then
		jobs_two=1
	fi
	if [ "$rc" -eq 0 ] && [ "$rc2" -eq 0 ] &&
		[ "$jobs_six" = 1 ] && [ "$jobs_two" = 1 ]; then
		ok "just build caps jobs at the native slot limit"
	else
		not_ok "just build caps jobs at the native slot limit (rc $rc/$rc2)"
	fi

	# Selecting another profile keeps the same worktree development profile.
	profile_id=
	for d in "$data_a"/xmms-classic/worktree-profiles/*; do
		if [ -d "$d" ]; then
			profile_id=${d##*/}
		fi
	done
	: > "$STUB_LOG"
	rc=0
	run_just_in "$repo_a" "$fakebin" "$data_a" "$cache_a" "$sched_a" \
		setup release > "$dir/setup-release.out" 2>&1 || rc=$?
	profile_id_after=
	for d in "$data_a"/xmms-classic/worktree-profiles/*; do
		if [ -d "$d" ]; then
			profile_id_after=${d##*/}
		fi
	done
	if [ "$rc" -eq 0 ] &&
		[ -f "$repo_a/build/release/build.ninja" ] &&
		[ -n "$profile_id" ] && [ "$profile_id" = "$profile_id_after" ] &&
		grep -q '^meson setup .*build/release .*--buildtype=release$' "$STUB_LOG"; then
		ok "just profile selection preserves the worktree development profile"
	else
		not_ok "just profile selection preserves the worktree development profile (rc $rc)"
	fi

	# just run builds, releases the slot, then execs the player with the
	# worktree profile environment and passed arguments.
	: > "$STUB_LOG"
	export XMMS_SOCKET_ABSTRACT=1
	rc=0
	out=$(run_just_in "$repo_a" "$fakebin" "$data_a" "$cache_a" "$sched_a" \
		run debug --version 'two words' 2>&1) || rc=$?
	unset XMMS_SOCKET_ABSTRACT
	if [ "$rc" -eq 0 ] &&
		printf '%s\n' "$out" | grep -q '^args=--version two words$' &&
		printf '%s\n' "$out" | grep -q "^XMMS_USER_DIR=$data_a/xmms-classic/worktree-profiles/$profile_id/user$" &&
		printf '%s\n' "$out" | grep -q "^TMPDIR=$data_a/xmms-classic/worktree-profiles/$profile_id/tmp$" &&
		printf '%s\n' "$out" | grep -q '^XMMS_SOCKET_ABSTRACT=unset$' &&
		printf '%s\n' "$out" | grep -q '^slot=released$' &&
		grep -q 'acquire native .*owner=just-run:' "$sched_a/events.log" &&
		grep -q 'release native owner=just-run:' "$sched_a/events.log"; then
		ok "just run launches with the worktree profile and releases the slot"
	else
		not_ok "just run launches with the worktree profile and releases the slot (rc $rc)"
	fi

	# just clean invokes meson clean only for the selected profile and
	# leaves unrelated files, other profiles and the profile data alone.
	mkdir -p "$repo_a/build/custom" "$repo_a/build/debug"
	printf 'keep\n' > "$repo_a/build/debug/unrelated.txt"
	printf 'keep\n' > "$repo_a/build/release/keep.txt"
	printf 'keep\n' > "$repo_a/build/custom/keep.txt"
	printf 'keep\n' > "$repo_a/build/unrelated.txt"
	printf 'settings\n' > "$data_a/xmms-classic/worktree-profiles/$profile_id/user/settings.ini"
	: > "$STUB_LOG"
	rc=0
	run_just_in "$repo_a" "$fakebin" "$data_a" "$cache_a" "$sched_a" \
		clean debug > "$dir/clean.out" 2>&1 || rc=$?
	if [ "$rc" -eq 0 ] &&
		grep -q '^meson compile -C .*build/debug --clean$' "$STUB_LOG" &&
		! grep -q 'build/release --clean' "$STUB_LOG" &&
		[ -f "$repo_a/build/debug/unrelated.txt" ] &&
		[ -f "$repo_a/build/release/keep.txt" ] &&
		[ -f "$repo_a/build/custom/keep.txt" ] &&
		[ -f "$repo_a/build/unrelated.txt" ] &&
		[ -f "$data_a/xmms-classic/worktree-profiles/$profile_id/user/settings.ini" ]; then
		ok "just clean only runs meson clean for the selected profile"
	else
		not_ok "just clean only runs meson clean for the selected profile (rc $rc)"
	fi

	# just distclean removes only known profile directories.
	mkdir -p "$repo_a/build/ci" "$repo_a/build/ubsan" "$repo_a/build/asan"
	printf 'x\n' > "$repo_a/build/ci/marker"
	printf 'x\n' > "$repo_a/build/ubsan/marker"
	printf 'x\n' > "$repo_a/build/asan/marker"
	printf 'cache\n' > "$cache_a/marker"
	rc=0
	run_just_in "$repo_a" "$fakebin" "$data_a" "$cache_a" "$sched_a" \
		distclean > "$dir/distclean.out" 2>&1 || rc=$?
	if [ "$rc" -eq 0 ] &&
		[ ! -e "$repo_a/build/debug" ] &&
		[ ! -e "$repo_a/build/release" ] &&
		[ ! -e "$repo_a/build/ci" ] &&
		[ ! -e "$repo_a/build/ubsan" ] &&
		[ ! -e "$repo_a/build/asan" ] &&
		[ -f "$repo_a/build/custom/keep.txt" ] &&
		[ -f "$repo_a/build/unrelated.txt" ] &&
		[ -f "$data_a/xmms-classic/worktree-profiles/$profile_id/user/settings.ini" ] &&
		[ -f "$data_a/xmms-classic/worktree-profiles/$profile_id/meta.conf" ] &&
		[ -f "$cache_a/marker" ]; then
		ok "just distclean removes only known profile directories"
	else
		not_ok "just distclean removes only known profile directories (rc $rc)"
	fi

	# Shared ccache storage when ccache is installed; ci and XMMS_CCACHE=0
	# use the uncached path.
	unset XMMS_CCACHE
	repo_cc=$dir/repo-cc
	make_repo "$repo_cc"
	: > "$STUB_LOG"
	rc=0
	run_just_in "$repo_cc" "$ccache_bin" "$dir/data-cc" "$dir/cache-cc" "$dir/sched-cc" \
		setup debug > "$dir/setup-cc.out" 2>&1 || rc=$?
	cached=0
	if [ "$rc" -eq 0 ] &&
		grep -F -q "env CC=ccache cc CCACHE_DIR=$dir/cache-cc/ccache CCACHE_BASEDIR=$repo_cc CCACHE_DISABLE=" "$STUB_LOG"; then
		cached=1
	fi
	: > "$STUB_LOG"
	export XMMS_CCACHE_DIR="$dir/custom-ccache"
	rc2=0
	run_just_in "$repo_cc" "$ccache_bin" "$dir/data-cc" "$dir/cache-cc" "$dir/sched-cc" \
		setup release > "$dir/setup-cc2.out" 2>&1 || rc2=$?
	unset XMMS_CCACHE_DIR
	custom=0
	if [ "$rc2" -eq 0 ] &&
		grep -q "CCACHE_DIR=$dir/custom-ccache" "$STUB_LOG"; then
		custom=1
	fi
	: > "$STUB_LOG"
	rc3=0
	run_just_in "$repo_cc" "$ccache_bin" "$dir/data-cc" "$dir/cache-cc" "$dir/sched-cc" \
		setup ci > "$dir/setup-ci.out" 2>&1 || rc3=$?
	ci_uncached=0
	if [ "$rc3" -eq 0 ] &&
		grep -q 'env CC=cc .*CCACHE_DISABLE=1' "$STUB_LOG"; then
		ci_uncached=1
	fi
	: > "$STUB_LOG"
	export XMMS_CCACHE=0
	rc4=0
	run_just_in "$repo_cc" "$ccache_bin" "$dir/data-cc" "$dir/cache-cc" "$dir/sched-cc" \
		setup debugoptimized > "$dir/setup-uncached.out" 2>&1 || rc4=$?
	unset XMMS_CCACHE
	env_uncached=0
	if [ "$rc4" -eq 0 ] &&
		grep -q 'env CC=cc .*CCACHE_DISABLE=1' "$STUB_LOG"; then
		env_uncached=1
	fi
	if [ "$cached" = 1 ] && [ "$custom" = 1 ] &&
		[ "$ci_uncached" = 1 ] && [ "$env_uncached" = 1 ]; then
		ok "just build uses shared ccache when installed and uncached otherwise"
	else
		not_ok "just build uses shared ccache when installed and uncached otherwise (cached=$cached custom=$custom ci=$ci_uncached env=$env_uncached)"
	fi

	# Concurrent worktrees share the single native slot and serialize.
	conc_a=$dir/conc-a
	conc_b=$dir/conc-b
	make_repo "$conc_a"
	make_repo "$conc_b"
	conc_sched=$dir/sched-conc
	export STUB_LOG="$dir/conc.log"
	: > "$STUB_LOG"
	export STUB_SLEEP=2
	(
		run_just_in "$conc_a" "$fakebin" "$dir/data-conc-a" "$dir/cache-conc-a" \
			"$conc_sched" build debug
	) > "$dir/conc-a.out" 2>&1 &
	pid_a=$!
	sleep 0.3
	(
		run_just_in "$conc_b" "$fakebin" "$dir/data-conc-b" "$dir/cache-conc-b" \
			"$conc_sched" build debug
	) > "$dir/conc-b.out" 2>&1 &
	pid_b=$!
	rc_a=0
	rc_b=0
	wait "$pid_a" || rc_a=$?
	wait "$pid_b" || rc_b=$?
	unset STUB_SLEEP
	acquires=$(grep -c 'acquire native .*owner=just-build:' "$conc_sched/events.log" || :)
	releases=$(grep -c 'release native owner=just-build:' "$conc_sched/events.log" || :)
	waited=$(grep -c 'acquire native .*owner=just-build:.*waited=[1-9]' "$conc_sched/events.log" || :)
	overlap=$(grep -c '^OVERLAP$' "$STUB_LOG" || :)
	if [ "$rc_a" -eq 0 ] && [ "$rc_b" -eq 0 ] &&
		[ -f "$conc_a/build/debug/build.ninja" ] &&
		[ -f "$conc_b/build/debug/build.ninja" ] &&
		[ "$acquires" -eq 2 ] && [ "$releases" -eq 2 ] &&
		[ "$waited" -ge 1 ] && [ "$overlap" -eq 0 ]; then
		ok "concurrent just builds serialize on the shared native slot"
	else
		not_ok "concurrent just builds serialize on the shared native slot (rc $rc_a/$rc_b, acquire $acquires, release $releases, waited $waited, overlap $overlap)"
	fi
	export STUB_LOG="$dir/stub.log"

	# The per-worktree build lock serializes writes even on a free slot.
	lock=
	for f in "$cache_a"/xmms-classic/worktree-profiles/*/native-build.lock; do
		if [ -e "$f" ]; then
			lock=$f
		fi
	done
	if [ -n "$lock" ]; then
		(
			exec 9>> "$lock"
			flock 9
			sleep 2
		) &
		locker=$!
		sleep 0.2
		export XMMS_SLOT_WAIT_SECS=1
		rc=0
		out=$(run_just_in "$repo_a" "$fakebin" "$data_a" "$cache_a" "$sched_a" \
			build debug 2>&1) || rc=$?
		unset XMMS_SLOT_WAIT_SECS
		kill "$locker" 2>/dev/null || :
		wait "$locker" 2>/dev/null || :
		if [ "$rc" -ne 0 ] &&
			printf '%s\n' "$out" | grep -q 'waiting for the native build lock'; then
			ok "concurrent just builds on one worktree wait for the build lock"
		else
			not_ok "concurrent just builds on one worktree wait for the build lock (rc $rc)"
		fi
	else
		not_ok "concurrent just builds on one worktree wait for the build lock (missing lock file)"
	fi
fi

if test "$failures" -ne 0; then
	echo "$failures Just command checks failed" >&2
	exit 1
fi
