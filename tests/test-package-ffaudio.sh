#!/bin/sh
# Contract and behavior tests for ffaudio package validation
# (xmms-classic-tqz.23). Static checks pin the package recipes, staged smoke
# checks, and package audit wiring. Dynamic checks build tiny fixture modules
# and libraries in a temporary directory and audit a synthetic stage without
# touching installed packages or real user profiles.
set -u

srcdir=$(CDPATH='' cd -- "${1:?usage: tests/test-package-ffaudio.sh <top_srcdir>}" && pwd -P)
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

require_absent_text()
{
	file=$1
	text=$2
	description=$3
	if test -f "$srcdir/$file" &&
		! grep -F -- "$text" "$srcdir/$file" >/dev/null; then
		ok "$description"
	else
		not_ok "$description"
	fi
}

for file in \
	packaging/debian/control \
	packaging/debian/rules \
	packaging/debian/copyright \
	snap/snapcraft.yaml \
	tools/build-appimage.sh \
	tools/build-deb.sh \
	tools/check-appimage.sh \
	tools/check-snap.sh \
	tools/package-smoke.sh \
	tools/verify-staged-radio.py \
	tools/package-audit.py \
	tests/test-package-ffaudio.sh \
	docs/PACKAGING.md \
	docs/ffaudio-migration.md
do
	require_file "$file"
done

# Debian package: FFmpeg development dependencies and enabled ffaudio build.
for dependency in libavcodec-dev libavformat-dev libavutil-dev libswresample-dev; do
	require_text packaging/debian/control " $dependency," \
		"Debian Build-Depends include $dependency"
done
require_text packaging/debian/control ' ffmpeg,' \
	'Debian Build-Depends include the ffmpeg CLI for packaged tests'
require_text packaging/debian/control ' glib-networking,' \
	'Debian Build-Depends declare glib-networking for TLS tests'
require_text packaging/debian/rules 'glib-networking TLS backend is missing' \
	'Debian package tests reject a missing glib-networking TLS backend'
require_text .github/workflows/release-linux-packages.yml 'glib-networking' \
	'release Debian package job installs glib-networking for TLS tests'
require_text .github/workflows/package-rehearsal.yml 'glib-networking' \
	'Debian package rehearsal installs glib-networking for build dependencies'
require_text packaging/debian/rules '-Dffaudio=enabled' \
	'Debian configures with ffaudio enabled'
require_text packaging/debian/copyright 'Input/ffaudio/third_party/audacious' \
	'Debian copyright names the imported Audacious ffaudio core'
require_text tools/build-deb.sh 'libffaudio.so' \
	'Debian package verification checks the ffaudio plugin'
require_text tools/build-deb.sh 'ffaudio' \
	'Debian package smoke checks include the ffaudio check'

# Snap: core24 build and runtime libraries for FFmpeg, enabled ffaudio.
for package in libavcodec-dev libavformat-dev libavutil-dev libswresample-dev; do
	require_text snap/snapcraft.yaml "      - $package" \
		"Snap build-packages include $package"
done
for package in libavformat60 libavcodec60 libavutil58 libswresample4; do
	require_text snap/snapcraft.yaml "      - $package" \
		"Snap stage-packages include $package"
done
require_text snap/snapcraft.yaml '      - ffmpeg' \
	'Snap build-packages include the ffmpeg CLI for configure probes'
require_text snap/snapcraft.yaml '-Dffaudio=enabled' \
	'Snap configures with ffaudio enabled'
require_text tools/check-snap.sh 'libffaudio.so' \
	'Snap checker gates the ffaudio plugin'
require_text tools/check-snap.sh 'libavformat' \
	'Snap checker gates staged FFmpeg shared libraries'

# AppImage: Ubuntu 24.04 builder dependencies and enabled ffaudio.
for package in libavcodec-dev libavformat-dev libavutil-dev libswresample-dev; do
	require_text tools/build-appimage.sh "$package" \
		"AppImage builder installs $package"
done
require_text tools/build-appimage.sh 'desktop-file-utils ffmpeg file' \
	'AppImage builder installs the ffmpeg CLI for configure probes'
require_text tools/build-appimage.sh '-Dffaudio=enabled' \
	'AppImage configures with ffaudio enabled'
require_text tools/check-appimage.sh 'libffaudio.so' \
	'AppImage checker gates the ffaudio plugin'
require_text tools/check-appimage.sh 'libavformat' \
	'AppImage checker gates bundled FFmpeg shared libraries'
require_text tools/build-appimage.sh '/lib/*) _src=/usr$_src' \
	'AppImage resolves merged-usr library paths for copyright notices'
require_text tools/build-appimage.sh 'source:Package' \
	'AppImage stages source-package copyright notices for ELF note packages'

# Staged smoke checks and audit wiring.
require_text tools/package-smoke.sh 'check_ffaudio' \
	'smoke helper shares the ffaudio export and dependency check'
require_text tools/package-smoke.sh 'check_equalizer' \
	'smoke helper checks enabled and bypassed equalizer playback'
require_text tools/package-smoke.sh 'write_alsa_capture_config' \
	'smoke helper captures decoded PCM through a file-backed ALSA output'
require_text tools/package-smoke.sh 'pcm_ready' \
	'smoke helper requires non-empty decoded PCM evidence'
require_text tools/package-smoke.sh 'od -v' \
	'smoke helper scans every captured PCM byte without duplicate suppression'
require_text tools/package-smoke.sh 'SNAP_USER_COMMON="$base/snap-common"' \
	'smoke helper isolates Snap profiles per equalizer mode'
require_text tools/package-smoke.sh 'check_legacy_plugin' \
	'smoke helper checks a legacy plugin still loads'
require_text tools/package-smoke.sh 'get_iplugin_eq_db_v1' \
	'smoke helper checks the EQ extension export'
require_text tools/package.sh 'tools/package-audit.py' \
	'shared package command runs the package audit'
require_absent_text tools/package.sh '--allow-unavailable-codec-probe' \
	'DEB package audit never allows an unavailable codec probe'
