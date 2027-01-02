# Vis host plugins: xmms-vis and the thin ABI

`xmms-vis` is the generic vis client host. It runs in its own process,
prefers a native Wayland display, and renders vis host plugins built against
the thin ABI in [`libxmms/visclient.h`](../../libxmms/visclient.h). The player
core keeps computing frames; the vis client prefers a dedicated v2 frame
stream and falls back to one frame at a time over the v1 poll when the core
does not offer it.

This keeps a graphics-driver crash in a vis host plugin out of the playback
process, and it lets visualization windows run native under Wayland while the
skinned windows stay on X11/XWayland. The in-process `VisPlugin` ABI is
unchanged; existing vis plugins keep loading in the core.

---

## 1. Process and transport

```mermaid
sequenceDiagram
    participant V as xmms-vis
    participant S as control socket
    participant C as player core
    V->>S: v2 handshake (VIS_STREAM) + CMD_VIS_STREAM
    S->>C: vis_frame_compute()
    C-->>S: ready PCM / frequency buffers
    S-->>V: XmmsCtrlVisStreamFrame reply
    loop every refresh_ms
        S->>C: sample latest eligible frame
        S-->>V: CMD_VIS_STREAM_FRAME event (newest replacement)
    end
    V->>V: plugin render()
```

- The v2 stream is a dedicated persistent connection. The core schedules
  frame events independently of command traffic and keeps at most one
  in-flight frame plus one newest replacement per stream; it never fills the
  command outbox for a stalled renderer. A client generation tracks the core
  instance, and stale serial/timestamp samples are discarded on both sides.
- Legacy cores and v2 cores without `XMMS_CTRL_V2_CAP_VIS_STREAM` use the
  v1 stateless poll: one command is one connection, like every other
  control-client command. The client controls its own tick rate and can slow
  down on a loaded machine.
- Connect, read, and write have a one-second timeout. A stalled core cannot
  freeze the client window.
- When the core is gone, the next connect fails and the host exits, closing
  its window. No registration hold is needed. A failed poll keeps retrying
  for three seconds first, so a briefly busy core does not close the
  visualizer.
- The frame reply mirrors the in-process vis data model: 512 PCM samples per
  channel and 256 frequency bins per channel.

An empty frame is a successful reply with `XMMS_VIS_CLIENT_FRAME_VALID` clear.
The host still calls `render()`, so the visualizer can draw an idle state.

While the window is visible, the host drives plugin rendering from the frame
clock. Between fresh replies it replays the last reply with
`XMMS_VIS_CLIENT_FRAME_STALE` set, so a plugin can advance elapsed-time
animation without treating stale audio as a new arrival. The optional
`get_frame_time` host callback reports a monotonic presentation clock in
microseconds built from frame-clock deltas and paused while hidden. Hiding,
minimizing, or unmapping the window suspends the stream or polling and stops
rendering; remapping resumes from the previous presentation state.

## 2. ABI summary

The header is installed as `<xmms/visclient.h>`. A module exports one symbol:

```c
const XmmsVisClient *xmms_vis_client_info(void);
```

`XmmsVisClient` declares the name, default window size, refresh interval,
channel wants, three required callbacks, and optional dialog callbacks.
`XmmsVisClientHost` also carries optional `get_size`, `gl_available`,
`make_gl_current`, `request_keep_awake`, and `get_frame_time` fields appended
after the original members. A visualizer checks `host->size` before using
them, so modules built against older struct layouts still work.

| Callback | Role |
| --- | --- |
| `init(host)` | Save the host handle, allocate resources, return success |
| `cleanup()` | Release everything allocated in `init` |
| `render(frame)` | Draw one frame, including the empty/idle frame |
| `configure()` | Optional configure dialog |
| `about()` | Optional about dialog |

`XmmsVisClientHost` carries the window size, an opaque `user_data` pointer,
and `present_rgba(user_data, pixels, width, height, stride)`. The visualizer
renders into an RGBA8 buffer and hands it to the host; the host copies it and
owns the window, presenting the buffer at the correct scale. The frame
buffers passed to `render()` stay valid only for the duration of that call.

