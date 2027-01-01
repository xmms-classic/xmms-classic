# Architecture

This is the system-level map of XMMS Classic: what runs in which process, how
the source tree is layered, which thread owns which state, and which call
directions are allowed. It is the entry point for developers. The documents in
[`docs/architecture/`](architecture/README.md) zoom into individual subsystems.

Diagrams use [Mermaid](https://mermaid.js.org/) and render on GitHub and most
Markdown previewers.

## 1. At a glance

XMMS Classic is a **single-process GTK4 player** with a **classic plugin ABI**.
The process owns the UI, the playlist, the configuration, and the control
socket; Input, Output, Effect, Visualization, and General plugins are shared
objects loaded into that process through GLib's GModule API. Audio never
passes through the UI: an Input plugin decodes, the Effect chain and Output plugin move the
samples to a device or a file.

| Concern | Answer |
| --- | --- |
| Supported platform | Linux on x86-64; other Linux architectures build from the same sources but are not a tested target ([ADR-0005](adr/0005-supported-platform-linux-x86_64.md)) |
| UI toolkit | GTK4 + GLib 2, on the **X11 backend** (`gdk_set_allowed_backends("x11")`); XWayland on Wayland |
| Player processes | One per session by default; `wmxmms` and scripts are separate clients |
| Media path | Input → Effect → Output (`Output/core` effect stage, ring, worker) |
| Plugin mechanism | GModule (`g_module_open`) + one `get_*plugin_info` entry point per module (CoverViewerXP also exports internal layout helpers) |
| Control plane | `AF_UNIX` socket + `libxmms` client API |
| Persistent state | `~/.xmms/` (config, playlist, skins, user plugins) |
| Extension headers | `xmms/plugin.h`, `xmms/fullscreen.h`, and the installed `libxmms` headers |

---

## 2. System context (C4 level 1)

Who talks to the player, and through what.

```mermaid
flowchart LR
    USER["User<br/>mouse, keyboard, IR / joystick"]
    subgraph desktop["Linux desktop (X11 or XWayland)"]
        XMMS["xmms-classic<br/>player process"]
        DOCK["wmxmms<br/>dock client"]
        CLIENT["scripts / other clients<br/>libxmms xmms_remote_*"]
        WM["X11 server + window manager"]
        DEV["ALSA device<br/>(PipeWire / PulseAudio<br/>via the ALSA layer)"]
        DISK["Filesystem<br/>music, skins, plugins, ~/.xmms"]
    end
    NET["HTTP / Icecast servers"]

    USER -->|"clicks, keys, remote buttons"| XMMS
    USER -->|"dock buttons"| DOCK
    XMMS -->|"skinned windows, dialogs"| WM
    DOCK -->|"dock window"| WM
    DOCK -->|"control socket"| XMMS
    CLIENT -->|"control socket"| XMMS
    XMMS -->|"PCM via libasound"| DEV
    XMMS <-->|"read audio and skin files,<br/>write config and playlist"| DISK
    XMMS <-->|"encoded bytes fetched<br/>by Input plugins"| NET
```

| Actor / system | Relationship |
| --- | --- |
| User | Drives the three skinned windows, dialogs, and hotkeys; may use an IR remote or joystick through a General plugin |
| `wmxmms` | Out-of-process Window Maker dockapp; polls and sends transport commands over `libxmms` |
| Scripts | Use the command line or `libxmms` to control a running session |
| X11 server | Owns the windows, input events, and the screen; XMMS uses Xlib for docking, raising, and iconifying |
| ALSA | The only shipped device backend; on modern desktops it usually reaches PipeWire or PulseAudio through their ALSA plugins |
| Filesystem | Music, skin archives, plugin `.so` files, and the `~/.xmms` state directory |
| Network | Only Input plugins that implement streaming (`ffaudio`; legacy Vorbis is retired); there is no HTTP stack in the core |

---

## 3. Processes and containers (C4 level 2)

```mermaid
flowchart TB
    subgraph player["xmms-classic process (GTK main loop)"]
        BIN["xmms-classic binary<br/>UI · playlist · config · control server"]
        subgraph plugins["plugin modules loaded with GModule"]
            IN["Input .so"]
            OUT["Output .so"]
            FX["Effect .so"]
            VIS["Visualization .so"]
            GEN["General .so"]
        end
        BIN -->|"scan, load, call vtables"| plugins
        plugins -->|"injected helpers,<br/>libxmms, exported core symbols"| BIN
    end

    LIB["libxmms.so<br/>xmms_remote_* · configfile<br/>titlestring · formatter · util"]
    DOCK["wmxmms"]
    SCRIPTS["scripts"]

    BIN --- LIB
    DOCK --> LIB
    SCRIPTS --> LIB
    LIB -->|"AF_UNIX socket<br/>$TMPDIR/xmms_user.N"| BIN
    OUT -.->|"links at build time"| OC["Output/core<br/>noinst static library"]
```

| Container | Runs in | Responsibility | Notes |
| --- | --- | --- | --- |
| **`xmms-classic` binary** | Player process | GTK4 UI, playlist model, playback glue, config, control server, plugin host | Plugins live in the same address space; `-export-dynamic` lets them resolve core symbols |
| **Plugin modules** | Player process | Decode, transform, render, or control the player | One `.so` per plugin, classified by its `get_*plugin_info` export |
| **`libxmms.so`** | Player, dock, clients, some plugins | Remote-control client API plus reusable helpers | Installed with public headers |
| **`wmxmms`** | Its own process | X11 dockapp front-end | No audio code; it controls a running player over the socket and can launch one |
| **`Output/core`** | Linked into output plugins | Shared ring buffer, prebuffer, timing, worker loop, effect stage; conversion helper for file sinks | Plain static library; no `plugin.h` dependency (see [ADR-0004](adr/0004-output-core-owns-the-pipeline.md)) |

### One instance per session

Each player claims the lowest free Unix socket, `$TMPDIR/xmms_<user>.<n>`, and
records `n` as its session id. By default `allow_multiple_instances` is off: if
session 0 is already running, the new process forwards its command line to that
session over `libxmms` and exits. `-n/--session` targets a specific session, and
enabling multiple instances lets later launches take the next free index.
Plugins receive the session id (`xmms_session`) so in-process Vis plugins and
background-thread General plugins can call the same remote API as external
clients. Main-thread General plugins such as CoverViewerXP and Song Change use
local notifications and actions instead.

---

## 4. Source tree map

| Path | Artifact | Responsibility |
| --- | --- | --- |
| `xmms/` | `xmms-classic` executable | UI shell, skinned widget kit, skin loader, playlist, playback glue, control socket, config |
| `libxmms/` | `libxmms.so` + installed headers | `xmms_remote_*` client, control wire codec, config files, title formatting, charset/string helpers |
| `Input/` | `build/<profile>/plugins/Input/*.so` | Decoders and streamers; produce PCM and drive the playback loop |
| `Output/` | `build/<profile>/plugins/Output/*.so` | Sinks: `alsa` (device) and `disk_writer` (file) |
| `Output/core/` | `liboutputcore.la` (noinst) | Ring, prebuffer, timing, worker thread, effect stage, and the conversion helper used by file sinks |
| `Effect/` | `build/<profile>/plugins/Effect/*.so` | In-place PCM transforms (`echo_plugin`, `stereo_plugin`, `voice`) |
| `Visualization/` | `build/<profile>/plugins/Visualization/*.so` | Spectrum and scope renderers (`sanalyzer`, `blur_scope`, `opengl_spectrum`) |
| `vis/` | `xmms-vis` executable, `VisClient/*.so` | Vis client host runtime, shared vis host plugin GL/EGL helpers, and installed vis host plugin modules |
| `vis/plugins/<name>/` | `lib<name>_vis.so` | One source directory per vis host plugin, named in `snake_case` after its module stem; runtime assets install under `$datadir/xmms/<name>` |
| `General/` | `build/<profile>/plugins/General/*.so` | Out-of-band integrations (`ir`, `joystick`, `song_change`, `coverviewerxp`); main-thread plugins consume local playback notifications |
| `wmxmms/` | `wmxmms` executable | Window Maker dock client |
| `tests/` | test programs + scripts | `just test` / `meson test`, golden-image parity, guard tests |
| `packaging/`, `tools/` | Debian recipes, build/release helpers | Packaging, lint, release and site automation |
| `docs/` | documentation | This map, subsystem deep dives, ADRs, manual |

`xmms/` is internally split by responsibility. The important groups:

| Group | Modules |
| --- | --- |
| Main window | `mainwin_window.c`, `mainwin_view.c`, `mainwin_controls.c`, `mainwin_events.c`, `mainwin_menu*.c`, `mainwin_idle.c` |
| Playlist model | `playlist.c`, `playlist_playback.c`, `playlist_load.c`, `playlist_dir.c`, `playlist_import.c`, `playlist_sort.c`, `playlist_info.c`, `playlist_api.c`, `playlist_persist.c`, `playlist_notify.c`, `playback_notify.c`, `playlist_transition.c` |
| Playlist window | `playlistwin.c`, `playlistwin_content.c`, `playlistwin_input.c`, `playlistwin_dialogs.c`, `playlistwin_menu.c`, `playlistwin_delete.c` |
| Equalizer | `equalizer.c`, `equalizer_window.c`, `equalizer_keys.c`, `eq_state.c`, `eq_gain.c`, `eq_display.c`, `eq_graph.c`, `eq_slider.c`, `eq_store_format.c`, `eq_presets*.c`, `eq_presets_store*.c` |
| Skinned windows | `skinnedwin.c`, `skinnedwin_chrome.c`, `skinnedwin_layout.c`, `dock.c` |
| Widget kit | `widget.c`, `pbutton.c`, `tbutton.c`, `sbutton.c`, `hslider.c`, `textbox.c`, `svis.c`, `menurow.c`, `playstatus.c`, `number.c` |
| Skin pipeline | `skin.c`, `bmp.c`, `bitmapfont.c`, `defskin/` |
| Playback glue | `input.c`, `output.c`, `effect.c`, `visualization.c`, `vis_frame.c`, `general.c`, `outputplugin.c`, `pluginenum.c` |
| Control plane | `controlsocket.c`, `controlsocket_actions.c`, `control_dispatch.c` (queued owner dispatch), `control_server.c` (display-free command handler), `control_backend.c` (core adapter) |
| Configuration | `mainwin_config.c`, `config_eq.c`, `config_save.c`, `config_persist*.c`, `config_merge.c`, `config_journal.c`, `settings_sync.c`, `util_config.c`, `main.h` (`Config cfg`) |

---

## 5. Module boundaries and dependency rules

```mermaid
flowchart TB
    subgraph ui["UI layer"]
        WINDOWS["Skinned windows + dialogs"]
        WIDGETS["Widget kit + skin"]
    end
    subgraph core["Core services"]
        FACADE["playlist · input · output · effect · vis · general"]
        IDLE["idle_func"]
        SOCK["control socket server"]
        NOTIFY["playlist_notify"]
        CFG["Config cfg"]
    end
    subgraph abi["Extension boundary"]
        PLUGIN["plugin .so"]
        ABI["xmms/plugin.h"]
    end
    LIB["libxmms"]
    OC["Output/core"]
    DOCK["wmxmms"]

    WINDOWS --> WIDGETS
    WINDOWS --> FACADE
    WINDOWS --> CFG
    IDLE --> FACADE
    SOCK --> FACADE
    FACADE --> ABI
    FACADE -->|"vtable calls"| PLUGIN
    PLUGIN -->|"injected helpers"| FACADE
    PLUGIN -->|"some plugins"| LIB
    PLUGIN -->|"output plugins"| OC
    FACADE --> LIB
    FACADE --> NOTIFY
    NOTIFY --> WINDOWS
    DOCK --> LIB
```

1. **UI calls core; core does not draw.** Window and dialog code call the
   playlist/input/output/effect/vis façades. Model changes reach the view
   through `playlist_notify.c`, which batches events and dispatches them on the
   main thread. The documented exceptions (skin reload, plugin info dialog) are
   listed in [playlist-and-streaming.md](architecture/playlist-and-streaming.md#1-playlist-entries-vs-playback).
2. **Core never links a codec or a device library.** `xmms/` knows the vtable
   layouts, not libavcodec, libvorbis, or libasound. All of those are resolved
   inside plugin modules at run time.
3. **Plugins do not depend on `xmms/*.c` internals.** They include the public
   `xmms/plugin.h` and, when needed, the public `libxmms` headers, and receive
   callback fields (`add_vis_pcm`, `set_info`, `output`, …) injected by the core
   at load time. In-tree plugins also use build-only headers, but the installed
   ABI is the public plugin and `libxmms` headers, not the private `.c` files.
4. **`Output/core` is a device- and plugin-agnostic boundary.** It depends
   only on GLib and pthread. Device operations arrive through `OutputCoreOps`;
   the effect and conversion stage arrives through `OutputCoreEffectOps`. It
   must not include `plugin.h` or call `get_current_effect_plugin()` itself.
5. **`libxmms` is the installed shared library.** `xmms/plugin.h`,
   `xmms/fullscreen.h`, and the installed `libxmms` headers are public.
   Everything else in `xmms/`, plus private `libxmms` headers such as
   `ctrlproto.h` and `xmmsctrl_internal.h`, may change without an ABI promise.
6. **`wmxmms` is only a client.** It links `libxmms` and X11, never `xmms/`.
7. **Streaming belongs to Input plugins.** The core treats `http://` like any
   other filename; the HTTP client and metadata parsing live inside the plugin
   that claims it.

[`tools/check-architecture.py`](../tools/check-architecture.py) checks
first-party self-IPC, blocked GUI waits, callback context and named queue
bounds in CI, ignoring comments and `#if 0` disabled regions. Its reviewed
exceptions live in
[`tools/architecture-exceptions.tsv`](../tools/architecture-exceptions.tsv);
see [build-and-test.md](architecture/build-and-test.md#architecture-guard).
[`tools/check-plugin-config-writes.py`](../tools/check-plugin-config-writes.py)
separately keeps bundled plugin code on protected sparse config updates and
off whole-profile rewrites; see
[shared-settings.md](architecture/shared-settings.md#approved-plugin-writer-path).

---

## 6. Inside the player (C4 level 3)

```mermaid
flowchart TB
    subgraph ui["UI layer (GTK main thread)"]
        WINS["main · playlist · equalizer windows"]
        DLG["skin browser · file dialogs"]
        WK["widget kit<br/>pbutton · tbutton · hslider · textbox · svis"]
        SK["skin loader<br/>skin.c · bmp.c · bitmapfont.c"]
        DK["dock.c"]
    end

    subgraph services["Core services"]
        IDLE["idle_func<br/>100 ms heartbeat<br/>4 Hz UI · 30 Hz vis"]
        PL["playlist model<br/>three lists · current entry"]
        PN["playlist_notify<br/>event queue"]
        IN["input glue"]
        OUT["output glue"]
        FX["effect glue"]
        VIS["visualization glue"]
        GEN["general glue"]
        SOCK["control socket server"]
        CFG["Config cfg"]
    end

    subgraph host["Plugin host"]
        PE["pluginenum<br/>scan · g_module_open · classify · enable lists"]
        VT["plugin vtables"]
    end

    WINS --> WK
    WINS --> SK
    WINS --> DK
    WINS --> IN
    WINS --> OUT
    WINS --> PL
    WINS --> CFG
    DLG --> CFG
    DLG --> SK
    IDLE --> IN
    IDLE --> PL
    IDLE --> VIS
    IDLE --> SOCK
    IDLE --> WINS
    PL --> PN
    PN --> WINS
    SOCK --> PL
    SOCK --> IN
    SOCK --> WINS
    IN --> VT
    OUT --> VT
    FX --> VT
    VIS --> VT
    GEN --> VT
    PE --> VT
    PL --> IN
    IN --> OUT
```

| Component | Owns | Talks to |
| --- | --- | --- |
| Skinned windows | Window chrome, widget lists, drawing surfaces, input events | Widget kit, skin loader, core façades |
| Dialog windows | Plain GTK4 skin browser and file/URL dialogs | `cfg`, skin loader |
| Widget kit | Hit-testing and draw callbacks for buttons, sliders, text, and vis | Skin loader; callbacks into windows |
| Skin loader | `Skin` state, bitmap caching, default skin, archive extraction | `bmp.c`, `defskin/` |
| `playlist.c` | The playlist, shuffle list, queue, current entry, `PL_LOCK` | `playlist_*` modules |
| `playlist_dir.c` | Cancellable recursive directory traversal and input-plugin file filtering on bulk work | Playlist import, input plugin list |
| `playlist_import.c` | Ordered directory imports, bounded low-priority batches, insertion anchors and deferred play | Playlist model, `libxmms` work pool |
| `playlist_notify.c` | View-update events, playback identity and the main-thread handoff | Playlist model, windows, local consumers |
| `playback_notify.c` | Listener registries for metadata, position, playback state and ordered transitions | Playlist model, local consumers |
| `playlist_transition.c` | Maps playback start, stop and end to ordered transition records | Playlist model, local consumers |
| `local_actions.c` | GTK-thread playlist, transport and window actions shared by startup options, socket handlers and plugins | Core façades, in-process plugins |
| Input glue | Current input, seek/pause/stop, vis tap, metadata probes | Input vtables, output glue |
| Output glue | Current output plugin, output selection | Output vtables |
| Effect glue | Enabled effect list and the pseudo-plugin façade | Effect vtables |
| Visualization glue | Vis queue, FFT, built-in analyzers, enabled Vis list | Vis vtables, windows |
| General glue | Enabled General list and lifecycle | General vtables |
| Control socket | Client sessions, wire framing, deferred replies | Core façades, windows |
| Config | `Config cfg` and `~/.xmms/config` persistence with shared-setting merge/journal sync | All of the above; `settings_sync.c` peers via `config.sync` |
| Plugin host | Loading, classification, enable/disable, cleanup | Every vtable list |

The preferences and about windows are not in this process. `xmms-prefs` is a
Wayland-first control client: its default mode reads and mutates config and
plugin state over the control socket, and `--about` shows the About window.
The core validates and applies Preferences edits and persists accepted shared
settings through its ordered merge writer. Multiple player instances may
persist the shared file: each write re-reads the file, merges independent
changes against its loaded baseline, journals the accepted merged config
snapshot to `config.sync` (peers apply only `xmms` keys live), and resolves
same-setting conflicts without overwriting newer saved values, leaving only
opt-in debug diagnostics. Save and journal failures remain visible errors with
Retry. Plugin-private sections still use direct
`libxmms` config-file access; see
[external-control.md](architecture/external-control.md) and
[shared-settings.md](architecture/shared-settings.md).

Vis host plugins are out of process too. `xmms-vis` loads a vis host plugin
built against the thin client ABI, consumes the dedicated v2 vis frame stream
with v1 polling as the fallback, and draws frames in its own Wayland-first
window; see [vis-client-abi.md](architecture/vis-client-abi.md).

---

## 7. Threads and shared state

```mermaid
flowchart TB
    subgraph main["GTK main thread"]
        GTK["GTK event loop"]
        IDLE["idle_func (100 ms heartbeat; 4 Hz UI; 30 Hz gated vis)"]
        UIOPS["window, playlist, config operations"]
        APPLY["control owner dispatch (bounded)"]
        DRAIN["playlist_notify drain"]
    end
    subgraph reader["control socket reader"]
        PARSE["accept, parse CMD_*<br/>getters · vis frames · queue work"]
    end
    subgraph info["playlist get-info thread"]
        PROBE["input_get_song_info()"]
    end
    subgraph decode["input decode thread (per track)"]
        DEC["decode → add_vis_pcm → capture frame → write_audio"]
    end
    subgraph worker["output worker (per output core)"]
        PUMP["ring → write_chunk → device"]
    end
    subgraph persist["playlist persist worker"]
        SAVE["snapshot → format → rename"]
    end

    GTK --> IDLE
    UIOPS -->|"playlist dirty"| SAVE
    UIOPS -->|"load / viewport snapshot"| PROBE
    PARSE -->|"queue + wake main context"| APPLY
    PROBE -->|"notify event"| DRAIN
    DEC -->|"vis queue"| IDLE
    DEC -->|"ring buffer"| PUMP
```

| Thread | Created by | Work | May touch |
| --- | --- | --- | --- |
| **GTK main** | `main()` | GTK events, drawing, playlist model, config, applying control commands | Everything on the UI side |
| **Control socket reader** | `setup_ctrlsocket()` | Accept clients, parse frames, answer read-only getters and `CMD_VIS_FRAME`, schedule v2 `CMD_VIS_STREAM` frames, queue model/UI work and wake the main context | Socket buffers, the packet queue, vis stream slots, read-only core queries under their locks, the vis frame buffer and FFT state under their locks |
| **Playlist get-info** | `playlist_start_get_info_thread()` | Probe missing titles and lengths | Copies filenames under `PL_LOCK`, then probes without it |
| **Playlist persist** | `playlist_persist_start()` | Debounce dirty playlist changes and atomically write the default `xmms.m3u` snapshot | Copies entries under `PL_LOCK`, then formats and writes outside it |
| **Input decode** | Each Input plugin's `play_file()` | Decode, tap vis, capture the frame, wait for `buffer_free()`, call `write_audio()` | The plugin's own state, the vis queue and frame buffer, the output ring, metadata callbacks |
| **Output worker** | `output_core_start()` | Wait for ring work, device readiness or an explicit control wake; write buffered samples, advance by the bytes accepted, maintain timing | The ring and whatever device lock the adapter uses |
| **Plugin-owned** | Plugins themselves | HTTP buffering, IR/joystick polling, OpenGL drawing, pulling vis frames | Their own state, the public APIs, the vis frame buffer and FFT state under their locks |

### Thread interactions over time

The [architecture article](architecture/xmms-classic-architecture-v3.md) traces
these events in XMMS Classic:

| Event sequence | Where the work changes threads |
| --- | --- |
| [End of a track](architecture/xmms-classic-architecture-v3.md#how-gtk-detects-the-end-of-a-track) | The decoder sets an end-of-file flag. GTK polls `input_get_time()`, which reports finish once buffered output drains, and advances the playlist. |
| [Partial device write](architecture/xmms-classic-architecture-v3.md#how-the-decoder-and-output-worker-share-a-buffer) | The decoder fills the ring. The output worker writes from it and updates the read position. |
| [Remote Pause](architecture/xmms-classic-architecture-v3.md#command-order-and-acknowledgements) | The socket reader acknowledges `CMD_PAUSE` once queued. GTK runs `input_pause()` when it processes the queue. |
| [Missing title](architecture/xmms-classic-architecture-v3.md#filling-in-a-missing-title) | The get-info thread checks the entry after reading the file and posts a refresh for GTK. |
| [Visualization redraw](architecture/xmms-classic-architecture-v3.md#when-two-frames-arrive-between-redraws) | In `xmms-vis`, the worker replaces the pending frame. GTK takes the latest one. |

### Shared-state rules

| State | Guard | Rule |
| --- | --- | --- |
| Playlist structure | `playlist_mutex` (`PL_LOCK`, private to the model) | Never hold across file or network I/O; publish snapshots instead |
| Vis queue | `vis_mutex` | Producer is the decode thread; consumer is the gated 30 Hz visualizer timer |
| Vis frame buffer | `frame_lock` | Producer is the decode thread; consumers are the control socket thread and in-process vis draw threads |
| Vis FFT state | `fft_lock` | Serializes `vis_frame_compute()` callers |
| Enabled effect list | `emutex` | Effect enable/disable and `mod_samples`/`query_format` serialize here |
| Window title text | `title_mutex` | Guards `mainwin_title_text`; `mainwin_set_info_text()` sets it and the 10 Hz heartbeat installs it on the window only when queued |
| Model → view events | `playlist_notify` mutex + main-thread id | Queued events drain in a fixed order on the main thread |
| Control packet queue | Queue mutex and condition variable | The socket thread answers getters, queues model/UI work and wakes the main context; the owner detaches bounded batches and replies outside the queue lock |
| Default playlist saves | Persist mutex, condition variable and file lock | Dirty markers and metadata format updates schedule the background writer; snapshots copy entries under `PL_LOCK` and file I/O runs outside it |
| Output ring | Single-producer/single-consumer indices plus the core wake descriptor | No ring lock; an adapter adds a device lock where the device needs one and releases it while polling |

Keep these rules in mind: **GTK and playlist-window drawing on the main
thread only; audio threads never block on UI; slow I/O happens outside
`PL_LOCK`; and cross-thread UI updates go through an event queue.**

---

## 8. The audio path on one page

```mermaid
flowchart LR
    PL["Playlist entry"] -->|"playlist_play"| IN["input_play<br/>first is_our_file() wins"]
    IN -->|"play_file"| DEC["Input decode thread"]
    EQ["Equalizer"] -->|"input_set_eq_db"| DEC
    DEC -->|"add_vis_pcm<br/>written_time"| VQ["vis queue"]
    DEC -->|"write_audio"| W["Output adapter<br/>alsa / disk_writer"]
    W -->|"Output/core write"| FX["Effect chain<br/>query_format · mod_samples"]
    FX --> CV["convert"]
    CV --> RING["ring buffer + prebuffer"]
    RING -->|"worker write_chunk"| SV["soft volume (ALSA)"] --> DEV["ALSA device<br/>or WAV file"]
    VQ -->|"30 Hz vis timer<br/>(visible/consumed only)"| VIS["FFT · Vis plugins<br/>skin analyzer"]
```

Two details matter for readers of the code:

- **The equalizer is input-side.** The host prefers the optional
  `get_iplugin_eq_db_v1` extension declared in the installed `xmms/plugin.h`
  with native dB gains and a synchronized frequency snapshot, and falls back
  to `InputPlugin.set_eq` in legacy units. It does not go through the Effect
  chain, so only decoders that implement equalization filter audio.
- **Effects and conversion run on the producer side.** The adapter's
  `OutputCoreEffectOps.process` is called from `output_core_write()` on the
  decode thread, before samples enter the ring. The worker applies pending
  pause and flush state, ALSA software volume and moves ring chunks to the
  device; it waits for device readiness or an explicit core wake and reuses
  the adapter poll storage; it never runs plugins. Output plugins may expose
  the optional `get_oplugin_notify_v1` extension so `Output/core` wakes a
  blocked producer when ring space or control state changes; legacy plugins
  keep the timed condition-wait fallback. This is the contract
  established by
  [ADR-0004](adr/0004-output-core-owns-the-pipeline.md) and covered in depth in
  [processing-pipeline.md](architecture/processing-pipeline.md).

---

## 9. Lifecycle

### Startup

```mermaid
sequenceDiagram
    autonumber
    participant Main as main()
    participant Cfg as read_config
    participant Sock as control socket
    participant UI as mainwin_create
    participant PE as init_plugins
    participant W as playlist/EQ windows
    participant Loop as GTK main loop

    Main->>Cfg: read ~/.xmms/config
    Main->>Main: choose X11 backend, gtk_init_check
    Main->>Sock: claim $TMPDIR/xmms_user.N (skipped with -n)
    alt socket owned, or -n targets a session
        Main->>Main: forward CLI (session 0 unless -n), exit
    else new session
        Main->>Main: X11 session management, skin scale
        Main->>UI: create main window
        Main->>PE: scan plugin dirs, load with GModule, classify
        PE->>PE: restore enabled / disabled / current plugin from cfg
        PE->>PE: init output, then input plugins
        Main->>W: create playlist and equalizer windows
        Main->>Main: load skin, popups, volume
        Main->>Main: load ~/.xmms/xmms.m3u
        Main->>Main: start playlist persistence
        Main->>Sock: start_ctrlsocket() (release reader)
        Main->>W: show windows
        Main->>Main: add 100 ms playback heartbeat (4 Hz UI, 30 Hz gated vis)
        Main->>Main: start get-info thread
        Main->>Loop: run GMainLoop
    end
```

### Shutdown

`mainwin_quit_cb()` starts a main-loop shutdown state machine. It sets the
quitting flag, stops settings sync and new control work, notifies v2 clients
in band, hides the windows, removes the idle timeout, stops playback and
cancels queued control commands and window placement. It then submits the
final configuration save and begins shutdown for the configuration,
equalizer-preset, playlist and visualizer-host services without blocking the
GTK loop.

`shutdown_tick()` polls every 10 ms until those services report no pending
work. Configuration and preset writers finish their latest snapshot with
retries disabled in shutdown mode; a failed final attempt remains unresolved
with its error retained. Visualizer hosts receive SIGTERM with a bounded
250 ms escalation deadline, after which lingering children receive SIGKILL.
When pending work finishes, unresolved persistence errors open a window that
lists every failed save and offers Retry and Exit Anyway, with Exit Anyway as
the default; the last valid files remain in place. Retry re-arms
all three writers and returns to draining. Exit Anyway runs the final bounded
teardown synchronously: the visualizer host fallback reap, control-socket
thread join, get-info thread stop, playlist clear, plugin cleanups, config
cleanup and session-manager cleanup, then exits. Plugin `cleanup()` hooks
must therefore be safe when called from the main thread with no audio
running.

---

## 10. Plugin boundary

Every plugin exports a `get_*plugin_info` entry point; the loader picks the
list from it:

| Kind | Entry symbol | Vtable | On the PCM path? |
| --- | --- | --- | --- |
| Input | `get_iplugin_info` | `InputPlugin` | Yes, source |
| Output | `get_oplugin_info`, optional `get_oplugin_notify_v1` | `OutputPlugin` | Yes, sink |
| Effect | `get_eplugin_info` | `EffectPlugin` | Yes, transform |
| Visualization | `get_vplugin_info` | `VisPlugin` | Side channel |
| General | `get_gplugin_info` | `GeneralPlugin` | No |

CoverViewerXP (`General/libcoverviewerxp.so`) also exports five internal
placement helpers: `cvr_plugin_get_window`, `cvr_plugin_get_window_geometry`,
`cvr_plugin_get_drag_bar`, `cvr_plugin_apply_window_size`, and
`cvr_plugin_apply_window_geometry`. The core resolves them through the
plugin's module handle with `g_module_symbol` for the first-run Default layout,
one-time upgrade placement, runtime scale changes, and resize snapping. Its
version script (`General/general_plugin.map`) limits the export list to
`get_gplugin_info` and those five helpers, and `tests/test-abi-compat.sh`
checks that exact list. All other plugins export only their single
`get_*plugin_info` symbol.

Search order is user plugins (`~/.xmms/Plugins`, including legacy subdirs),
then the build tree when the install prefix is not populated, then the
installed `$libdir/xmms/{Input,Output,Effect,General,Visualization}`. The same
basename shadows earlier copies. Output and Input plugins are initialized at
startup; effects, Vis, and General plugins activate through persisted enable
lists. Discovery, enable/disable, and the full vtable contracts are in
[plugin-system.md](architecture/plugin-system.md).

Portable builds (`-Dportable=true` in Meson)
resolve plugins, data and translations relative to the running executable
using the configured `bindir` layout, skip build-tree and source-tree
fallbacks, and keep the explicit `XMMS_*_DIR`, user-directory and skin/font
overrides ahead of the relocatable defaults.

A plugin is built against the installed headers with `xmms-config` (and the
`xmms.m4` Autoconf macro). It receives core callbacks through fields the loader
fills in, so it does not link against the `xmms-classic` executable.

---

## 11. Files and state

| Path | Contents |
| --- | --- |
| `~/.xmms/config` | Key/value `ConfigFile` data: `cfg` fields, plugin enable lists and basenames, window state; instances merge accepted shared-setting writes against their loaded baseline |
| `~/.xmms/config.sync` | Full accepted merged configuration snapshot journaled after a successful config replacement; other instances watch it to apply `xmms` preference updates live and use all sections for merge acceptance checks |
| `~/.xmms/xmms.m3u` | Default playlist, loaded at startup, saved by the debounced background writer and flushed on exit |
| `~/.xmms/eq.preset`, `~/.xmms/eq.auto_preset` | User and automatic equalizer presets; `config` and these stores carry `db-v1` gain markers and one-time `.pre-db-v1.bak` backups after migration |
| `~/.xmms/Skins/` | User skins (directory or archive export) |
| `~/.xmms/Plugins/` | User plugin `.so` files; legacy subdirectories are still scanned |
| `~/.xmms/Covers/` | CoverViewerXP cover images; `XMMS_USER_DIR` overrides the location |
| `~/.xmms/Lyrics/` | CoverViewerXP `.lrc` lyrics; `XMMS_USER_DIR` overrides the location |
| `$TMPDIR/xmms_<user>.<n>` | Control socket for session `n` |
| `$libdir/xmms/` | Installed plugin directories; vis host plugins sit flat in `VisClient/` as `lib<name>_vis.so` |
| `$datadir/xmms/Skins` | System skins; `SKINSDIR` adds colon-separated search paths |
| `$datadir/xmms/<name>/` | Runtime assets for one vis host plugin; `XMMS_DATA_DIR/<name>` overrides, then checked-out `vis/plugins/<name>/assets/`, then this installed path |

Plugins persist their own settings in `~/.xmms/config` under private section
names using `libxmms/configfile.c`. Skins may also be loaded from `.wsz`, `.zip`,
`.tar`, `.tar.gz`, `.tgz`, or `.tar.bz2` archives; see
[skins.md](architecture/skins.md).

---

## 12. Build-time link map

```mermaid
flowchart LR
    subgraph built["Built artifacts"]
        BIN["xmms-classic"]
        LIB["libxmms.so"]
        PL["Input / Output / Effect / Vis / General .so"]
        OC["Output/core (static)"]
        DOCK["wmxmms"]
    end
    GTK["GTK4 + GLib"]
    X11["X11 + Xext"]
    Z["zlib"]
    CODEC["codec / device libraries<br/>ffmpeg · vorbis · mikmod · asound"]
    PTH["pthread"]

    BIN --> LIB
    BIN --> GTK
    BIN --> X11
    BIN --> Z
    BIN --> PTH
    LIB --> GTK
    DOCK --> LIB
    DOCK --> GTK
    DOCK --> X11
    PL -.->|"most plugins"| GTK
    PL -.-> PTH
    PL -.->|"some plugins"| CODEC
    PL -.->|"some plugins"| LIB
    PL -.->|"output plugins"| OC
```

`Output/core` is a private static helper: it is linked into each built-in
output adapter and never installed. `xmms-classic` and `libxmms` are built with
`-export-dynamic`, so plugins that link neither GTK nor `libxmms` can resolve
those symbols from the host process. Meson feature gates leave optional
plugins out of the build when their dependency is missing; ALSA is the only
device backend. The full Meson layout, test suite, packaging, and CI map
live in [build-and-test.md](architecture/build-and-test.md).

---

## 13. Where to go next

| If you want to… | Read |
| --- | --- |
| Trace a click to playback | [UI interaction](architecture/ui-interaction.md) |
| Work on skinned window sizing, double size, shapes, or docking | [Skinned windows](architecture/skinned-windows.md), [ADR-0008](adr/0008-baseline-relative-skin-scale.md) |
| Change decode, effects, buffering, or device output | [Processing pipeline](architecture/processing-pipeline.md), [ADR-0004](adr/0004-output-core-owns-the-pipeline.md) |
| Review the design for asynchronous playback and gapless transitions | [ADR-0022](adr/0022-asynchronous-playback-coordination.md) |
| Understand equalizer gain migration and its implementation record | [Equalizer migration](architecture/equalizer-migration.md), [ADR-0019](adr/0019-equalizer-gain-in-decibels.md) |
| Add or debug a plugin | [Plugin system](architecture/plugin-system.md) |
| Control the player from another process | [External control](architecture/external-control.md) |
| Understand preference conflicts and profile isolation | [Shared settings](architecture/shared-settings.md), [ADR-0020](adr/0020-shared-settings-and-profile-isolation.md) |
| Write or run a vis host plugin | [Vis client ABI](architecture/vis-client-abi.md), [ADR-0009](adr/0009-vis-host-plugin-layout.md) |
| Work on playlist metadata or streaming | [Playlist and streaming](architecture/playlist-and-streaming.md) |
| Change the build, tests, packaging, or CI | [Build and test](architecture/build-and-test.md) |
| Work on skin loading or draw a skin | [Skins](architecture/skins.md), [manual §2.3](manual.md#23-skin-installation) |
| Learn the vocabulary | [GLOSSARY.md](../GLOSSARY.md) |
| See why a decision was made | [`docs/adr/`](adr/) |
| Follow coding and test rules | [STANDARDS.md](STANDARDS.md), [CONTRIBUTING.md](../CONTRIBUTING.md) |
