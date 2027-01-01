#!/bin/sh
set -eu

if test "$#" -ne 4; then
	echo "usage: $0 VERSION SOURCE_ARCHIVE OUTPUT_DIRECTORY PACKAGING_DIRECTORY" >&2
	exit 2
fi

version=$1
source_archive=$2
output_dir=$3
packaging_dir=$4

script_dir=$(CDPATH='' cd -- "$(dirname "$0")" && pwd -P) || exit 1
project_root=$(CDPATH='' cd -- "$script_dir/.." && pwd -P) || exit 1

if ! printf '%s\n' "$version" | grep -Eq \
    '^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$'; then
	echo "error: invalid package version: $version" >&2
	exit 1
fi

if test ! -f "$source_archive"; then
	echo "error: source archive not found: $source_archive" >&2
	exit 1
fi
if test ! -d "$packaging_dir/debian"; then
	echo "error: Debian packaging recipes not found: $packaging_dir/debian" >&2
	exit 1
fi

source_archive=$(CDPATH='' cd -- "$(dirname "$source_archive")" && pwd -P)/$(basename "$source_archive")
packaging_dir=$(CDPATH='' cd -- "$packaging_dir" && pwd -P)
mkdir -p "$output_dir"
output_dir=$(CDPATH='' cd -- "$output_dir" && pwd -P)

is_ubuntu_2404()
{
	[ -r /etc/os-release ] || return 1
	# shellcheck disable=SC1091
	. /etc/os-release
	[ "${ID:-}" = ubuntu ] && [ "${VERSION_ID:-}" = 24.04 ]
}

