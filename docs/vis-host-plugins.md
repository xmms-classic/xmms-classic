# Vis host plugin developer guide

Vis host plugins are visualizers that run inside `xmms-vis`, a separate vis
client process, rather than inside the player core. The host owns the native
Wayland/X11 window, the GL context, fullscreen keys, frame delivery, and the
process lifecycle. A plugin implements a small descriptor and callbacks from
[`libxmms/visclient.h`](../libxmms/visclient.h), then draws with direct GL,
offscreen EGL, or a CPU fallback.

Two working plugins are the reference examples:

- [`vis/plugins/opengl_spectrum/`](../vis/plugins/opengl_spectrum/opengl_spectrum.c)
  is the compact direct-GL/EGL reference without assets.
- [`vis/plugins/christmas_santa_dj/`](../vis/plugins/christmas_santa_dj/christmas_santa_dj.c)
  is the fuller example with audio analysis, Blender-authored glTF assets,
  animation, shared helpers, and CPU fallback drawing.

There is no template generator or project template. Copy the layout and the
relevant pieces from the worked examples.

## 1. How the pieces fit

`xmms-vis` is a generic vis client host. The player core enumerates installed
modules, persists the enabled set, and spawns `xmms-vis -s <session> -p
<module>` when a listener enables a visualizer in Preferences. The core
reaps the child when the visualizer is disabled or the player exits
([ADR-0007](adr/0007-player-core-owns-the-vis-client-lifecycle.md)). Frames
arrive over the v2 visualization stream when the core offers it, with the
v1 `CMD_VIS_FRAME` poll as the fallback.

Inside `xmms-vis`:

1. The host loads the module and validates `xmms_vis_client_info()`, then
   sets the process application id from the descriptor before GTK initialises.
2. It creates and realizes its GTK window with the plugin title and icon, using
   a `GtkGLArea` when GL is available and a `GtkPicture` otherwise.
3. It calls `init(host)` with a capability-checked `XmmsVisClientHost`.
4. A worker thread consumes the v2 `CMD_VIS_STREAM` stream, or polls
   `CMD_VIS_FRAME` on older cores, every `refresh_ms` (clamped to 10 to
   1000 ms; `--interval` overrides it) while the window is visible. Hiding or
   minimizing the window closes the stream or suspends polling and rendering;
   remapping resumes cleanly.
5. A frame clock calls `render_gl(frame)` when direct GL is available, or
   `render(frame)` with the buffer presentation path, on every visible frame.
   A fresh frame arrives at the stream cadence; between updates the host
   replays the last frame with `XMMS_VIS_CLIENT_FRAME_STALE` set.
6. On exit or a lost core it calls `cleanup()` and unloads the module.

`F11` or `Alt+Enter` toggles compositor fullscreen and `Escape` leaves
fullscreen; the host handles those keys. Plugins must not create their own
visualization window or link against host symbols; optional configure and
about callbacks may present
dialog windows in the host process, and the host stays alive until those
windows close. A crash or missing asset in a plugin stays in the vis client
process and cannot take playback down with it.

## 2. Directory layout, naming, and installation

Every vis host plugin lives in its own `snake_case` directory under
`vis/plugins/`, named after its module stem:

```text
vis/                              vis client host runtime (xmms-vis)
vis/vis_plugin_gl.*               shared GL/shader helpers
vis/vis_plugin_egl.*              shared offscreen EGL helpers
vis/plugins/opengl_spectrum/          minimal reference plugin
vis/plugins/christmas_santa_dj/       asset-bearing example plugin
  assets/christmas_santa_dj.glb       exported runtime asset
  assets/christmas_santa_dj_icon.png  transparent launcher icon master
  blender/christmas_santa_dj.blend    editable Blender source
  blender/export_christmas_santa_dj.py
  third_party/cglm/...            vendored helpers + license files
  third_party/cgltf/...
```

A plugin named `<name>` builds `lib<name>_vis.so` and installs flat under
`$(plugindir)/VisClient/`, beside the other vis host modules, keeping the
`xmms_vis_client_info` descriptor ABI unchanged. In the build tree the module
is staged at `build/<profile>/plugins/VisClient/lib<name>_vis.so`; the player
core's registry scan reads that development root.

Runtime assets install under `$(datadir)/xmms/<name>/`. Plugins resolve them
through `xmms_vis_plugin_asset_path()` from `libxmms/xmms_paths.h`, which
applies this order:

