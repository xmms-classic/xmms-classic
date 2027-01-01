# Processing pipeline architecture

This document explains how audio moves through XMMS Classic: from a playlist
entry to PCM samples, through effects, out to the selected output backend,
and sideways into visualization.

Primary sources:

| Area | Files |
| --- | --- |
| Plugin vtables | [`xmms/plugin.h`](../../xmms/plugin.h) |
| Playback dispatch | [`xmms/playlist.c`](../../xmms/playlist.c), [`xmms/input.c`](../../xmms/input.c) |
| Effect chaining | [`xmms/effect.c`](../../xmms/effect.c) |
| Output pipeline | [`Output/core/output_core.c`](../../Output/core/output_core.c), `output_pump.c`, `output_convert.c` |
| Output / effects call site | e.g. [`Output/alsa/audio.c`](../../Output/alsa/audio.c) |
| Visualization | [`xmms/input.c`](../../xmms/input.c) (`input_add_vis_pcm`), [`xmms/visualization.c`](../../xmms/visualization.c) |
| UI timebase | [`xmms/mainwin_idle.c`](../../xmms/mainwin_idle.c) (`idle_func`) |

---

## 1. High-level pipeline

XMMS is not a single media graph library. It is a **pull/push hybrid** built
around five plugin kinds. Only three of those sit on the PCM path
(Input → Effect → Output). Visualization is a **side-channel** fed from the
decoder thread; General plugins sit outside the audio path entirely.

```mermaid
flowchart LR
    subgraph UI["Core / UI thread"]
        PL[Playlist]
        EQ[Equalizer settings]
        IDLE[idle_func timer]
    end

    subgraph Decode["Input plugin thread"]
        IP[Input plugin<br/>decode / demux]
        PCM["PCM block"]
    end

    subgraph Out["Output plugin + Output/core"]
        WR[write_audio]
        EP[Effect chain<br/>pseudo plugin]
        CVT[format / rate / ch<br/>conversion]
        RING[ring buffer +<br/>prebuffer]
        VOL[optional volume<br/>e.g. ALSA soft vol]
        HW["Audio device / disk file"]
    end

    subgraph Vis["Visualization side-channel"]
        VQ[time-stamped<br/>vis frame ring]
        VS[vis_send_data]
        VP[Vis plugins]
        IV[Built-in analyzer / scope]
    end

    PL -->|input_play filename| IP
    EQ -->|input_set_eq_db| IP
    IP --> PCM
    PCM -->|add_vis_pcm| VQ
    PCM -->|write_audio| WR
    WR --> EP --> CVT --> RING --> VOL --> HW
    IDLE -->|input_update_vis time| VQ
    VQ --> VS --> VP
    VS --> IV
```

### Roles on the path

| Stage | Who owns it | Responsibility |
| --- | --- | --- |
| Source selection | Playlist / UI | Choose filename, start/stop/seek |
| Decode | **Input** plugin | Open file/stream, decode to interleaved PCM, drive playback loop |
| EQ (optional) | Input plugin `get_iplugin_eq_db_v1` or legacy `set_eq` | Applied inside the decoder in native dB by FFmpeg; legacy callback receives converted units |
| Vis tap | Core (`input_add_vis_pcm`) | When a consumer exists, normalize PCM to `gint16[2][512]` and push by output timestamp; native S16 writes directly |
| Buffering | `Output/core` in the output plugin | Ring buffer, prebuffer, written/output accounting, worker thread |
| Effects | **Effect** plugins via pseudo-plugin, run by the output adapter | Producer-side `query_format` / `mod_samples` on the decode thread |
| Device write | **Output** adapter | Adapter-specific `write_chunk`; conversion sits in its effect stage, soft volume applies as the ring drains to the device |
| Vis render | Core + **Vis** plugins | FFT / mono-stereo prep, `render_pcm` / `render_freq` |

---

## 2. Playback start sequence

Starting a track is a thin orchestration layer. The heavy work happens inside
the input plugin’s own thread after `play_file` returns (or is kicked off).

