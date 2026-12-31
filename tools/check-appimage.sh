#!/usr/bin/env bash
set -euo pipefail

if [ "$#" -gt 2 ]; then
	echo "usage: $0 [PROJECT_ROOT [APPIMAGE_DIRECTORY]]" >&2
	exit 2
fi

script_dir="$(cd "$(dirname "$0")" && pwd)"
root="${1:-$(cd "$script_dir/.." && pwd)}"
declared_version="$(sed -n '1p' "$root/VERSION")"
if [ -z "$declared_version" ]; then
	echo "check-appimage: FAIL: could not read the version from VERSION" >&2
	exit 1
fi

if [ "$#" -ge 2 ]; then
	appimage_dir="$2"
else
	appimage_dir=
	for candidate in "$root/dist/appimage" "$root/appimage-artifacts"; do
		shopt -s nullglob
		candidate_images=("$candidate"/xmms-classic_"$declared_version"_*.AppImage)
		shopt -u nullglob
		if [ "${#candidate_images[@]}" -gt 0 ]; then
			appimage_dir="$candidate"
			break
		fi
	done
	[ -n "$appimage_dir" ] || appimage_dir="$root/dist/appimage"
fi

shopt -s nullglob
appimages=("$appimage_dir"/xmms-classic_"$declared_version"_*.AppImage)
shopt -u nullglob
if [ "${#appimages[@]}" -ne 1 ]; then
	echo "check-appimage: expected exactly one xmms-classic_${declared_version}_*.AppImage in $appimage_dir, found ${#appimages[@]}" >&2
	echo "check-appimage: run \`just package appimage\` or \`make appimage\` first" >&2
	exit 1
fi
appimage="${appimages[0]}"
appimage="$(cd "$(dirname "$appimage")" && pwd)/$(basename "$appimage")"

fail() {
	echo "check-appimage: FAIL: $*" >&2
	exit 1
}

extract_root=
player_pid=
player_wait_pid=

cleanup_extract()
{
	if [ -n "${player_pid:-}" ]; then
		kill "$player_pid" 2>/dev/null || :
	fi
	if [ -n "${player_wait_pid:-}" ]; then
		kill "$player_wait_pid" 2>/dev/null || :
	fi
	if [ -n "${extract_root:-}" ]; then
		rm -rf "$extract_root"
	fi
}

stop_player()
{
	local i
	if [ -n "${player_pid:-}" ]; then
		kill "$player_pid" 2>/dev/null || :
		for ((i = 0; i < 50; i++)); do
			kill -0 "$player_pid" 2>/dev/null || break
			sleep 0.1
		done
		kill -9 "$player_pid" 2>/dev/null || :
		wait "$player_pid" 2>/dev/null || :
	fi
	player_pid=
	if [ -n "${player_wait_pid:-}" ]; then
		for ((i = 0; i < 50; i++)); do
			kill -0 "$player_wait_pid" 2>/dev/null || break
			sleep 0.1
		done
		kill -9 "$player_wait_pid" 2>/dev/null || :
		wait "$player_wait_pid" 2>/dev/null || :
	fi
	player_wait_pid=
}