if [ "${XMMS_DEB_IN_CONTAINER:-}" != 1 ] &&
	{ ! is_ubuntu_2404 || [ "$(uname -m 2>/dev/null || :)" != x86_64 ]; }; then
	engine=$(command -v podman || command -v docker || true)
	if [ -z "$engine" ]; then
		echo "error: Debian package builds outside Ubuntu 24.04 amd64 require podman or docker" >&2
		exit 1
	fi
	image=${XMMS_DEB_IMAGE:-ghcr.io/xmms-classic/xmms-classic/ci-noble@sha256:7dc77834c54234b00e33c7ae78ce3d486748527ca25d9c6e8023c8526a96ad15}
	image_ready=0
	if "$engine" run --rm --network=none "$image" sh -c '
		command -v meson >/dev/null 2>&1 &&
		command -v ninja >/dev/null 2>&1 &&
		command -v ffmpeg >/dev/null 2>&1 &&
		command -v ffprobe >/dev/null 2>&1 &&
		pkg-config --exists libavformat &&
		pkg-config --exists libavcodec &&
		pkg-config --exists libavutil &&
		pkg-config --exists libswresample &&
		test -f /usr/lib/x86_64-linux-gnu/gio/modules/libgiognutls.so
	' >/dev/null 2>&1; then
		image_ready=1
	fi
	if [ "$image_ready" -ne 1 ]; then
		base_image=$image
		image=xmms-classic-deb:24.04-ffmpeg
		image_ready=0
		if "$engine" image inspect "$image" >/dev/null 2>&1 &&
			"$engine" run --rm --network=none "$image" sh -c '
				command -v meson >/dev/null 2>&1 &&
				command -v ninja >/dev/null 2>&1 &&
				command -v ffmpeg >/dev/null 2>&1 &&
				command -v ffprobe >/dev/null 2>&1 &&
				pkg-config --exists libavformat &&
				pkg-config --exists libavcodec &&
				pkg-config --exists libavutil &&
				pkg-config --exists libswresample &&
				test -f /usr/lib/x86_64-linux-gnu/gio/modules/libgiognutls.so
			' >/dev/null 2>&1; then
			image_ready=1
		fi
		if [ "$image_ready" -ne 1 ]; then
			printf '%s\n' \
				"FROM $base_image" \
				'ENV DEBIAN_FRONTEND=noninteractive' \
				'RUN apt-get update \' \
				' && apt-get install -y --no-install-recommends meson ninja-build ffmpeg glib-networking \' \
				'    libavcodec-dev libavformat-dev libavutil-dev libswresample-dev \' \
				' && rm -rf /var/lib/apt/lists/*' |
				"$engine" build -q -t "$image" -
		fi
	fi
	set -- run --rm --init --network=none \
		-e XMMS_DEB_IN_CONTAINER=1 \
		-e DEBIAN_FRONTEND=noninteractive \
		-e LC_ALL=C.UTF-8 \
		-w /project \
		-v "$project_root":/project
	if [ -n "${SOURCE_DATE_EPOCH:-}" ]; then
		set -- "$@" -e "SOURCE_DATE_EPOCH=$SOURCE_DATE_EPOCH"
	fi
	if [ -n "${DEB_DISTRIBUTION:-}" ]; then
		set -- "$@" -e "DEB_DISTRIBUTION=$DEB_DISTRIBUTION"
	fi
	if [ -n "${DEB_REVISION:-}" ]; then
		set -- "$@" -e "DEB_REVISION=$DEB_REVISION"
	fi
	if [ -n "${DEB_MAINTAINER:-}" ]; then
		set -- "$@" -e "DEB_MAINTAINER=$DEB_MAINTAINER"
	fi
	if [ -n "${XMMS_SMOKE_PLAYBACK_SECS:-}" ]; then
		set -- "$@" -e "XMMS_SMOKE_PLAYBACK_SECS=$XMMS_SMOKE_PLAYBACK_SECS"
	fi
	if [ -n "${DEB_BUILD_OPTIONS:-}" ]; then
		set -- "$@" -e "DEB_BUILD_OPTIONS=$DEB_BUILD_OPTIONS"
	fi
	case $source_archive in
		"$project_root"/*)
			archive_arg=/project/${source_archive#"$project_root"/}
			;;
		*)
			set -- "$@" -v "$(dirname "$source_archive")":/input-archive:ro
			archive_arg=/input-archive/$(basename "$source_archive")
			;;
	esac
	case $packaging_dir in
		"$project_root"/*)
			packaging_arg=/project/${packaging_dir#"$project_root"/}
			;;
		*)
			set -- "$@" -v "$packaging_dir":/packaging:ro
			packaging_arg=/packaging
			;;
	esac
	case $output_dir in
		"$project_root"/*)
			output_arg=/project/${output_dir#"$project_root"/}
			;;
		*)
			set -- "$@" -v "$output_dir":/output
			output_arg=/output
			;;
	esac
	echo "build-deb: building in Ubuntu 24.04 amd64 image $image" >&2
	set -- "$@" "$image" /bin/sh /project/tools/build-deb.sh \
		"$version" "$archive_arg" "$output_arg" "$packaging_arg"
	exec "$engine" "$@"
fi

for command in cc dpkg dpkg-architecture dpkg-buildpackage dpkg-deb \
	dpkg-query ldd lintian meson ninja pkg-config readelf tar timeout unzip \
	xvfb-run; do
	if ! command -v "$command" >/dev/null 2>&1; then
		echo "error: just package deb requires $command" >&2
		exit 1
	fi
done

source_date_epoch=${SOURCE_DATE_EPOCH:-$(stat -c %Y "$source_archive")}
distribution=${DEB_DISTRIBUTION:-noble}
revision=${DEB_REVISION:-1~ubuntu24.04}
maintainer=${DEB_MAINTAINER:-XMMS Classic contributors <47913151+tuunanet@users.noreply.github.com>}

build_root=$(mktemp -d "${TMPDIR:-/tmp}/xmms-deb.XXXXXX")
trap 'rm -rf "$build_root"' EXIT HUP INT TERM

tar -xzf "$source_archive" -C "$build_root"
source_dir=$build_root/xmms-$version
if test ! -d "$source_dir"; then
	echo "error: archive does not contain xmms-$version" >&2
	exit 1
fi
rm -rf "$source_dir/packaging" "$source_dir/debian"
cp -a "$packaging_dir" "$source_dir/packaging"
cp -a "$packaging_dir/debian" "$source_dir/debian"
release_date=$(date --date="@$source_date_epoch" --rfc-email)
cat > "$source_dir/debian/changelog" <<EOF
xmms-classic ($version-$revision) $distribution; urgency=medium

  * Package XMMS Classic $version.

 -- $maintainer  $release_date
EOF

(
	cd "$source_dir"
	dpkg-buildpackage --build=binary --no-sign
)

set -- "$build_root"/*.deb
if test "$#" -ne 2 || test ! -f "$1" || test ! -f "$2"; then
	echo "error: expected exactly two Debian packages" >&2
	exit 1
fi

runtime=$(find "$build_root" -maxdepth 1 -name 'xmms-classic_*.deb' -type f -print)
devel=$(find "$build_root" -maxdepth 1 -name 'xmms-classic-dev_*.deb' -type f -print)
test -n "$runtime" && test -n "$devel"
test "$(dpkg-deb --field "$runtime" Package)" = xmms-classic
test "$(dpkg-deb --field "$devel" Package)" = xmms-classic-dev
test "$(dpkg-deb --field "$runtime" Version)" = "$version-$revision"
lintian --fail-on error "$runtime" "$devel"

multiarch=$(dpkg-architecture -qDEB_HOST_MULTIARCH)
test -n "$multiarch"
runtime_listing=$(dpkg-deb -c "$runtime")
dev_listing=$(dpkg-deb -c "$devel")
for entry in \
	"usr/bin/xmms-classic" \
	"usr/bin/xmms-prefs" \
	"usr/bin/xmms-vis" \
	"usr/bin/wmxmms" \
	"usr/lib/$multiarch/libxmms.so.1" \
	"usr/lib/$multiarch/xmms/Input/libffaudio.so" \
	"usr/lib/$multiarch/xmms/libxmms-audio-tags.so" \
	"usr/lib/$multiarch/xmms/Output/libALSA.so" \
	"usr/lib/$multiarch/xmms/Effect/libecho.so" \
	"usr/lib/$multiarch/xmms/General/libcoverviewerxp.so" \
	"usr/lib/$multiarch/xmms/Visualization/libsanalyzer.so" \
	"usr/share/xmms/coverviewerxp/empty_cover.jpg" \
	"usr/share/doc/xmms-classic/copyright" \
	"usr/share/doc/xmms-classic/COPYING"; do
	if ! printf '%s\n' "$runtime_listing" |
		awk -v path="./$entry" '$6 == path { found = 1 } END { exit !found }'; then
		echo "error: runtime package is missing $entry" >&2
		exit 1
	fi
done
if printf '%s\n' "$runtime_listing" |
	grep -Eq ' \./usr/lib/[^/]+/xmms/Input/lib(aac|wav|vorbis)\.so$'; then
	echo "error: runtime package contains a retired input plugin (libaac.so, libwav.so or libvorbis.so)" >&2
	exit 1
fi
if printf '%s\n' "$runtime_listing" |
	grep -Eq ' \./usr/(include(/|$)|bin/xmms-config$)| \./usr/lib/xmms(/|$)|\.(a|la)$|/pkgconfig(/|$)'; then
	echo "error: runtime package contains development or non-multiarch paths" >&2
	exit 1
fi
for entry in \
	"usr/bin/xmms-config" \
	"usr/include/xmms/plugin.h" \
	"usr/lib/$multiarch/libxmms.a" \
	"usr/lib/$multiarch/libxmms.so" \
	"usr/lib/$multiarch/pkgconfig/xmms-classic.pc" \
	"usr/share/aclocal/xmms.m4"; do
	if ! printf '%s\n' "$dev_listing" |
		awk -v path="./$entry" '$6 == path { found = 1 } END { exit !found }'; then
		echo "error: development package is missing $entry" >&2
		exit 1
	fi
done
if printf '%s\n' "$dev_listing" |
	grep -Eq ' \./usr/lib/xmms(/|$)| \./usr/lib/libxmms'; then
	echo "error: development package uses non-multiarch library paths" >&2
	exit 1
fi

mkdir -p "$build_root/check"
dpkg-deb -x "$runtime" "$build_root/check"
ffaudio=$build_root/check/usr/lib/$multiarch/xmms/Input/libffaudio.so
if test ! -x "$build_root/check/usr/bin/xmms-classic"; then
	echo "error: runtime package does not contain usr/bin/xmms-classic" >&2
	exit 1
fi
if test ! -f "$ffaudio"; then
	echo "error: runtime package does not contain Input/libffaudio.so" >&2
	exit 1
fi
if test -e "$build_root/check/usr/lib/$multiarch/xmms/Input/libmpg123.so"; then
	echo "error: runtime package contains retired Input/libmpg123.so" >&2
	exit 1
fi
for lib in libavformat libavcodec libavutil libswresample; do
	if ! readelf -d "$ffaudio" | grep -Eq "NEEDED.*${lib}\.so"; then
		echo "error: packaged libffaudio.so does not link $lib" >&2
		exit 1
	fi
	if ! dpkg-deb --field "$runtime" Depends | grep -q "$lib"; then
		echo "error: runtime package Depends does not include $lib" >&2
		exit 1
	fi
done
if LD_LIBRARY_PATH="$build_root/check/usr/lib/$multiarch" \
	ldd "$ffaudio" 2>&1 | grep -q 'not found'; then
	echo "error: packaged libffaudio.so has unresolved shared libraries" >&2
	exit 1
fi
for checked in \
	"$build_root/check/usr/bin/xmms-classic" \
	"$build_root/check/usr/lib/$multiarch/libxmms.so.1" \
	"$build_root/check/usr/lib/$multiarch/xmms/General/libcoverviewerxp.so"; do
	if readelf -d "$checked" 2>/dev/null |
		grep -Eq 'NEEDED.*lib(avformat|avcodec|avutil|swresample)\.so'; then
		echo "error: packaged host or CoverViewerXP links directly to FFmpeg" >&2
		exit 1
	fi
done
install_root=$build_root/isolated
mkdir -p "$install_root/var/lib/dpkg/updates" \
	"$install_root/var/lib/dpkg/info" "$install_root/var/log" \
	"$install_root/usr/bin"
for package in "$runtime" "$devel"; do
	if ! dpkg --root="$install_root" \
		--admindir="$install_root/var/lib/dpkg" \
		--path-include='/*' \
		--force-not-root --force-depends --force-script-chrootless \
		-i "$package" >"$build_root/dpkg-install.log" 2>&1; then
		cat "$build_root/dpkg-install.log" >&2
		echo "error: isolated install failed for $package" >&2
		exit 1
	fi
done
for package in xmms-classic xmms-classic-dev; do
	status=$(dpkg-query --admindir="$install_root/var/lib/dpkg" -W \
		-f='${Status}' "$package" 2>/dev/null || true)
	if test "$status" != 'install ok installed'; then
		echo "error: $package is not installed in the isolated root" >&2
		exit 1
	fi
done
for entry in \
	"usr/bin/xmms-classic" \
	"usr/bin/xmms-prefs" \
	"usr/bin/xmms-vis" \
	"usr/bin/wmxmms" \
	"usr/lib/$multiarch/libxmms.so.1" \
	"usr/lib/$multiarch/xmms/Input/libffaudio.so" \
	"usr/share/xmms/coverviewerxp/empty_cover.jpg" \
	"usr/share/doc/xmms-classic/copyright" \
	"usr/share/doc/xmms-classic/COPYING"; do
	if test ! -e "$install_root/$entry"; then
		echo "error: isolated install is missing $entry" >&2
		exit 1
	fi
done
for entry in \
	"usr/bin/xmms-config" \
	"usr/include/xmms/plugin.h" \
	"usr/lib/$multiarch/libxmms.a" \
	"usr/lib/$multiarch/libxmms.so" \
	"usr/lib/$multiarch/pkgconfig/xmms-classic.pc" \
	"usr/share/aclocal/xmms.m4"; do
	if test ! -e "$install_root/$entry"; then
		echo "error: isolated development install is missing $entry" >&2
		exit 1
	fi
done

smoke_helper=$source_dir/tools/package-smoke.sh
if test ! -f "$smoke_helper"; then
	echo "error: packaged source is missing tools/package-smoke.sh" >&2
	exit 1
fi
(
	unset DISPLAY WAYLAND_DISPLAY XAUTHORITY
	sh "$smoke_helper" --version "$version" \
		--checks playback,discovery,helpers,cvr-default,ffaudio,eq,legacy-plugin \
		"$install_root"
)

fixture_source=$build_root/sdk-fixture.c
cat > "$fixture_source" <<'EOF'
#include <xmms/plugin.h>
#include <xmms/xmmsctrl.h>

InputPlugin *get_iplugin_info(void)
{
	static InputPlugin plugin;

	plugin.description = "sdk fixture";
	return &plugin;
}

int sdk_fixture_probe(gint session)
{
	return xmms_remote_is_running(session);
}
EOF
installed_config=$install_root/usr/bin/xmms-config
config_version=$("$installed_config" --version)
if test "$config_version" != "$version"; then
	echo "error: installed xmms-config reports '$config_version', expected '$version'" >&2
	exit 1
fi
pc_dir=$install_root/usr/lib/$multiarch/pkgconfig
pc_version=$(PKG_CONFIG_PATH="$pc_dir" pkg-config --modversion xmms-classic)
if test "$pc_version" != "$version"; then
	echo "error: installed xmms-classic.pc reports '$pc_version', expected '$version'" >&2
	exit 1
fi
pc_cflags=$(PKG_CONFIG_PATH="$pc_dir" pkg-config --cflags xmms-classic)
pc_libs=$(PKG_CONFIG_PATH="$pc_dir" pkg-config --libs xmms-classic)
pc_libdir=$(PKG_CONFIG_PATH="$pc_dir" pkg-config --variable=libdir xmms-classic)
pc_includedir=$(PKG_CONFIG_PATH="$pc_dir" pkg-config --variable=includedir xmms-classic)
if test "$pc_libdir" != "/usr/lib/$multiarch" ||
	test "$pc_includedir" != /usr/include ||
	! printf '%s\n' "$pc_cflags" | grep -F -- '-I/usr/include/xmms' >/dev/null ||
	! printf '%s\n' "$pc_libs" | grep -F -- '-lxmms' >/dev/null; then
	echo "error: installed xmms-classic.pc does not expose the multiarch SDK paths" >&2
	exit 1
fi
config_prefix=$("$installed_config" --prefix)
if test "$config_prefix" != /usr; then
	echo "error: installed xmms-config prefix is '$config_prefix', expected /usr" >&2
	exit 1
fi
sdk_cflags=$("$installed_config" --cflags |
	sed "s|-I/usr/include/xmms|-I$install_root/usr/include -I$install_root/usr/include/xmms|g")
sdk_libs=$("$installed_config" --libs |
	sed "s|-L/usr/lib/$multiarch|-L$install_root/usr/lib/$multiarch|g")
# shellcheck disable=SC2086
set -- -shared -fPIC $sdk_cflags "$fixture_source" $sdk_libs
if ! cc "$@" -o "$build_root/sdk-fixture.so"; then
	echo "error: failed to build the SDK fixture against the installed development package" >&2
	exit 1
fi
if ! readelf -d "$build_root/sdk-fixture.so" |
	grep -F 'libxmms.so.1' >/dev/null; then
	echo "error: SDK fixture does not link to libxmms.so.1 from the development package" >&2
	exit 1
fi

keep_path=$install_root/usr/share/xmms-classic-unrelated.txt
printf 'keep\n' > "$keep_path"
remove_script=$build_root/remove-packages.sh
cat > "$remove_script" <<'EOF'
#!/bin/sh
set -eu
root=${XMMS_SMOKE_STAGE%/usr}
dpkg --root="$root" --admindir="$root/var/lib/dpkg" \
	--force-not-root --force-depends --force-script-chrootless \
	-r xmms-classic-dev xmms-classic
EOF
chmod +x "$remove_script"
sh "$smoke_helper" removal --keep "$keep_path" \
	"$install_root/usr" -- "$remove_script"
for package in xmms-classic xmms-classic-dev; do
	if dpkg-query --admindir="$install_root/var/lib/dpkg" -W \
		-f='${Status}' "$package" 2>/dev/null |
		grep -q '^install ok installed$'; then
		echo "error: $package is still installed after removal" >&2
		exit 1
	fi
done

rm -f "$output_dir"/xmms_*.deb "$output_dir"/libxmms-dev_*.deb \
	"$output_dir"/xmms-classic_*.deb "$output_dir"/xmms-classic-dev_*.deb
cp "$runtime" "$devel" "$output_dir"/
runtime=$output_dir/$(basename "$runtime")
devel=$output_dir/$(basename "$devel")
printf '%s\n' "Built Debian packages:"
printf '  %s\n' "$runtime" "$devel"