```mermaid
sequenceDiagram
    autonumber
    participant UI as UI / playlist
    participant PL as playlist_play()
    participant IN as input_play()
    participant IP as InputPlugin
    participant OP as OutputPlugin
    participant VIS as Vis plugins

    UI->>PL: play / next / jump
    PL->>PL: stop previous input if playing
    PL->>PL: clear built-in vis buffers
    PL->>IN: input_play(filename)
    IN->>IN: require current OutputPlugin
    loop each enabled InputPlugin
        IN->>IP: is_our_file(filename)?
        alt claims file
            IN->>IP: ip->output = current OutputPlugin
            IN->>IP: play_file(filename)
            Note over IP: decoder thread starts
            IP->>OP: open_audio(fmt, rate, nch)
            IP->>OP: write_audio / buffer_free loop
            IP->>IN: add_vis_pcm(...)
        end
    end
    PL->>IP: input_set_eq_db(on, preamp_db, bands_db)
    Note over UI,VIS: heartbeat calls vis_playback_start;<br/>gated 30 Hz timer calls input_update_vis
```

Key points from the code:

1. **`playlist_play()`** stops any current input, clears vis widgets, resolves
   the current playlist entry, then calls `input_play(filename)`.
2. **`input_play()`** walks the input list (skipping disabled plugins) and
   picks the first plugin whose `is_our_file()` returns true.
3. Before `play_file`, the core **activates** the pending selected output and
   injects `ip->output = get_active_output_plugin()` so the decoder keeps
   talking to the active output through the `OutputPlugin` vtable.
4. After play starts successfully, the playlist applies the **equalizer** via
   `input_set_eq_db` → optional native extension or legacy
   `InputPlugin.set_eq`.
5. If no input plugin claims the file, XMMS still marks `playing = TRUE` so
   the idle loop will advance to the next playlist entry.

---

## 3. Steady-state PCM path (decode → device)

Once playing, the input plugin owns a decode loop. A representative path
(ffaudio for WAV/Vorbis/MPEG/AAC, and the mikmod/CD/tone Input plugins,
follow the same pattern):

```mermaid
flowchart TB
    subgraph InputThread["Input plugin decode thread"]
        D1[Decode next PCM frame/block]
        D2[Handle seek / EOS / format change]
        D3["add_vis_pcm(written_time, fmt, nch, len, ptr)"]
        D4{"buffer_free() >= needed?"}
        D5["write_audio(ptr, length)"]
        D6["wait for notification or legacy retry"]
        D1 --> D2 --> D3 --> D4
        D4 -->|yes| D5 --> D1
        D4 -->|no| D6 --> D4
    end

    subgraph Producer["Output adapter on the decode thread<br/>(output_core_write)"]
        P1["effects get_format<br/>→ pseudo query_format"]
        P2{"format / rate /<br/>channels changed?"}
        P3[reopen device]
        P4["effects process<br/>→ mod_samples chain"]
        P5[format / stereo / rate convert]
        P6["ring write (wr_index)"]
        P1 --> P2
        P2 -->|yes| P3 --> P4
        P2 -->|no| P4
        P4 --> P5 --> P6
    end

    subgraph Worker["Output/core worker thread"]
        W1[Dequeue chunk]
        W2[optional soft volume<br/>adapter-specific]
        W3["write_chunk → snd_pcm_writei<br/>or WAV file"]
        W1 --> W2 --> W3
    end

    D5 --> P1
    P6 --> W1
```

Effects and conversion run **before** the ring, on the decode thread, inside
`output_core_write()`. The worker thread applies pending pause/flush state and
adapter soft volume, then moves ring chunks to the device, so the input never
touches device APIs and the worker never runs plugins. The worker waits for
ring work, device readiness or an explicit core wake instead of a periodic
timeout; stop, pause, flush, reopen, format change and failure wake it
promptly. The ALSA adapter includes the core wake descriptor in its wait and
reuses its poll descriptor storage without per-wait allocation. If creating
the wake pipe fails, the core logs the failure and falls back to bounded timed
waits; ALSA then caps its device poll so stop and reopen still complete.

### Back-pressure contract

The input thread must not overrun the output buffer:

| Call | Meaning |
| --- | --- |
| `open_audio(fmt, rate, nch)` | Open/reconfigure device; output may downmix if h/w cannot match |
| `buffer_free()` | Bytes the input may still write |
| `write_audio(ptr, length)` | Run the effect stage, then push PCM into the ring (or write inline for a realtime adapter) |
| `written_time()` | Timestamp of data already handed to output (used for vis sync) |
| `output_time()` | Current audible position (used for UI time and seeking) |
| `flush(time)` | Drop buffered audio and reset internal clocks (seek) |
| `pause(paused)` | Pause/resume device |
| `close_audio()` | Tear down stream |

A common pattern is: **tap vis first** (using `written_time()`), then wait
until `buffer_free()` has space, then **`write_audio`**. That keeps the
visualization ring aligned with what the output has accepted, not with
wall-clock decode time.

Output plugins may export the optional `get_oplugin_notify_v1` symbol declared
with `XmmsOutputNotifyV1` in the installed `xmms/plugin.h` header. The
descriptor carries the plugin pointer and `register_wait`/`unregister_wait`
callbacks; the caller validates its magic, version, size and plugin pointer.
`Output/core` invokes the registered callback outside its state and pause
locks when ring space is released or pause, flush, format change, stop or
failure state changes. A callback may re-register or unregister itself;
unregistering waits for other in-flight callback invocations before returning
so callback context stays valid. Bundled ALSA and Disk Writer export the extension and
register the core notifier, so ffaudio waits on the callback condition plus
transport events instead of waking every 10 ms while the ring is full. Input
plugins look up the extension through the output plugin's module handle; a
legacy output plugin without it keeps the timed 10 ms condition wait fallback
and remains fully compatible. The installed `OutputPlugin` vtable layout is
unchanged.

---

## 4. Effect chain (the “pseudo” plugin)

Historically XMMS exposed a single effect plugin to output backends. Multiple
effects are supported by presenting a **pseudo EffectPlugin** that walks the
enabled list under a mutex.

```mermaid
flowchart TB
    OP["Output adapter write path<br/>(output_core_write)"]
    GCEP["get_current_effect_plugin()"]
    PSEUDO["pseudo_effect_plugin<br/>(xmms/effect.c)"]
    QF["query_format(fmt, rate, nch)"]
    MS["mod_samples(data, length, fmt, srate, nch)"]

    E1[Effect 1 e.g. echo]
    E2[Effect 2 e.g. stereo]
    E3[Effect N e.g. voice removal]

    OP --> GCEP --> PSEUDO
    PSEUDO --> QF
    PSEUDO --> MS
    QF --> E1 --> E2 --> E3
    MS --> E1
    E1 --> E2 --> E3
```

`query_format` and `mod_samples` are **two separate passes** over the same
enabled-list order, not one combined walk.

### Contract

From [`xmms/plugin.h`](../../xmms/plugin.h) and [`xmms/effect.c`](../../xmms/effect.c):

- **`query_format`** — each enabled effect may rewrite the negotiated
  `AFormat`, sample rate, and channel count. `Output/core` compares the result
  with the current effect format and calls the adapter's `reopen` op when it
  changed.
- **`mod_samples`** — transforms PCM in place (via `gpointer *data`) and
  returns the new length in bytes. Effects run in **enabled-list order**.
- **Both passes run on the decode thread** from `output_core_write()`, before
  the samples enter the ring. The worker thread never calls effect plugins.
- **`effects_enabled()`** always returns true; the pseudo plugin is always the
  “current” effect. Individual effects are toggled via
  `enable_effect_plugin()`.
- Output plugins still call the old single-plugin API:

  ```c
  ep = get_current_effect_plugin();
  if (effects_enabled() && ep && ep->mod_samples)
      length = ep->mod_samples(&data, length, fmt, rate, nch);
  ```

### ALSA write path (concrete)

Simplified from `Output/alsa/audio.c` (`alsa_effect_get_format`,
`alsa_effect_process`, `alsa_write_chunk`) and `Output/core/output_core.c`:

```mermaid
flowchart TD
    A["PCM block from decoder<br/>output->write_audio"] --> B["output_core_write"]
    B --> C{effects_enabled?}
    C -->|yes| D["alsa_effect_get_format<br/>→ ep->query_format"]
    D --> E{format/rate/ch changed?}
    E -->|yes| F["reopen ALSA PCM"]
    E -->|no| G["alsa_effect_process"]
    F --> G
    C -->|no| G
    G --> H[format convert]
    H --> I[stereo convert]
    I --> J[rate convert]
    J --> M[ring write]
    M --> N["worker: alsa_write_chunk"]
    N --> K{soft_volume?}
    K -->|yes| L[alsa_volume_adjust]
    K -->|no| O["snd_pcm_writei"]
    L --> O
```

Effects and device conversion run **on the producer side inside the output
adapter**, before the ring buffer, not inside the input decoder and not in the
worker. ALSA software volume is applied by the worker just before
`snd_pcm_writei`, so slider changes affect the next chunk written to the
device instead of audio already queued in the ring. Other outputs do not have
to convert or apply soft volume; Disk Writer converts to its WAV target format
through `output_core_convert()` and drains before finalising the header.

---

## 5. Visualization side-channel

Visualization does **not** read from the output device. The input plugin
pushes a copy of each PCM block into a fixed 2,048-slot timestamped ring
(`vis_frame.c`); the UI idle loop and control clients select the newest frame
timestamped at or before audible playback time.

```mermaid
sequenceDiagram
    participant IP as Input thread
    participant GATE as capture predicate
    participant RING as vis frame ring<br/>(frame_lock, RING_CAPACITY)
    participant IDLE as 30 Hz vis timer (UI)
    participant CORE as vis_send_data()
    participant VP as Enabled VisPlugins
    participant BUILTIN as Built-in vis widgets

    IP->>IP: decode PCM block
    IP->>GATE: input_add_vis_pcm(time=written_time, fmt, nch, len, ptr)
    alt no consumer
        GATE-->>IP: drop without copy or trace stages
    else consumer or active frame request
        GATE->>RING: native S16 interleaved or converted planar push
    end

    loop ~30 Hz while built-in/plugin consumer visible
        IDLE->>IP: input_get_time()
        IDLE->>RING: input_update_vis(time) selects newest due frame
        RING-->>IDLE: frame (or none)
        IDLE->>CORE: vis_send_data(pcm, nch, length)
        CORE->>CORE: shared mono/stereo PCM and FFT cache per serial
        CORE->>VP: render_pcm / render_freq as requested
        CORE->>BUILTIN: analyzer bars / scope / shaded VU
    end
```

Capture is gated on a consumer predicate covering the built-in visualizer
type and visibility, enabled `VisPlugin`s, and active `CMD_VIS_FRAME` polling
or `CMD_VIS_STREAM` clients. With no consumer, `input_add_vis_pcm()` returns
before conversion, zeroing and ring insertion, and the 30 Hz in-process timer
is detached. Control-socket frame and stream requests keep capture active
even when the built-in visualizer type is off; a failed request registers its
requested formats for a two-second TTL so the decoder resumes capture for the
next poll. Ring insertion is skipped rather than allocated per chunk.

Native `FMT_S16_NE` input is written directly from the interleaved decoder
buffer into the planar slot, zeroing only any tail beyond the block length.
Other formats use `convert_to_s16_ne()` into a planar buffer first. Selection
uses a binary search over a timestamp-sorted slot index maintained with
binary-search insertion on every push, including out-of-order timestamps, not
a full capacity scan per tick. Playback start, stop, seek and clear reset the
ring so stale frames cannot be selected; title revisions stay on the frame
metadata path.

### Data shapes

| Stage | Shape | Notes |
| --- | --- | --- |
| Input tap | raw `AFormat` buffer | Whatever the decoder produces |
| Ring slot | `gint16 pcm[2][512]` | Native-endian signed 16-bit, ≤512 samples/ch |
| Vis PCM | `gint16[2][512]` | Mono duplicated or true stereo |
| Vis frequency | `gint16[2][256]` | From core FFT (`xmms/fft.c`) |
| Built-in analyzer | `gint8[75]` (or 19 bars / 2 VU) | Log-scaled bins for skin widgets |

