#!/bin/sh
set -eu

if [ "$#" -lt 3 ] || [ "$#" -gt 4 ]; then
	echo "usage: $0 VERSION SOURCE_ARCHIVE OUTPUT_DIRECTORY [PROJECT_ROOT]" >&2
	exit 2
fi

version=$1
source_archive=$2
output_dir=$3
script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
project_root=${4:-$(CDPATH= cd -- "$script_dir/.." && pwd)}

if ! printf '%s\n' "$version" | grep -Eq \
    '^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$'; then
	echo "error: invalid AppImage version: $version" >&2
	exit 1
fi

if [ ! -f "$source_archive" ]; then
	echo "error: source archive not found: $source_archive" >&2
	exit 1
fi
if [ ! -f "$project_root/packaging/xmms.desktop" ] ||
	[ ! -f "$project_root/packaging/santa-dj-visualization.desktop" ] ||
	[ ! -f "$project_root/packaging/icons/hicolor/512x512/apps/xmms.png" ] ||
	[ ! -f "$project_root/packaging/icons/hicolor/512x512/apps/santa-dj-visualization.png" ]; then
	echo "error: packaging assets not found under $project_root/packaging" >&2
	exit 1
fi

source_archive=$(CDPATH= cd -- "$(dirname -- "$source_archive")" && pwd)/$(basename "$source_archive")
project_root=$(CDPATH= cd -- "$project_root" && pwd)
mkdir -p "$output_dir"
output_dir=$(CDPATH= cd -- "$output_dir" && pwd)

appimagetool_url=https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-x86_64.AppImage
appimagetool_sha256=e8c1169c4af66c3184d7ee110713d4be04befe671fa358e2c1591ee840553b03

is_ubuntu_2404()
{
	[ -r /etc/os-release ] || return 1
	# shellcheck disable=SC1091
	. /etc/os-release
	[ "${ID:-}" = ubuntu ] && [ "${VERSION_ID:-}" = 24.04 ]
}