require_text tools/package.sh 'libavformat.so.60' \
	'DEB package audit runs in a matching Ubuntu 24.04 environment'
require_text docs/PACKAGING.md 'tools/package-audit.py' \
	'packaging docs describe the package audit tool'
require_text docs/PACKAGING.md 'ffaudio' \
	'packaging docs describe ffaudio package validation'
require_text tools/verify-staged-radio.py 'for scheme in ("http", "https")' \
	'staged radio helper verifies loopback HTTP and HTTPS stations'
require_text tools/verify-staged-radio.py 'staged-radio/{scheme}' \
	'staged radio helper reports per-scheme results'
require_text tools/verify-staged-radio.py 'decoded PCM' \
	'staged radio helper requires decoded PCM playback evidence'
require_text snap/snapcraft.yaml \
	'ALSA_CONFIG_PATH="${ALSA_CONFIG_PATH:-$SNAP/usr/share/alsa/alsa.conf}"' \
	'Snap launcher preserves the smoke test ALSA configuration override'
require_text snap/snapcraft.yaml \
	'XMMS_USER_DIR="${XMMS_USER_DIR:-$SNAP_USER_COMMON/.xmms}"' \
	'Snap launcher preserves isolated smoke test profile directories'
require_file docs/measurements/2026-12-31-workflow-parity.md
require_text docs/measurements/2026-12-31-workflow-parity.md 'verify-staged-radio.py' \
	'workflow evidence names the reproducible staged radio check'
require_text docs/PACKAGING.md 'partial' \
	'packaging docs describe the non-passing partial report status'
require_text docs/PACKAGING.md 'staged notices' \
	'packaging docs require staged copyright notices'
require_text docs/PACKAGING.md 'glib-networking' \
	'packaging docs declare the Debian TLS test prerequisite'
require_text tools/package-audit.py 'names.append(f"{name}-base")' \
	'package audit accepts the gcc-N-base copyright notice for gcc-N ELF notes'
require_text tools/package-audit.py 'forbidden_payload_entries' \
	'package audit rejects runtime/test environment paths'
require_text tools/package-audit.py 'build_config_status' \
	'package audit records missing or unparseable FFmpeg configuration'
require_text docs/PACKAGING.md 'every linked FFmpeg SONAME' \
	'packaging docs require complete FFmpeg dependency discovery'
require_text docs/PACKAGING.md 'Unresolved or unavailable dependencies stay in the JSON report' \
	'packaging docs require unresolved dependencies in the audit report'

# Dynamic audit test with synthetic ELF modules and libraries.
if ! command -v cc >/dev/null 2>&1 ||
	! command -v readelf >/dev/null 2>&1; then
	ok "package audit synthetic ELF fixture (skipped: cc or readelf unavailable)"
	ok "package audit reports missing ffaudio exports (skipped: cc or readelf unavailable)"
	ok "package audit reads staged copyright notices and fails license gaps (skipped: cc or readelf unavailable)"
	ok "package audit rejects non-free FFmpeg builds (skipped: cc or readelf unavailable)"
	ok "package audit rejects non-free FFmpeg flags before the prefix (skipped: cc or readelf unavailable)"
	ok "package audit rejects missing or unparseable FFmpeg configuration (skipped: cc or readelf unavailable)"
	ok "package audit rejects mixed valid and malformed FFmpeg library configurations (skipped: cc or readelf unavailable)"
	ok "package audit rejects transitive non-free FFmpeg libraries (skipped: cc or readelf unavailable)"
	ok "package audit fails when one linked FFmpeg library is unresolved (skipped: cc or readelf unavailable)"
	ok "package audit fails when all required FFmpeg libraries are unresolved (skipped: cc or readelf unavailable)"
	ok "package smoke rejects all-zero captured PCM (skipped: cc or readelf unavailable)"
	ok "package audit reports unavailable codec probes as partial or failed (skipped: cc or readelf unavailable)"
	ok "package audit requires staged copyright notices (skipped: cc or readelf unavailable)"
	ok "package smoke checks ffaudio exports and equalizer playback (skipped: cc or readelf unavailable)"
	ok "package smoke fails missing playback evidence, silent PCM and early exits (skipped: cc or readelf unavailable)"
	ok "staged radio helper requires decoded PCM evidence (skipped: cc or readelf unavailable)"
else
	dir=$(mktemp -d "${TMPDIR:-/tmp}/xmms-package-ffaudio.XXXXXX")
	trap 'rm -rf "$dir"' EXIT HUP INT TERM
	stage=$dir/stage
	libdir=$stage/usr/lib/x86_64-linux-gnu
	plugindir=$libdir/xmms/Input
	mkdir -p "$plugindir" "$stage/usr/bin" "$stage/usr/share/locale/fi/LC_MESSAGES" \
		"$stage/usr/share/xmms/coverviewerxp" "$stage/usr/lib/x86_64-linux-gnu/xmms/Output" \
		"$stage/usr/lib/x86_64-linux-gnu/xmms/Effect" \
		"$stage/usr/lib/x86_64-linux-gnu/xmms/General" \
		"$stage/usr/lib/x86_64-linux-gnu/xmms/Visualization" \
		"$stage/usr/lib/x86_64-linux-gnu/xmms/VisClient" \
		"$stage/usr/share/doc/xmms-classic" "$stage/usr/share/doc/ffmpeg"
	cp "$srcdir/packaging/debian/copyright" \
		"$stage/usr/share/doc/xmms-classic/copyright"
	cp "$srcdir/packaging/debian/copyright" \
		"$stage/usr/share/doc/ffmpeg/copyright"

	cat > "$dir/stub.c" <<'EOF'
static const char ffmpeg_config[] __attribute__((used)) =
	"--prefix=/usr --enable-gpl --enable-shared";
void *avcodec_find_decoder_by_name(const char *name)
{
	(void)name;
	return (void *)1;
}
int avformat_network_init(void) { return 0; }
EOF
	for lib in libavformat.so.60 libavcodec.so.60 libavutil.so.58 libswresample.so.4; do
		cc -shared -fPIC -Wl,-soname,"$lib" "$dir/stub.c" \
			-o "$libdir/$lib" || exit 1
	done
	cat > "$dir/format.c" <<'EOF'