1. an explicit `XMMS_DATA_DIR` value, as `XMMS_DATA_DIR/<name>/...` (also
   honored when it points at missing or corrupt files for fallback tests);
2. checked-out build-tree assets at
   `<source>/vis/plugins/<name>/assets/...` when that file exists;
3. the installed data directory, `$(datadir)/xmms/<name>/...`.

The source root is captured by Meson at configure time, so out-of-tree
profiles find the checked-out assets, and a build-tree run uses them even when
an older installed copy exists. A build-tree run needs no
`XMMS_DATA_DIR` setup or asset copying:

```c
#include "libxmms/xmms_paths.h"

static gchar *model_path(void)
{
	return xmms_vis_plugin_asset_path("christmas_santa_dj",
					  "christmas_santa_dj.glb");
}
```

Editable Blender sources and export scripts stay in `blender/` and are never
invoked by the normal build. Only exported runtime assets such as `.glb`
models are installed. Keep vendored headers and their license files inside the
plugin's `third_party/` directory, and build under the existing EGL/OpenGL
Meson feature gate without adding new probes.

### Build wiring

The plugin definition lives in `vis/plugins/meson.build`, guarded by
`have_opengl_egl`, and compiles the shared GL/EGL helper sources into its own
module. For example, the Santa DJ module:

```meson
if have_opengl_egl
  christmas_santa_dj_vis = shared_module(
    'christmas_santa_dj_vis',
    files(
      'christmas_santa_dj/christmas_santa_dj.c',
      'christmas_santa_dj/dialogs.c',
      'christmas_santa_dj/dialogs.h',
      'christmas_santa_dj/direct_gl.c',
      'christmas_santa_dj/direct_gl.h',
      'christmas_santa_dj/shaders.c',
      'christmas_santa_dj/shaders.h',
      'christmas_santa_dj/gl_helpers.c',
      'christmas_santa_dj/gl_helpers.h',
      'christmas_santa_dj/audio_analysis.c',
      'christmas_santa_dj/audio_analysis.h',
      'christmas_santa_dj/scene_effects.c',
      'christmas_santa_dj/scene_effects.h',
      'christmas_santa_dj/placeholder.c',
      'christmas_santa_dj/placeholder.h',
      'christmas_santa_dj/placeholder_gl.c',
      'christmas_santa_dj/placeholder_gl.h',
    ) + vis_plugin_sources,
    include_directories: include_directories(
      '../..', '../../libxmms', '../../xmms', '..',
      'christmas_santa_dj',
      'christmas_santa_dj/third_party/cglm/include',
      'christmas_santa_dj/third_party/cgltf',
    ),
    dependencies: vis_client_common_deps + [gtk_dep],
    c_args: vis_client_c_args,
    link_args: vis_client_plugin_link_args + (
      vis_client_plugin_elf ? ['-Wl,-soname,libchristmas_santa_dj_vis.so'] : []),
    install: true,
    install_dir: vis_client_install_dir,
  )
endif
```

The build stages the module into `dev_plugin_dirs['VisClient']` and installs
it flat under `plugindir/VisClient`. Source distribution follows the tracked
tree; add source files to Meson so they are built, and add any `_()` sources
to [`po/POTFILES.in`](../po/POTFILES.in). Shared helper sources live under
`vis/` and are compiled into each plugin.

## 3. Descriptor ABI and lifecycle

Include `libxmms/visclient.h` (installed as `<xmms/visclient.h>`) and export
exactly `xmms_vis_client_info`:

```c
const XmmsVisClient *xmms_vis_client_info(void)
{
	static XmmsVisClient spectrum = {
		.abi_version = XMMS_VIS_CLIENT_ABI_VERSION,
		.size = sizeof (spectrum),
		.name = NULL,
		.description = NULL,
		.width = 640,
		.height = 480,
		.refresh_ms = 33,
		.wants = XMMS_VIS_CLIENT_WANT_FREQ,
		.pcm_channels = 1,
		.freq_channels = 1,
		.init = spectrum_init,
		.cleanup = spectrum_cleanup,
		.render = spectrum_render,
		.render_gl = spectrum_render_gl,
	};

	spectrum.name = _("OpenGL Spectrum analyzer");
	spectrum.description = _("Rotating OpenGL spectrum bars");
	return &spectrum;
}
```

Descriptor fields:

| Field | Meaning |
| --- | --- |
| `abi_version` | `XMMS_VIS_CLIENT_ABI_VERSION` |
| `size` | `sizeof (XmmsVisClient)` for this build |
| `name`, `description` | User-visible window title and Preferences description (translatable) |
| `width`, `height` | Default window size |
| `refresh_ms` | Requested frame poll interval; host clamps 10 to 1000 ms |
| `wants`, `pcm_channels`, `freq_channels` | Requested audio data; declare only what you render |
| `init`, `cleanup`, `render` | Required callbacks |
| `render_gl`, `configure`, `about` | Optional callbacks appended to the struct |
| `icon_path` | Optional path to a transparent PNG icon the host publishes as the window icon |
| `app_id` | Optional launcher application id matching the installed `.desktop` basename; the host sets it as the GTK program name before display init |

`icon_path` and `app_id` are optional appended fields. Plugins should resolve
`icon_path` through `xmms_vis_plugin_asset_path()` just like model assets. The
host sets the window icon name and X11 `_NET_WM_ICON` / `WM_HINTS` from the PNG,
and sets `g_set_prgname(app_id)` before `gtk_init_check()` so Wayland `app_id`
and X11 `WM_CLASS` match the launcher desktop entry. A packaged launcher entry
and hicolor icon are required for GNOME/Ubuntu to associate the icon with the
running window on Wayland; the Santa DJ entry lives at
`packaging/santa-dj-visualization.desktop` and its themed renditions live
under `packaging/icons/hicolor/`. When no system entry is installed, as in a
build-tree or AppImage run, the host writes a user copy under
`~/.local/share/applications/` and matching hicolor icons before creating the
window.

`XmmsVisClientHost` carries `width`, `height`, `user_data`, `present_rgba`,
`get_size`, `gl_available`, `make_gl_current`, `request_keep_awake`, and
`get_frame_time`. Appended fields may be absent on older hosts, so guard
optional callbacks with `host->size`. `get_frame_time` returns monotonic
frame-clock presentation time in microseconds that pauses while the window is
hidden; fall back to `g_get_monotonic_time()` when it is absent:

```c
static gboolean host_make_current(void)
{
	if (!host || host->size < G_STRUCT_OFFSET(XmmsVisClientHost,
						   make_gl_current) +
					   sizeof (host->make_gl_current) ||
	    !host->make_gl_current)
		return FALSE;
	return host->make_gl_current(host->user_data);
}
```

`request_keep_awake(user_data, enabled)` lets a plugin state whether it wants
the host to prevent desktop idle during fullscreen. The host only inhibits
while the window is actually fullscreen and releases when fullscreen ends,
when the plugin passes `FALSE`, or when the visualization exits. It tries
`org.freedesktop.portal.Inhibit`, `org.freedesktop.ScreenSaver`, and
`org.gnome.SessionManager` in turn, logging one warning if none is available.
Santa DJ's configure dialog persists this preference and syncs it to the
running plugin.

`init` saves the host handle, allocates resources, and returns `TRUE` even
when it has selected a fallback tier. `cleanup` releases everything allocated
by `init` and resets static state so repeated enable/disable cycles work.
`render` and `render_gl` are called once per visible host frame; do not retain
the `XmmsVisClientFrame` or its audio pointers beyond the call.

The host clears its surface and passes a frame with
`XMMS_VIS_CLIENT_FRAME_VALID` clear when the core has no active data. Treat
that as idle, not as an error. Between fresh audio replies the host replays
the last frame with `XMMS_VIS_CLIENT_FRAME_STALE` set; advance elapsed-time
animation without re-running onset detection or other stale audio effects.

## 4. Audio frames and wants

A frame carries up to two channels of PCM and/or frequency data. The relevant
constants in `visclient.h` are:

```c
#define XMMS_VIS_CLIENT_PCM_SAMPLES 512
#define XMMS_VIS_CLIENT_FREQ_BINS   256
#define XMMS_VIS_CLIENT_WANT_PCM    (1 << 0)
#define XMMS_VIS_CLIENT_WANT_FREQ   (1 << 1)
#define XMMS_VIS_CLIENT_FRAME_VALID (1 << 0)
#define XMMS_VIS_CLIENT_FRAME_STALE (1 << 1)
```

Set `wants = XMMS_VIS_CLIENT_WANT_FREQ` with `freq_channels = 1` for a mono
frequency frame; the host sends that request to the core on every poll. The
Santa DJ plugin keeps only a pure analysis interface behind that frame:

```c
static gint64 host_frame_time(void)
{
	if (host &&
	    host->size >=
		    G_STRUCT_OFFSET(XmmsVisClientHost, get_frame_time) +
			    sizeof (host->get_frame_time) &&
	    host->get_frame_time)
		return host->get_frame_time(host->user_data);
	return g_get_monotonic_time();
}

static void update_analysis(const XmmsVisClientFrame *frame)
{
	gboolean valid;
	gboolean stale;
	gint64 now = host_frame_time();
	gdouble seconds = (now - last_render) / 1000000.0;

	if (seconds < 0.0)
		seconds = 0.0;
	last_render = now;
	valid = frame &&
		(frame->flags & XMMS_VIS_CLIENT_FRAME_VALID) &&
		frame->freq[0] && frame->freq_bins;
	stale = valid && (frame->flags & XMMS_VIS_CLIENT_FRAME_STALE);
	if (stale)
		christmas_audio_analysis_advance(&analysis, seconds);
	else
		christmas_audio_analysis_update(
			&analysis, valid ? frame->freq[0] : NULL,
			valid ? frame->freq_bins : 0, valid, seconds);
}
```

`audio_analysis_update()` in
[`vis/plugins/christmas_santa_dj/audio_analysis.c`](../vis/plugins/christmas_santa_dj/audio_analysis.c)
turns the 256-bin frame into bass/mid/treble envelopes, beat/onset strength,
idle animation targets, and smoothed animation values. Its inputs are plain
`gint16` bins and time deltas, so unit tests drive it deterministically
without a GPU or socket:
[`tests/test-christmas-tree-audio.c`](../tests/test-christmas-tree-audio.c).
`christmas_audio_analysis_advance()` advances elapsed time and decays active
audio state without replacing the previous weighted level, so replaying a
stale frame does not trigger a new onset or beat.

## 5. Rendering tiers: direct GL, offscreen EGL, CPU fallback

The host picks the tier from the capabilities it exposes:

| Host condition | Host calls | Plugin behavior |
| --- | --- | --- |
| `gl_available` and plugin exports `render_gl` | `render_gl(frame)` with the host GL context current | Draw straight to the GPU; do not read pixels back |
| No host GL or no `render_gl` | `render(frame)` with a buffer host | Render offscreen through EGL and call `present_rgba()` |
| Model missing/corrupt, or EGL context creation fails | `render(frame)` or `render_gl(frame)` depending on host | Log a warning and draw the CPU festive placeholder; never leave a blank surface |

### Direct GL

`render_gl` runs with the host's GL context current. Use libepoxy, keep your
own shader bodies and geometry in the plugin directory, and use the shared
shader helpers for context detection and program linking:

```c
#include "vis_plugin_gl.h"

static gboolean create_scene_program(void)
{
	static const gchar *gles_vertex = "#version 100\n...";
	static const gchar *gles_fragment = "#version 100\n...";
	static const gchar *legacy_vertex = "#version 120\n...";
	static const gchar *legacy_fragment = "#version 120\n...";
	static const gchar *core_vertex = "#version 150\n...";
	static const gchar *core_fragment = "#version 150\n...";
	VisShaderPair sources;

	sources = vis_plugin_gl_select_shader(
		&(VisShaderPair) { gles_vertex, gles_fragment },
		&(VisShaderPair) { legacy_vertex, legacy_fragment },
		&(VisShaderPair) { core_vertex, core_fragment });
	scene_program = vis_plugin_gl_link_program(&sources,
						   "My visualizer");
	return scene_program != 0;
}
```

`vis_plugin_gl_select_shader()` chooses GLES, legacy desktop GLSL, or core
GLSL from `glGetString(GL_VERSION)`; `vis_plugin_gl_link_program()` compiles
and links both stages with diagnostics. `vis_plugin_gl_context_is_gles()`
also tells you whether VAOs are usable (desktop GL uses them, GLES in the
compatibility variants here does not). Delete GL objects in `cleanup()` while
the context is current, using the host's `make_gl_current` callback.

The reference plugin's
[`direct_gl.c`](../vis/plugins/opengl_spectrum/direct_gl.c) and the Santa DJ
plugin's
[`direct_gl.c`](../vis/plugins/christmas_santa_dj/direct_gl.c) are complete
examples.

