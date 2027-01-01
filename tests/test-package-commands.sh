#!/bin/sh
# Contract tests for the shared packaging commands and artifact layout
# (xmms-classic-9bj.8.6). Static wiring checks always run; dynamic checks
# use throwaway roots and staged fixtures so they never touch packager state.
set -u

srcdir=$(CDPATH='' cd -- "${1:?usage: tests/test-package-commands.sh <top_srcdir>}" && pwd -P)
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
	if test -f "$srcdir/$file" &&
		grep -F -- "$text" "$srcdir/$file" >/dev/null; then
		ok "$description"
	else
		not_ok "$description"
	fi
}

for file in \
	Justfile \
	.gitignore \
	meson.build \
	docs/PACKAGING.md \
	docs/dev-profiles.md \
	tools/package.sh \
	tools/package-smoke.sh \
	tests/test-package-commands.sh
do
	require_file "$file"
done

require_text Justfile 'package format:' \
	'exposes the shared package format command'
require_text Justfile 'tools/package.sh package "$1"' \
	'routes just package through the shared helper'
require_text Justfile 'package-check format:' \
	'exposes package tool checks'
require_text Justfile 'package-clean format="all":' \
	'exposes constrained package cleanup'
require_text Justfile 'dist *args:' \
	'keeps the existing just dist entry point'
require_text .gitignore '/dist/' \
	'ignores generated dist artifacts'
for file in tools/package.sh tools/package-smoke.sh tests/test-package-commands.sh docs/PACKAGING.md; do
	require_file "$file"
done
require_text Justfile 'package format:' 'exposes the shared package recipe'
require_text Justfile 'tools/package.sh package "$1"' 'routes just package through the shared helper'
require_text docs/PACKAGING.md 'just package <format>' \
	'documents the shared package command'
require_text docs/PACKAGING.md 'package-check' \
	'documents tool checks per format'
require_text docs/PACKAGING.md 'package-clean' \
	'documents constrained package cleanup'
require_text docs/PACKAGING.md 'dist/checksums/' \
	'documents the checksum artifact directory'
require_text docs/PACKAGING.md 'dist/reports/' \
	'documents the report artifact directory'
require_text docs/PACKAGING.md 'tools/package-smoke.sh' \
	'documents the shared staged-package smoke helper'
require_text docs/dev-profiles.md 'just package' \
	'documents packaging commands in the Just command reference'
require_text tools/package.sh 'nothing was installed' \
	'reports missing tools without installing them'
require_text tools/package.sh 'package_snap' \
	'wires the Snap recipe into the shared command'
require_text tools/package.sh 'tools/check-snap.sh' \
	'runs the Snap checker from the recipe'
require_text tools/package.sh 'snap-SHA256SUMS' \
	'writes the Snap checksum'
require_text tools/package.sh 'snap-report.txt' \
	'saves the Snap checker report'
require_text docs/PACKAGING.md 'just package snap' \
	'documents the shared Snap package command'
require_text tools/package-smoke.sh 'write_wav_fixture' \
	'generates the shared playback fixture'
require_text tools/package-smoke.sh 'check_playback' \
	'shares the playback smoke check'
require_text tools/package-smoke.sh 'check_discovery' \
	'shares the discovery smoke check'
require_text tools/package-smoke.sh 'check_helpers' \
	'shares the helper smoke check'
require_text tools/package-smoke.sh 'run_removal' \
	'shares the removal smoke check'
require_text tools/package-smoke.sh 'write_wsz_fixture' \
	'generates the shared zipped skin fixture'
require_text tools/package-smoke.sh 'check_skin' \
	'shares the skin smoke check'
require_text tools/package-smoke.sh 'check_cvr_default' \
	'shares the default CoverViewerXP smoke check'
require_text tools/package-smoke.sh 'cvr-default' \
	'accepts the cvr-default smoke check name'
require_text tools/build-deb.sh 'cvr-default' \
	'runs the default CoverViewerXP smoke check for DEBs'
require_text tools/check-appimage.sh 'cvr-default' \
	'runs the default CoverViewerXP smoke check for AppImages'
require_text tools/check-snap.sh 'cvr-default' \
	'runs the default CoverViewerXP smoke check for Snaps'
require_text docs/PACKAGING.md 'cvr-default' \
	'documents the default CoverViewerXP smoke check'
require_text tools/package.sh 'package_appimage' \
	'wires the AppImage recipe into the shared command'
require_text tools/package.sh 'tools/check-appimage.sh' \
	'runs the AppImage checker from the recipe'
require_text tools/package.sh 'appimage-SHA256SUMS' \
	'writes the AppImage checksum'
require_text tools/package.sh 'appimage-report.txt' \
	'saves the AppImage checker report'
