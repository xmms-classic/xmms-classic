#!/usr/bin/env bash
set -euo pipefail

if [ "$#" -gt 2 ]; then
	echo "usage: $0 [PROJECT_ROOT [SNAP_DIRECTORY]]" >&2
	exit 2
fi

script_dir="$(cd "$(dirname "$0")" && pwd)"
root="${1:-$(cd "$script_dir/.." && pwd)}"
snap_dir="${2:-$root/snap-artifacts}"
conf="$root/configure.in"

declared_version="$(sed -n 's/^AM_INIT_AUTOMAKE(\[xmms\], \[\([^]]*\)\])$/\1/p' "$conf")"
if [ -z "$declared_version" ]; then
	echo "check-snap: FAIL: could not read the version from configure.in" >&2
	exit 1
fi

shopt -s nullglob
snaps=("$snap_dir"/xmms-classic_"$declared_version"_*.snap)
shopt -u nullglob
if [ "${#snaps[@]}" -ne 1 ]; then
	echo "check-snap: expected exactly one xmms-classic_${declared_version}_*.snap in $snap_dir, found ${#snaps[@]}" >&2
	echo "check-snap: run \`make snap\` first" >&2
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
	usr/lib/xmms/Input/libmpg123.so \
	usr/lib/xmms/Input/libvorbis.so \
	usr/lib/xmms/Input/libmikmod.so \
	usr/lib/xmms/Input/libwav.so \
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
	usr/share/fonts/X11/misc/fonts.dir \
	usr/share/fonts/X11/misc/fonts.alias \
	meta/gui/xmms-classic.desktop \
	meta/gui/icon.png; do
	grep -q " squashfs-root/$entry\$" <<<"$listing" || fail "expected payload entry missing: $entry"
done

grep -Eq ' squashfs-root/usr/lib/libxmms\.so\.1(\.|$)' <<<"$listing" ||
	fail "libxmms.so.1 is missing from the payload"
grep -Eq ' squashfs-root/usr/share/locale/[^/]+/LC_MESSAGES/xmms\.mo$' <<<"$listing" ||
	fail "installed translations are missing from the payload"

if grep -Eq ' squashfs-root/usr/(include|lib/pkgconfig|share/gettext|share/aclocal)(/|$)| squashfs-root/usr/bin/xmms-config$' <<<"$listing"; then
	fail "development files are present in the runtime snap"
fi
if grep -Eq '\.(a|la)$' <<<"$listing"; then
	fail "static archives or libtool files are present in the runtime snap"
fi

extract="$(mktemp -d)"
trap 'rm -rf "$extract"' EXIT
unsquashfs -no-progress -d "$extract" "$snap" \
	meta/snap.yaml meta/gui/xmms-classic.desktop bin/xmms-launcher \
	usr/bin/xmms-classic usr/share/alsa/alsa.conf \
	usr/share/glib-2.0/schemas/gschemas.compiled >/dev/null ||
	fail "unsquashfs could not extract the snap metadata"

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
	fail "meta/snap.yaml version $snap_version does not match configure.in $declared_version"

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
grep -q 'ALSA_CONFIG_PATH=' "$launcher" ||
	fail "the launcher lost the staged ALSA configuration path"
grep -q 'ALSA_PLUGIN_DIR=' "$launcher" ||
	fail "the launcher lost the staged ALSA plugin directory"
grep -q 'PULSE_SERVER=' "$launcher" ||
	fail "the launcher lost the PulseAudio socket export"
grep -q 'GDK_PIXBUF_MODULE_FILE=' "$launcher" ||
	fail "the launcher lost the staged gdk-pixbuf loader cache"
grep -Fq 'export GSK_RENDERER=cairo' "$launcher" ||
	fail "the launcher does not force the Cairo renderer"
grep -Fq 'export XMMS_VIS_GSK_RENDERER="${XMMS_VIS_GSK_RENDERER:-gl}"' "$launcher" ||
	fail "the launcher does not default visualization windows to GL"
grep -Fq 'XMMS_USER_DIR="$SNAP_USER_COMMON/.xmms"' "$launcher" ||
	fail "the launcher does not point XMMS at the snap common state directory"
if grep -Eq 'SNAP_REAL_HOME.*\.xmms|\$HOME/\.xmms' "$launcher"; then
	fail "the launcher accesses host ~/.xmms"
fi
grep -Fq 'export XDG_CONFIG_HOME="$SNAP_USER_DATA/.config"' "$launcher" ||
	fail "the launcher does not point XDG_CONFIG_HOME at the snap user config"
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

grep -aFq '/snap/xmms-classic/current/usr/lib/xmms' "$extract/usr/bin/xmms-classic" ||
	fail "usr/bin/xmms-classic does not use the snap-relative plugin directory"
grep -aFq '/snap/xmms-classic/current/usr/share/locale' "$extract/usr/bin/xmms-classic" ||
	fail "usr/bin/xmms-classic does not use the snap-relative locale directory"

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

echo "check-snap: OK (version $snap_version, amd64, strict/stable, core24, bundled plugins/fonts, snap-relative paths locked)"