if [ "${XMMS_APPIMAGE_IN_CONTAINER:-}" != 1 ] && ! is_ubuntu_2404; then
	engine=$(command -v podman || command -v docker || true)
	if [ -z "$engine" ]; then
		echo "error: AppImage builds outside Ubuntu 24.04 require podman or docker" >&2
		exit 1
	fi
	image=xmms-classic-appimage:24.04
	image_ready=0
	if "$engine" image inspect "$image" >/dev/null 2>&1 &&
		"$engine" run --rm --network=none "$image" sh -c '
			command -v meson >/dev/null 2>&1 &&
			command -v ninja >/dev/null 2>&1 &&
			command -v ffmpeg >/dev/null 2>&1 &&
			pkg-config --exists libavformat &&
			pkg-config --exists libavcodec &&
			pkg-config --exists libavutil &&
			pkg-config --exists libswresample
		' >/dev/null 2>&1; then
		image_ready=1
	fi
	if [ "$image_ready" -ne 1 ]; then
		printf '%s\n' \
			'FROM ubuntu:24.04' \
			'ENV DEBIAN_FRONTEND=noninteractive' \
			'RUN apt-get update \' \
			' && apt-get install -y --no-install-recommends \' \
			'    adwaita-icon-theme binutils build-essential ca-certificates curl \' \
			'    desktop-file-utils ffmpeg file fonts-dejavu-core gettext \' \
			'    libasound2-dev libasound2-plugins libavcodec-dev libavformat-dev \' \
			'    libavutil-dev \' \
			'    libegl-dev libgl-dev libglib2.0-bin libgtk-4-dev \' \
			'    libmikmod-dev libpulse0 libsm-dev libswresample-dev libvorbis-dev \' \
			'    libwayland-dev libx11-dev libxext-dev libxtst-dev libxxf86vm-dev \' \
			'    librsvg2-common meson ninja-build pkg-config shared-mime-info unzip \' \
			'    xauth xfonts-base xfonts-utils xvfb zlib1g-dev \' \
			' && rm -rf /var/lib/apt/lists/*' |
			"$engine" build -q -t "$image" -
	fi

	set -- run --rm -e XMMS_APPIMAGE_IN_CONTAINER=1 \
		-v "$project_root":/project
	case "$source_archive" in
		"$project_root"/*)
			container_archive=/project/${source_archive#"$project_root"/}
			;;
		*)
			archive_dir=$(dirname -- "$source_archive")
			base=$(basename -- "$source_archive")
			set -- "$@" -v "$archive_dir":/input-archive:ro
			container_archive=/input-archive/$base
			;;
	esac
	case "$output_dir" in
		"$project_root"/*)
			container_output=/project/${output_dir#"$project_root"/}
			;;
		*)
			set -- "$@" -v "$output_dir":/output
			container_output=/output
			;;
	esac
	set -- "$@" -w /project "$image" /project/tools/build-appimage.sh \
		"$version" "$container_archive" "$container_output" /project
	"$engine" "$@"
	exit $?
fi

for command in file ldd meson ninja pkg-config sha256sum tar unzip; do
	if ! command -v "$command" >/dev/null 2>&1; then
		echo "error: AppImage build requires $command" >&2
		exit 1
	fi
done
if [ ! -x /usr/lib/x86_64-linux-gnu/gdk-pixbuf-2.0/gdk-pixbuf-query-loaders ] &&
	[ ! -x /usr/lib/x86_64-linux-gnu/gdk-pixbuf-2.0/2.10.0/loaders/gdk-pixbuf-query-loaders ]; then
	echo "error: gdk-pixbuf-query-loaders is required" >&2
	exit 1
fi
alsa_plugin_dir=/usr/lib/x86_64-linux-gnu/alsa-lib
for module in libasound_module_pcm_pulse.so libasound_module_ctl_pulse.so; do
	if [ ! -f "$alsa_plugin_dir/$module" ]; then
		echo "error: $module is required (install libasound2-plugins)" >&2
		exit 1
	fi
done
unzip_bin=$(command -v unzip)

copy_package_copyright()
{
	_src=$1
	if ! command -v dpkg-query >/dev/null 2>&1; then
		return 0
	fi
	case $_src in
	/lib/*) _src=/usr$_src ;;
	esac
	_package=$(dpkg-query -S "$_src" 2>/dev/null | sed -n '1s/: .*//p')
	_package=${_package%%:*}
	if [ -n "$_package" ] && [ -f "/usr/share/doc/$_package/copyright" ]; then
		install -D -m 644 "/usr/share/doc/$_package/copyright" \
			"$appdir/usr/share/doc/$_package/copyright"
	fi
	[ -n "$_package" ] || return 0
	_source=$(dpkg-query -W -f='${source:Package}' "$_package" 2>/dev/null || :)
	if [ -n "$_source" ] && [ "$_source" != "$_package" ] &&
		[ ! -f "/usr/share/doc/$_source/copyright" ]; then
		for _candidate in "$_source-base" "$_source"; do
			if [ -f "/usr/share/doc/$_candidate/copyright" ]; then
				install -D -m 644 "/usr/share/doc/$_candidate/copyright" \
					"$appdir/usr/share/doc/$_source/copyright"
				break
			fi
		done
	fi
}

build_root=$(mktemp -d "${TMPDIR:-/tmp}/xmms-appimage.XXXXXX")
trap 'rm -rf "$build_root"' EXIT HUP INT TERM

tool=${APPIMAGETOOL:-}
if [ -z "$tool" ]; then
	tool=$build_root/appimagetool-x86_64.AppImage
	if command -v curl >/dev/null 2>&1; then
		curl -fsSL "$appimagetool_url" -o "$tool"
	elif command -v wget >/dev/null 2>&1; then
		wget -qO "$tool" "$appimagetool_url"
	else
		echo "error: downloading appimagetool requires curl or wget" >&2
		exit 1
	fi
fi
actual_sha256=$(sha256sum "$tool" | awk '{print $1}')
if [ "$actual_sha256" != "$appimagetool_sha256" ]; then
	echo "error: appimagetool checksum mismatch: $actual_sha256" >&2
	exit 1
fi
chmod +x "$tool"

mkdir -p "$build_root/src"
tar -xzf "$source_archive" -C "$build_root/src"
source_dir=$build_root/src/xmms-$version
if [ ! -d "$source_dir" ]; then
	echo "error: archive does not contain xmms-$version" >&2
	exit 1
fi

appdir=$build_root/XMMS_Classic.AppDir
mkdir -p "$appdir"
(
	cd "$source_dir"
	meson setup build --prefix=/usr --libdir=lib \
		--buildtype=debugoptimized --wrap-mode=nodownload \
		-Dgtk-mcp=disabled -Dportable=true \
		-Dffaudio=enabled
	meson compile -C build -j"$(nproc)"
	DESTDIR="$appdir" meson install -C build --no-rebuild
)

install -d -m 755 "$appdir/usr/share/doc/xmms-classic"
install -m 644 "$project_root/COPYING" \
	"$appdir/usr/share/doc/xmms-classic/COPYING"