launch_and_verify_maps()
{
	local label=$1
	local mode=$2
	shift 2
	local work_home=$extract_root/home-${mode}
	local work_tmp=$extract_root/tmp-${mode}
	local work_runtime=$extract_root/runtime-${mode}
	local pidfile=$extract_root/player-${mode}.pid
	local log=$extract_root/player-${mode}.log
	local maps=$extract_root/player-${mode}.maps
	local i item foreign
	mkdir -p -m 700 "$work_home/.xmms" "$work_tmp" "$work_runtime"
	rm -f "$pidfile" "$log" "$maps"
	local -a launch_env=(
		HOME="$work_home"
		TMPDIR="$work_tmp"
		XDG_RUNTIME_DIR="$work_runtime"
		XMMS_USER_DIR="$work_home/.xmms"
		PATH="$appdir/usr/bin:/usr/bin:/bin"
	)
	if [ "$mode" = direct ]; then
		launch_env+=(
			LD_LIBRARY_PATH="$appdir/usr/lib"
			XDG_DATA_DIRS="$appdir/usr/share:/usr/share"
			GSETTINGS_SCHEMA_DIR="$appdir/usr/share/glib-2.0/schemas"
		)
	fi
	local -a clean_env=(
		env -u XMMS_PLUGIN_DIR -u XMMS_DATA_DIR -u XMMS_LOCALE_DIR
		-u XMMS_FONT_PATH -u LD_LIBRARY_PATH -u GDK_PIXBUF_MODULE_FILE
		-u FONTCONFIG_FILE -u PULSE_SERVER -u XDG_DATA_DIRS
		-u GSETTINGS_SCHEMA_DIR
	)
	local -a wrapper=(
		sh -c 'echo $$ > "$1"; shift; exec "$@"' sh "$pidfile"
	)
	if [ -n "${DISPLAY:-}" ]; then
		"${clean_env[@]}" "${launch_env[@]}" "${wrapper[@]}" "$@" \
			>"$log" 2>&1 &
	else
		xvfb-run --auto-servernum "${clean_env[@]}" "${launch_env[@]}" \
			"${wrapper[@]}" "$@" >"$log" 2>&1 &
	fi
	player_wait_pid=$!
	for ((i = 0; i < 100; i++)); do
		[ -s "$pidfile" ] && break
		kill -0 "$player_wait_pid" 2>/dev/null || break
		sleep 0.1
	done
	if [ ! -s "$pidfile" ]; then
		sed -n '1,40p' "$log" >&2 || :
		fail "$label did not start a player process"
	fi
	player_pid=$(cat "$pidfile")
	local -a expected=(
		usr/lib/libxmms.so.1
		usr/lib/libgtk-4.so.1
		usr/lib/libglib-2.0.so.0
		usr/lib/xmms/Output/libALSA.so
		usr/lib/xmms/Input/libffaudio.so
		usr/lib/xmms/General/libcoverviewerxp.so
		usr/lib/xmms/Visualization/libsanalyzer.so
	)
	local ready=0
	for ((i = 0; i < 100; i++)); do
		kill -0 "$player_pid" 2>/dev/null || break
		if [ -r "/proc/$player_pid/maps" ]; then
			sed 's/\\040/ /g' "/proc/$player_pid/maps" > "$maps"
			ready=1
			for item in "${expected[@]}"; do
				if ! grep -Fq -- "$appdir/$item" "$maps"; then
					ready=0
					break
				fi
			done
			[ "$ready" -eq 1 ] && break
		fi
		sleep 0.1
	done
	if [ "$ready" -ne 1 ]; then
		sed -n '1,40p' "$log" >&2 || :
		if [ -r "/proc/$player_pid/maps" ]; then
			sed 's/\\040/ /g' "/proc/$player_pid/maps" > "$maps"
			for item in "${expected[@]}"; do
				grep -Fq -- "$appdir/$item" "$maps" ||
					echo "check-appimage: missing bundled mapping: $appdir/$item" >&2
			done
		fi
		stop_player
		fail "$label did not load bundled libraries and plugins from the relocated path"
	fi
	foreign=$(grep -F 'libxmms.so' "$maps" | grep -Fv -- "$appdir/" || :)
	if [ -n "$foreign" ]; then
		stop_player
		fail "$label loaded libxmms outside the relocated AppDir: $foreign"
	fi
	foreign_ffmpeg=$(grep -E 'lib(avformat|avcodec|avutil|swresample)\.so' "$maps" |
		grep -Fv -- "$appdir/" || :)
	if [ -n "$foreign_ffmpeg" ]; then
		stop_player
		fail "$label loaded FFmpeg outside the relocated AppDir: $foreign_ffmpeg"
	fi
	stop_player
	echo "check-appimage: $label loaded bundled libraries and plugins from the relocated path"
}

echo "check-appimage: inspecting $(basename "$appimage")"

expected_name="xmms-classic_${declared_version}_amd64.AppImage"
[ "$(basename "$appimage")" = "$expected_name" ] ||
	fail "expected filename $expected_name"

magic="$(dd if="$appimage" bs=1 skip=8 count=3 2>/dev/null | od -An -tx1 | tr -d ' \n')"
[ "$magic" = "414902" ] ||
	fail "not a type-2 AppImage (magic at offset 8 is '$magic', expected 414902)"

