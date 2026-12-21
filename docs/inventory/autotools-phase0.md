# Autotools behavior and artifact inventory

This [migration baseline](../BUILD-MIGRATION.md) records `bc17519`, XMMS Classic
0.1.8, on Ubuntu 26.10 x86-64 with GCC 15.3, GTK 4.24.1, GLib 2.90.0,
ALSA 1.2.16.1, epoxy 1.5.10 and the shipped Libtool 1.5.22.

## Reproduce the staged installs

Start each row in a fresh worktree or run `make distclean` between rows.
Changing the prefix in place left an old `/usr/local/lib` path in a Libtool
relink command. The release install then failed to find `-lxmms`.

| Manifest | Configure options | Prefix | Library directory | Files and links |
| --- | --- | --- | --- | ---: |
| [Default](manifests/install-default.txt) | none | `/usr/local` | `/usr/local/lib` | 119 |
| [Minimal](manifests/install-minimal.txt) | `--disable-opengl --disable-mikmod --disable-vorbis` | `/usr/local` | `/usr/local/lib` | 111 |
| [Release](manifests/install-release.txt) | Debian layout and flags below | `/usr` | `/usr/lib/x86_64-linux-gnu` | 119 |

Run `./configure` with the selected options. For the release row, use these
settings from `packaging/debian/rules` in a separate shell:

```sh
export DEB_BUILD_MAINT_OPTIONS="hardening=+all optimize=-lto"
export DEB_CFLAGS_MAINT_APPEND="-Wno-error -Wno-error=incompatible-pointer-types"
./configure --prefix=/usr --libdir=/usr/lib/x86_64-linux-gnu \
  CFLAGS="$(dpkg-buildflags --get CFLAGS)" LDFLAGS="$(dpkg-buildflags --get LDFLAGS)"
```

Then build and capture paths relative to an empty staging directory:

```sh
make build
stage=$(mktemp -d)
make install DESTDIR="$stage"
(cd "$stage" && find . -type f -o -type l | LC_ALL=C sort)
```

Default and release match exactly after replacing `/usr/local/lib/` with
`/usr/lib/x86_64-linux-gnu/` and the remaining `/usr/local/` with `/usr/`.
This covers both `libxmms` and the plugins. Minimal omits eight entries:
the `.so` and `.la` pairs for `libogl_spectrum` and both VisClient modules,
plus Santa DJ's model and icon.

## Feature probes

All three builds enabled ALSA, Linux CD-ROM and joystick support, SM/ICE,
category directories and per-user plugins. IPv6 and GTK-MCP stayed off.
Default and release enabled GL/GLX, EGL and the Wayland client. Minimal
disabled OpenGL, which also disabled both EGL clients and Wayland support.
The native host lacked MikMod and Vorbis development packages, so those
two inputs are absent throughout. The Noble CI image includes both packages.

`configure` ignored `/snap/bin/xmms-classic` when choosing the default prefix.
The Xlib thread probe reported `no` because GCC 15 rejected an undeclared
`exit()` in the probe. That result says nothing about Xlib thread safety.

Default CFLAGS started with `-g -O2`. Both configure scripts added `-Wall
-Wpointer-arith`. The top-level script also added `-finline-functions
-Wno-error=incompatible-pointer-types -ffast-math -funroll-all-loops`.
With Ubuntu's default LTO flags, GCC 15 rejected the Libtool symbol probe's
redeclaration of `nm_test_func` as a variable. The empty symbol filter broke
the disk writer link. The Debian `optimize=-lto` setting avoided that failure.

## Installed SDK and applications

- `bin/` contains `xmms-classic`, `xmms-prefs`, `xmms-vis`, `wmxmms` and
  `xmms-config`. All four programs need `libxmms.so.1`. The release player
  exports 905 defined global dynamic symbols via `-export-dynamic`.
- Libtool `4:1:3` produces `libxmms.so.1.3.1` with SONAME `libxmms.so.1`,
  links `libxmms.so.1` and `libxmms.so`, a static archive and a `.la` file.
  The bitmap font, GTK theme and output core libraries stay private.
- `include/xmms/` contains nine headers in these phase 0 manifests.
  `libxmms/Makefile.am` lists a tenth, `xentry.h`, but the shipped
  `libxmms/Makefile.in` omitted it from `xmmsinclude_HEADERS`. The generated
  rule is now synchronized so Autotools and Meson both install all ten
  declared public headers; use the nine historical paths only when comparing
  against the captured phase 0 manifests.
