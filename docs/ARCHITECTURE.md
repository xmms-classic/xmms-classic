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
| Network | Only Input plugins that implement streaming (mpg123, Vorbis); there is no HTTP stack in the core |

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
Plugins receive the session id (`xmms_session`) so in-process General and Vis
plugins can call the same remote API as external clients.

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
| `General/` | `build/<profile>/plugins/General/*.so` | Out-of-band integrations (`ir`, `joystick`, `song_change`, `coverviewerxp`) |
| `wmxmms/` | `wmxmms` executable | Window Maker dock client |
| `tests/` | test programs + scripts | `just test` / `meson test`, golden-image parity, guard tests |
| `packaging/`, `tools/` | Debian recipes, build/release helpers | Packaging, lint, release and site automation |
| `docs/` | documentation | This map, subsystem deep dives, ADRs, manual |

`xmms/` is internally split by responsibility. The important groups:

| Group | Modules |
| --- | --- |
| Main window | `mainwin_window.c`, `mainwin_view.c`, `mainwin_controls.c`, `mainwin_events.c`, `mainwin_menu*.c`, `mainwin_idle.c` |
| Playlist model | `playlist.c`, `playlist_playback.c`, `playlist_load.c`, `playlist_sort.c`, `playlist_info.c`, `playlist_api.c`, `playlist_notify.c`, `playback_notify.c` |
| Playlist window | `playlistwin.c`, `playlistwin_content.c`, `playlistwin_input.c`, `playlistwin_dialogs.c`, `playlistwin_menu.c`, `playlistwin_delete.c` |
| Equalizer | `equalizer.c`, `equalizer_window.c`, `equalizer_keys.c`, `eq_state.c`, `eq_presets*.c` |
| Skinned windows | `skinnedwin.c`, `skinnedwin_chrome.c`, `skinnedwin_layout.c`, `dock.c` |
| Widget kit | `widget.c`, `pbutton.c`, `tbutton.c`, `sbutton.c`, `hslider.c`, `textbox.c`, `svis.c`, `menurow.c`, `playstatus.c`, `number.c` |
| Skin pipeline | `skin.c`, `bmp.c`, `bitmapfont.c`, `defskin/` |
| Playback glue | `input.c`, `output.c`, `effect.c`, `visualization.c`, `vis_frame.c`, `general.c`, `outputplugin.c`, `pluginenum.c` |
| Control plane | `controlsocket.c`, `controlsocket_actions.c`, `control_server.c` (display-free command handler), `control_backend.c` (core adapter) |
| Configuration | `mainwin_config.c`, `util_config.c`, `main.h` (`Config cfg`) |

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
   layouts, not libmpg123, libvorbis, or libasound. All of those are resolved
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
        IDLE["idle_func<br/>10 ms timeout"]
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
| `playlist_notify.c` | View-update events and the main-thread handoff | Playlist model, windows |
| `playback_notify.c` | Playback metadata/position listeners and disconnect | Playlist model, local consumers |
| Input glue | Current input, seek/pause/stop, vis tap, metadata probes | Input vtables, output glue |
| Output glue | Current output plugin, output selection | Output vtables |
| Effect glue | Enabled effect list and the pseudo-plugin façade | Effect vtables |
| Visualization glue | Vis queue, FFT, built-in analyzers, enabled Vis list | Vis vtables, windows |
| General glue | Enabled General list and lifecycle | General vtables |
| Control socket | Client sessions, wire framing, deferred replies | Core façades, windows |
| Config | `Config cfg` and `~/.xmms/config` persistence | All of the above |
| Plugin host | Loading, classification, enable/disable, cleanup | Every vtable list |

The preferences and about windows are not in this process. `xmms-prefs` is a
Wayland-first control client: its default mode reads and mutates config and
plugin state over the control socket, and `--about` shows the About window.
The core stays the only writer of `~/.xmms/config`; see
[external-control.md](architecture/external-control.md).

Vis host plugins are out of process too. `xmms-vis` loads a vis host plugin
built against the thin client ABI, polls ready frames over the control
socket, and draws them in its own Wayland-first window; see
[vis-client-abi.md](architecture/vis-client-abi.md).