extract_root="$(mktemp -d)"
trap cleanup_extract EXIT HUP INT TERM
relocated_root="$extract_root/XMMS Classic relocated"
extract_subdir="$relocated_root/unpack path"
mkdir -p "$extract_subdir"
(
	cd "$extract_subdir"
	"$appimage" --appimage-extract >/dev/null
) || fail "could not extract the AppImage without FUSE"
[ -d "$extract_subdir/squashfs-root" ] ||
	fail "extraction did not create squashfs-root"
mkdir -p "$relocated_root"
mv "$extract_subdir/squashfs-root" "$relocated_root/XMMS Classic.AppDir"
appdir="$relocated_root/XMMS Classic.AppDir"
[ -d "$appdir" ] || fail "could not relocate the extracted AppImage"

if [ -e "$appdir/usr/lib/xmms/Input/libaac.so" ]; then
	fail "retired AAC input plugin is present in the AppImage payload"
fi
if [ -e "$appdir/usr/lib/xmms/Input/libwav.so" ]; then
	fail "retired WAV input plugin is present in the AppImage payload"
fi
if [ -e "$appdir/usr/lib/xmms/Input/libmpg123.so" ]; then
	fail "retired MPEG input plugin is present in the AppImage payload"
fi

for entry in \
	AppRun \
	xmms-classic.desktop \
	xmms-classic.png \
	.DirIcon \
	usr/bin/xmms-classic \
	usr/bin/xmms-prefs \
	usr/bin/xmms-vis \
	usr/bin/wmxmms \
	usr/bin/unzip \
	usr/lib/x86_64-linux-gnu/alsa-lib/libasound_module_pcm_pulse.so \
	usr/lib/x86_64-linux-gnu/alsa-lib/libasound_module_ctl_pulse.so \
	usr/lib/xmms/Output/libALSA.so \
	usr/lib/xmms/Input/libffaudio.so \
	usr/lib/xmms/Input/libmikmod.so \
	usr/lib/xmms/General/libcoverviewerxp.so \
	usr/share/xmms/coverviewerxp/empty_cover.jpg \
	usr/share/xmms/coverviewerxp/lyrics_yes.png \
	usr/share/xmms/coverviewerxp/lyrics_no.png \
	usr/lib/xmms/VisClient/libopengl_spectrum_vis.so \
	usr/lib/xmms/Visualization/libogl_spectrum.so \
	usr/lib/xmms/Visualization/libbscope.so \
	usr/lib/xmms/Visualization/libsanalyzer.so \
	usr/share/alsa/alsa.conf \
	usr/share/alsa/xmms-pulse-default.conf \
	usr/share/applications/santa-dj-visualization.desktop \
	usr/share/icons/hicolor/512x512/apps/santa-dj-visualization.png \
	usr/share/fonts/X11/misc/fonts.dir \
	usr/share/doc/xmms-classic/copyright \
	usr/share/doc/xmms-classic/COPYING \
	usr/share/fonts/X11/misc/fonts.alias \
	usr/share/fonts/truetype/dejavu/DejaVuSans.ttf \
	usr/share/glib-2.0/schemas/gschemas.compiled \
	usr/lib/x86_64-linux-gnu/gdk-pixbuf-2.0/2.10.0/loaders.cache.template \
	etc/fonts/fonts.conf.template; do
	[ -e "$appdir/$entry" ] || fail "expected payload entry missing: $entry"
done

[ -x "$appdir/usr/bin/unzip" ] ||
	fail "the staged unzip binary is not executable"
if [ -e "$appdir/usr/lib/xmms/Input/libvorbis.so" ]; then
	fail "retired Vorbis input plugin is present in the payload"
fi
compgen -G "$appdir/usr/lib/libxmms.so.1*" >/dev/null ||
	fail "libxmms.so.1 is missing from the payload"
compgen -G "$appdir/usr/share/locale/*/LC_MESSAGES/xmms.mo" >/dev/null ||
	fail "installed translations are missing from the payload"
compgen -G "$appdir/usr/lib/x86_64-linux-gnu/gdk-pixbuf-2.0/2.10.0/loaders/*.so" >/dev/null ||
	fail "gdk-pixbuf loaders are missing from the payload"