static const char ffmpeg_config[] __attribute__((used)) =
	"--prefix=/usr --enable-gpl --enable-shared";
void *av_find_input_format(const char *name)
{
	(void)name;
	return (void *)1;
}
EOF
	cc -shared -fPIC -Wl,-soname,libavformat.so.60 "$dir/format.c" \
		-L"$libdir" -Wl,--no-as-needed -l:libavcodec.so.60 \
		-o "$libdir/libavformat.so.60" || exit 1
	cat > "$dir/plugin.c" <<'EOF'
static const char package_note[] __attribute__((used)) =
	"{\"type\":\"deb\",\"os\":\"ubuntu\",\"name\":\"ffmpeg\","
	"\"version\":\"7:6.1.1-3ubuntu5\",\"architecture\":\"amd64\"}";
void *get_iplugin_info(void) { return (void *)package_note; }
void *get_iplugin_eq_db_v1(void *plugin) { return plugin; }
EOF
	cc -shared -fPIC -Wl,-soname,libffaudio.so "$dir/plugin.c" \
		-L"$libdir" -Wl,--no-as-needed -l:libavformat.so.60 \
		-l:libavcodec.so.60 -l:libavutil.so.58 -l:libswresample.so.4 \
		-o "$plugindir/libffaudio.so" || exit 1

	for plugin in Output/libALSA.so Effect/libecho.so General/libcoverviewerxp.so \
		Visualization/libsanalyzer.so VisClient/libopengl_spectrum_vis.so; do
		: > "$libdir/xmms/$plugin"
	done
	: > "$libdir/libxmms.so.1"
	: > "$stage/usr/share/xmms/coverviewerxp/empty_cover.jpg"
	: > "$stage/usr/share/xmms/coverviewerxp/lyrics_yes.png"
	: > "$stage/usr/share/xmms/coverviewerxp/lyrics_no.png"
	: > "$stage/usr/share/locale/fi/LC_MESSAGES/xmms.mo"

	report=$dir/audit.json
	rc=0
	python3 "$tools/package-audit.py" --format native --version 9.9.9 \
		--stage "$stage" --report "$report" >/dev/null 2>&1 || rc=$?
	if [ "$rc" -eq 0 ] && [ -f "$report" ] &&
		python3 - "$report" <<'PY'
import json, sys
report = json.load(open(sys.argv[1]))
assert report["schema"] == "xmms-package-audit-v1"
assert report["plugin_exports"]["Input/libffaudio.so"] == [
    "get_iplugin_eq_db_v1",
    "get_iplugin_info",
]
assert "Input/libaac.so" not in report["plugin_exports"]
assert "Input/libwav.so" not in report["plugin_exports"]
assert "Input/libmpg123.so" not in report["plugin_exports"]
assert "Input/libvorbis.so" not in report["plugin_exports"]
assert report["ffaudio"]["linked_ffmpeg"] is True
deps = report["ffaudio"]["ffmpeg_dependencies"]
assert len(deps) == 4, deps
assert all(d["resolved"] and d["inspection"] == "ok"
           and d["direct"] is True for d in deps), deps
probe = report["ffaudio"]["codec_probe"]
assert probe["status"] == "passed", probe
assert probe["demuxers"]["wav"] is True
assert probe["decoders"]["ape"] is True
versions = {(p["name"], p["version"]) for p in report["packages"]}
assert ("ffmpeg", "7:6.1.1-3ubuntu5") in versions, versions
assert report["installed_size_bytes"] > 0
assert any(lib["path"].endswith("libffaudio.so") for lib in report["libraries"])
assert report["licenses"]["project"]["license"] == "GPL-2.0-or-later"
PY
	then
		ok "package audit records staged libraries, exports, licenses, and codec probe"
	else
		not_ok "package audit records staged libraries, exports, licenses, and codec probe (rc $rc)"
		[ -f "$report" ] && cat "$report" >&2
	fi

	# A shipped uv/pytest environment must fail the audit.
	if python3 - "$report" <<'PY'
import json, sys
report = json.load(open(sys.argv[1]))
assert report["runtime_environment_absent"] is True
assert report["runtime_environment_found"] == []
PY
	then
		ok "package audit reports no runtime/test environment in the payload"
	else
		not_ok "package audit reports no runtime/test environment in the payload"
	fi
	mkdir -p "$stage/usr/bin"
	: > "$stage/usr/bin/uv"
	rc=0
	out=$(python3 "$tools/package-audit.py" --format native --version 9.9.9 \
		--stage "$stage" --report "$dir/envbad.json" 2>&1) || rc=$?
	if [ "$rc" -ne 0 ] &&
		printf '%s\n' "$out" | grep -q 'runtime/test environment path: usr/bin/uv'; then
		ok "package audit rejects uv in the payload"
	else
		not_ok "package audit rejects uv in the payload (rc $rc)"
	fi
	rm -f "$stage/usr/bin/uv"

	# A missing EQ export must fail the audit.
	cat > "$dir/noeq.c" <<'EOF'
void *get_iplugin_info(void) { return (void *)0; }
EOF
	cp "$plugindir/libffaudio.so" "$dir/libffaudio.so.good"
	cc -shared -fPIC -Wl,-soname,libffaudio.so "$dir/noeq.c" \
		-o "$plugindir/libffaudio.so" || exit 1
	rc=0
	out=$(python3 "$tools/package-audit.py" --format native --version 9.9.9 \
		--stage "$stage" --report "$dir/bad.json" 2>&1) || rc=$?
	if [ "$rc" -ne 0 ] &&
		printf '%s\n' "$out" | grep -q 'libffaudio.so'; then
		ok "package audit rejects a staged ffaudio module without EQ exports"
	else
		not_ok "package audit rejects a staged ffaudio module without EQ exports (rc $rc)"
		printf '%s\n' "$out" >&2
	fi
	cp "$dir/libffaudio.so.good" "$plugindir/libffaudio.so"

	# Staged notices are read from the stage by default, and bundled package
	# notices are required; an unmapped package without a notice fails.
	cat > "$dir/unknown.c" <<'EOF'
