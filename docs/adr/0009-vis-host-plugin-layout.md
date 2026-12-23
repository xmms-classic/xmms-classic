# Vis host plugins live in per-plugin directories and render with low-level GL

The vis client host runtime and the first vis host plugin, OpenGL Spectrum,
shared the `vis/` source directory with no stated convention for new plugins,
their data files, or editable 3D sources. More community plugins were planned,
including an asset-bearing 3D visualizer, so without a layout rule plugin
files would collide with the host runtime and with each other, and there was
no answer for where runtime assets install or how Blender sources are kept
out of the build.

## Decision

Every vis host plugin has its own source directory under `vis/plugins/`,
named in `snake_case` after its module stem. The vis client host runtime
(`xmms-vis`) stays directly in `vis/`. A plugin named `<name>` builds
`lib<name>_vis.so` and installs it flat under `$(plugindir)/VisClient` beside
the other vis host plugins, keeping the existing `xmms_vis_client_info`
descriptor ABI. The OpenGL Spectrum plugin moved to
`vis/plugins/opengl_spectrum/` as the reference for the convention.

Per-plugin assets follow one rule:

- editable source assets live in the plugin's `assets/` directory;
- Blender sources and the export script live in the plugin's `blender/`
  directory;
- only exported runtime assets are installed, under
  `$(datadir)/xmms/<name>/`; and
- runtime lookup uses `xmms_vis_plugin_asset_path()`: an explicit
  `XMMS_DATA_DIR/<name>/...` override first, then checked-out
  `vis/plugins/<name>/assets/...` when present, then the installed
  `$(datadir)/xmms/<name>/...` path.

Exporting from Blender is a documented manual step, never part of the normal
build. There is no placeholder directory or template generator yet.

Shared GL/EGL helpers live directly under `vis/` as `vis_plugin_gl.*` and
`vis_plugin_egl.*`. Each plugin compiles those sources into its own module;
there is no separate shared runtime library or ABI. They cover only the
concerns the OpenGL Spectrum and Santa DJ plugins both proved:

- GL context version detection, shader variant selection (OpenGL ES, legacy
  desktop GL, and core GLSL), and shader compile/link diagnostics;
- offscreen EGL pbuffer setup, resize, RGBA readback, and teardown for the
  buffer-presentation tier.

Add to these helpers only when a second real plugin repeats a concern. Keep
shader bodies, meshes, animation, asset loading, and CPU fallbacks in the
plugin directory that owns them.

For rendering, plugins use direct OpenGL through libepoxy with small vendored
helper libraries (`cglm`, `cgltf`, and optionally `stb_image` if image
textures are needed later), stored with their license files inside the
plugin's third-party area. They do not adopt a 3D engine or framework.

## Considered options

- **Keep plugins directly under `vis/`** — rejected. The host runtime files
  and plugin sources share one namespace, and a second plugin would give no
  clue where its assets or Blender sources belong.
- **Install plugins into per-plugin subdirectories** — rejected. Flat
  `VisClient/lib<name>_vis.so` modules keep discovery, packaging, and the
  existing descriptor ABI unchanged.
- **Adopt a 3D engine such as Godot, OGRE, or a scene-graph framework** —
  rejected. It adds a large dependency and build surface for a handful of
  static meshes, duplicates the host's window and GL/EGL ownership, and
  works against the direct-GL, offscreen-EGL, and CPU-fallback tiers the
  host supports. Low-level GL with tiny vendored headers keeps packages
  unchanged and the rendered behavior explicit.
- **Extract shared GL/EGL helpers before a second plugin exists**. Rejected
  at first and deferred until the Santa DJ plugin also exercised shader
  variants and offscreen EGL rendering. The shared helpers now come from
  those two consumers instead of speculation.

## Consequences

- Plugin directories, module filenames, and runtime asset paths are
  predictable for contributors and packagers, and the host runtime remains
  clearly separate.
- The build-tree registry scan reads the Meson development root
  `build/<profile>/plugins/VisClient`; installed discovery stays unchanged in
  `VisClient`. Build-tree runs also resolve source assets from
  `vis/plugins/<name>/assets/` without `XMMS_DATA_DIR` or an asset copy.
- Asset-bearing plugins own their math, shader, mesh-loading, and animation
  code, so they must carry the maintenance cost of the small helper
  libraries they vendor.
- Each plugin can still fall back independently from direct GL to offscreen
  EGL to CPU drawing without a framework deciding its lifecycle, while the
  shared helpers keep GL context detection, shader linking, and offscreen EGL
  lifecycle handling consistent between plugins.