`VisPlugin` declares how many channels it wants:

- `num_pcm_chs_wanted` → `render_pcm`
- `num_freq_chs_wanted` → `render_freq`

The core computes mono/stereo variants **lazily once per frame serial** and
reuses them across plugins and control-frame requests.

Seeking (`input_seek`) **flushes** the ring so stale blocks do not flash
after a jump.

---

## 6. Equalizer placement

The graphic equalizer is **not** a generic Effect plugin. It is applied
through the input plugin interface:

```text
UI bands / preamp (dB)  →  input_set_eq_db()
    → get_iplugin_eq_db_v1 native dB setter
    → or legacy InputPlugin.set_eq(on, preamp, bands) converted to legacy units
```

Implications:

- Only inputs that implement native equalization or `set_eq` filter audio
  (`ffaudio`; the legacy mpg123 decoder is retired). Others bypass it and report
  EQ unavailable.
- EQ state is pushed when a track starts (`playlist_play`) and when the user
  moves sliders (`equalizerwin_set_band` / `equalizerwin_set_preamp` →
  `eq_state_emit` → `input_set_eq_db`). Stored gains are native decibels from
  −12 to +12 dB; legacy callbacks and control-socket commands convert units.
- Because EQ is decoder-side, it is **not** visible to the Effect chain and
  does not appear in the ALSA conversion path.

```mermaid
flowchart LR
    EQW[Equalizer window]
    CFG["cfg.equalizer_preamp / bands (dB)"]
    ISE[input_set_eq_db]
    EXT[get_iplugin_eq_db_v1]
    LEG[InputPlugin.set_eq legacy units]
    DEC[decoder / synthesis]

    EQW --> CFG --> ISE
    ISE --> EXT --> DEC
    ISE --> LEG --> DEC
```

---

## 7. Threading model

```mermaid
flowchart TB
    subgraph Main["Main / GTK thread"]
        GTK[GTK event loop]
        IDLE[idle_func]
        PLCTL[playlist / seek / stop / prefs]
        GTK --- IDLE
        GTK --- PLCTL
    end

    subgraph InT["Per-track input thread(s)"]
        DEC[decode + write_audio loop]
    end

    subgraph OutT["Output/core worker thread(s)"]
        RING[ring buffer consumer]
        FX[device write]
        RING --> FX
    end

    subgraph Shared["Shared state"]
        VQ["vis frame ring + frame_lock"]
        EL["effect enabled_list + emutex"]
        OPS[OutputPlugin / InputPlugin pointers]
        CFG2[cfg / playlist locks]
    end

    DEC -->|add_vis_pcm| VQ
    IDLE -->|input_update_vis| VQ
    DEC -->|mod_samples via output adapter| EL
    PLCTL --> OPS
    DEC --> OPS
```

| Thread | Typical work |
| --- | --- |
| GTK main | UI, preferences, playlist edits |
| Control-socket reader | Accept clients, answer read-only getters and vis frames, queue model/UI work, wake the main context |
| Playlist-persist worker | Debounce dirty playlist changes and write default playlist snapshots atomically |
| `idle_func` | 10 Hz heartbeat: poll `input_get_time()`, advance playlist on EOF, notify position; 4 Hz cached display refresh; 30 Hz vis timer while consumed |
| Input plugin | Blocking decode, effects/convert via the output adapter, `buffer_free` wait, `write_audio` |
| Output worker | Drain the ring buffer and write to ALSA/disk; apply pause/flush state and ALSA soft volume |

Cross-thread rules of thumb from the existing code:

- Vis frame ring access is guarded by `frame_lock`; capture consumer state is atomic and request TTLs use `request_lock`.
- Effect enable list access is guarded by `emutex`.
- Playlist structure uses its own lock (`PL_LOCK` in playlist code).
- Plugins must not do heavy UI work from audio threads; configure/about run
  on the UI side.

---

## 8. Control & lifecycle around the pipeline