static const char package_note[] __attribute__((used)) =
	"{\"type\":\"deb\",\"os\":\"ubuntu\",\"name\":\"unmapped-dependency\","
	"\"version\":\"1.0\",\"architecture\":\"amd64\"}";
int unmapped_marker(void) { return 0; }
EOF
	cc -shared -fPIC -Wl,-soname,libunmapped.so.1 "$dir/unknown.c" \
		-o "$libdir/libunmapped.so.1" || exit 1
	mkdir -p "$stage/usr/share/doc/unmapped-dependency"
	printf 'License: MIT\n' > "$stage/usr/share/doc/unmapped-dependency/copyright"
	rc=0
	python3 "$tools/package-audit.py" --format native --version 9.9.9 \
		--stage "$stage" --report "$dir/staged-license.json" \
		>/dev/null 2>&1 || rc=$?
	if [ "$rc" -eq 0 ] &&
		python3 - "$dir/staged-license.json" <<'PY'
import json, sys
report = json.load(open(sys.argv[1]))
entry = next(p for p in report["packages"]
             if p["name"] == "unmapped-dependency")
assert entry["license"] == "MIT", entry
assert entry["source_kind"] == "copyright-file", entry
PY
	then
		ok "package audit reads staged copyright notices by default"
	else
		not_ok "package audit reads staged copyright notices by default (rc $rc)"
		[ -f "$dir/staged-license.json" ] && cat "$dir/staged-license.json" >&2
	fi
	rm "$stage/usr/share/doc/unmapped-dependency/copyright"
	rc=0
	out=$(python3 "$tools/package-audit.py" --format native --version 9.9.9 \
		--stage "$stage" --report "$dir/license-gap.json" 2>&1) || rc=$?
	if [ "$rc" -ne 0 ] &&
		printf '%s\n' "$out" | grep -q 'license gap for package unmapped-dependency' &&
		python3 - "$dir/license-gap.json" <<'PY'
import json, sys
report = json.load(open(sys.argv[1]))
assert report["status"] == "failed", report["status"]
assert any("license gap for package unmapped-dependency" in e
           for e in report["errors"]), report["errors"]
PY
	then
		ok "package audit fails license gaps"
	else
		not_ok "package audit fails license gaps (rc $rc)"
		printf '%s\n' "$out" >&2
	fi
	rm -f "$libdir/libunmapped.so.1"
	rm -rf "$stage/usr/share/doc/unmapped-dependency"

	# Missing required project notice fails the audit.
	mv "$stage/usr/share/doc/xmms-classic/copyright" "$dir/project-copyright"
	rc=0
	out=$(python3 "$tools/package-audit.py" --format native --version 9.9.9 \
		--stage "$stage" --report "$dir/missing-notice.json" 2>&1) || rc=$?
	if [ "$rc" -ne 0 ] &&
		printf '%s\n' "$out" | grep -q 'missing required staged notice' &&
		python3 - "$dir/missing-notice.json" <<'PY'
import json, sys
report = json.load(open(sys.argv[1]))
assert report["status"] == "failed", report["status"]
assert any("missing required staged notice" in e
           for e in report["errors"]), report["errors"]
PY
	then
		ok "package audit requires the staged project notice"
	else
		not_ok "package audit requires the staged project notice (rc $rc)"
		printf '%s\n' "$out" >&2
	fi
	mv "$dir/project-copyright" "$stage/usr/share/doc/xmms-classic/copyright"

	# A non-free FFmpeg build must fail the audit, even when the
	# --enable-nonfree token follows --enable-shared.
	cat > "$dir/nonfree_format.c" <<'EOF'
static const char ffmpeg_config[] __attribute__((used)) =
	"--prefix=/usr --enable-gpl --enable-shared --enable-nonfree";
void *av_find_input_format(const char *name)
{
	(void)name;
	return (void *)1;
}
EOF
	cc -shared -fPIC -Wl,-soname,libavformat.so.60 "$dir/nonfree_format.c" \
		-L"$libdir" -Wl,--no-as-needed -l:libavcodec.so.60 \
		-o "$libdir/libavformat.so.60" || exit 1
	rc=0
	out=$(python3 "$tools/package-audit.py" --format native --version 9.9.9 \
		--stage "$stage" --report "$dir/nonfree.json" 2>&1) || rc=$?
	if [ "$rc" -ne 0 ] &&
		printf '%s\n' "$out" | grep -q 'non-free' &&
		python3 - "$dir/nonfree.json" <<'PY'
import json, sys
report = json.load(open(sys.argv[1]))
assert report["status"] == "failed", report["status"]
assert report["ffaudio"]["ffmpeg"]["nonfree"] is True
PY
	then
		ok "package audit fails non-free FFmpeg builds"
	else
		not_ok "package audit fails non-free FFmpeg builds (rc $rc)"
		printf '%s\n' "$out" >&2
	fi
	cc -shared -fPIC -Wl,-soname,libavformat.so.60 "$dir/format.c" \
		-L"$libdir" -Wl,--no-as-needed -l:libavcodec.so.60 \
		-o "$libdir/libavformat.so.60" || exit 1

	# --enable-nonfree before --prefix must still be seen as part of the
	# complete configure string.
	cat > "$dir/preprefix_nonfree_format.c" <<'EOF'
static const char ffmpeg_config[] __attribute__((used)) =
	"--enable-nonfree --prefix=/usr --enable-gpl --enable-shared";
void *av_find_input_format(const char *name)
{
	(void)name;
	return (void *)1;
}
EOF
	cc -shared -fPIC -Wl,-soname,libavformat.so.60 \
		"$dir/preprefix_nonfree_format.c" \
		-L"$libdir" -Wl,--no-as-needed -l:libavcodec.so.60 \
		-o "$libdir/libavformat.so.60" || exit 1
	rc=0
	out=$(python3 "$tools/package-audit.py" --format native --version 9.9.9 \
		--stage "$stage" --report "$dir/preprefix-nonfree.json" 2>&1) || rc=$?
	if [ "$rc" -ne 0 ] &&
		printf '%s\n' "$out" | grep -q 'non-free' &&
		python3 - "$dir/preprefix-nonfree.json" <<'PY'
