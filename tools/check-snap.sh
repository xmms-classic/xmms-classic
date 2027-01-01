#!/usr/bin/env bash
set -euo pipefail

if [ "$#" -gt 2 ]; then
	echo "usage: $0 [PROJECT_ROOT [SNAP_DIRECTORY]]" >&2
	exit 2
fi

script_dir="$(cd "$(dirname "$0")" && pwd)"
root="${1:-$(cd "$script_dir/.." && pwd)}"
snap_dir="${2:-$root/dist/snap}"
declared_version="$(sed -n '1p' "$root/VERSION")"
if [ -z "$declared_version" ]; then
	echo "check-snap: FAIL: could not read the version from VERSION" >&2
	exit 1
fi

shopt -s nullglob
snaps=("$snap_dir"/xmms-classic_"$declared_version"_*.snap)
shopt -u nullglob
if [ "${#snaps[@]}" -ne 1 ]; then
	echo "check-snap: expected exactly one xmms-classic_${declared_version}_*.snap in $snap_dir, found ${#snaps[@]}" >&2
	echo "check-snap: run \`just package snap\` or \`make snap\` first" >&2
	exit 1
fi
snap="${snaps[0]}"

fail() {
	echo "check-snap: FAIL: $*" >&2
	exit 1
}

echo "check-snap: inspecting $(basename "$snap")"

case "$snap" in
*_amd64.snap) ;;
*) fail "unexpected architecture suffix (expected amd64)" ;;
esac

listing="$(unsquashfs -ll "$snap")" || fail "unsquashfs -ll could not read the snap"

setuid_lines="$(awk '/^[-bd]..[sS]|^[-bd].....[sS]/ {print}' <<<"$listing" || true)"
[ -z "$setuid_lines" ] ||
	fail "unexpected setuid/setgid payload entries (strict bans them): $setuid_lines"

for entry in \
	bin/xmms-launcher \
	usr/bin/xmms-classic \
	usr/bin/xmms-prefs \
	usr/bin/xmms-vis \
	usr/bin/wmxmms \
	usr/bin/unzip \
	usr/lib/xmms/Output/libALSA.so \
	usr/lib/xmms/Input/libffaudio.so \
	usr/lib/xmms/libxmms-audio-tags.so \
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
	usr/lib/x86_64-linux-gnu/alsa-lib/libasound_module_pcm_pulse.so \
	usr/lib/x86_64-linux-gnu/alsa-lib/libasound_module_ctl_pulse.so \
	usr/lib/x86_64-linux-gnu/gdk-pixbuf-2.0/2.10.0/loaders.cache \
	usr/lib/x86_64-linux-gnu/gio/modules/libdconfsettings.so \
	usr/lib/x86_64-linux-gnu/gio/modules/giomodule.cache \
	usr/share/glib-2.0/schemas/gschemas.compiled \
	usr/share/glib-2.0/schemas/org.gnome.desktop.interface.gschema.xml \
	usr/share/themes/Yaru-purple-dark/gtk-4.0/gtk.css \
	usr/share/icons/breeze_cursors/cursors/default \
	usr/share/icons/breeze_cursors/index.theme \
	usr/share/icons/Breeze_Light/cursors/default \
	usr/share/icons/Breeze_Light/index.theme \
	usr/share/doc/xmms-classic/copyright \
	usr/share/doc/xmms-classic/COPYING \
	usr/share/fonts/X11/misc/fonts.dir \
	usr/share/fonts/X11/misc/fonts.alias \
	meta/gui/xmms-classic.desktop \
	meta/gui/icon.png; do
	grep -q " squashfs-root/$entry\$" <<<"$listing" || fail "expected payload entry missing: $entry"
done

if grep -Eq ' squashfs-root/usr/lib/xmms/Input/libaac\.so$' <<<"$listing"; then
	fail "retired AAC input plugin is present in the snap payload"
fi
if grep -Eq ' squashfs-root/usr/lib/xmms/Input/libwav\.so$' <<<"$listing"; then
	fail "retired WAV input plugin is present in the snap payload"