### Offscreen EGL and buffer presentation

When the host has no GL area, `render(frame)` must produce an RGBA8 buffer
and hand it to `present_rgba()`. The shared `VisPluginEgl` helper creates an
offscreen EGL context through the compositor's Wayland display when
`WAYLAND_DISPLAY` is set, otherwise Mesa's surfaceless platform or the EGL
default display. It manages the pbuffer, resize, readback, and teardown:

```c
#include "vis_plugin_egl.h"

static VisPluginEgl egl;

if (!vis_plugin_egl_start(&egl, width, height))
{
	g_warning("My visualizer: offscreen EGL unavailable; using CPU "
		  "placeholder");
	mode = RENDER_CPU_PLACEHOLDER;
}
else
	mode = RENDER_OFFSCREEN_EGL;

/* On each render(frame) in the EGL tier: */
vis_plugin_egl_resize(&egl, width, height);
draw_scene();
vis_plugin_egl_read(&egl, TRUE); /* TRUE flips GL bottom-up rows */
host->present_rgba(host->user_data, egl.pixels, egl.width, egl.height,
		   egl.width * 4);

/* In cleanup(): delete GL objects while the EGL context is current. */
vis_plugin_egl_stop(&egl);
```

The optional `configure` and `about` callbacks are appended to
`XmmsVisClient` and guarded by `info->size`, just like `render_gl`.
`xmms-vis --plugin PATH --configure` and `--about` run one dialog and exit;
the Preferences client reaches them through the same plugin commands as the
in-process plugins. The player core records only whether the callbacks exist,
and never runs plugin code itself.

Pass `TRUE` to `vis_plugin_egl_read()` when your projection renders in normal
OpenGL orientation, as the Santa DJ plugin does. The OpenGL Spectrum
plugin flips its projection in `configure_gl()` instead and passes `FALSE`.
On resize, the helper allocates the new pbuffer and pixel buffer before
destroying the old ones, and keeps the old surface if allocation fails.

The plugin must use no X11, GLX, or Xlib symbols; this is enforced by
[`tests/test-vis-christmas-tree-isolation`](../tests/test-vis-christmas-tree.c)
and the corresponding Meson-run isolation test in `tests/test-vis-christmas-tree*.c`.

### CPU placeholder fallback

Keep the placeholder independent of GL so it works both on buffer-only hosts
and when a GL host is present but the model is missing. The Santa DJ
plugin has one pure function that fills an RGBA buffer from the audio
analysis:

```c
void christmas_placeholder_fill(guint8 *pixels, guint width, guint height,
				guint stride,
				const ChristmasAudioAnalysis *animation);
```

It draws the night sky, tree, star, ornaments, snow mound, and snowfall with
colored fills that respond to band energy, beat, and idle animation. In the
buffer path it is passed straight to `present_rgba()`; when the host has a GL
context but no model, `placeholder_gl.c` uploads the same CPU-drawn pixels as
a texture and draws a fullscreen quad so the window is never blank. Any
missing or corrupt asset logs a warning, selects the placeholder tier, and
keeps `init()` successful.

Tests cover all three fallback states in
[`tests/test-christmas-tree-fallback.c`](../tests/test-christmas-tree-fallback.c)
and in the real host under Xvfb in
[`tests/test-vis-christmas-tree-fallback.c`](../tests/test-vis-christmas-tree-fallback.c).

## 6. Blender to glTF asset workflow

The Santa DJ plugin is the worked example for shipping a static
Blender-authored scene:

1. Edit `vis/plugins/christmas_santa_dj/blender/christmas_santa_dj.blend` in Blender.
2. Export the runtime asset manually from the repository root:

   ```sh
   blender --background \
     vis/plugins/christmas_santa_dj/blender/christmas_santa_dj.blend \
     --python vis/plugins/christmas_santa_dj/blender/export_christmas_santa_dj.py -- \
     vis/plugins/christmas_santa_dj/assets/christmas_santa_dj.glb
   ```

3. Commit the updated `.blend`, export script if changed, and exported
   `.glb`. Normal Meson builds and installs copy only the `.glb`; Blender is
   never required for builds, tests, or CI.

Scene rules keep the runtime simple and reproducible:

- Static low-poly meshes and simple materials using glTF color/emissive factors
  only. No image textures, UV atlases, skins, morph targets, or baked
  animation.
