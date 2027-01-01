# Plugin system

XMMS Classic’s processing pipeline is entirely plugin-driven. This document
covers how plugins are discovered, classified, wired into the core, and
lifecycle-managed. For the PCM path itself, see
[processing-pipeline.md](processing-pipeline.md).

Primary sources:

| Area | Files |
| --- | --- |
| Vtable definitions | [`xmms/plugin.h`](../../xmms/plugin.h) |
| Discovery / load / unload | [`xmms/pluginenum.c`](../../xmms/pluginenum.c) |
| Per-type glue | [`xmms/input.c`](../../xmms/input.c), [`output.c`](../../xmms/output.c), [`effect.c`](../../xmms/effect.c), [`visualization.c`](../../xmms/visualization.c), [`general.c`](../../xmms/general.c) |
| ALSA path preference helpers | [`xmms/outputplugin.c`](../../xmms/outputplugin.c) |

---

## 1. Plugin kinds

```mermaid
flowchart TB
    CORE[XMMS core]
    CORE --> I[InputPlugin]
    CORE --> O[OutputPlugin]
    CORE --> E[EffectPlugin]
    CORE --> V[VisPlugin]
    CORE --> G[GeneralPlugin]

    I -->|produces PCM| O
    O -->|calls| E
    I -->|add_vis_pcm| V
    G -.->|session / UI only| CORE
```

| Kind | Entry symbol | Multiplicity in use | On PCM path? |
| --- | --- | --- | --- |
| **Input** | `get_iplugin_info` | One *current* while playing; many loaded | Yes — source |
| **Output** | `get_oplugin_info` | Exactly one *current* | Yes — sink |
| **Effect** | `get_eplugin_info` | Zero or more *enabled*, chained | Yes — transform |
| **Visualization** | `get_vplugin_info` | Zero or more *enabled* | Side-channel |
| **General** | `get_gplugin_info` | Zero or more *enabled* | No |

Each shared object exports one `get_*plugin_info` function as its loader entry
point. The core opens shared objects with GLib's GModule API
(`g_module_open` / `g_module_symbol`), which wraps `dlopen` / `dlsym` on
Linux. The entry function returns a pointer to a static vtable struct
(`InputPlugin`, `OutputPlugin`, …). The core fills bookkeeping fields
(`handle`, `filename`, and several callbacks) after load.

CoverViewerXP is the one exception to a single exported symbol. Its linker
version script (`General/general_plugin.map`) exports `get_gplugin_info` plus
five internal placement helpers: `cvr_plugin_get_window`,
`cvr_plugin_get_window_geometry`, `cvr_plugin_get_drag_bar`,
`cvr_plugin_apply_window_size`, and `cvr_plugin_apply_window_geometry`. The
core looks them up on the CVR module handle with `g_module_symbol` to position
and size the window during first-run, upgrade, runtime scale, and resize
layouts. The GeneralPlugin vtable layout does not change, and
`tests/test-abi-compat.sh` checks the exact exported symbol set.

---

## 2. Discovery and load order

```mermaid
flowchart TD
    A[init_plugins] --> B["~/.xmms/Plugins<br/>(and legacy subdirs)"]
    B --> C{installed PLUGIN_DIR exists?}
    C -->|no| D["build/&lt;profile&gt;/plugins/{Input,Output,...}<br/>(uninstalled / build tree)"]
    C -->|yes| E["PLUGIN_DIR/{Output,Input,Effect,General,Visualization}"]
    D --> E
    E --> F["scan_plugins: open each *.so with GModule"]
    F --> G["g_module_symbol get_*plugin_info"]
    G --> H[classify + prepend to type list]
    H --> I[sort lists by description]
    I --> J[restore enabled / current from config]
    J --> K[call init on outputs + inputs]
```

Search order favors **user plugins first**, then the build tree (only when
not installed), then the system plugin directory. Basename de-duplication
means a user-installed `libALSA.so` shadows the system one.

### Classification (`add_plugin`)