for lib in libgtk-4.so.1 libglib-2.0.so.0 libgdk_pixbuf-2.0.so.0 libasound.so.2; do
	[ -e "$appdir/usr/lib/$lib" ] ||
		fail "bundled runtime library missing: $lib"
done
for lib in libavformat libavcodec libavutil libswresample; do
	compgen -G "$appdir/usr/lib/$lib.so.*" >/dev/null ||
		fail "bundled FFmpeg library missing: $lib"
done
compgen -G "$appdir/usr/lib/xmms/libxmms-audio-tags.so" >/dev/null ||
	fail "bundled audio tags provider missing from the payload"
compgen -G "$appdir/usr/lib/libpulse.so.*" >/dev/null ||
	fail "bundled PulseAudio client library missing"
compgen -G "$appdir/usr/lib/libpulsecommon-*.so" >/dev/null ||
	fail "bundled PulseAudio common library missing"

alsa_pulse="$appdir/usr/share/alsa/xmms-pulse-default.conf"
grep -q '^pcm\.!default' "$alsa_pulse" ||
	fail "PulseAudio ALSA override does not set pcm.!default"
grep -q '^ctl\.!default' "$alsa_pulse" ||
	fail "PulseAudio ALSA override does not set ctl.!default"
grep -q 'type pulse' "$alsa_pulse" ||
	fail "PulseAudio ALSA override does not route through PulseAudio"
if compgen -G "$appdir/usr/lib/libc.so.*" >/dev/null ||
	compgen -G "$appdir/usr/lib/ld-linux*" >/dev/null ||
	compgen -G "$appdir/usr/lib/libm.so.*" >/dev/null; then
	fail "glibc or the dynamic loader is bundled"
fi
if compgen -G "$appdir/usr/lib/libGL.so.*" >/dev/null ||
	compgen -G "$appdir/usr/lib/libEGL.so.*" >/dev/null ||
	compgen -G "$appdir/usr/lib/libdrm.so.*" >/dev/null ||
	compgen -G "$appdir/usr/lib/libgbm.so.*" >/dev/null; then
	fail "host graphics driver libraries are bundled"
fi
if compgen -G "$appdir/usr/lib/libwayland-client.so.*" >/dev/null; then
	fail "host Wayland client library is bundled"
fi

if [ -e "$appdir/usr/include" ] || [ -e "$appdir/usr/lib/pkgconfig" ] ||
	[ -e "$appdir/usr/share/gettext" ] ||
	[ -e "$appdir/usr/share/aclocal" ] || [ -e "$appdir/usr/bin/xmms-config" ]; then
	fail "development files are present in the runtime AppImage"
fi
if find "$appdir" \( -name '*.a' -o -name '*.la' \) -print -quit | grep -q .; then
	fail "static archives or libtool files are present in the runtime AppImage"
fi

desktop="$appdir/xmms-classic.desktop"
grep -q '^Exec=xmms-classic$' "$desktop" || fail "desktop entry has no Exec=xmms-classic line"
grep -q '^Name=XMMS Classic$' "$desktop" || fail "desktop entry Name is not XMMS Classic"
grep -q '^Icon=xmms-classic$' "$desktop" || fail "desktop entry Icon is not xmms-classic"
grep -q '^StartupWMClass=xmms$' "$desktop" ||
	fail "desktop entry does not associate the launcher with the xmms window class"
grep -q '^Actions=show-all-windows;show-skinned-windows;$' "$desktop" ||
	fail "desktop entry has no window actions"
grep -q '^Exec=xmms-classic --show-all-windows$' "$desktop" ||
	fail "desktop entry does not wire Show All Windows"
grep -q '^Exec=xmms-classic --show-skinned-windows$' "$desktop" ||
	fail "desktop entry does not wire Show Skinned Windows"
grep -q '^Type=Application$' "$desktop" || fail "desktop entry is not Type=Application"
grep -q '^Terminal=false$' "$desktop" || fail "desktop entry does not set Terminal=false"
grep -q '^Categories=AudioVideo;Audio;Player;' "$desktop" ||
	fail "desktop entry Categories do not mirror the deb"
if command -v desktop-file-validate >/dev/null 2>&1; then
	desktop-file-validate "$desktop" ||
		fail "desktop-file-validate rejected the desktop entry"