fi
if grep -Eq ' squashfs-root/usr/lib/xmms/Input/libmpg123\.so$' <<<"$listing"; then
	fail "retired MPEG input plugin is present in the snap payload"
fi
grep -Eq ' squashfs-root/usr/lib/libxmms\.so\.1(\.|$)' <<<"$listing" ||
	fail "libxmms.so.1 is missing from the payload"
if grep -q ' squashfs-root/usr/lib/xmms/Input/libvorbis.so$' <<<"$listing"; then
	fail "retired Vorbis input plugin is present in the payload"
fi
for lib in libavformat libavcodec libavutil libswresample; do
	grep -Eq " squashfs-root/usr/lib/[^/]+/${lib}\\.so\\.[0-9]+(\\.[0-9]+)*$" \
		<<<"$listing" || fail "staged FFmpeg shared library missing: $lib"
done
grep -Eq ' squashfs-root/usr/share/locale/[^/]+/LC_MESSAGES/xmms\.mo$' <<<"$listing" ||
	fail "installed translations are missing from the payload"

if grep -Eq ' squashfs-root/usr/(include|lib/pkgconfig|share/gettext|share/aclocal)(/|$)| squashfs-root/usr/bin/xmms-config$' <<<"$listing"; then
	fail "development files are present in the runtime snap"
fi
if grep -Eq '\.(a|la)$' <<<"$listing"; then
	fail "static archives or libtool files are present in the runtime snap"
fi

extract_root="$(mktemp -d)"
extract="$extract_root/snap"
trap 'rm -rf "$extract_root"' EXIT HUP INT TERM
unsquashfs -no-progress -d "$extract" "$snap" >/dev/null ||
	fail "unsquashfs could not extract the snap"

snap_name="$(sed -n 's/^name: *//p' "$extract/meta/snap.yaml" | head -n1)"
[ "$snap_name" = "xmms-classic" ] || fail "meta/snap.yaml name is '$snap_name', expected xmms-classic"
confinement="$(sed -n 's/^confinement: *//p' "$extract/meta/snap.yaml" | head -n1)"
[ "$confinement" = "strict" ] || fail "meta/snap.yaml confinement is '$confinement', expected strict"
grade="$(sed -n 's/^grade: *//p' "$extract/meta/snap.yaml" | head -n1)"
[ "$grade" = "stable" ] || fail "meta/snap.yaml grade is '$grade', expected stable"
base="$(sed -n 's/^base: *//p' "$extract/meta/snap.yaml" | head -n1)"
[ "$base" = "core24" ] || fail "meta/snap.yaml base is '$base', expected core24"
snap_version="$(sed -n 's/^version: *//p' "$extract/meta/snap.yaml" | head -n1)"
[ "$snap_version" = "$declared_version" ] ||
	fail "meta/snap.yaml version $snap_version does not match VERSION $declared_version"

for plug in audio-playback gsettings network network-bind; do
	grep -Eq "^    - ${plug}$" "$extract/meta/snap.yaml" ||
		fail "meta/snap.yaml does not request the $plug plug"
done

if grep -q 'interface: personal-files' "$extract/meta/snap.yaml"; then
	fail "meta/snap.yaml requests the privileged personal-files interface"
fi
if grep -Fq '$HOME/.xmms' "$extract/meta/snap.yaml"; then
	fail "meta/snap.yaml grants access to host \$HOME/.xmms"
fi

grep -aFq 'org.gnome.desktop.interface' \
	"$extract/usr/share/glib-2.0/schemas/gschemas.compiled" ||
	fail "compiled schemas do not include org.gnome.desktop.interface"

launcher="$extract/bin/xmms-launcher"
grep -q 'XMMS_FONT_PATH=' "$launcher" ||
	fail "the launcher lost the XMMS_FONT_PATH export"
grep -q 'LD_LIBRARY_PATH=.*pulseaudio' "$launcher" ||
	fail "the launcher lost the staged PulseAudio library path"
grep -Fq 'ALSA_CONFIG_PATH="${ALSA_CONFIG_PATH:-$SNAP/usr/share/alsa/alsa.conf}"' \
	"$launcher" ||
	fail "the launcher does not default or preserve the staged ALSA configuration path"