import json, sys
report = json.load(open(sys.argv[1]))
assert report["status"] == "failed", report["status"]
assert report["ffaudio"]["ffmpeg"]["nonfree"] is True, report["ffaudio"]["ffmpeg"]
PY
	then
		ok "package audit rejects non-free FFmpeg flags before the prefix"
	else
		not_ok "package audit rejects non-free FFmpeg flags before the prefix (rc $rc)"
		printf '%s\n' "$out" >&2
	fi
	cc -shared -fPIC -Wl,-soname,libavformat.so.60 "$dir/format.c" \
		-L"$libdir" -Wl,--no-as-needed -l:libavcodec.so.60 \
		-o "$libdir/libavformat.so.60" || exit 1

	# Missing or unparseable FFmpeg configure configuration must fail the
	# audit instead of being treated as a permissive default.
	cat > "$dir/noconfig.c" <<'EOF'
void *avcodec_find_decoder_by_name(const char *name)
{
	(void)name;
	return (void *)1;
}
int avformat_network_init(void) { return 0; }
void *av_find_input_format(const char *name)
{
	(void)name;
	return (void *)1;
}
EOF
	cat > "$dir/badconfig.c" <<'EOF'
static const char ffmpeg_config[] __attribute__((used)) =
	"--prefix=/usr --enable-gpl --enable-shared\001";
void *avcodec_find_decoder_by_name(const char *name)
{
	(void)name;
	return (void *)1;
}
int avformat_network_init(void) { return 0; }
void *av_find_input_format(const char *name)
{
	(void)name;
	return (void *)1;
}
EOF
	for config_case in missing unparseable; do
		case $config_case in
			missing)
				source_c=$dir/noconfig.c
				expected_error='build configuration is missing'
				;;
			unparseable)
				source_c=$dir/badconfig.c
				expected_error='build configuration is unparseable'
				;;
		esac
		stage_config=$dir/stage-$config_case
		cp -a "$stage" "$stage_config"
		config_libdir=$stage_config/usr/lib/x86_64-linux-gnu
		for lib in libavformat.so.60 libavcodec.so.60 libavutil.so.58 libswresample.so.4; do
			cc -shared -fPIC -Wl,-soname,"$lib" "$source_c" \
				-o "$config_libdir/$lib" || exit 1
		done
		cc -shared -fPIC -Wl,-soname,libavformat.so.60 "$source_c" \
			-L"$config_libdir" -Wl,--no-as-needed -l:libavcodec.so.60 \
			-o "$config_libdir/libavformat.so.60" || exit 1
		rc=0
		out=$(python3 "$tools/package-audit.py" --format native --version 9.9.9 \
			--stage "$stage_config" --report "$dir/$config_case.json" 2>&1) || rc=$?
		if [ "$rc" -ne 0 ] &&
			printf '%s\n' "$out" | grep -q "$expected_error" &&
			python3 - "$dir/$config_case.json" <<'PY'
import json, sys
report = json.load(open(sys.argv[1]))
assert report["status"] == "failed", report["status"]
ffmpeg = report["ffaudio"]["ffmpeg"]
assert ffmpeg["build_config"] is None, ffmpeg
assert ffmpeg["nonfree"] is None, ffmpeg
assert ffmpeg["build_config_status"] != "ok", ffmpeg
PY
		then
			ok "package audit rejects $config_case FFmpeg configuration"
		else
			not_ok "package audit rejects $config_case FFmpeg configuration (rc $rc)"
			printf '%s\n' "$out" >&2
		fi
		rm -rf "$stage_config"
	done

	# A valid configure string in one resolved library must not mask a
	# malformed non-free configure string in another.
	cat > "$dir/malformed_nonfree.c" <<'EOF'
static const char ffmpeg_config[] __attribute__((used)) =
	"--enable-nonfree --prefix=/usr --enable-gpl --enable-shared\001";
void *avcodec_find_decoder_by_name(const char *name)
{
	(void)name;
	return (void *)1;
}
int avformat_network_init(void) { return 0; }
void *av_find_input_format(const char *name)
{
	(void)name;
	return (void *)1;
}
EOF
	stage_mixed=$dir/stage-mixed-config
	cp -a "$stage" "$stage_mixed"
	mixed_libdir=$stage_mixed/usr/lib/x86_64-linux-gnu
	cc -shared -fPIC -Wl,-soname,libavcodec.so.60 "$dir/malformed_nonfree.c" \
		-o "$mixed_libdir/libavcodec.so.60" || exit 1
	rc=0
	out=$(python3 "$tools/package-audit.py" --format native --version 9.9.9 \
		--stage "$stage_mixed" --report "$dir/mixed-config.json" 2>&1) || rc=$?
	if [ "$rc" -ne 0 ] &&
		printf '%s\n' "$out" | grep -q 'build configuration is unparseable' &&
		python3 - "$dir/mixed-config.json" <<'PY'
import json, sys
report = json.load(open(sys.argv[1]))
assert report["status"] == "failed", report["status"]
ffmpeg = report["ffaudio"]["ffmpeg"]
assert ffmpeg["build_config_status"] != "ok", ffmpeg
assert ffmpeg["nonfree"] is not False, ffmpeg
PY
	then
		ok "package audit rejects mixed valid and malformed FFmpeg library configurations"
	else
		not_ok "package audit rejects mixed valid and malformed FFmpeg library configurations (rc $rc)"
		printf '%s\n' "$out" >&2
	fi
	rm -rf "$stage_mixed"

	# Additional FFmpeg libraries resolved transitively through a direct
	# dependency must be inspected for complete non-free configuration too.
	transitive=$dir/stage-transitive-nonfree
	cp -a "$stage" "$transitive"
	transitive_libdir=$transitive/usr/lib/x86_64-linux-gnu
	cat > "$dir/transitive_nonfree.c" <<'EOF'