- `xmms-config --version` reports `0.1.8`. Its flags include GTK, the XMMS
  include path and `-lxmms`. `--plugin-dir` reports `$libdir/xmms`.
  `share/aclocal/xmms.m4` accompanies the script.
- `share/` contains 55 `xmms.mo` catalogs, two man pages, `xmms/wmxmms.xpm`,
  three CoverViewerXP images and, with EGL, the two Santa DJ assets.
  Debian packaging subsequently removes `.la` files and adds desktop files
  and icons. The release manifest stops before those steps.

## Plugin ABI

`readelf -d` showed an unversioned SONAME equal to the installed filename
for each of the 18 default modules. `nm -D --defined-only` showed one export
per module. Each filename below also has a `.la` companion.

| Directory under `$libdir/xmms` | Default modules | Export |
| --- | --- | --- |
| Input | `libcdaudio.so`, `libmpg123.so`, `libtonegen.so`, `libwav.so` | `get_iplugin_info` |
| Output | `libALSA.so`, `libdisk_writer.so` | `get_oplugin_info` |
| Effect | `libecho.so`, `libstereo.so`, `libvoice.so` | `get_eplugin_info` |
| General | `libcoverviewerxp.so`, `libir.so`, `libjoy.so`, `libsong_change.so` | `get_gplugin_info` |
| Visualization | `libbscope.so`, `libogl_spectrum.so`, `libsanalyzer.so` | `get_vplugin_info` |
| VisClient | `libopengl_spectrum_vis.so`, `libchristmas_santa_dj_vis.so` | `xmms_vis_client_info` |

With successful codec probes, expect `Input/libmikmod.so` and
`Input/libvorbis.so` with `get_iplugin_info`. Classic discovery checks user
plugins first, scans build-tree `.libs` directories when the installed root
is missing, then checks installed categories. `--enable-one-plugin-dir`
combines classic categories under `Plugins`. VisClient stays separate.

### Legacy fixture

[libtonegen.zip](legacy-plugin/libtonegen.zip) preserves the default build's
`Input/tonegen/.libs/libtonegen.so` after `strip --strip-debug` removed
local source paths. Extract it outside the discovery directories:

```sh
fixture=$(mktemp -d)
unzip docs/inventory/legacy-plugin/libtonegen.zip -d "$fixture"
sha256sum "$fixture/libtonegen.so"
readelf -d "$fixture/libtonegen.so"
nm -D --defined-only "$fixture/libtonegen.so"
```

The extracted x86-64 ELF is 17,144 bytes, SHA-256
`8e362552b4d7a48ab3c13a29602804c19e20617e0720ff442664daa28e3b5c06`.
It needs only `libc.so.6`, exports `get_iplugin_info` and has SONAME
`libtonegen.so`. Keep this binary fixed for loader compatibility tests.

## Tests and skips

`./configure` and `make build` passed. `make test-local` passed all ten
smoke tests in the pinned Noble container. `make gate-local` exited 0 with
`gate-local: all steps green`. It deletes successful logs, so that output
doesn't establish individual case counts or runtime skips.

`make -s -C tests inventory` lists 97 prerequisites. These include scripts
and source checks. `test-skinnedwin-chrome` builds without an invocation in
the `check` recipe. `test-alsa-mixer-probe` runs with four separate filters.
The recipe checks for the following `.libs` files before running nine tests:

| Missing module | Tests that print `SKIP` |
| --- | --- |
| `libALSA.so` | `test-output-pacing` |
| `libopengl_spectrum_vis.so` | `test-vis-opengl` |
| `libchristmas_santa_dj_vis.so` | `test-christmas-tree-fallback`, `test-vis-christmas-tree`, `test-vis-christmas-tree-fallback`, `test-vis-christmas-dialogs`, `test-vis-app-icon` |
| `libogl_spectrum.so` | `test-opengl-resize` |
| `libbscope.so` | `test-blur-scope-render` |

The native minimal run covered build and install only. In a clean minimal
tree `test-vis-christmas-dialogs` requires the missing Santa DJ module at
build time, so `make check` can fail before reaching its skip message.