```mermaid
flowchart TD
    SO["*.so opened via GModule"] --> S1{get_iplugin_info?}
    S1 -->|yes| IP[InputPlugin list]
    S1 -->|no| S2{get_oplugin_info?}
    S2 -->|yes| OP[OutputPlugin list]
    S2 -->|no| S3{get_eplugin_info?}
    S3 -->|yes| EP[EffectPlugin list]
    S3 -->|no| S4{get_gplugin_info?}
    S4 -->|yes| GP[GeneralPlugin list]
    S4 -->|no| S5{get_vplugin_info?}
    S5 -->|yes| VP[VisPlugin list]
    S5 -->|no| X["g_module_close — not a plugin"]
```

After a successful Input load, the core **injects** helpers the plugin will
call back into:

| Field set by core | Implementation |
| --- | --- |
| `get_vis_type` | stub (`INPUT_VIS_OFF`) — obsolete API |
| `add_vis_pcm` | `input_add_vis_pcm` |
| `set_info` | `playlist_set_info` |
| `set_info_text` | `input_set_info_text` |
| `output` | set later, at `input_play` time |

First-party plugins capture the playback identity when playback starts
(`playlist_notify_playback_identity()`) and pass it with metadata and status
updates through `playlist_set_info_identity()` and
`playlist_notify_info_text_set_identity()`; the injected vtable stays the
compatibility path for third-party plugins.

Vis and General plugins also receive `xmms_session` (control socket id) and
Vis gets `disable_plugin`.

---

## 3. Vtable cheat sheet

### InputPlugin — decode & control

```text
is_our_file → play_file → (decode thread)
                ├─ output->open_audio / write_audio / buffer_free / …
                ├─ add_vis_pcm(...)
                ├─ set_info / set_info_text
                └─ stop / pause / seek / get_time / set_eq
```

| Method | Role |
| --- | --- |
| `is_our_file` | Probe; first match wins |
| `play_file` / `stop` / `pause` / `seek` | Transport |
| `get_time` | ms position, or `-1` EOF / `-2` output failure |
| `set_eq` | Optional decoder-side equalizer in legacy XMMS units |
| `get_song_info` / `file_info_box` / `scan_dir` | Metadata & browsing |
| `output` | Filled by core; decoder’s only link to the sink |

Input modules may additionally export the optional `get_iplugin_eq_db_v1`
symbol declared with `XmmsInputEqDbV1` in the installed `xmms/plugin.h`
header. It returns a descriptor for the module's `InputPlugin` with a native
decibel setter and a synchronized `get_band_hz` callback for ten band
frequencies. The host validates the descriptor's magic, version, size, plugin
pointer, setter and frequency snapshot before use, and otherwise falls back to
`InputPlugin.set_eq`. Bundled ffaudio exports the extension and keeps
`set_eq` for older hosts; the retired mpg123 plugin did the same; the
installed vtable layout is unchanged.

### OutputPlugin — buffer & device

| Method | Role |
| --- | --- |
| `open_audio` / `close_audio` | Stream lifetime |
| `write_audio` / `buffer_free` | Producer API used by inputs |
| `buffer_playing` / `output_time` / `written_time` | Timing |
| `flush` / `pause` | Seek & pause support |
| `get_volume` / `set_volume` | Hardware or software volume |

Output modules may additionally export the optional `get_oplugin_notify_v1`
symbol declared with `XmmsOutputNotifyV1` in the installed `xmms/plugin.h`
header. It returns a validated descriptor for the module's `OutputPlugin` with
`register_wait` and `unregister_wait` callbacks. The callback is invoked when
ring space becomes available and when pause, flush, format change, stop or
failure state changes; bundled ALSA and Disk Writer forward it to
`Output/core`, which invokes it without holding its locks. A callback may
re-register or unregister itself; unregistering waits for other in-flight
invocations before returning so callback context stays valid. Callers without
the extension, including older third-party output plugins, retain the
documented timed condition-wait fallback. The installed `OutputPlugin` vtable
layout is unchanged.

### EffectPlugin — PCM transform

| Method | Role |
| --- | --- |
| `mod_samples` | In-place process; may change length |
| `query_format` | May request different fmt/rate/channels |
| `init` / `cleanup` | Called when enabled/disabled |

### VisPlugin — render