static const char ffmpeg_config[] __attribute__((used)) =
	"--prefix=/usr --enable-gpl --enable-shared --enable-nonfree";
void *avcodec_find_decoder_by_name(const char *name)
{
	(void)name;
	return (void *)1;
}
EOF
	cc -shared -fPIC -Wl,-soname,libavcodec.so.61 \
		"$dir/transitive_nonfree.c" \
		-o "$transitive_libdir/libavcodec.so.61" || exit 1
	cc -shared -fPIC -Wl,-soname,libavutil.so.58 "$dir/stub.c" \
		-L"$transitive_libdir" -Wl,--no-as-needed -l:libavcodec.so.61 \
		-o "$transitive_libdir/libavutil.so.58" || exit 1
	rc=0
	out=$(python3 "$tools/package-audit.py" --format native --version 9.9.9 \
		--stage "$transitive" --report "$dir/transitive-nonfree.json" 2>&1) || rc=$?
	if [ "$rc" -ne 0 ] &&
		printf '%s\n' "$out" | grep -q 'non-free' &&
		python3 - "$dir/transitive-nonfree.json" <<'PY'
import json, sys
report = json.load(open(sys.argv[1]))
assert report["status"] == "failed", report["status"]
ffaudio = report["ffaudio"]
assert ffaudio["ffmpeg"]["nonfree"] is True, ffaudio["ffmpeg"]
assert ffaudio["unresolved_ffmpeg"] == [], ffaudio["unresolved_ffmpeg"]
deps = {d["soname"]: d for d in ffaudio["ffmpeg_dependencies"]}
for soname in ("libavformat.so.60", "libavcodec.so.60",
               "libavutil.so.58", "libswresample.so.4"):
    assert deps[soname]["direct"] is True, deps[soname]
assert deps["libavcodec.so.61"]["direct"] is False, deps["libavcodec.so.61"]
assert all(d["resolved"] and d["inspection"] == "ok"
           for d in deps.values()), deps
PY
	then
		ok "package audit rejects transitive non-free FFmpeg libraries"
	else
		not_ok "package audit rejects transitive non-free FFmpeg libraries (rc $rc)"
		printf '%s\n' "$out" >&2
	fi
	rm -rf "$transitive"

	# Incomplete FFmpeg discovery must fail the audit and keep unresolved
	# libraries in the report so missing license and config evidence cannot pass.
	missing_one=$dir/stage-missing-one
	cp -a "$stage" "$missing_one"
	missing_libdir=$missing_one/usr/lib/x86_64-linux-gnu
	mkdir -p "$dir/missing-soname-libs"
	cc -shared -fPIC -Wl,-soname,libswresample.so.999 "$dir/stub.c" \
		-o "$dir/missing-soname-libs/libswresample.so.999" || exit 1
	cc -shared -fPIC -Wl,-soname,libffaudio.so "$dir/plugin.c" \
		-L"$missing_libdir" -L"$dir/missing-soname-libs" \
		-Wl,--no-as-needed -l:libavformat.so.60 \
		-l:libavcodec.so.60 -l:libavutil.so.58 \
		-l:libswresample.so.999 \
		-o "$missing_libdir/xmms/Input/libffaudio.so" || exit 1
	rc=0
	out=$(python3 "$tools/package-audit.py" --format native --version 9.9.9 \
		--stage "$missing_one" --report "$dir/missing-one.json" 2>&1) || rc=$?
	if [ "$rc" -ne 0 ] &&
		printf '%s\n' "$out" | grep -q 'libswresample.so.999' &&
		python3 - "$dir/missing-one.json" <<'PY'
import json, sys
report = json.load(open(sys.argv[1]))
assert report["status"] == "failed", report["status"]
assert report["ffaudio"]["linked_ffmpeg"] is True, report["ffaudio"]
assert "libswresample.so.999" in report["ffaudio"]["unresolved_ffmpeg"], report["ffaudio"]
assert any("libswresample.so.999" in e for e in report["errors"]), report["errors"]
PY
	then
		ok "package audit fails when one linked FFmpeg library is unresolved"
	else
		not_ok "package audit fails when one linked FFmpeg library is unresolved (rc $rc)"
		printf '%s\n' "$out" >&2
	fi
	rm -rf "$missing_one"

	all_unresolved=$dir/stage-all-unresolved
	cp -a "$stage" "$all_unresolved"
	all_unresolved_libdir=$all_unresolved/usr/lib/x86_64-linux-gnu
	for lib in libavformat.so.999 libavcodec.so.999 \
		libavutil.so.999 libswresample.so.999; do
		cc -shared -fPIC -Wl,-soname,"$lib" "$dir/stub.c" \
			-o "$dir/missing-soname-libs/$lib" || exit 1
	done
	cc -shared -fPIC -Wl,-soname,libffaudio.so "$dir/plugin.c" \
		-L"$dir/missing-soname-libs" -Wl,--no-as-needed \
		-l:libavformat.so.999 -l:libavcodec.so.999 \
		-l:libavutil.so.999 -l:libswresample.so.999 \
		-o "$all_unresolved_libdir/xmms/Input/libffaudio.so" || exit 1
	rm -f "$all_unresolved_libdir"/libavformat.so.60 \
		"$all_unresolved_libdir"/libavcodec.so.60 \
		"$all_unresolved_libdir"/libavutil.so.58 \
		"$all_unresolved_libdir"/libswresample.so.4
	rc=0
	out=$(python3 "$tools/package-audit.py" --format native --version 9.9.9 \
		--stage "$all_unresolved" --report "$dir/all-unresolved.json" \
		--allow-unavailable-codec-probe 2>&1) || rc=$?
	if [ "$rc" -ne 0 ] &&
		printf '%s\n' "$out" | grep -q 'build configuration' &&
		python3 - "$dir/all-unresolved.json" <<'PY'