grep -Fq 'ALSA_PLUGIN_DIR="${ALSA_PLUGIN_DIR:-$SNAP/usr/lib/x86_64-linux-gnu/alsa-lib}"' \
	"$launcher" ||
	fail "the launcher does not default or preserve the staged ALSA plugin directory"
grep -q 'PULSE_SERVER=' "$launcher" ||
	fail "the launcher lost the PulseAudio socket export"
grep -q 'GDK_PIXBUF_MODULE_FILE=' "$launcher" ||
	fail "the launcher lost the staged gdk-pixbuf loader cache"
grep -Fq 'export GSK_RENDERER=cairo' "$launcher" ||
	fail "the launcher does not force the Cairo renderer"
grep -Fq 'export XMMS_VIS_GSK_RENDERER="${XMMS_VIS_GSK_RENDERER:-gl}"' "$launcher" ||
	fail "the launcher does not default visualization windows to GL"
grep -Fq 'XMMS_USER_DIR="${XMMS_USER_DIR:-$SNAP_USER_COMMON/.xmms}"' \
	"$launcher" ||
	fail "the launcher does not default or preserve the snap common state directory"
if grep -Eq 'SNAP_REAL_HOME.*\.xmms|\$HOME/\.xmms' "$launcher"; then
	fail "the launcher accesses host ~/.xmms"
fi
grep -Fq 'export XDG_CONFIG_HOME="${XDG_CONFIG_HOME:-$SNAP_USER_DATA/.config}"' \
	"$launcher" ||
	fail "the launcher does not default or preserve the snap user config"
grep -Fq 'ln -s "$SNAP_REAL_HOME/.config/dconf/user" "$XDG_CONFIG_HOME/dconf/user"' "$launcher" ||
	fail "the launcher does not mirror host GSettings for cursor settings"
grep -Fq 'ln -s "$SNAP_REAL_HOME/.config/gtk-4.0/settings.ini" "$XDG_CONFIG_HOME/gtk-4.0/settings.ini"' "$launcher" ||
	fail "the launcher does not mirror host GTK 4 settings for cursor settings"
grep -q 'GIO_MODULE_DIR=' "$launcher" ||
	fail "the launcher lost the staged GIO module directory"
grep -q 'XMMS_SOCKET_ABSTRACT=1' "$launcher" ||
	fail "the launcher does not enable the abstract control socket"
grep -q 'GTK_A11Y=none' "$launcher" ||
	fail "the launcher does not disable the GTK accessibility bus"
grep -q 'XCURSOR_PATH=' "$launcher" ||
	fail "the launcher lost the XCURSOR_PATH export"
grep -Fq 'exec "$SNAP/usr/bin/xmms-classic" "$@"' "$launcher" ||
	fail "the launcher no longer execs the snap's xmms-classic binary"

grep -q 'pcm\.!default' "$extract/usr/share/alsa/alsa.conf" ||
	fail "the staged ALSA config does not override the default PCM"
grep -q 'ctl\.!default' "$extract/usr/share/alsa/alsa.conf" ||
	fail "the staged ALSA config does not override the default control device"
grep -q 'type pulse' "$extract/usr/share/alsa/alsa.conf" ||
	fail "the staged ALSA config does not route through PulseAudio"

grep -aFq '/usr/lib/xmms' "$extract/usr/bin/xmms-classic" ||
	fail "usr/bin/xmms-classic does not embed the staged plugin directory"
grep -aFq '/usr/share/locale' "$extract/usr/bin/xmms-classic" ||
	fail "usr/bin/xmms-classic does not embed the staged locale directory"
grep -aFq '$ORIGIN/../lib' "$extract/usr/bin/xmms-classic" ||
	fail "usr/bin/xmms-classic does not use the portable ORIGIN library path"
if grep -aFq '/snap/xmms-classic/current/usr' "$extract/usr/bin/xmms-classic"; then
	fail "usr/bin/xmms-classic still depends on the snap mount path"
fi