| Method | Role |
| --- | --- |
| `num_pcm_chs_wanted` / `num_freq_chs_wanted` | Declares needs |
| `render_pcm` / `render_freq` | Fast per-block draw hooks |
| `playback_start` / `playback_stop` | Track boundaries |

### GeneralPlugin — everything else

General vtables expose `init`, `about`, `configure`, and `cleanup` hooks. Typical
uses: multimedia keys, tray integration, remote helpers. They talk to XMMS
through the control socket (`libxmms/xmmsctrl`) rather than PCM APIs. General
plugins other than CoverViewerXP export only `get_gplugin_info`; CoverViewerXP's
extra placement symbols are ordinary module exports, not vtable slots.

---

## 4. Runtime selection model

```mermaid
flowchart LR
    subgraph Loaded["All loaded plugins"]
        IL[input_list]
        OL[output_list]
        EL[effect_list]
        VL[vis_list]
        GL[general_list]
    end

    subgraph Active["Active subset"]
        CI[current_input_plugin<br/>while playing]
        CO[current_output_plugin<br/>exactly one]
        EE[enabled effect list<br/>ordered chain]
        EV[enabled vis list]
        EG[enabled general list]
        DI[disabled_iplugins]
    end

    IL --> CI
    IL --> DI
    OL --> CO
    EL --> EE
    VL --> EV
    GL --> EG
```

| Type | How “active” is chosen | Persisted as |
| --- | --- | --- |
| Output | User preference / first available; basename match on `cfg.outputplugin` | single module basename |
| Input | First `is_our_file` hit among non-disabled | disabled list (comma-separated basenames) |
| Effect | Explicit enable checkboxes | `cfg.enabled_eplugins` |
| Vis | Explicit enable checkboxes | `cfg.enabled_vplugins` |
| General | Explicit enable checkboxes | `cfg.enabled_gplugins` |

The persisted plugin names are module basenames, including the output
selection. Control clients address a plugin by that same stable basename
through the identity-bearing commands, so reordering enumeration or restarting
with a different load order does not retarget an operation. Duplicate,
ambiguous or absent basenames fail instead of falling back to another plugin,
including a configured output module that is no longer installed; legacy
numeric indices are resolved to the selected module's basename and then
checked the same way.

Effects and visualization are always mediated by **enabled lists**. The
effect side additionally exposes a compatibility facade:

```c
EffectPlugin *get_current_effect_plugin(void);  /* → pseudo chain */
int effects_enabled(void);                      /* → always TRUE */
```

Output plugins written for classic single-effect XMMS keep working; the
pseudo plugin fans calls out to every enabled effect in order.

---

## 5. Config ↔ plugin wiring at startup

```mermaid
sequenceDiagram
    participant MAIN as main()
    participant PE as init_plugins()
    participant CFG as ~/.xmms/config
    participant SO as shared objects

    MAIN->>CFG: read preferences
    MAIN->>PE: init_plugins()
    PE->>SO: scan + g_module_open + classify
    PE->>PE: sort lists by description
    PE->>CFG: enabled_e/v/gplugins → enable_*_from_stringified_list
    PE->>CFG: outputplugin basename → current_output_plugin
    PE->>SO: OutputPlugin.init() for each
    PE->>CFG: disabled_iplugins → disabled_iplugins GList
    PE->>SO: InputPlugin.init() for each
```