---

## 7. Threads and shared state

```mermaid
flowchart TB
    subgraph main["GTK main thread"]
        GTK["GTK event loop"]
        IDLE["idle_func (~10 ms)"]
        UIOPS["window, playlist, config operations"]
        APPLY["check_ctrlsocket()"]
        DRAIN["playlist_notify drain"]
    end
    subgraph reader["control socket reader"]
        PARSE["accept, parse CMD_*<br/>getters · playlist edits · vis frames"]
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

    GTK --> IDLE
    IDLE --> APPLY
    UIOPS -->|"load / viewport snapshot"| PROBE
    PARSE -->|"packet queue"| APPLY
    PROBE -->|"notify event"| DRAIN
    DEC -->|"vis queue"| IDLE
    DEC -->|"ring buffer"| PUMP
```

| Thread | Created by | Work | May touch |
| --- | --- | --- | --- |
| **GTK main** | `main()` | GTK events, drawing, playlist model, config, applying control commands | Everything on the UI side |
| **Control socket reader** | `setup_ctrlsocket()` | Accept clients, parse frames, answer read-only getters and `CMD_VIS_FRAME`, apply some playlist edits, queue the rest | Socket buffers, the packet queue, the playlist model under `PL_LOCK`, read-only core queries, the vis frame buffer and FFT state under their locks |
| **Playlist get-info** | `playlist_start_get_info_thread()` | Probe missing titles and lengths | Copies filenames under `PL_LOCK`, then probes without it |
| **Input decode** | Each Input plugin's `play_file()` | Decode, tap vis, capture the frame, wait for `buffer_free()`, call `write_audio()` | The plugin's own state, the vis queue and frame buffer, the output ring, metadata callbacks |
| **Output worker** | `output_core_start()` | Pop chunks, write to the device, maintain timing | The ring and whatever device lock the adapter uses |
| **Plugin-owned** | Plugins themselves | HTTP buffering, IR/joystick polling, OpenGL drawing, pulling vis frames | Their own state, the public APIs, the vis frame buffer and FFT state under their locks |

### Thread interactions over time

Four flows carry nearly all cross-thread traffic: steady-state playback, the
hand-off to the next track, a control command from another program, and
filling in a missing title.

**Steady state.** The decode thread produces samples, the output worker
consumes them, and the GTK thread observes and draws.

```mermaid
sequenceDiagram
    autonumber
    participant GTK as GTK main
    participant DEC as decode thread
    participant RING as output ring
    participant WORK as output worker
    participant DEV as device or WAV file
    participant VISQ as vis queue

    GTK->>DEC: input_play() → play_file(), the plugin starts the decode thread
    par producer
        loop until the file ends or playback stops
            DEC->>DEC: decode a chunk, run effects and conversion in output_core_write()
            DEC->>RING: write_audio()
            DEC->>VISQ: add_vis_pcm()
        end
    and consumer
        loop while the ring holds chunks
            WORK->>RING: output_core_pump_once() pops a chunk
            WORK->>DEV: adapter write_chunk()
        end
    and UI
        loop every ~10 ms in idle_func()
            GTK->>DEC: input_get_time()
            DEC-->>GTK: playback position
            GTK->>VISQ: drain samples for FFT and Vis plugins
            GTK->>GTK: check_ctrlsocket(), window redraws, pending title
        end
    end
```

Effects and conversion run on the decode thread inside `output_core_write()`.
The worker moves bytes to the device and never runs plugins
([ADR-0004](adr/0004-output-core-owns-the-pipeline.md)).

**End of track.** The decoder stops first, the ring drains, and the GTK thread
picks the next entry.