else
	echo "check-appimage: desktop-file-validate not installed; skipped (structure still checked)"
fi
vis_desktop="$appdir/usr/share/applications/santa-dj-visualization.desktop"
grep -q '^Icon=santa-dj-visualization$' "$vis_desktop" ||
	fail "visualizer desktop entry Icon is not santa-dj-visualization"
grep -q '^StartupWMClass=santa-dj-visualization$' "$vis_desktop" ||
	fail "visualizer desktop entry does not match its window class"
if command -v desktop-file-validate >/dev/null 2>&1; then
	desktop-file-validate "$vis_desktop" ||
		fail "desktop-file-validate rejected the visualizer desktop entry"
fi

apprun="$appdir/AppRun"
for export_line in \
	'XMMS_PLUGIN_DIR=' \
	'XMMS_DATA_DIR=' \
	'XMMS_LOCALE_DIR=' \
	'XMMS_FONT_PATH=' \
	'PATH=' \
	'LD_LIBRARY_PATH=' \
	'XDG_DATA_DIRS=' \
	'GSETTINGS_SCHEMA_DIR=' \
	'GDK_PIXBUF_MODULE_FILE=' \
	'FONTCONFIG_FILE=' \
	'ALSA_CONFIG_PATH=' \
	'ALSA_PLUGIN_DIR=' \
	'PULSE_SERVER='; do
	grep -q "$export_line" "$apprun" ||
		fail "AppRun lost the $export_line export"
done
grep -Fq 'pulse_socket=' "$apprun" ||
	fail "AppRun has no host PulseAudio socket detection"
grep -Fq '[ -S "$pulse_socket" ]' "$apprun" ||
	fail "AppRun does not test for the host PulseAudio socket"
grep -Fq 'if [ -z "${ALSA_CONFIG_PATH:-}" ]; then' "$apprun" ||
	fail "AppRun does not preserve a caller ALSA_CONFIG_PATH override"
for snap_only in \
	'XMMS_SOCKET_ABSTRACT=' \
	'GTK_A11Y=none' \
	'GSK_RENDERER=cairo' \
	'XMMS_USER_DIR=' \
	'GIO_MODULE_DIR='; do
	if grep -Fq "$snap_only" "$apprun"; then
		fail "AppRun carries the snap-only setting $snap_only"
	fi
done
grep -Fq 'exec "$APPDIR/usr/bin/xmms-classic" "$@"' "$apprun" ||
	fail "AppRun no longer execs the bundled xmms-classic binary"

for env_name in XMMS_PLUGIN_DIR XMMS_DATA_DIR XMMS_LOCALE_DIR; do
	grep -aFq "$env_name" "$appdir/usr/bin/xmms-classic" ||
		fail "usr/bin/xmms-classic does not carry the $env_name override"
done
grep -aFq XMMS_LOCALE_DIR "$appdir/usr/bin/xmms-prefs" ||
	fail "usr/bin/xmms-prefs does not carry the XMMS_LOCALE_DIR override"
grep -aFq XMMS_LOCALE_DIR "$appdir/usr/bin/xmms-vis" ||
	fail "usr/bin/xmms-vis does not carry the XMMS_LOCALE_DIR override"
grep -aFq XMMS_DATA_DIR "$appdir/usr/bin/wmxmms" ||
	fail "usr/bin/wmxmms does not carry the XMMS_DATA_DIR override"
grep -aFq XMMS_LOCALE_DIR "$appdir/usr/bin/wmxmms" ||
	fail "usr/bin/wmxmms does not carry the XMMS_LOCALE_DIR override"
grep -Fq '@APPDIR@' "$appdir/usr/lib/x86_64-linux-gnu/gdk-pixbuf-2.0/2.10.0/loaders.cache.template" ||
	fail "gdk-pixbuf loader cache template lacks @APPDIR@"
grep -Fq '@APPDIR@' "$appdir/etc/fonts/fonts.conf.template" ||
	fail "fontconfig template lacks @APPDIR@"