require_text tools/package-smoke.sh 'xvfb-run -a' \
	'runs staged smoke checks on a headless Xvfb display'
require_text tools/package-smoke.sh 'ALSA_CONFIG_PATH' \
	'uses a file-backed ALSA null output for playback smoke checks'
require_text tools/package-smoke.sh 'write_alsa_capture_config' \
	'captures decoded PCM during smoke playback checks'
require_text tools/package-smoke.sh 'type null' \
	'configures the null ALSA PCM without a sound card'
require_text tests/meson.build "'test-package-commands'" \
	'registers the packaging command contract test with Meson'
require_text tests/meson.build 'test-package-commands.sh' \
	'runs the packaging command contract test from Meson'
require_text tests/expected-inventory.json '"test-package-commands"' \
	'records the packaging command contract test in the expected inventory'

dir=$(mktemp -d "${TMPDIR:-/tmp}/xmms-package-commands.XXXXXX")
trap 'rm -rf "$dir"' EXIT HUP INT TERM

fixture_repo=$dir/repo
mkdir -p "$fixture_repo"
cp "$srcdir/VERSION" "$fixture_repo/VERSION"
cp "$srcdir/.gitignore" "$fixture_repo/.gitignore"
ln -s "$tools" "$fixture_repo/tools"

make_restricted_bin()
{
	bin=$1
	mkdir -p "$bin"
	ln -s "$(command -v mkdir)" "$bin/mkdir"
	ln -s "$(command -v mktemp)" "$bin/mktemp"
	ln -s "$(command -v rm)" "$bin/rm"
	ln -s "$(command -v tr)" "$bin/tr"
}

stub_tool()
{
	bin=$1
	name=$2
	cat > "$bin/$name" <<'EOF'
#!/bin/sh
exit 0
EOF
	chmod +x "$bin/$name"
}

add_install_stubs()
{
	bin=$1
	for name in sudo apt-get apt snap; do
		cat > "$bin/$name" <<'EOF'
#!/bin/sh
printf '%s %s\n' "${0##*/}" "$*" >> "$INSTALL_LOG"
exit 1
EOF
		chmod +x "$bin/$name"
	done
}

install_log=$dir/install.log
: > "$install_log"
export INSTALL_LOG=$install_log

deb_missing=$dir/deb-missing
make_restricted_bin "$deb_missing"
add_install_stubs "$deb_missing"
for tool in cc dpkg dpkg-architecture dpkg-buildpackage dpkg-deb \
	dpkg-query ldd meson ninja pkg-config python3 readelf tar timeout unzip \
	xvfb-run; do
	stub_tool "$deb_missing" "$tool"
done