- Named empty nodes mark runtime placement: `LightAnchor_*`,
  `OrnamentAnchor_*`, `TreeTop`, `TreeRoot`, `LaserLeft`, and `LaserRight`
  in the Christmas scene. Keep the mesh prefixes in `gl_helpers.c` when
  editing the characters, booth, mirror ball, and lights.
- The export script enables `export_apply` and Y-up, and disables texcoords,
  cameras, lights, animations, skins, morphs, and extras. Keep the exported
  `.glb` small; the cabin scene shares meshes and stays under 512 KiB.

The plugin has a pure loader interface in
[`gltf_loader.h`](../vis/plugins/christmas_santa_dj/gltf_loader.h):

```c
ChristmasModel *model = christmas_model_load(path, &error);
if (!model)
{
	g_warning("Santa DJ: %s; using CPU placeholder",
		  error ? error->message : "model unavailable");
	g_clear_error(&error);
}
```

`christmas_model_load()` returns renderable primitives, materials, anchors,
and bounds, or a `GError` for missing, unreadable, or malformed input. All
motion runs in the plugin. The tree turns and snow falls outside the
window at steady speeds. Audio drives the DJ, elves, meters, and lighting.
The loader and committed model are tested in
[`tests/test-christmas-tree-gltf.c`](../tests/test-christmas-tree-gltf.c);
the procedural light/snow effects are tested in
[`tests/test-christmas-tree-effects.c`](../tests/test-christmas-tree-effects.c).

## 7. Discovery, install paths, and launching

The player core scans for vis host modules in this order (described in
[`docs/architecture/vis-client-abi.md`](architecture/vis-client-abi.md) and
[ADR-0007](adr/0007-player-core-owns-the-vis-client-lifecycle.md)):

| Context | Where modules load from |
| --- | --- |
| Installed | `PLUGIN_DIR/VisClient/lib<name>_vis.so` |
| Build tree | `build/<profile>/plugins/VisClient/lib<name>_vis.so` |
| User plugins | `~/.xmms/Plugins/VisClient/` (unless `-Duser-plugin-dir=false`) |

Runtime assets use `xmms_vis_plugin_asset_path()`: explicit
`XMMS_DATA_DIR/<name>/...` first, then checked-out
`vis/plugins/<name>/assets/...` when present, then installed
`$(datadir)/xmms/<name>/...`. Build-tree runs therefore need no
`XMMS_DATA_DIR`, asset copy, or installation; set `XMMS_DATA_DIR` only to
redirect assets or test missing/corrupt fallback behavior.

Discovery validates every module through the shared
`xmms_vis_client_descriptor_valid()` code, sorted in Preferences by
description. Enabled state is stored only through the core's configuration
API and Preferences; enabling spawns the vis client host and disabling
terminates it. The host is installed as `xmms-vis` and can also be started
manually while a player session is running:

```sh
xmms-vis --session 0 \
  --plugin ./build/debug/plugins/VisClient/libopengl_spectrum_vis.so
```

Useful host options are `--session N`, `--plugin PATH`, and `--interval MS`.
The host selects the Wayland or X11 GDK backend and asks the core for only
the channels declared in the plugin descriptor. Santa DJ installs a hidden
desktop entry (`santa-dj-visualization.desktop`) and hicolor icon set so the
Ubuntu launcher shows its icon instead of the generic gear while the
visualizer process is running.

## 8. Testing a vis host plugin

Run the repository checks from a configured checkout:

```sh
meson setup build/debug -Dgtk-mcp=disabled
meson compile -C build/debug
meson test -C build/debug --print-errorlogs
sh tools/run-c-lint.sh
```

`just build`, `just test`, and `just lint` wrap the same steps.

Tests launch the build-tree binaries with `XMMS_DATA_DIR` unset, so in-tree
asset discovery is exercised by default. Set `XMMS_DATA_DIR` explicitly only
when a test deliberately needs a missing, corrupt, or alternate data root.

Useful test seams already in the tree:

- **Pure unit seams**: test audio band/beat analysis, animation effects, and
  glTF loading directly by compiling the source files into a small `g_test`
  program, as `test-christmas-tree-audio`, `test-christmas-tree-effects`, and
  `test-christmas-tree-gltf` do.
- **Plugin buffer/fallback seam**: open the built module with
  `xmms_vis_client_module_open()`, provide a fake `XmmsVisClientHost` with
  `present_rgba` and `get_size`, and assert presented dimensions, colored
  output, resize, and fallback behavior without a window, as
  `test-christmas-tree-fallback` does.