Bundled plugin settings that live in the shared profile submit only their
intended keys and removals with `xmms_cfg_apply_default_changes()` from
`libxmms/configfile.h`. The player core records the edit order, merges the
sparse change into the current file under its profile lock, and replaces the
file atomically while preserving unrelated settings and unknown sections;
isolated tests without the core receive the same sparse read-apply-atomic
behavior from libxmms. Do not call `xmms_cfg_write_default_file()` or rewrite
the shared config path with `xmms_cfg_write_file()` or direct file APIs from
bundled plugin code. Private plugin files and standalone third-party plugins
stay supported, and `tools/check-plugin-config-writes.py` enforces the rules
for the bundled plugin families without changing their public plugin ABI. See
[shared-settings.md](shared-settings.md#approved-plugin-writer-path).

Shutdown (`cleanup_plugins`) reverses this carefully: stop playback, cancel
plugin dialog work, call input/effect cleanups (pumping the GTK main loop
between plugins), disable general/vis plugins, then `g_module_close`
everything.

### Loading and unloading rules

- Loading, vtable lookup and `g_module_close` stay on the player main thread.
  The plugin vtable layouts and exported entry symbols do not change.
- A plugin's `cleanup()` runs before its module closes. Any worker or pending
  callback owned by that module must be cancelled and joined before
  `g_module_close`, so it cannot call code that has been unloaded.
- First-party plugin dialogs use the shared work limits in
  [`libxmms/work.c`](../../libxmms/work.c): at most two active probes and eight
  queued probes. Slow device enumeration and file probes run on those workers,
  emit opt-in trace spans for their work, and return results to the owning
  main context.
- Closing a dialog cancels its work and drops late results.
  `cleanup_plugins()` destroys tracked plugin dialogs and calls
  `xmms_work_shutdown_all()` before closing any module, rejecting callbacks
  after unload.
- Slow callback diagnostics are opt-in through `XMMS_TRACE=1`. The plugin
  configure and about wrappers and the control-server plugin commands record
  spans, including the shared stall classes (`warn`, `investigate`,
  `significant`, `severe`), so slow callbacks can be diagnosed without an
  enforced runtime budget. Tracing stays silent when off.

---

## 6. How a third-party plugin attaches to the pipeline

Minimal mental model for each kind:

```mermaid
flowchart TB
    subgraph NewInput["New Input plugin"]
        A1[export get_iplugin_info]
        A2[implement is_our_file + play_file]
        A3["in play_file thread:<br/>output->open_audio<br/>add_vis_pcm<br/>output->write_audio"]
        A1 --> A2 --> A3
    end

    subgraph NewOutput["New Output plugin"]
        B1[export get_oplugin_info]
        B2[implement open/write/buffer_free/times]
        B3["in write path:<br/>get_current_effect_plugin<br/>mod_samples then h/w write"]
        B4[optional get_oplugin_notify_v1]
        B1 --> B2 --> B3
        B1 -.-> B4
    end

    subgraph NewEffect["New Effect plugin"]
        C1[export get_eplugin_info]
        C2[implement mod_samples]
        C3[optional query_format]
        C1 --> C2 --> C3
    end

    subgraph NewVis["New Vis plugin"]
        D1[export get_vplugin_info]
        D2["set num_*_chs_wanted"]
        D3[implement render_pcm and/or render_freq]
        D1 --> D2 --> D3
    end
```

Install location (user override):

```text
~/.xmms/Plugins/<anything>.so
```

Or the matching system directory under `PLUGIN_DIR` after `meson install`.

---

## 7. Relationship to the processing pipeline

```mermaid
flowchart LR
    subgraph Discovery["pluginenum.c"]
        LOAD[load vtables]
    end

    subgraph Select["runtime selection"]
        IP[current Input]
        OP[current Output]
        EP[enabled Effects]
        VP[enabled Vis]
    end

    subgraph Path["processing pipeline"]
        DEC[decode]
        FX[effect chain]
        DEV[device]
        VIS[vis render]
    end

    LOAD --> Select
    IP --> DEC
    DEC --> OP
    OP --> FX --> DEV
    DEC --> VIS
    EP --> FX
    VP --> VIS
```

- **Discovery** is orthogonal to playback: all plugins are loaded at startup.
- **Selection** decides which vtables the pipeline will call.
- **Pipeline behavior** (buffering, effect order, vis timing) is documented in
  [processing-pipeline.md](processing-pipeline.md).

---

## Related reading

- [UI interaction](ui-interaction.md) — prefs, remote control, and how users enable plugins
- [Processing pipeline](processing-pipeline.md)
- [External control](external-control.md) — General plugins and libxmms clients
- [Build and test](build-and-test.md) — where `.so` files are built and tested
- [`xmms/plugin.h`](../../xmms/plugin.h) — authoritative struct layouts
- [User manual — Plugins](../manual.md#36-plugins)