smoke_home="$extract_root/home"
smoke_tmp="$extract_root/tmp"
smoke_no_pulse="$extract_root/no-pulse-runtime"
smoke_pulse="$extract_root/pulse-runtime"
mkdir -p -m 700 "$smoke_home" "$smoke_tmp" "$smoke_no_pulse" "$smoke_pulse"
version_output="$(
	cd "$extract_root"
	env -u XMMS_PLUGIN_DIR -u XMMS_DATA_DIR -u XMMS_LOCALE_DIR \
		-u LD_LIBRARY_PATH -u GDK_PIXBUF_MODULE_FILE -u FONTCONFIG_FILE \
		-u PULSE_SERVER \
		HOME="$smoke_home" TMPDIR="$smoke_tmp" \
		XDG_RUNTIME_DIR="$smoke_no_pulse" \
		"$appdir/AppRun" --version 2>&1
)" || fail "extracted AppRun --version failed: $version_output"
[ "$version_output" = "xmms-classic $declared_version" ] ||
	fail "AppRun --version printed '$version_output', expected 'xmms-classic $declared_version'"

version_output="$(
	cd "$extract_root"
	env -u XMMS_PLUGIN_DIR -u XMMS_DATA_DIR -u XMMS_LOCALE_DIR \
		-u LD_LIBRARY_PATH -u GDK_PIXBUF_MODULE_FILE -u FONTCONFIG_FILE \
		HOME="$smoke_home" TMPDIR="$smoke_tmp" \
		XDG_RUNTIME_DIR="$smoke_pulse" \
		PULSE_SERVER="unix:/nonexistent-xmms-pulse" \
		"$appdir/AppRun" --version 2>&1
)" || fail "extracted AppRun --version with PulseAudio failed: $version_output"
[ "$version_output" = "xmms-classic $declared_version" ] ||
	fail "AppRun --version with PulseAudio printed '$version_output', expected 'xmms-classic $declared_version'"

smoke_output="$(
	"$root/tools/package-smoke.sh" --version "$declared_version" \
		--checks playback,discovery,helpers,skin,cvr-default,ffaudio,eq,legacy-plugin \
		"$appdir" 2>&1
)" || {
	printf '%s\n' "$smoke_output" >&2
	fail "package smoke checks failed"
}
printf '%s\n' "$smoke_output"

launch_and_verify_maps "AppRun smoke" apprun "$appdir/AppRun"
launch_and_verify_maps "portable binary smoke" direct \
	"$appdir/usr/bin/xmms-classic"

# Reproduce the host's 99-pipewire-default.conf through the same ALSA load hook.
cat > "$smoke_home/.asoundrc" <<'EOF'
pcm.!default { type pipewire }
ctl.!default { type pipewire }
EOF

# Run the probe in place of the extracted player to use AppRun's library and
# config paths. Resolving the defaults needs neither a sound card nor a server.
cc -x c -o "$appdir/usr/bin/xmms-classic" - -lasound <<'EOF'
#include <alsa/asoundlib.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
	const char *keys[] = { "pcm.default.type", "ctl.default.type" };

	if (argc != 2 || snd_config_update() < 0)
		return 1;
	for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++)
	{
		snd_config_t *node;
		const char *type;

		if (snd_config_search(snd_config, keys[i], &node) < 0 ||
		    snd_config_get_string(node, &type) < 0)
			return 1;
		if (strcmp(type, argv[1]) != 0)
		{
			fprintf(stderr, "%s: expected %s, got %s\n", keys[i], argv[1], type);
			return 1;
		}
	}
	return 0;
}
EOF
env -u PULSE_SERVER HOME="$smoke_home" XDG_CONFIG_HOME="$smoke_home/.config" \
	XDG_RUNTIME_DIR="$smoke_no_pulse" "$apprun" pipewire ||
	fail "AppRun changed the ALSA defaults without a PulseAudio server"
env PULSE_SERVER="unix:/nonexistent-xmms-pulse" HOME="$smoke_home" \
	XDG_CONFIG_HOME="$smoke_home/.config" XDG_RUNTIME_DIR="$smoke_pulse" \
	"$apprun" pulse ||
	fail "AppRun lost the PulseAudio defaults after loading host ALSA settings"

echo "check-appimage: OK (version $declared_version, amd64, type-2, bundled plugins/fonts/audio/unzip, relocated paths, skin, helpers and playback verified)"