- **Real host integration seam**: start a mock control server with
  [`tests/test-vis-server.c`](../tests/test-vis-server.c), spawn
  `vis/xmms-vis` on a private Xvfb display, wait for the window, and assert
  structural/behavioral output such as colored pixels, resize, unmap/remap,
  idle frames, and clean child exit. See
  [`tests/test-vis-opengl.c`](../tests/test-vis-opengl.c) and
  [`tests/test-vis-christmas-tree.c`](../tests/test-vis-christmas-tree.c).
  Avoid brittle pixel-exact checks; assert presence of colors and valid
  geometry/state instead.
- **Host service seam**: `test-vis-keep-awake` compiles the host's
  `vis_keep_awake.c` against a private D-Bus session and mock portal,
  ScreenSaver, and SessionManager services to cover the inhibition fallback
  chain.
- **Source isolation guard**: add a `test-<name>-isolation` check that greps
  plugin sources for X11/GLX/`Xlib.h`/`XF86VidMode` and inspects undefined
  dynamic symbols with `nm -D --undefined-only` for `glX`, `XOpenDisplay`,
  `Xrm`, and `XCreate` symbols. The Santa DJ guard lives in
  [`tests/meson.build`](../tests/meson.build) and
  [`tests/test-vis-christmas-tree.c`](../tests/test-vis-christmas-tree.c).

Add each new test target to `tests/meson.build`, register its suites and
expected cases in `tests/expected-inventory.json`, and guard module-dependent
tests with the built `.so` path. Automated tests run under X11/Xvfb; verify
native Wayland behavior manually in a Wayland session and record that manual
check with the change.

## 9. Worked examples

### OpenGL Spectrum: minimal direct GL + EGL reference

The reference plugin lives in
[`vis/plugins/opengl_spectrum/`](../vis/plugins/opengl_spectrum/). It has:

- `opengl_spectrum.c`: descriptor, frequency frame updates, host lifecycle,
  shared `VisPluginEgl` fallback in `render()`.
- `direct_gl.c`: GLES/legacy/core shader source strings, shared
  `vis_plugin_gl_select_shader()`/`vis_plugin_gl_link_program()`, a dynamic
  vertex buffer, and direct drawing in `render_gl()`.
- `bars.c`: pure geometry and matrix helpers.

It requests only `XMMS_VIS_CLIENT_WANT_FREQ`, has no assets or fallback
drawing beyond failing `init` if offscreen EGL cannot start, and caps its
offscreen render at 1280×960. Use it when you want the smallest working
module.

### Santa DJ: fuller asset-bearing example

The Santa DJ plugin lives in
[`vis/plugins/christmas_santa_dj/`](../vis/plugins/christmas_santa_dj/). It adds:

- `audio_analysis.c/h`: band energies, beat detection, smoothing, and idle
  targets from mono frequency frames.
- `gltf_loader.c/h` and the vendored `cgltf` header: loading the committed
  static `.glb` into meshes, materials, anchors, and bounds.
- `scene_effects.c/h`: procedural lights and snowfall generated at runtime
  from model anchors and audio animation.
- `direct_gl.c`, `shaders.c/h`, `gl_helpers.c/h`: low-poly scene rendering,
  transformed baubles/ornaments, star scaling, and lights using cglm.
- `placeholder.c/h` and `placeholder_gl.c/h`: CPU-drawn festive placeholder
  for missing/corrupt assets or failed EGL, presented as RGBA in the buffer
  tier and drawn through a texture in the direct-GL tier.
- `assets/christmas_santa_dj.glb`, `blender/christmas_santa_dj.blend`, and
  `blender/export_christmas_santa_dj.py`: reproducible static asset workflow.
- `dialogs.c/h`: optional configure and about dialogs, including the persisted
  "Keep screen awake" preference and fullscreen shortcut reference.
- Both GL/EGL tiers compile the shared `vis/vis_plugin_gl.c` and
  `vis/vis_plugin_egl.c` sources into the module.

It keeps the descriptor identity 960×720, 16 ms refresh, and mono frequency
wants, and its tests cover descriptor/discovery, direct GL rendering under
Xvfb, audio analysis, glTF loading, scene effects, offscreen/EGL fallback,
missing/corrupt assets, and server-side source isolation.