rc=0
out=$(PATH="$deb_missing" XMMS_DEB_IN_CONTAINER=1 \
	XMMS_PACKAGE_ROOT="$fixture_repo" \
	/bin/sh "$tools/package.sh" package deb 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'missing required tools for deb: lintian' &&
	printf '%s\n' "$out" | grep -q 'sudo apt install' &&
	printf '%s\n' "$out" | grep -q 'lintian' &&
	printf '%s\n' "$out" | grep -q 'nothing was installed' &&
	[ ! -s "$install_log" ] &&
	[ -d "$fixture_repo/dist/deb" ] &&
	[ -d "$fixture_repo/dist/appimage" ] &&
	[ -d "$fixture_repo/dist/snap" ] &&
	[ -d "$fixture_repo/dist/checksums" ] &&
	[ -d "$fixture_repo/dist/reports" ]; then
	ok "missing deb tool reports actionable diagnostics without installing"
else
	not_ok "missing deb tool reports actionable diagnostics without installing (rc $rc)"
	printf '%s\n' "$out" >&2
fi

appimage_missing=$dir/appimage-missing
make_restricted_bin "$appimage_missing"
add_install_stubs "$appimage_missing"
for tool in file ldd meson ninja pkg-config python3 readelf sha256sum tar curl \
	xvfb-run; do
	stub_tool "$appimage_missing" "$tool"
done
rc=0
out=$(env -u DISPLAY PATH="$appimage_missing" XMMS_APPIMAGE_IN_CONTAINER=1 \
	XMMS_PACKAGE_ROOT="$fixture_repo" \
	/bin/sh "$tools/package.sh" check appimage 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'missing required tools for appimage: unzip' &&
	printf '%s\n' "$out" | grep -q 'sudo apt install unzip' &&
	printf '%s\n' "$out" | grep -q 'nothing was installed' &&
	[ ! -s "$install_log" ]; then
	ok "missing appimage tool reports actionable diagnostics without installing"
else
	not_ok "missing appimage tool reports actionable diagnostics without installing (rc $rc)"
	printf '%s\n' "$out" >&2
fi

appimage_no_display=$dir/appimage-no-display
make_restricted_bin "$appimage_no_display"
add_install_stubs "$appimage_no_display"
for tool in file ldd meson ninja pkg-config python3 readelf sha256sum tar curl \
	unzip; do
	stub_tool "$appimage_no_display" "$tool"
done
rc=0
out=$(env -u DISPLAY PATH="$appimage_no_display" XMMS_APPIMAGE_IN_CONTAINER=1 \
	XMMS_PACKAGE_ROOT="$fixture_repo" \
	/bin/sh "$tools/package.sh" check appimage 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'missing required tools for appimage: xvfb-run' &&
	printf '%s\n' "$out" | grep -q 'sudo apt install xvfb' &&
	printf '%s\n' "$out" | grep -q 'nothing was installed' &&
	[ ! -s "$install_log" ]; then
	ok "missing xvfb-run without DISPLAY reports actionable diagnostics"
else
	not_ok "missing xvfb-run without DISPLAY reports actionable diagnostics (rc $rc)"
	printf '%s\n' "$out" >&2
fi

snap_missing=$dir/snap-missing
make_restricted_bin "$snap_missing"
add_install_stubs "$snap_missing"
for tool in python3 readelf unzip; do
	stub_tool "$snap_missing" "$tool"
done
stub_tool "$snap_missing" unsquashfs
rc=0
out=$(env -u DISPLAY PATH="$snap_missing" XMMS_PACKAGE_ROOT="$fixture_repo" \
	/bin/sh "$tools/package.sh" check snap 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'missing required tools for snap: snapcraft' &&
	printf '%s\n' "$out" | grep -q 'sudo snap install snapcraft --classic' &&
	printf '%s\n' "$out" | grep -q 'nothing was installed' &&
	[ ! -s "$install_log" ]; then
	ok "missing snap tool reports actionable diagnostics without installing"
else
	not_ok "missing snap tool reports actionable diagnostics without installing (rc $rc)"
	printf '%s\n' "$out" >&2
fi

snap_no_display=$dir/snap-no-display
make_restricted_bin "$snap_no_display"
add_install_stubs "$snap_no_display"
for tool in python3 readelf snapcraft unsquashfs unzip; do
	stub_tool "$snap_no_display" "$tool"
done
stub_tool "$snap_no_display" sha256sum
rc=0
out=$(DISPLAY=:fixture PATH="$snap_no_display" XMMS_PACKAGE_ROOT="$fixture_repo" \
	/bin/sh "$tools/package.sh" check snap 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'missing required tools for snap: xvfb-run' &&
	printf '%s\n' "$out" | grep -q 'sudo apt install xvfb' &&
	printf '%s\n' "$out" | grep -q 'nothing was installed' &&
	[ ! -s "$install_log" ]; then
	ok "missing snap xvfb-run reports actionable diagnostics even with DISPLAY set"
else
	not_ok "missing snap xvfb-run reports actionable diagnostics even with DISPLAY set (rc $rc)"
	printf '%s\n' "$out" >&2
fi

deb_ready=$dir/deb-ready
make_restricted_bin "$deb_ready"
add_install_stubs "$deb_ready"
for tool in cc dpkg dpkg-architecture dpkg-buildpackage dpkg-deb \
	dpkg-query ldd lintian meson ninja pkg-config python3 readelf tar timeout \
	unzip xvfb-run; do
	stub_tool "$deb_ready" "$tool"
done
rc=0
out=$(PATH="$deb_ready" XMMS_DEB_IN_CONTAINER=1 \
	XMMS_PACKAGE_ROOT="$fixture_repo" \
	/bin/sh "$tools/package.sh" check deb 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'required tools for deb are present' &&
	[ ! -s "$install_log" ]; then
	ok "reports when a format's required tools are present"
else
	not_ok "reports when a format's required tools are present (rc $rc)"
	printf '%s\n' "$out" >&2
fi

rc=0
out=$(PATH="$deb_ready" XMMS_PACKAGE_ROOT="$fixture_repo" \
	/bin/sh "$tools/package.sh" package bogus 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q "unknown format 'bogus'"; then
	ok "unknown package format fails clearly after validation"
else
	not_ok "unknown package format fails clearly after validation (rc $rc)"
	printf '%s\n' "$out" >&2
fi

appimage_ready=$dir/appimage-ready
make_restricted_bin "$appimage_ready"
add_install_stubs "$appimage_ready"
for tool in file ldd meson ninja pkg-config python3 readelf tar unzip curl \
	xvfb-run; do
	stub_tool "$appimage_ready" "$tool"
done
for tool in cat dirname mktemp sed sha256sum tr; do
	ln -s "$(command -v "$tool")" "$appimage_ready/$tool"
done
for tool in mkdir rm; do
	ln -sf "$(command -v "$tool")" "$appimage_ready/$tool"
done

appimage_repo=$dir/appimage-repo
version=$(sed -n '1p' "$srcdir/VERSION")
mkdir -p "$appimage_repo/tools"
cp "$srcdir/VERSION" "$appimage_repo/VERSION"
ln -s "$tools/package.sh" "$appimage_repo/tools/package.sh"
cat > "$appimage_repo/tools/source-archive.sh" <<'EOF'
#!/bin/sh
set -eu
[ "$1" = create ]
mkdir -p "$(dirname "$2")"
printf 'archive\n' > "$2"
EOF
cat > "$appimage_repo/tools/build-appimage.sh" <<'EOF'
#!/bin/sh
set -eu
version=$1
archive=$2
output=$3
[ -f "$archive" ]
mkdir -p "$output"
printf 'appimage\n' > "$output/xmms-classic_${version}_amd64.AppImage"
EOF
cat > "$appimage_repo/tools/check-appimage.sh" <<'EOF'
#!/bin/sh
set -eu
root=$1
dir=$2
version=$(sed -n '1p' "$root/VERSION")
[ -f "$dir/xmms-classic_${version}_amd64.AppImage" ]
printf 'ok - appimage fixture check\n'
EOF
chmod +x "$appimage_repo/tools/source-archive.sh" \
	"$appimage_repo/tools/build-appimage.sh" \
	"$appimage_repo/tools/check-appimage.sh"

rc=0
out=$(env -u DISPLAY PATH="$appimage_ready" XMMS_APPIMAGE_IN_CONTAINER=1 \
	XMMS_PACKAGE_ROOT="$appimage_repo" \
	/bin/sh "$tools/package.sh" package appimage 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	[ -f "$appimage_repo/dist/appimage/xmms-classic_${version}_amd64.AppImage" ] &&
	[ -f "$appimage_repo/dist/checksums/appimage-SHA256SUMS" ] &&
	(cd "$appimage_repo/dist/appimage" &&
		sha256sum --check ../checksums/appimage-SHA256SUMS >/dev/null) &&
	[ -f "$appimage_repo/dist/reports/appimage-report.txt" ] &&
	grep -q 'ok - appimage fixture check' \
		"$appimage_repo/dist/reports/appimage-report.txt" &&
	printf '%s\n' "$out" | grep -q 'ok - appimage fixture check'; then
	ok "AppImage recipe creates the artifact, checksum, and report"
else
	not_ok "AppImage recipe creates the artifact, checksum, and report (rc $rc)"
	printf '%s\n' "$out" >&2
fi

snap_ready=$dir/snap-ready
make_restricted_bin "$snap_ready"
add_install_stubs "$snap_ready"
for tool in python3 readelf snapcraft unsquashfs unzip xvfb-run; do
	stub_tool "$snap_ready" "$tool"
done
for tool in cat sed sha256sum tr; do
	ln -s "$(command -v "$tool")" "$snap_ready/$tool"
done
for tool in mkdir rm; do
	ln -sf "$(command -v "$tool")" "$snap_ready/$tool"
done

snap_repo=$dir/snap-repo
mkdir -p "$snap_repo/tools"
cp "$srcdir/VERSION" "$snap_repo/VERSION"
ln -s "$tools/package.sh" "$snap_repo/tools/package.sh"
cat > "$snap_repo/tools/build-snap.sh" <<'EOF'
#!/bin/sh
set -eu
root=$1
output=$2
version=$(sed -n '1p' "$root/VERSION")
mkdir -p "$output"
printf 'snap\n' > "$output/xmms-classic_${version}_amd64.snap"
EOF
cat > "$snap_repo/tools/check-snap.sh" <<'EOF'
#!/bin/sh
set -eu
root=$1
dir=$2
version=$(sed -n '1p' "$root/VERSION")
[ -f "$dir/xmms-classic_${version}_amd64.snap" ]
printf 'ok - snap fixture check\n'
EOF
chmod +x "$snap_repo/tools/build-snap.sh" "$snap_repo/tools/check-snap.sh"

rc=0
out=$(DISPLAY=:fixture PATH="$snap_ready" XMMS_PACKAGE_ROOT="$snap_repo" \
	/bin/sh "$tools/package.sh" package snap 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	[ -f "$snap_repo/dist/snap/xmms-classic_${version}_amd64.snap" ] &&
	[ -f "$snap_repo/dist/checksums/snap-SHA256SUMS" ] &&
	(cd "$snap_repo/dist/snap" &&
		sha256sum --check ../checksums/snap-SHA256SUMS >/dev/null) &&
	[ -f "$snap_repo/dist/reports/snap-report.txt" ] &&
	grep -q 'ok - snap fixture check' \
		"$snap_repo/dist/reports/snap-report.txt" &&
	printf '%s\n' "$out" | grep -q 'ok - snap fixture check'; then
	ok "Snap recipe creates the artifact, checksum, and report"
else
	not_ok "Snap recipe creates the artifact, checksum, and report (rc $rc)"
	printf '%s\n' "$out" >&2
fi

deb_repo=$dir/deb-repo
mkdir -p "$deb_repo/packaging/debian"
cp "$srcdir/VERSION" "$deb_repo/VERSION"
cp "$srcdir/.gitignore" "$deb_repo/.gitignore"
cp -R "$tools" "$deb_repo/tools"
deb_call_log=$dir/deb-calls.log
: > "$deb_call_log"
fixture_version=$(tr -d '\r\n' < "$deb_repo/VERSION")
export DEB_CALL_LOG=$deb_call_log
export FIXTURE_VERSION=$fixture_version
cat > "$deb_repo/tools/source-archive.sh" <<'EOF'
#!/bin/sh
set -eu
printf 'source-archive %s\n' "$*" >> "$DEB_CALL_LOG"
test "${1:-}" = create
archive=$2
mkdir -p "${archive%/*}"
printf 'fixture archive\n' > "$archive"
EOF
cat > "$deb_repo/tools/build-deb.sh" <<'EOF'
#!/bin/sh
set -eu
printf 'build-deb %s\n' "$*" >> "$DEB_CALL_LOG"
test "$#" -eq 4
output_dir=$3
mkdir -p "$output_dir"
: > "$output_dir/xmms-classic_${FIXTURE_VERSION}-1~ubuntu24.04_amd64.deb"
: > "$output_dir/xmms-classic-dev_${FIXTURE_VERSION}-1~ubuntu24.04_amd64.deb"
EOF
chmod +x "$deb_repo/tools/source-archive.sh" \
	"$deb_repo/tools/build-deb.sh"
rc=0
out=$(PATH="$deb_ready" XMMS_DEB_IN_CONTAINER=1 \
	XMMS_PACKAGE_ROOT="$deb_repo" \
	/bin/sh "$deb_repo/tools/package.sh" package deb 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	grep -q '^source-archive create ' "$deb_call_log" &&
	grep -q "^build-deb $fixture_version .*/xmms-$fixture_version.tar.gz $deb_repo/dist/deb $deb_repo/packaging$" \
		"$deb_call_log" &&
	[ -f "$deb_repo/dist/deb/xmms-classic_${fixture_version}-1~ubuntu24.04_amd64.deb" ] &&
	[ -f "$deb_repo/dist/deb/xmms-classic-dev_${fixture_version}-1~ubuntu24.04_amd64.deb" ]; then
	ok "deb recipe creates a source archive and routes packages into dist/deb"
else
	not_ok "deb recipe creates a source archive and routes packages into dist/deb (rc $rc)"
	printf '%s\n' "$out" >&2
	cat "$deb_call_log" >&2
fi

if command -v git >/dev/null 2>&1; then
	git -C "$fixture_repo" init -q -b main
	if git -C "$fixture_repo" check-ignore -q dist/deb/artifact.deb; then
		ok "dist artifact directories are ignored by Git"
	else
		not_ok "dist artifact directories are ignored by Git"
	fi
else
	ok "dist artifact directories are ignored by Git (skipped: git not available)"
fi

clean_repo=$dir/clean-repo
mkdir -p "$clean_repo/tools" "$clean_repo/dist/deb" \
	"$clean_repo/dist/appimage" "$clean_repo/dist/snap" \
	"$clean_repo/dist/checksums" "$clean_repo/dist/reports"
ln -s "$tools/package.sh" "$clean_repo/tools/package.sh"
printf 'deb\n' > "$clean_repo/dist/deb/xmms-classic_0.1.0_amd64.deb"
printf 'dev\n' > "$clean_repo/dist/deb/xmms-classic-dev_0.1.0_amd64.deb"
printf 'keep\n' > "$clean_repo/dist/deb/keep.txt"
printf 'app\n' > "$clean_repo/dist/appimage/xmms-classic_0.1.0_amd64.AppImage"
printf 'keep\n' > "$clean_repo/dist/appimage/keep.txt"
printf 'snap\n' > "$clean_repo/dist/snap/xmms-classic_0.1.0_amd64.snap"
printf 'keep\n' > "$clean_repo/dist/snap/keep.txt"
printf 'sum\n' > "$clean_repo/dist/checksums/deb-SHA256SUMS"
printf 'sum\n' > "$clean_repo/dist/checksums/appimage-SHA256SUMS"
printf 'sum\n' > "$clean_repo/dist/checksums/SHA256SUMS"
printf 'keep\n' > "$clean_repo/dist/checksums/keep.txt"
printf 'log\n' > "$clean_repo/dist/reports/deb-smoke.log"
printf 'log\n' > "$clean_repo/dist/reports/deb-report.txt"
printf 'log\n' > "$clean_repo/dist/reports/appimage-smoke.log"
printf 'keep\n' > "$clean_repo/dist/reports/keep.txt"
printf 'keep\n' > "$clean_repo/keep-root.txt"

rc=0
out=$(XMMS_PACKAGE_ROOT="$clean_repo" /bin/sh "$tools/package.sh" clean deb 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	[ ! -e "$clean_repo/dist/deb/xmms-classic_0.1.0_amd64.deb" ] &&
	[ ! -e "$clean_repo/dist/deb/xmms-classic-dev_0.1.0_amd64.deb" ] &&
	[ ! -e "$clean_repo/dist/checksums/deb-SHA256SUMS" ] &&
	[ ! -e "$clean_repo/dist/reports/deb-smoke.log" ] &&
	[ ! -e "$clean_repo/dist/reports/deb-report.txt" ] &&
	[ -f "$clean_repo/dist/deb/keep.txt" ] &&
	[ -f "$clean_repo/dist/appimage/xmms-classic_0.1.0_amd64.AppImage" ] &&
	[ -f "$clean_repo/dist/snap/xmms-classic_0.1.0_amd64.snap" ] &&
	[ -f "$clean_repo/dist/checksums/SHA256SUMS" ] &&
	[ -f "$clean_repo/dist/checksums/keep.txt" ] &&
	[ -f "$clean_repo/dist/reports/keep.txt" ] &&
	[ -f "$clean_repo/keep-root.txt" ]; then
	ok "format cleanup removes only generated deb outputs and preserves unrelated files"
else
	not_ok "format cleanup removes only generated deb outputs and preserves unrelated files (rc $rc)"
	printf '%s\n' "$out" >&2
fi

rc=0
out=$(XMMS_PACKAGE_ROOT="$clean_repo" /bin/sh "$tools/package.sh" clean all 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	[ ! -e "$clean_repo/dist/appimage/xmms-classic_0.1.0_amd64.AppImage" ] &&
	[ ! -e "$clean_repo/dist/snap/xmms-classic_0.1.0_amd64.snap" ] &&
	[ ! -e "$clean_repo/dist/checksums/appimage-SHA256SUMS" ] &&
	[ ! -e "$clean_repo/dist/checksums/SHA256SUMS" ] &&
	[ ! -e "$clean_repo/dist/reports/appimage-smoke.log" ] &&
	[ -f "$clean_repo/dist/deb/keep.txt" ] &&
	[ -f "$clean_repo/dist/appimage/keep.txt" ] &&
	[ -f "$clean_repo/dist/snap/keep.txt" ] &&
	[ -f "$clean_repo/dist/checksums/keep.txt" ] &&
	[ -f "$clean_repo/dist/reports/keep.txt" ] &&
	[ -f "$clean_repo/keep-root.txt" ]; then
	ok "all-format cleanup removes generated outputs and preserves unrelated files"
else
	not_ok "all-format cleanup removes generated outputs and preserves unrelated files (rc $rc)"
	printf '%s\n' "$out" >&2
fi

stage=$dir/stage
mkdir -p "$stage/usr/bin" "$stage/usr/lib/x86_64-linux-gnu/xmms/Input" \
	"$stage/usr/lib/x86_64-linux-gnu/xmms/Output" \
	"$stage/usr/lib/x86_64-linux-gnu/xmms/Effect" \
	"$stage/usr/lib/x86_64-linux-gnu/xmms/General" \
	"$stage/usr/lib/x86_64-linux-gnu/xmms/Visualization" \
	"$stage/usr/lib/x86_64-linux-gnu/xmms/VisClient" \
	"$stage/usr/share/xmms/coverviewerxp" \
	"$stage/usr/share/locale/fi/LC_MESSAGES"
for plugin in Input/libffaudio.so Output/libALSA.so \
	Effect/libecho.so General/libcoverviewerxp.so \
	Visualization/libsanalyzer.so VisClient/libopengl_spectrum_vis.so; do
	: > "$stage/usr/lib/x86_64-linux-gnu/xmms/$plugin"
done
: > "$stage/usr/lib/x86_64-linux-gnu/libxmms.so.1.0.0"
: > "$stage/usr/share/xmms/coverviewerxp/empty_cover.jpg"
: > "$stage/usr/share/xmms/coverviewerxp/lyrics_yes.png"
: > "$stage/usr/share/xmms/coverviewerxp/lyrics_no.png"
: > "$stage/usr/share/locale/fi/LC_MESSAGES/xmms.mo"
if command -v unzip >/dev/null 2>&1; then
	ln -s "$(command -v unzip)" "$stage/usr/bin/unzip"
fi
cat > "$stage/usr/bin/xmms-classic" <<'EOF'
#!/bin/sh
case ${1:-} in
	--version) printf 'xmms-classic 0.1.0\n' ;;
	-h|--help) printf 'usage\n' ;;
	*)
		printf 'read_bmp(): Error in BMP file: wrong type\n' >&2
		if [ -n "${ALSA_CONFIG_PATH:-}" ] && [ -f "$ALSA_CONFIG_PATH" ]; then
			pcm=$(sed -n 's/^[[:space:]]*file "\(.*\)"/\1/p' "$ALSA_CONFIG_PATH" | head -n 1)
			if [ -n "$pcm" ]; then
				dd if=/dev/zero bs=2048 count=1 2>/dev/null |
					LC_ALL=C tr '\000' '\177' >> "$pcm"
			fi
		fi
		sleep 30
		;;
esac
EOF
cat > "$stage/usr/bin/wmxmms" <<'EOF'
#!/bin/sh
if [ "${1:-}" = --version ]; then
	printf 'libEGL warning: fixture\n'
	printf 'wmxmms 0.1.0\n'
	exit 0
fi
exit 1
EOF
for helper in xmms-prefs xmms-vis; do
	cat > "$stage/usr/bin/$helper" <<'EOF'
#!/bin/sh
if [ "${1:-}" = --help ]; then
	exit 0
fi
exit 1
EOF
done
cat > "$stage/usr/bin/xmms-config" <<'EOF'
#!/bin/sh
if [ "${1:-}" = --version ]; then
	printf '0.1.0\n'
	exit 0
fi
exit 1
EOF
chmod +x "$stage/usr/bin/xmms-classic" "$stage/usr/bin/wmxmms" \
	"$stage/usr/bin/xmms-prefs" "$stage/usr/bin/xmms-vis" \
	"$stage/usr/bin/xmms-config"

rc=0
out=$(DISPLAY=:fixture XMMS_SMOKE_PLAYBACK_SECS=1 \
	/bin/sh "$tools/package-smoke.sh" --version 0.1.0 \
	--checks playback,discovery,helpers,skin "$stage" 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'ok - playback:' &&
	printf '%s\n' "$out" | grep -q 'ok - skin: zipped .wsz skin extracted and loaded' &&
	printf '%s\n' "$out" | grep -q 'ok - discovery: staged plugins, library, data, and locale layout resolved' &&
	printf '%s\n' "$out" | grep -q 'ok - helpers: staged binaries launch and report version 0.1.0'; then
	ok "staged fixture runs the shared playback, skin, discovery, and helper smoke checks"
else
	not_ok "staged fixture runs the shared playback, skin, discovery, and helper smoke checks (rc $rc)"
	printf '%s\n' "$out" >&2
fi

make_cvr_fixture_launcher()
{
	_launcher_path=$1
	_launcher_mode=$2
	cat > "$_launcher_path" <<EOF
#!/bin/sh
udir=\${XMMS_USER_DIR:-\$HOME/.xmms}
for arg in "\$@"; do
	if [ "\$arg" = "-q" ]; then
		if [ -f "\$udir/fake.pid" ]; then
			kill "\$(cat "\$udir/fake.pid")" 2>/dev/null || true
		fi
		exit 0
	fi
done
mkdir -p "\$udir"
printf '%s\n' "\$\$" > "\$udir/fake.pid"
cfg=\$udir/config
if [ -f "\$cfg" ] && grep -q '^coverviewerxp_default_applied=TRUE' "\$cfg"; then
	:
elif [ "$_launcher_mode" = good ]; then
	{
		printf '[xmms]\n'
		printf 'enabled_gplugins=libcoverviewerxp.so\n'
		printf '[coverviewerxp]\n'
		printf 'coverviewerxp_default_applied=TRUE\n'
		printf 'window_width=275\n'
		printf 'window_height=232\n'
	} > "\$cfg"
else
	{
		printf '[xmms]\n'
		printf '[coverviewerxp]\n'
		printf 'coverviewerxp_default_applied=TRUE\n'
	} > "\$cfg"
fi
if [ -n "\${DISPLAY:-}" ] && grep -q 'libcoverviewerxp.so' "\$cfg"; then
	exec python3 -c '
import ctypes, time
x11 = ctypes.cdll.LoadLibrary("libX11.so.6")
x11.XOpenDisplay.restype = ctypes.c_void_p
dpy = x11.XOpenDisplay(None)
if dpy:
	root = x11.XDefaultRootWindow(ctypes.c_void_p(dpy))
	win = x11.XCreateSimpleWindow(ctypes.c_void_p(dpy), ctypes.c_ulong(root), 0, 0, 275, 232, 0, 0, 0)
	x11.XStoreName(ctypes.c_void_p(dpy), ctypes.c_ulong(win), b"CoverViewerXP")
	x11.XMapWindow(ctypes.c_void_p(dpy), ctypes.c_ulong(win))
	x11.XFlush(ctypes.c_void_p(dpy))
time.sleep(30)
'
fi
exec sleep 30
EOF
	chmod +x "$_launcher_path"
}

cvr_good_stage=$dir/cvr-good-stage
mkdir -p "$cvr_good_stage/usr/bin"
make_cvr_fixture_launcher "$cvr_good_stage/usr/bin/xmms-classic" good
rc=0
out=$(DISPLAY=:fixture /bin/sh "$tools/package-smoke.sh" --version 0.1.0 \
	--checks cvr-default "$cvr_good_stage" 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'ok - cvr-default:'; then
	ok "cvr-default smoke check verifies fresh default, upgrade migration, and no resurrection"
else
	not_ok "cvr-default smoke check verifies fresh default, upgrade migration, and no resurrection (rc $rc)"
	printf '%s\n' "$out" >&2
fi

cvr_broken_stage=$dir/cvr-broken-stage
mkdir -p "$cvr_broken_stage/usr/bin"
make_cvr_fixture_launcher "$cvr_broken_stage/usr/bin/xmms-classic" broken
rc=0
out=$(DISPLAY=:fixture /bin/sh "$tools/package-smoke.sh" --version 0.1.0 \
	--checks cvr-default "$cvr_broken_stage" 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'not ok - cvr-default:'; then
	ok "cvr-default smoke check rejects CoverViewerXP disabled by default"
else
	not_ok "cvr-default smoke check rejects CoverViewerXP disabled by default (rc $rc)"
	printf '%s\n' "$out" >&2
fi

removal_stage=$dir/removal-stage
mkdir -p "$removal_stage/usr/bin" "$removal_stage/usr/share/doc"
printf 'bin\n' > "$removal_stage/usr/bin/xmms-classic"
printf 'doc\n' > "$removal_stage/usr/share/doc/readme"
printf 'keep\n' > "$removal_stage/usr/share/doc/unrelated.txt"
cat > "$dir/remove-package" <<'EOF'
#!/bin/sh
set -eu
rm -f "$XMMS_SMOKE_STAGE/usr/bin/xmms-classic" \
	"$XMMS_SMOKE_STAGE/usr/share/doc/readme"
EOF
chmod +x "$dir/remove-package"
rc=0
out=$(/bin/sh "$tools/package-smoke.sh" removal \
	--keep "$removal_stage/usr/share/doc/unrelated.txt" \
	"$removal_stage" -- /bin/sh "$dir/remove-package" 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'ok - removal: staged package files were removed' &&
	printf '%s\n' "$out" | grep -q 'ok - removal: preserved unrelated path' &&
	[ -f "$removal_stage/usr/share/doc/unrelated.txt" ]; then
	ok "removal smoke check clears staged files and preserves unrelated files"
else
	not_ok "removal smoke check clears staged files and preserves unrelated files (rc $rc)"
	printf '%s\n' "$out" >&2
fi

bad_removal_stage=$dir/bad-removal-stage
mkdir -p "$bad_removal_stage/usr/bin"
printf 'bin\n' > "$bad_removal_stage/usr/bin/xmms-classic"
printf 'keep\n' > "$bad_removal_stage/unrelated.txt"
cat > "$dir/remove-everything" <<'EOF'
#!/bin/sh
rm -rf "$XMMS_SMOKE_STAGE/usr" "$XMMS_SMOKE_STAGE/unrelated.txt"
EOF
chmod +x "$dir/remove-everything"
rc=0
out=$(/bin/sh "$tools/package-smoke.sh" removal \
	--keep "$bad_removal_stage/unrelated.txt" \
	"$bad_removal_stage" -- /bin/sh "$dir/remove-everything" 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -q 'unrelated path was removed'; then
	ok "removal smoke check rejects removal of unrelated files"
else
	not_ok "removal smoke check rejects removal of unrelated files (rc $rc)"
	printf '%s\n' "$out" >&2
fi

if command -v just >/dev/null 2>&1; then
	rc=0
	out=$(just --justfile "$srcdir/Justfile" --list 2>&1) || rc=$?
	if [ "$rc" -eq 0 ] &&
		printf '%s\n' "$out" | grep -q 'package ' &&
		printf '%s\n' "$out" | grep -q 'package-check ' &&
		printf '%s\n' "$out" | grep -q 'package-clean ' &&
		printf '%s\n' "$out" | grep -q 'dist '; then
		ok "just lists the packaging and dist commands"
	else
		not_ok "just lists the packaging and dist commands (rc $rc)"
		printf '%s\n' "$out" >&2
	fi
else
	ok "just lists the packaging and dist commands (skipped: just not available)"
fi

if test "$failures" -ne 0; then
	echo "$failures packaging command checks failed" >&2
	exit 1
fi