import json, sys
report = json.load(open(sys.argv[1]))
assert report["status"] == "failed", report["status"]
ffaudio = report["ffaudio"]
assert ffaudio["linked_ffmpeg"] is True, ffaudio
assert len(ffaudio["unresolved_ffmpeg"]) == 4, ffaudio
assert all(dep["resolved"] is False for dep in ffaudio["ffmpeg_dependencies"]), ffaudio
assert any("build configuration" in e for e in report["errors"]), report["errors"]
PY
	then
		ok "package audit fails when all required FFmpeg libraries are unresolved"
	else
		not_ok "package audit fails when all required FFmpeg libraries are unresolved (rc $rc)"
		printf '%s\n' "$out" >&2
	fi
	rm -rf "$all_unresolved" "$dir/missing-soname-libs"

	# An unavailable codec probe is failed by default and partial, never
	# passed, even when explicitly allowed.
	stage_unavailable=$dir/stage-unavailable
	cp -a "$stage" "$stage_unavailable"
	cc -shared -fPIC -Wl,-soname,libavcodec.so.60 "$dir/format.c" \
		-o "$stage_unavailable/usr/lib/x86_64-linux-gnu/libavcodec.so.60" || exit 1
	rc=0
	out=$(python3 "$tools/package-audit.py" --format native --version 9.9.9 \
		--stage "$stage_unavailable" --report "$dir/unavailable-failed.json" \
		--allow-unavailable-codec-probe 2>&1) || rc=$?
	if [ "$rc" -ne 0 ] &&
		python3 - "$dir/unavailable-failed.json" <<'PY'
import json, sys
report = json.load(open(sys.argv[1]))
assert report["status"] == "partial", report["status"]
probe = report["ffaudio"]["codec_probe"]
assert probe["status"] == "unavailable", probe
PY
	then
		ok "package audit reports an allowed unavailable codec probe as partial, not passed"
	else
		not_ok "package audit reports an allowed unavailable codec probe as partial, not passed (rc $rc)"
		printf '%s\n' "$out" >&2
	fi
	rc=0
	out=$(python3 "$tools/package-audit.py" --format native --version 9.9.9 \
		--stage "$stage_unavailable" --report "$dir/unavailable-failed.json" 2>&1) || rc=$?
	if [ "$rc" -ne 0 ] &&
		printf '%s\n' "$out" | grep -q 'codec availability probe unavailable' &&
		python3 - "$dir/unavailable-failed.json" <<'PY'
import json, sys
report = json.load(open(sys.argv[1]))
assert report["status"] == "failed", report["status"]
PY
	then
		ok "package audit fails an unavailable codec probe by default"
	else
		not_ok "package audit fails an unavailable codec probe by default (rc $rc)"
		printf '%s\n' "$out" >&2
	fi
	rm -rf "$stage_unavailable"

	cat > "$stage/usr/bin/xmms-classic" <<'EOF'
#!/bin/sh
case ${1:-} in
	--version)
		printf 'xmms-classic 9.9.9\n'
		exit 0
		;;
esac
pcm=
if [ -n "${ALSA_CONFIG_PATH:-}" ] && [ -f "$ALSA_CONFIG_PATH" ]; then
	pcm=$(sed -n 's/^[[:space:]]*file "\(.*\)"/\1/p' "$ALSA_CONFIG_PATH" |
		head -n 1)
fi
if [ -n "$pcm" ]; then
	case ${1:-} in
	tone://*)
		dd if=/dev/zero bs=2048 count=1 2>/dev/null |
			LC_ALL=C tr '\000' '\177' >> "$pcm"
		;;
	*)
		mode=$(sed -n 's/^equalizer_active=//p' \
			"${XMMS_USER_DIR:-/nonexistent}/config" 2>/dev/null |
			tail -n 1)
		if [ "$mode" = TRUE ]; then
			dd if=/dev/zero bs=256 count=1 2>/dev/null |
				LC_ALL=C tr '\000' '\077' >> "$pcm"
		else
			dd if=/dev/zero bs=256 count=1 2>/dev/null |
				LC_ALL=C tr '\000' '\177' >> "$pcm"
		fi
		;;
	esac
fi
sleep 30
EOF
	cat > "$stage/usr/bin/wmxmms" <<'EOF'
#!/bin/sh
[ "${1:-}" = --version ] && printf 'wmxmms 9.9.9\n'
EOF
	for helper in xmms-prefs xmms-vis; do
		cat > "$stage/usr/bin/$helper" <<'EOF'
#!/bin/sh
exit 0
EOF
	done
	chmod +x "$stage/usr/bin/xmms-classic" "$stage/usr/bin/wmxmms" \
		"$stage/usr/bin/xmms-prefs" "$stage/usr/bin/xmms-vis"
	if command -v unzip >/dev/null 2>&1; then
		ln -s "$(command -v unzip)" "$stage/usr/bin/unzip"
	fi
	rc=0
	out=$(env -u DISPLAY XMMS_SMOKE_PLAYBACK_SECS=1 \
		/bin/sh "$tools/package-smoke.sh" --version 9.9.9 \
		--checks ffaudio,eq,legacy-plugin "$stage" 2>&1) || rc=$?
	if [ "$rc" -eq 0 ] &&
		printf '%s\n' "$out" | grep -q 'ok - ffaudio:' &&
		printf '%s\n' "$out" | grep -q 'ok - eq:' &&
		printf '%s\n' "$out" | grep -q 'ok - legacy-plugin:'; then
		ok "package smoke checks ffaudio exports, equalizer playback, and legacy plugin loading"
	else
		not_ok "package smoke checks ffaudio exports, equalizer playback, and legacy plugin loading (rc $rc)"
		printf '%s\n' "$out" >&2
	fi

	# A launcher that stays alive without decoded PCM, or exits 0 early,
	# must not be accepted as successful playback or equalizer evidence.
	cp "$stage/usr/bin/xmms-classic" "$dir/xmms-classic.good"
	cat > "$stage/usr/bin/xmms-classic" <<'EOF'
#!/bin/sh
case ${1:-} in
	--version) printf 'xmms-classic 9.9.9\n' ;;
	*) sleep 30 ;;