desktop="$extract/meta/gui/xmms-classic.desktop"
[ -f "$desktop" ] || fail "desktop entry missing (meta/gui/xmms-classic.desktop)"
grep -q '^Exec=xmms-classic$' "$desktop" || fail "desktop entry has no Exec=xmms-classic line"
grep -q '^Name=XMMS Classic$' "$desktop" || fail "desktop entry Name is not XMMS Classic"
grep -q '^Icon=\${SNAP}/meta/gui/icon.png$' "$desktop" ||
	fail "desktop entry does not point at the snap's meta/gui icon"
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
	sed 's|\${SNAP}|/snap/xmms-classic/current|g' "$desktop" \
		> "$extract/xmms-classic-expanded.desktop"
	desktop-file-validate "$extract/xmms-classic-expanded.desktop" ||
		fail "desktop-file-validate rejected the desktop entry"
else
	echo "check-snap: desktop-file-validate not installed; skipped (structure still checked)"
fi

# Rewrite staged cache paths and drop staged glibc from the throwaway
# extraction so the host loader can run the confined launcher without
# installing the snap.
for cache in \
	usr/lib/x86_64-linux-gnu/gdk-pixbuf-2.0/2.10.0/loaders.cache \
	etc/fonts/fonts.conf \
	usr/lib/x86_64-linux-gnu/gio/modules/giomodule.cache; do
	if [ -f "$extract/$cache" ]; then
		sed -i "s|/snap/xmms-classic/current|$extract|g" "$extract/$cache"
	fi
done
for lib in \
	libc.so.6 libm.so.6 libpthread.so.0 libdl.so.2 librt.so.1 \
	libresolv.so.2 libutil.so.1 libanl.so.1 libBrokenLocale.so.1 \
	libmvec.so.1 libnsl.so.1 libthread_db.so.1 ld-linux-x86-64.so.2 \
	libnss_compat.so.2 libnss_dns.so.2 libnss_files.so.2 libnss_hesiod.so.2; do
	rm -f "$extract/usr/lib/x86_64-linux-gnu/$lib"
done
rm -f "$extract/usr/lib64/ld-linux-x86-64.so.2"

portable_home="$extract/.check-snap/home"
mkdir -p "$portable_home/common" "$portable_home/data" \
	"$portable_home/real" "$portable_home/tmp" "$portable_home/runtime"
portable_out="$(
	env -u DISPLAY -u XMMS_PLUGIN_DIR -u XMMS_DATA_DIR -u XMMS_LOCALE_DIR \
		-u XMMS_USER_DIR -u XMMS_FONT_PATH -u LD_LIBRARY_PATH \
		HOME="$portable_home" TMPDIR="$portable_home/tmp" \
		XDG_RUNTIME_DIR="$portable_home/runtime" \
		SNAP="$extract" \
		SNAP_USER_COMMON="$portable_home/common" \
		SNAP_USER_DATA="$portable_home/data" \
		SNAP_REAL_HOME="$portable_home/real" \
		LD_LIBRARY_PATH="$extract/usr/lib/x86_64-linux-gnu" \
		"$extract/bin/xmms-launcher" --version 2>&1
)" || fail "extracted snap launcher --version failed: $portable_out"
[ "$portable_out" = "xmms-classic $declared_version" ] ||
	fail "extracted snap launcher printed '$portable_out', expected 'xmms-classic $declared_version'"

smoke_checks=discovery,helpers,ffaudio
if command -v xvfb-run >/dev/null 2>&1; then
	smoke_checks=cvr-default,playback,eq,legacy-plugin,$smoke_checks
else
	echo "check-snap: xvfb-run not installed; skipped playback, equalizer, legacy-plugin and cvr-default smoke checks"
fi
env -u DISPLAY "$root/tools/package-smoke.sh" --version "$declared_version" \
	--checks "$smoke_checks" "$extract" ||
	fail "staged-package smoke checks failed"

removal_keep="$extract_root/removal-keep.txt"
printf 'keep\n' > "$removal_keep"
"$root/tools/package-smoke.sh" removal --keep "$removal_keep" "$extract" \
	-- rm -rf "$extract" ||
	fail "removal smoke check failed"

echo "check-snap: OK (version $snap_version, amd64, strict/stable, core24, bundled plugins/fonts, portable paths and staged smoke checks passed)"