```mermaid
sequenceDiagram
    autonumber
    participant GTK as GTK main
    participant DEC as decode thread
    participant RING as output ring
    participant WORK as output worker
    participant DEV as device or WAV file
    participant PL as playlist model

    DEC->>DEC: reach the end of the file and stop writing
    WORK->>RING: output_core_pump_once() drains the remaining chunks
    WORK->>DEV: adapter write_chunk(), the last samples play
    GTK->>DEC: input_get_time()
    DEC-->>GTK: -1, the track is finished
    GTK->>PL: playlist_eof_reached()
    PL->>PL: under PL_LOCK, choose the next entry (queue, next, shuffle, repeat)
    PL->>DEC: playlist_play() → input_play(), a new decode thread starts
    Note over GTK,PL: the playlist model is edited on the GTK thread
```

**Control command.** The socket reader thread answers what it can and hands
the rest to the GTK thread. Replies leave through the outbox when the
connection accepts them.

```mermaid
sequenceDiagram
    autonumber
    participant C as client
    participant R as socket reader thread
    participant Q as packet queue
    participant GTK as GTK main
    participant O as outbox

    C->>R: connect and send a command
    alt read-only getter or CMD_VIS_FRAME
        R->>R: answer from core state or the vis frame buffer
        R->>O: queue the reply
    else playlist edit
        R->>R: apply it under PL_LOCK
        R->>O: queue the completion acknowledgement
    else everything else (windows, playback, config, plugins)
        R->>Q: enqueue the packet
        R->>O: queue the enqueue acknowledgement
        GTK->>Q: check_ctrlsocket() → ctrl_dispatch_drain()
        GTK->>GTK: apply the command on the GTK thread
        GTK->>O: queue the completion reply
    end
    O->>C: send as the connection accepts it
```

**Missing titles.** The get-info thread probes titles and lengths with no lock
held and posts refresh events to the GTK thread.

```mermaid
sequenceDiagram
    autonumber
    participant INFO as get-info thread
    participant PL as playlist model
    participant IP as Input plugin
    participant GTK as GTK main

    Note over INFO: waits for a pending scan, or rows visible in the playlist window
    loop one entry per pass
        INFO->>PL: under PL_LOCK, find an entry without a title
        INFO->>PL: copy the filename, release PL_LOCK
        INFO->>IP: input_get_song_info()
        INFO->>PL: under PL_LOCK, check the entry still exists
        alt still in the playlist
            INFO->>PL: store title and length
        else deleted while probing
            INFO->>INFO: drop the result
        end
        INFO->>GTK: playlist_notify_list(), plus playlist_notify_info_text() for the current track
    end
```

Shared-state rules:

| State | Guard | Rule |
| --- | --- | --- |
| Playlist structure | `playlist_mutex` (`PL_LOCK`, private to the model) | Never hold across file or network I/O; publish snapshots instead |
| Vis queue | `vis_mutex` | Producer is the decode thread, consumer is `idle_func` |
| Vis frame buffer | `frame_lock` | Producer is the decode thread; consumers are the control socket thread and in-process vis draw threads |
| Vis FFT state | `fft_lock` | Serializes `vis_frame_compute()` callers |
| Enabled effect list | `emutex` | Effect enable/disable and `mod_samples`/`query_format` serialize here |
| Window title text | `title_mutex` | Guards `mainwin_title_text`; `mainwin_set_info_text()` sets it and `idle_func` installs it on the window |
| Model → view events | `playlist_notify` mutex + main-thread id | Queued events drain in a fixed order on the main thread |
| Control packet queue | Socket mutexes and condition variables | The socket thread answers getters and applies playlist edits; other mutations wait for the main thread to apply them and reply |
| Output ring | Single-producer/single-consumer indices | No ring lock; an adapter adds a device lock where the device needs one |

Keep these rules in mind: **GTK and playlist-window drawing on the main
thread only; audio threads never block on UI; slow I/O happens outside
`PL_LOCK`; and cross-thread UI updates go through an event queue.**

---

## 8. The audio path on one page

```mermaid
flowchart LR
    PL["Playlist entry"] -->|"playlist_play"| IN["input_play<br/>first is_our_file() wins"]
    IN -->|"play_file"| DEC["Input decode thread"]
    EQ["Equalizer"] -->|"input_set_eq"| DEC
    DEC -->|"add_vis_pcm<br/>written_time"| VQ["vis queue"]
    DEC -->|"write_audio"| W["Output adapter<br/>alsa / disk_writer"]
    W -->|"Output/core write"| FX["Effect chain<br/>query_format · mod_samples"]
    FX --> CV["convert"]
    CV --> RING["ring buffer + prebuffer"]
    RING -->|"worker write_chunk"| SV["soft volume (ALSA)"] --> DEV["ALSA device<br/>or WAV file"]
    VQ -->|"idle_func"| VIS["FFT · Vis plugins<br/>skin analyzer"]
```