esac
EOF
	chmod +x "$stage/usr/bin/xmms-classic"
	rc=0
	out=$(env -u DISPLAY XMMS_SMOKE_PLAYBACK_SECS=1 \
		/bin/sh "$tools/package-smoke.sh" --version 9.9.9 \
		--checks playback,eq,legacy-plugin "$stage" 2>&1) || rc=$?
	if [ "$rc" -ne 0 ] &&
		printf '%s\n' "$out" | grep -q 'not ok - playback:' &&
		printf '%s\n' "$out" | grep -q 'not ok - eq:' &&
		printf '%s\n' "$out" | grep -q 'not ok - legacy-plugin:'; then
		ok "package smoke rejects launchers without decoded PCM evidence"
	else
		not_ok "package smoke rejects launchers without decoded PCM evidence (rc $rc)"
		printf '%s\n' "$out" >&2
	fi
	cat > "$stage/usr/bin/xmms-classic" <<'EOF'
#!/bin/sh
case ${1:-} in
	--version) printf 'xmms-classic 9.9.9\n' ;;
	tone://*)
		pcm=$(sed -n 's/^[[:space:]]*file "\(.*\)"/\1/p' "$ALSA_CONFIG_PATH" | head -n 1)
		dd if=/dev/zero bs=2048 count=1 2>/dev/null | LC_ALL=C tr '\000' '\177' >> "$pcm"
		exit 0
		;;
	*) exit 0 ;;
esac
EOF
	chmod +x "$stage/usr/bin/xmms-classic"
	rc=0
	out=$(env -u DISPLAY XMMS_SMOKE_PLAYBACK_SECS=1 \
		/bin/sh "$tools/package-smoke.sh" --version 9.9.9 \
		--checks playback,eq,legacy-plugin "$stage" 2>&1) || rc=$?
	if [ "$rc" -ne 0 ] &&
		printf '%s\n' "$out" | grep -q 'not ok - playback:' &&
		printf '%s\n' "$out" | grep -q 'not ok - eq:' &&
		printf '%s\n' "$out" | grep -q 'not ok - legacy-plugin:'; then
		ok "package smoke rejects launchers that exit successfully before the smoke window"
	else
		not_ok "package smoke rejects launchers that exit successfully before the smoke window (rc $rc)"
		printf '%s\n' "$out" >&2
	fi
	cat > "$stage/usr/bin/xmms-classic" <<'EOF'
#!/bin/sh
case ${1:-} in
	--version) printf 'xmms-classic 9.9.9\n' ;;
esac
pcm=$(sed -n 's/^[[:space:]]*file "\(.*\)"/\1/p' "$ALSA_CONFIG_PATH" | head -n 1)
if [ -n "$pcm" ]; then
	dd if=/dev/zero bs=4096 count=1 2>/dev/null >> "$pcm"
fi
sleep 30
EOF
	chmod +x "$stage/usr/bin/xmms-classic"
	rc=0
	out=$(env -u DISPLAY XMMS_SMOKE_PLAYBACK_SECS=1 \
		/bin/sh "$tools/package-smoke.sh" --version 9.9.9 \
		--checks playback,eq,legacy-plugin "$stage" 2>&1) || rc=$?
	if [ "$rc" -ne 0 ] &&
		printf '%s\n' "$out" | grep -q 'not ok - playback:' &&
		printf '%s\n' "$out" | grep -q 'not ok - eq:' &&
		printf '%s\n' "$out" | grep -q 'not ok - legacy-plugin:'; then
		ok "package smoke rejects all-zero captured PCM"
	else
		not_ok "package smoke rejects all-zero captured PCM (rc $rc)"
		printf '%s\n' "$out" >&2
	fi
	cp "$dir/xmms-classic.good" "$stage/usr/bin/xmms-classic"
	chmod +x "$stage/usr/bin/xmms-classic"

	# The staged radio helper must observe decoded PCM, not only a loopback
	# request and process survival.
	radio_stage=$dir/radio-stage
	mkdir -p "$radio_stage/usr/bin"
	cat > "$radio_stage/usr/bin/xmms-classic" <<'EOF'
#!/usr/bin/env python3
import os
import re
import ssl
import sys
import time
import urllib.request

url = sys.argv[1]
try:
    context = ssl._create_unverified_context()
    urllib.request.urlopen(url, timeout=2, context=context).read(64)
except Exception:
    pass
if os.environ.get("FAKE_RADIO_MODE") == "good":
    config = os.environ.get("ALSA_CONFIG_PATH", "")
    match = re.search(r'file "([^"]+)"', open(config).read())
    if match:
        with open(match.group(1), "ab") as output:
            output.write(b"\x7f" * 4096)
time.sleep(30)
EOF
	chmod +x "$radio_stage/usr/bin/xmms-classic"
	rc=0
	out=$(DISPLAY=:fixture FAKE_RADIO_MODE=good \
		python3 "$tools/verify-staged-radio.py" "$radio_stage" \
		--seconds 1 2>&1) || rc=$?
	if [ "$rc" -eq 0 ] &&
		printf '%s\n' "$out" | grep -q 'ok - staged-radio/http:' &&
		printf '%s\n' "$out" | grep -q 'ok - staged-radio/https:' &&
		printf '%s\n' "$out" | grep -q 'decoded PCM'; then
		ok "staged radio helper accepts loopback stations with decoded PCM"
	else
		not_ok "staged radio helper accepts loopback stations with decoded PCM (rc $rc)"
		printf '%s\n' "$out" >&2
	fi
	rc=0
	out=$(DISPLAY=:fixture FAKE_RADIO_MODE=empty \
		python3 "$tools/verify-staged-radio.py" "$radio_stage" \
		--seconds 1 2>&1) || rc=$?
	if [ "$rc" -ne 0 ] &&
		printf '%s\n' "$out" | grep -q 'not ok - staged-radio/http:' &&
		printf '%s\n' "$out" | grep -q 'decoded PCM'; then
		ok "staged radio helper rejects loopback stations without decoded PCM"
	else
		not_ok "staged radio helper rejects loopback stations without decoded PCM (rc $rc)"
		printf '%s\n' "$out" >&2
	fi
fi

if test "$failures" -ne 0; then
	echo "$failures package ffaudio checks failed" >&2
	exit 1
fi