```mermaid
stateDiagram-v2
    [*] --> Stopped
    Stopped --> Playing: playlist_play / input_play
    Playing --> Paused: input_pause
    Paused --> Playing: input_pause
    Playing --> Playing: input_seek (flush out + vis)
    Playing --> Stopped: input_stop / user stop
    Playing --> Stopped: get_time() == -1 → playlist_eof_reached
    Playing --> Failed: get_time() == -2 → output_failed
    Failed --> Stopped
    Stopped --> [*]
```

| User / system event | Pipeline reaction |
| --- | --- |
| Play | Resolve input, `open_audio`, start decode thread, `vis_playback_start` |
| Pause | `InputPlugin.pause` → usually `OutputPlugin.pause` |
| Seek | Clear vis ring; input seeks; output `flush(time)` |
| Stop | `InputPlugin.stop` → `close_audio`; clear vis; `vis_playback_stop` |
| EOF (`get_time() == -1`) | Playlist advances (next / repeat / stop) |
| Output failure (`-2`) | Report the active plugin failure without changing selection; offer retry |
| Change output plugin | Pending until next playback start; active controls keep the active vtable |
| Toggle effect | Append/remove from `enabled_list`; `init`/`cleanup` |

Volume is special-cased: if the **current input** implements
`get_volume`/`set_volume`, those win (e.g. some CD/audio paths); otherwise
volume goes to the **output** plugin.

---

## 9. End-to-end example: play an Ogg file via ALSA

```mermaid
flowchart TB
    A["User hits Play on track.ogg"] --> B["playlist_play()"]
    B --> C["input_play('track.ogg')"]
    C --> D["ffaudio is_our_file → yes"]
    D --> E["ffaudio play_file → decode worker"]
    E --> F["output->open_audio(FMT_S16_NE, rate, ch)"]
    F --> G["ALSA opens PCM device"]
    G --> H["decode loop"]
    H --> I["add_vis_pcm(written_time, ...)"]
    H --> J["wait buffer_free"]
    H --> K["output->write_audio(pcm, n)"]
    K --> L["output_core_write<br/>effects → convert"]
    L --> M["ring buffer"]
    M --> N["worker: alsa_write_chunk<br/>soft vol → write"]
    N --> O["snd_pcm_writei → speakers"]
    I --> Q["gated vis frame ring"]
    R["30 Hz vis timer / frame requests"] --> Q
    Q --> S["FFT + Vis plugins + skin analyzer"]
```

Shipped plugins that participate in this story:

| Kind | Examples |
| --- | --- |
| Input | `ffaudio`, `mikmod`, `cdaudio`, `tonegen` |
| Output | `alsa` (default on modern Linux), `disk_writer` |
| Effect | `echo_plugin`, `stereo_plugin`, `voice` |
| Visualization | `blur_scope`, `opengl_spectrum`, `sanalyzer` |

---

## 10. Design takeaways

1. **Inputs push; outputs buffer.** The decoder thread is the producer;
   `Output/core` absorbs burstiness with a ring buffer and back-pressure via
   `buffer_free()`.
2. **Effects are output-owned but producer-side.** The output adapter runs them
   from `output_core_write()` before the ring, and they may force a device
   reopen through `query_format`.
3. **Visualization is time-aligned, not device-tapped.** Using
   `written_time()` keeps scopes/analyzers roughly in sync with buffered
   audio rather than raw decode time.
4. **Vtables are C structs filled at module load.** The core never links
   directly against a codec or audio API; see
   [plugin-system.md](plugin-system.md).
5. **EQ is a special case** hanging off Input, not Effect — a historical
   WinAmp-era choice that still shapes where filtering can happen. Inputs
   without equalization bypass it and report unavailable EQ feedback.
6. **General plugins** (remote control helpers, tray icons, etc.) attach via
   the control socket / UI and never see PCM.

---

## Related reading

- [UI interaction](ui-interaction.md) — how windows and controls reach this pipeline
- [Plugin system](plugin-system.md) — discovery, symbols, enable lists
- [Playlist and streaming](playlist-and-streaming.md) — metadata thread and HTTP inside inputs
- [External control](external-control.md) — clients that start playback remotely
- User-facing plugin overview in [docs/manual.md](../manual.md#36-plugins)
- Public vtable definitions in [`xmms/plugin.h`](../../xmms/plugin.h)