install -m 644 "$project_root/packaging/debian/copyright" \
	"$appdir/usr/share/doc/xmms-classic/copyright"

rm -rf "$appdir/usr/include" \
	"$appdir/usr/lib/pkgconfig" \
	"$appdir/usr/share/gettext" \
	"$appdir/usr/share/aclocal" \
	"$appdir/usr/share/info" \
	"$appdir/usr/bin/xmms-config"
find "$appdir" \( -name '*.a' -o -name '*.la' \) -delete
rm -f "$appdir/usr/lib/libxmms.so"

mkdir -p "$appdir/usr/share/fonts/X11/misc" \
	"$appdir/usr/share/fonts/truetype/dejavu"
cp -a /usr/share/fonts/X11/misc/. "$appdir/usr/share/fonts/X11/misc/"
if command -v mkfontdir >/dev/null 2>&1; then
	mkfontdir "$appdir/usr/share/fonts/X11/misc"
fi
if [ -f /etc/X11/fonts/misc/xfonts-base.alias ]; then
	cp /etc/X11/fonts/misc/xfonts-base.alias \
		"$appdir/usr/share/fonts/X11/misc/fonts.alias"
else
	: > "$appdir/usr/share/fonts/X11/misc/fonts.alias"
fi
cp -a /usr/share/fonts/truetype/dejavu/. \
	"$appdir/usr/share/fonts/truetype/dejavu/"

for font_conf in fonts.conf fonts.conf.template; do
	rm -f "$appdir/etc/fonts/$font_conf"
done
mkdir -p "$appdir/etc/fonts"
if [ -d /etc/fonts/conf.d ]; then
	cp -RL /etc/fonts/conf.d "$appdir/etc/fonts/conf.d"
fi
cat > "$appdir/etc/fonts/fonts.conf.template" <<'EOF'
<?xml version="1.0"?>
<!DOCTYPE fontconfig SYSTEM "urn:fontconfig:fonts.dtd">
<fontconfig>
  <dir>@APPDIR@/usr/share/fonts</dir>
  <cachedir>@CACHE_DIR@/fontconfig</cachedir>
  <include ignore_missing="yes">@APPDIR@/etc/fonts/conf.d</include>
</fontconfig>
EOF