Two details matter for readers of the code:

- **The equalizer is input-side.** It goes through `InputPlugin.set_eq`, not
  through the Effect chain, so only decoders that implement it filter audio.
- **Effects and conversion run on the producer side.** The adapter's
  `OutputCoreEffectOps.process` is called from `output_core_write()` on the
  decode thread, before samples enter the ring. The worker applies pending
  pause and flush state, ALSA software volume and moves ring chunks to the
  device; it never runs plugins. This is the contract established by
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
        Main->>Sock: start_ctrlsocket() (release reader)
        Main->>W: show windows
        Main->>Main: add 10 ms idle timeout
        Main->>Main: start get-info thread
        Main->>Loop: run GMainLoop
    end
```

### Shutdown

`mainwin_quit_cb()` stops playback, hides the windows, removes the idle
timeout, saves `~/.xmms/config`, joins the control-socket and get-info
threads, clears the playlist, calls plugin cleanups while pumping the GTK
loop, and then exits. Plugin `cleanup()` hooks must therefore be safe when
called from the main thread with no audio running.

---

## 10. Plugin boundary

Every plugin exports a `get_*plugin_info` entry point; the loader picks the
list from it:

| Kind | Entry symbol | Vtable | On the PCM path? |
| --- | --- | --- | --- |
| Input | `get_iplugin_info` | `InputPlugin` | Yes, source |
| Output | `get_oplugin_info` | `OutputPlugin` | Yes, sink |
| Effect | `get_eplugin_info` | `EffectPlugin` | Yes, transform |
| Visualization | `get_vplugin_info` | `VisPlugin` | Side channel |
| General | `get_gplugin_info` | `GeneralPlugin` | No |

CoverViewerXP (`General/libcoverviewerxp.so`) also exports three internal
placement helpers: `cvr_plugin_get_window`, `cvr_plugin_apply_window_size`,
and `cvr_plugin_apply_window_geometry`. The core resolves them through the
plugin's module handle with `g_module_symbol` for the first-run Default layout
and one-time upgrade placement. Its version script (`General/general_plugin.map`)
limits the export list to `get_gplugin_info` and those three helpers, and
`tests/test-abi-compat.sh` checks that exact list. All other plugins export
only their single `get_*plugin_info` symbol.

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
| `~/.xmms/config` | Key/value `ConfigFile` data: `cfg` fields, plugin enable lists and basenames, window state |
| `~/.xmms/xmms.m3u` | Default playlist, loaded at startup and saved on exit |
| `~/.xmms/eq.preset`, `~/.xmms/eq.auto_preset` | User and automatic equalizer presets |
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
    CODEC["codec / device libraries<br/>mpg123 · vorbis · mikmod · asound"]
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
| Add or debug a plugin | [Plugin system](architecture/plugin-system.md) |
| Control the player from another process | [External control](architecture/external-control.md) |
| Write or run a vis host plugin | [Vis client ABI](architecture/vis-client-abi.md), [ADR-0009](adr/0009-vis-host-plugin-layout.md) |
| Work on playlist metadata or streaming | [Playlist and streaming](architecture/playlist-and-streaming.md) |
| Change the build, tests, packaging, or CI | [Build and test](architecture/build-and-test.md) |
| Work on skin loading or draw a skin | [Skins](architecture/skins.md), [manual §2.3](manual.md#23-skin-installation) |
| Learn the vocabulary | [GLOSSARY.md](../GLOSSARY.md) |
| See why a decision was made | [`docs/adr/`](adr/) |
| Follow coding and test rules | [STANDARDS.md](STANDARDS.md), [CONTRIBUTING.md](../CONTRIBUTING.md) |