Both structs carry optional fields appended at the end, guarded by `size`:
`XmmsVisClientHost.gl_available`, `make_gl_current`, `request_keep_awake`,
and `get_frame_time`, and `XmmsVisClient.render_gl`, `configure`, `about`,
`icon_path`, and `app_id`.
When both sides support it, the host calls `render_gl()` from its GL render
pass with the context current, so the visualizer draws straight to the GPU
without a pixel readback; otherwise the host calls `render()` and presents
the buffer. `icon_path` supplies a transparent PNG for the X11 window icon,
and `app_id` names the launcher desktop entry matched by the Wayland `app_id`
and X11 `WM_CLASS`. Modules and hosts built against the original buffer-only
structs keep working.

The player core records whether `configure` and `about` are present without
calling them. Preferences shows Configure and About for the selected vis host
visualization, and the core launches `xmms-vis --plugin PATH --configure` or
`--about` so the dialog stays in the vis client process.

No toolkit type appears in the ABI. The pixel buffer is a plain byte array.

## 3. Channel wants

`wants` is a bitmask of `XMMS_VIS_CLIENT_WANT_PCM` and
`XMMS_VIS_CLIENT_WANT_FREQ`; `pcm_channels` and `freq_channels` are 1 or 2.
The host forwards those values in its `CMD_VIS_STREAM` subscription, or in
every `CMD_VIS_FRAME` request on older cores, so the core computes only the
data the visualizer asked for. Replies echo the wants and channels alongside
the buffers.

## 4. Host lifecycle

1. Parse `--session N` and `--plugin PATH`, open the module, check the ABI
   version, size, wants, callbacks, and optional `app_id`, then set the GTK
   program name before choosing Wayland then X11
   (`gdk_set_allowed_backends("wayland,x11")`) and opening the display. With
   `--configure` or `--about`, call that optional callback, keep the main loop
   running until its windows close, and exit without polling the core.
2. Create and realize the window with the plugin title and optional
   `icon_path` window icon, then call `init()` with the host handle.
3. Subscribe to the v2 `CMD_VIS_STREAM` stream on a worker thread while the
   window is visible, at `refresh_ms` (the visualizer's request, overridden by
   `--interval`, default 50 ms, clamped to 10–1000 ms), and keep the latest
   frame in a one-slot mailbox. Fall back to `CMD_VIS_FRAME` polling when the
   core is legacy or lacks the stream capability. The drawing area's frame
   clock renders every visible frame, passing a fresh frame when one arrived
   or replaying the last frame with `XMMS_VIS_CLIENT_FRAME_STALE` set between
   updates. Hiding or minimizing the window closes the stream or suspends
   polling and stops rendering; remapping resumes cleanly. The
   host uses a `GtkGLArea` when GL is available and falls back to a
   `GtkPicture` otherwise.
   For visualization windows, `XMMS_VIS_GSK_RENDERER` takes precedence over
   `GSK_RENDERER`. The default is `gl`. The Snap uses this override to keep
   the player and plugin dialogs on Cairo while presenting GL frames on the GPU.
   `XMMS_VIS_DISABLE_GL=1` forces the picture path for fallback tests and
   diagnostics.
   An empty frame clears the host surface before `render()`, so a visualizer
   that ignores the flag cannot leave a stale frame on screen.
4. On stream disconnection or poll failure, reconnect and retry for three
   seconds; if the core is still unreachable, quit the main loop. Otherwise
   close the window and unload the module.

The host owns the window, so fullscreen is a host concern: `F11` or
`Alt+Enter` toggles `gtk_window_fullscreen()`, and `Escape` leaves fullscreen.
The compositor chooses the mode; the host never touches XRandR or the legacy
video-mode switching code.

A plugin can call the optional `request_keep_awake()` host callback to state
its preference for keeping the screen awake. The host inhibits desktop idle
only while the window is fullscreen and the preference is on, trying the
`org.freedesktop.portal.Inhibit` idle flag, `org.freedesktop.ScreenSaver`, and
`org.gnome.SessionManager` in that order over D-Bus. It releases the chosen
inhibition when fullscreen ends, the plugin turns the preference off, or the
host cleans up, and logs one warning when no service is available.

The host is installed as `xmms-vis` by the normal build. Other processes can
launch it directly; the module path is the only argument a visualizer port
needs to supply.

## 5. Vis host plugin source and asset layout

Every vis host plugin has one source directory under `vis/plugins/`, named in
`snake_case` after its module stem. The vis client host runtime stays in
`vis/`, outside those per-plugin directories:

```text
vis/                            vis client host runtime (xmms-vis)
vis/plugins/<name>/             one vis host plugin, named for its module stem
vis/plugins/<name>/assets/      runtime assets kept in the source tree
vis/plugins/<name>/blender/     editable Blender sources and export script
```