loaders_rel=usr/lib/x86_64-linux-gnu/gdk-pixbuf-2.0/2.10.0/loaders
loaders_cache_rel=usr/lib/x86_64-linux-gnu/gdk-pixbuf-2.0/2.10.0/loaders.cache.template
if [ -d "/$loaders_rel" ]; then
	mkdir -p "$appdir/$(dirname "$loaders_rel")"
	cp -a "/$loaders_rel" "$appdir/$(dirname "$loaders_rel")/"
	for loader in "/$loaders_rel"/*; do
		[ -f "$loader" ] || continue
		copy_package_copyright "$loader"
	done
	if [ -x /usr/lib/x86_64-linux-gnu/gdk-pixbuf-2.0/gdk-pixbuf-query-loaders ]; then
		query=/usr/lib/x86_64-linux-gnu/gdk-pixbuf-2.0/gdk-pixbuf-query-loaders
	else
		query="/$loaders_rel/gdk-pixbuf-query-loaders"
		rm -f "$appdir/$loaders_rel/gdk-pixbuf-query-loaders"
	fi
	"$query" "$appdir/$loaders_rel"/*.so |
		sed "s|$appdir/$loaders_rel|@APPDIR@/$loaders_rel|g" \
		> "$appdir/$loaders_cache_rel"
fi

if [ -d /usr/share/glib-2.0/schemas ]; then
	mkdir -p "$appdir/usr/share/glib-2.0"
	cp -a /usr/share/glib-2.0/schemas "$appdir/usr/share/glib-2.0/"
	if command -v glib-compile-schemas >/dev/null 2>&1; then
		glib-compile-schemas "$appdir/usr/share/glib-2.0/schemas"
	fi
fi

if [ -d /usr/share/alsa ]; then
	mkdir -p "$appdir/usr/share"
	cp -a /usr/share/alsa "$appdir/usr/share/"
	cat > "$appdir/usr/share/alsa/xmms-pulse.conf" <<'EOF'
<confdir:alsa.conf>

# Run after alsa.conf's host config hook, which can select an unbundled
# plugin such as PipeWire even when the PulseAudio socket is available.
@hooks [
    {
        func load
        files [
            {
                @func concat
                strings [ { @func datadir } "/xmms-pulse-default.conf" ]
            }
        ]
    }
]
EOF
	cat > "$appdir/usr/share/alsa/xmms-pulse-default.conf" <<'EOF'
pcm.!default {
    type pulse
    hint {
        show on
        description "Default ALSA Output (PulseAudio)"
    }
}
ctl.!default {
    type pulse
}
EOF
fi

if [ -d /usr/share/mime ]; then
	mkdir -p "$appdir/usr/share"
	cp -a /usr/share/mime "$appdir/usr/share/"
	if command -v update-mime-database >/dev/null 2>&1; then
		update-mime-database "$appdir/usr/share/mime"
	fi
fi

if [ -d /usr/share/icons/Adwaita ]; then
	mkdir -p "$appdir/usr/share/icons"
	cp -a /usr/share/icons/Adwaita "$appdir/usr/share/icons/"
fi

alsa_plugin_dst="$appdir/usr/lib/x86_64-linux-gnu/alsa-lib"
install -d -m 755 "$alsa_plugin_dst"
install -m 644 "$alsa_plugin_dir/libasound_module_pcm_pulse.so" \
	"$alsa_plugin_dir/libasound_module_ctl_pulse.so" "$alsa_plugin_dst/"
copy_package_copyright "$alsa_plugin_dir/libasound_module_pcm_pulse.so"
install -m 755 "$unzip_bin" "$appdir/usr/bin/unzip"
copy_package_copyright "$unzip_bin"

find "$appdir/usr" -type f \
	\( -perm -111 -o -name '*.so' -o -name '*.so.*' \) \
	-print > "$build_root/elf-candidates"
: > "$build_root/ldd.out"
while IFS= read -r elf; do
	[ -L "$elf" ] && continue
	if file "$elf" | grep -q 'ELF'; then
		LD_LIBRARY_PATH="$appdir/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
			ldd "$elf" >> "$build_root/ldd.out" 2>/dev/null || true
	fi
done < "$build_root/elf-candidates"

if ! awk '
/=>/ {
	if ($3 == "not found") {
		printf "error: missing runtime library %s\n", $1 > "/dev/stderr"
		exit 1
	}
	if ($3 ~ /^\//) print $1 "\t" $3
	next
}
' "$build_root/ldd.out" > "$build_root/raw-deps"; then
	exit 1
fi
sort -u "$build_root/raw-deps" > "$build_root/deps"

while IFS="$(printf '\t')" read -r name path; do
	case "$path" in
		"$appdir"/*) continue ;;
	esac
	case "$name" in
		ld-linux-x86-64.so.2|linux-vdso.so.1|libc.so.6|libm.so.6|libmvec.so.1|\
		libdl.so.2|libpthread.so.0|librt.so.1|libresolv.so.2|libutil.so.1|\
		libnsl.so.1|libanl.so.1|libBrokenLocale.so.1|libthread_db.so.1)
			continue
			;;
		libGL.so.*|libEGL.so.*|libGLX.so.*|libOpenGL.so.*|libGLdispatch.so.*|\
		libGLESv1_CM.so.*|libGLESv2.so.*|libgbm.so.*|libdrm.so.*|libdrm_*.so.*|\
		libvulkan.so.*|libnvidia-*.so.*|libcuda.so.*|\
		libwayland-client.so.*|libwayland-cursor.so.*|libwayland-egl.so.*|\
		libwayland-server.so.*)
			continue
			;;
	esac
	dest="$appdir/usr/lib/$name"
	if [ ! -e "$dest" ]; then
		mkdir -p "$appdir/usr/lib"
		cp -L "$path" "$dest"
		chmod 644 "$dest"
	fi
done < "$build_root/deps"

while IFS="$(printf '\t')" read -r name path; do
	case "$path" in
		"$appdir"/*) continue ;;
	esac
	copy_package_copyright "$path"
done < "$build_root/deps"

install -d -m 755 "$appdir/usr/bin"
install -m 644 "$project_root/packaging/icons/hicolor/512x512/apps/xmms.png" \
	"$appdir/xmms-classic.png"
ln -sf xmms-classic.png "$appdir/.DirIcon"
sed -e 's|^Exec=xmms-classic %U$|Exec=xmms-classic|' \
	-e 's|^Icon=xmms$|Icon=xmms-classic|' \
	"$project_root/packaging/xmms.desktop" \
	> "$appdir/xmms-classic.desktop"
chmod 644 "$appdir/xmms-classic.desktop"
install -d -m 755 "$appdir/usr/share/applications" \
	"$appdir/usr/share/icons/hicolor"
install -m 644 "$project_root/packaging/santa-dj-visualization.desktop" \
	"$appdir/usr/share/applications/santa-dj-visualization.desktop"
set -e
for icon in "$project_root"/packaging/icons/hicolor/*/*/*.png; do
	rel=${icon#"$project_root"/packaging/icons/hicolor/}
	install -D -m 644 "$icon" "$appdir/usr/share/icons/hicolor/$rel"
done

cat > "$appdir/AppRun" <<'EOF'
#!/bin/sh
set -eu
if [ -z "${APPDIR:-}" ]; then
	APPDIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
fi
export APPDIR
export XMMS_PLUGIN_DIR="${XMMS_PLUGIN_DIR:-$APPDIR/usr/lib/xmms}"
export XMMS_DATA_DIR="${XMMS_DATA_DIR:-$APPDIR/usr/share/xmms}"
export XMMS_LOCALE_DIR="${XMMS_LOCALE_DIR:-$APPDIR/usr/share/locale}"
export XMMS_FONT_PATH="$APPDIR/usr/share/fonts/X11/misc${XMMS_FONT_PATH:+:$XMMS_FONT_PATH}"
export PATH="$APPDIR/usr/bin:$PATH"
export LD_LIBRARY_PATH="$APPDIR/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export XDG_DATA_DIRS="$APPDIR/usr/share:${XDG_DATA_DIRS:-/usr/local/share:/usr/share}"
export GSETTINGS_SCHEMA_DIR="$APPDIR/usr/share/glib-2.0/schemas"
export ALSA_PLUGIN_DIR="$APPDIR/usr/lib/x86_64-linux-gnu/alsa-lib"
runtime_base="${XDG_RUNTIME_DIR:-${TMPDIR:-/tmp}}"
runtime_cache="$runtime_base/xmms-classic-$(id -u)"
mkdir -p -m 700 "$runtime_cache"
if [ -f "$APPDIR/usr/share/alsa/alsa.conf" ]; then
	alsa_dir="$APPDIR/usr/share/alsa"
	case "$APPDIR" in
		*[[:space:]:]*)
			ln -sfn "$alsa_dir" "$runtime_cache/alsa"
			alsa_dir="$runtime_cache/alsa"
			;;
	esac
	export ALSA_CONFIG_DIR="${ALSA_CONFIG_DIR:-$alsa_dir}"
	pulse_available=0
	if [ -n "${PULSE_SERVER:-}" ]; then
		pulse_available=1
	else
		pulse_socket="${XDG_RUNTIME_DIR:-/run/user/$(id -u)}/pulse/native"
		if [ -S "$pulse_socket" ]; then
			export PULSE_SERVER="unix:$pulse_socket"
			pulse_available=1
		fi
	fi
	if [ -z "${ALSA_CONFIG_PATH:-}" ]; then
		if [ "$pulse_available" = 1 ]; then
			export ALSA_CONFIG_PATH="$alsa_dir/xmms-pulse.conf"
		else
			export ALSA_CONFIG_PATH="$alsa_dir/alsa.conf"
		fi
	fi
fi
if [ -f "$APPDIR/usr/lib/x86_64-linux-gnu/gdk-pixbuf-2.0/2.10.0/loaders.cache.template" ]; then
	sed "s|@APPDIR@|$APPDIR|g" \
		"$APPDIR/usr/lib/x86_64-linux-gnu/gdk-pixbuf-2.0/2.10.0/loaders.cache.template" \
		> "$runtime_cache/loaders.cache"
	export GDK_PIXBUF_MODULE_FILE="$runtime_cache/loaders.cache"
fi
if [ -f "$APPDIR/etc/fonts/fonts.conf.template" ]; then
	sed -e "s|@APPDIR@|$APPDIR|g" \
		-e "s|@CACHE_DIR@|$runtime_cache|g" \
		"$APPDIR/etc/fonts/fonts.conf.template" \
		> "$runtime_cache/fonts.conf"
	export FONTCONFIG_FILE="$runtime_cache/fonts.conf"
fi
exec "$APPDIR/usr/bin/xmms-classic" "$@"
EOF
chmod 755 "$appdir/AppRun"

mkdir -p "$output_dir"
rm -f "$output_dir"/xmms-classic_*.AppImage
destination="$output_dir/xmms-classic_${version}_amd64.AppImage"
ARCH=x86_64 "$tool" --appimage-extract-and-run --no-appstream \
	"$appdir" "$destination"
chmod 755 "$destination"
printf 'Built AppImage: %s\n' "$destination"