The module builds as `lib<name>_vis.so` and installs flat in
`$(plugindir)/VisClient` beside the other vis host plugins, with the existing
`xmms_vis_client_info` descriptor ABI unchanged. In the build tree Meson
stages it at `build/<profile>/plugins/VisClient/lib<name>_vis.so`, which the
player core's registry scan reads.

Runtime assets install under a per-plugin directory in the XMMS data
directory, `$(datadir)/xmms/<name>/`. Plugins use
`xmms_vis_plugin_asset_path()` from `libxmms/xmms_paths.h`, preferring an
explicit `XMMS_DATA_DIR/<name>/...`, then checked-out assets under
`vis/plugins/<name>/assets/...` when present, then the installed path. The
Meson-configured source root makes this work for out-of-tree profiles without
environment setup, while packaged builds and fallback tests can still redirect
lookup through `XMMS_DATA_DIR`. Editable `.blend` files and
the manual export script live in `blender/` and are never invoked by the
normal build; only exported runtime assets such as `.glb` models and icon
PNGs are installed. A plugin with no assets ships neither directory. There is
no template generator or placeholder directory.

Shared GL/EGL helpers for vis host plugins live directly under `vis/`:

```text
vis/vis_plugin_gl.c, vis_plugin_gl.h     shader variants and program linking
vis/vis_plugin_egl.c, vis_plugin_egl.h   offscreen EGL setup and RGBA readback
```

Each plugin compiles these sources into its own module; they are not a
separate installed library and add no ABI. Extend them only with concerns
that two or more real plugins repeat, and keep plugin-specific shaders,
meshes, animation, asset loading, and CPU fallback drawing in the plugin's
own directory.

## 6. Writing a vis host plugin

1. Implement the required callbacks, optionally add configure/about dialogs,
   and export `xmms_vis_client_info`.
2. Declare exactly the channels you render; do not assume PCM is present.
3. Treat a frame without `XMMS_VIS_CLIENT_FRAME_VALID` as idle, not an error.
   A valid frame with `XMMS_VIS_CLIENT_FRAME_STALE` set replays the previous
   reply; advance elapsed-time animation without re-running onset detection.
4. Build a shared module named `lib<name>_vis.so` against
   `<xmms/visclient.h>`; no host symbols are linked, only the callbacks in
   `XmmsVisClientHost`.
5. For GL or offscreen-EGL rendering, compile `vis/vis_plugin_gl.c` and
   `vis/vis_plugin_egl.c` into the module rather than duplicating shader
   variant or EGL lifecycle code.
6. Test it with `tests/fixture-vis-client.c` as a reference and the host
   lifecycle test as a harness.

## 7. Reference vis host plugin: OpenGL Spectrum analyzer

`vis/plugins/opengl_spectrum/` builds `libopengl_spectrum_vis.so`, the first
vis host plugin. It is installed under `$(plugindir)/VisClient` and loads
through `xmms-vis`. It asks only for frequency data and renders the rotating
bars from shared vertex geometry.
Against a GL-capable host it compiles GLES/OpenGL shaders once through the
shared `vis_plugin_gl` helpers and draws the bars through a dynamic vertex
buffer directly into the host's context, with no pixel readback or texture
upload. Against a buffer-only host it falls back through the shared
`vis_plugin_egl` helpers to an offscreen EGL pbuffer, reads the pixels back as
RGBA (with the projection already flipped to match host row order), and hands
them to `present_rgba()`. The fallback opens the compositor's Wayland display
and uses `EGL_PLATFORM_WAYLAND_KHR` when `WAYLAND_DISPLAY` is set, falls back
to the EGL default display on X11, and uses Mesa's surfaceless platform when
neither is available; it reads the window size through `get_size` and caps the
render at 1280x960. The module uses no GLX and no Xlib calls. The in-process
`Visualization/opengl_spectrum` plugin keeps its X11/GLX path and stays
available to the core. It pulls the latest captured frame from its own draw
thread, so its bars keep moving while the player window is minimized or
covered.

`vis/plugins/christmas_santa_dj/` builds `libchristmas_santa_dj_vis.so`, the
Santa DJ Visualization asset-bearing example using the same shared GL/EGL
helpers for direct GL, offscreen EGL, and CPU placeholder fallback tiers.
