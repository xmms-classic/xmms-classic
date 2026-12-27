# From XMMS 1.2.11 to XMMS Classic: rebuilding the architecture without losing the player

XMMS Classic is a modernization of the original X Multimedia System, not a new player designed around a Winamp-like appearance. Its starting point is the actual XMMS 1.2.11 source code. The classic skins, transport controls, docked windows and C plugin interfaces are therefore more than visual references: they are constraints on the architecture itself.

The challenge is to retain the parts of that design that still work while removing the dependencies that make a modern desktop application unnecessarily fragile. A decoder should not need to know about the playlist window. An incomplete message from a remote controller should not hold up the player. Resizing an artwork panel should not repeatedly decode images. A new audio format should not require another copy of the playback lifecycle.

The resulting architecture is neither a monolithic rewrite nor a collection of independent services. It is an incremental transformation of the existing C application: one authoritative playback owner, a familiar plugin boundary, deliberately separated auxiliary processes, and increasingly explicit rules about which thread owns work and which state may cross a boundary.

Three principles recur throughout the transformation: share policy where implementations have drifted apart; keep slow or replaceable work out of the path of ordered user actions; and preserve the behavior at a boundary while replacing the implementation behind it. The most interesting changes are often revealed by failures: an equalizer slider that moves without changing the sound, a decoder that finishes without advancing to the next track, or a socket client that freezes a window in its own server process.

*Architecture snapshot: 27 December 2026, `main` at [`10a46375`](https://github.com/xmms-classic/xmms-classic/commit/10a46375fef16d0d1f2019819eb3fb97200c8cd0). The historical baseline is the archived XMMS 1.2.11 source distribution. This revision also incorporates a synchronized Beads/Dolt evidence supplement covering 434 regular issues and 480 comments, with the latest tracker update at 02:22:07 UTC on the same date. Git establishes what landed; Beads explains why, the acceptance criteria and what remains open. Measurements are reported evidence, not new benchmark runs.*

## 1. The architecture XMMS already had in 2007

XMMS 1.2.11 was already a modular, multithreaded application. It used GTK+ 1.2 and X11 for its windows, dynamically loaded shared libraries for media processing and extensions, and exposed a Unix-domain socket for external control. Its Window Maker dock application, `wmxmms`, was already a separate process. These were good foundations for a portable, extensible desktop music player.

The five plugin categories defined in `xmms/plugin.h` divided responsibilities as follows:

| Plugin | Responsibility |
| --- | --- |
| Input | Recognize a source, decode it to PCM, manage playback and seeking, provide metadata |
| Output | Accept PCM, deliver it to an audio device or file, expose timing and buffer state |
| Effect | Transform PCM and optionally change its format |
| Visualization | Render waveform or frequency data |
| General | Extend the player with functionality outside the audio data path |

Rather than make the main program depend on every decoder, XMMS loaded modules with `dlopen()` and resolved their entry points with `dlsym()`. The resulting function tables were ordinary C structures. The Input interface included an Output pointer, assigned by the player when it chose a decoder. This made the data path direct: the decoder could send PCM to the selected sink without routing the samples through GTK.

```mermaid
flowchart LR
    subgraph P["XMMS 1.2.11 process · GTK1 / X11"]
        direction TB
        UI["Player · playlist · EQ · Preferences"] --> PL["Playlist and playback coordination"]
        PL --> IN["Input plugin / decode thread"]
        IN --> OUT["Output plugin / device-specific buffering"]
        OUT --> FX["Effect callbacks"]
        IN -. timestamped PCM .-> V["Classic visualization"]
        V --> UI
        META["Get-info thread"] --> PL
        S["Socket reader"] --> Q["Command queue"] --> UI
    end
    C["wmxmms / external scripts"] -->|Unix socket| S
    OUT --> D["Audio device or file"]
```

*The arrows show ownership and important calls, not a complete call graph. Effects are invoked within the output path; the visualization tap is separate from the sink.*

### Where the boundaries became difficult to maintain

The original plugin architecture separated media formats from the executable, but it did not separate all concerns inside the executable. The playlist could directly update windows. A decoder's metadata callback could reach presentation code. Plugins could create dialogs using the same GTK generation as the player. The socket reader handled accepted connections sequentially, and the GTK thread drained pending commands.

For example, the original `playlist_set_info()` changed the current entry under the playlist mutex, then called `mainwin_set_song_info()`. It did not receive an identity identifying the playback operation that produced the metadata. The original `check_ctrlsocket()` iterated its command list under `packet_list_mutex`. And the original `ctrlsocket_func()` used `read_all()` to finish the header and payload of an accepted connection before progressing to another one.

Not every useful concurrency rule is new. The 1.2.11 implementation of `playlist_get_info_entry()` already copied the filename and released the playlist mutex before probing metadata, then reacquired it and checked that the entry was still present. Classic extends this existing principle rather than replacing a wholly synchronous predecessor.

The GTK migration also had a compatibility cost. An old binary plugin containing GTK1 dialogs could not simply be loaded unchanged into a GTK4 application. Retaining the classic C interface does not remove dependencies on toolkit symbols, library versions, data layouts or machine architecture. The aim is to preserve the extension model and compatible interfaces, not to promise that every binary built in 2007 will run today.

### Two baselines, two different questions

The historical comparison is with GTK+ 1.2 in XMMS 1.2.11. During development, however, the GTK4 port was compared against a frozen GTK2 reference build (`gtk2-reference`, revision `5f67e1a`). The team captured the three original skinned panels at three scales, both normal and shaded: 18 reference images. Both reference self-check and GTK4 comparison passed all 18. The obsolete GTK2 harness was later removed, but its reference images were retained byte-for-byte.

Pixel parity did not imply interaction parity. Right-click initially failed because the GTK4 gesture accepted only button 1; correcting that exposed menu actions with a doubled `mw.` prefix. The port also had to fix window positions saved while unmapped and incorrect initial toggle states. A closing report records 270 passing checks and one environment-limited smoke item on both builds; session restoration and the old video-mode path were not exercised at runtime on that host. These incidents explain why a successful port must test input, state and rendering separately.

**Beads:** `xmms-classic-eid`, `xmms-classic-pzb`, `xmms-classic-a66`, `xmms-classic-zig`, `xmms-classic-kcn`, `xmms-classic-gh9`.

**Original source:** `configure.in:77`; `xmms/plugin.h:35–154`; `xmms/pluginenum.c:222–255`; `xmms/playlist.c:552–631, 1834–1866`; `xmms/input.c:244–284`; `xmms/controlsocket.c:203–260, 474–633`. See also [the story of XMMS](https://xmms-classic.github.io/history.html).

## 2. The architectural transformation at a glance

XMMS Classic keeps the main process as the authoritative owner of the playlist, playback, plugin lifecycle and skinned windows. It does not introduce a separate audio daemon. The transformations instead concentrate on making that process less dependent on unrelated work, and moving selected user interfaces outside its address space.

| Area | XMMS 1.2.11 | XMMS Classic at the reviewed revision |
| --- | --- | --- |
| Desktop | GTK1 on X11 | GTK4; X11/XWayland skinned core and Wayland-first auxiliary clients |
| Playlist | Model, playback and window calls interleaved in large modules | Responsibility-specific model files, snapshots and main-thread notifications; remaining legacy seams documented |
| Output | Sink-specific processing, timing and buffering | Shared `Output/core` for ALSA and Disk Writer, device adapters |
| Input | Format-specific decoder implementations | Existing plugins retained; opt-in unified FFmpeg-based `ffaudio` with tested format policy |
| Remote control | Blocking sequential connection reads | Nonblocking request reactor, bounded reply outbox, tested legacy acknowledgement semantics |
| Preferences | In-process GTK window | Separate `xmms-prefs` program, asynchronous v1 requests, dirty-only edits |
| Visualizers | In-process callbacks | Classic callbacks retained; additional isolated `xmms-vis` hosts with a thin ABI |
| Rendering | GTK1/GDK drawing and bitmap skins | GTK4 drawing surfaces, integer skin scaling, cached assets and dirty-region rendering in CoverViewerXP |
| Search | Original Jump to File implementation | Cancellable background search and virtualized results in GTK4 |
| Build | Autotools, Make, Libtool | Meson, Ninja, Just workflows and automated package/test gates |

The last row matters as much as it might appear not to. A modular architecture is easier to maintain when it is possible to build and test a module independently, reproduce a regression without a physical sound card, and verify that a package contains the intended plugins and public headers.

### Current process boundaries

```mermaid
flowchart TB
    subgraph CORE["xmms-classic · X11 / XWayland"]
        direction TB
        UI["GTK4 skinned windows · menus · plugin dialogs"]
        CVR["CoverViewerXP · General plugin"]
        P["Playlist / playback / configuration"]
        N["Playlist and playback notifications"]
        S["Control reactor · dispatch · outbox"]
        IN["Input plugins"]
        OUT["Output plugins + shared Output/core"]
        V["Visualization frame preparation"]
        UI --> P
        P --> N --> UI
        P --> IN --> OUT
        IN --> V
        CVR -->|legacy remote calls| S
        S --> P
        S --> V
    end
    PREF["xmms-prefs · Preferences or About\nWayland-first"] <-->|Unix socket| S
    HOST["xmms-vis · one hosted visualization\nWayland-first"] <-->|frame requests| S
    EXT["wmxmms (X11) · CLI · external controllers"] <-->|libxmms remote API| S
    OUT --> DEVICE["Audio device / WAV file"]
```

`libxmms` supplies the shared remote API and utilities, not a second playback engine. The main player is still a stateful C application with shared structures and in-process plugins. The process split limits particular failure domains; it does not turn all plugins into sandboxed components.

### The module boundaries were discovered through refactoring

The first decomposition series started with 51 oversized files containing 49,902 lines on a file-length exception list. After nine changes the list held 35 files containing 27,929 lines. Those are measurements of the exception list, not a reduction of 21,973 lines in total application code: moving a responsibility into smaller files also removes lines from that count.

The 5,166-line `main.c` was split into window construction, event handling, controls, menus and volume handling. The widget implementation made its internal state private. Shared skinned-window code replaced combinations of role-specific flags; a declarative menu description began supplying actions, shortcuts and initial state instead of replaying callbacks to initialize check marks. Similar extractions separated preset storage, playlist presentation, output timing, the control wire codec and test support. The architectural gain was not smaller files alone, but the ability to change one responsibility without relying on the order of operations in another.

| Boundary | Main implementation areas | Contract |
| --- | --- | --- |
| Playlist model | `playlist*.c`, `playlist_internal.h` | Own lists, queue, entry identity and lock; export snapshots and mutations |
| Presentation | `mainwin_*`, `playlistwin_*`, `equalizer_*`, `skinnedwin*` | Draw and handle input; consume model APIs and notifications |
| Audio | `Input/`, `Output/core/`, `Output/` | Decode and deliver PCM; isolate sink-specific policy |
| Control | `libxmms/ctrlproto.c`, `control_*` | Separate framing, peer I/O, dispatch and reply ownership |
| Extensions | `pluginenum.c`, `plugin.h`, `libxmms/visclient.h` | Preserve classic extension interfaces; offer a separate hosted visualization ABI |

**Beads:** `xmms-classic-ug0`, `xmms-classic-6w9`, `xmms-classic-cca`, `xmms-classic-gp9`.

See [system architecture][arch], [plugin system][plugins] and [external control][external].

## 3. Following one track: separating the audio path from the interface

When a listener double-clicks a playlist row, the GTK thread coordinates a state transition. The playlist selects the entry and calls `input_play()`. The input glue finds an enabled plugin whose `is_our_file()` accepts the source, supplies the active Output interface and calls the plugin's `play_file()`.

The selected plugin supplies decoded PCM. A typical first-party decoder does this from a worker thread. The output receives samples, runs the appropriate effect and conversion stage, buffers them where appropriate and passes them to the device or file. The visualization tap takes timestamped PCM along the way; no skinned window has to paint before sound can reach the speakers.

```mermaid
flowchart LR
    A["GTK transport action"] --> B["Playlist / Input selection"] --> C["Decoder"]
    C --> E["Decoder EQ / gain where applicable"]
    E --> T["PCM + visualization tap"] --> F["Output effects / conversion"] --> R["Output ring / pump"] --> D["Device or file"]
    T -.-> V["Timestamped PCM / spectrum"]
    D -. playback position .-> V
    V -.-> U["Built-in or hosted visualization"]
```

The precise EQ and gain placement depends on the selected Input plugin; the unified ffaudio path explicitly performs the relevant processing before the visualization and output handoff. The Output contract remains responsible for Output-side effects.

### Why music can continue while controls freeze

The output worker can drain buffered PCM while GTK is busy. But the old coordination loop is not gone. In 1.2.11, `main.c` scheduled `idle_func()` every 10 milliseconds; Classic retains that periodic coordination in `mainwin_idle.c`. It checks input time, handles end-of-track and output failure, updates visualization and processes deferred control work.

A GLib timeout is an opportunity to run, not an interrupt or a real-time deadline. A long-running GTK callback can prevent the next timeout from executing. Thus a player can deliver the current track's audio normally but respond late to Pause or start the next track late. Separating PCM delivery is necessary, but not sufficient to guarantee responsive playback control.

The current architecture still relies on this GTK owner for certain transitions. Moving more playback coordination away from unrelated window work is a possible further improvement, not a completed headless-engine redesign.

### One equalizer state, regardless of who changes it

A remote `CMD_SET_EQ_BAND` once moved the on-screen slider without updating configuration or calling `input_set_eq()`. The knob looked correct while the listener heard the old response. The correction in [PR #41][pr41] placed clamping, snapping, state mutation, applying the change and redrawing behind a single state interface. The slider, preset loader and socket handler can now use the same commit path; `test-eq-state` exercises it. The decoder still owns the applicable DSP. Preset check marks likewise derive from the current quantized values rather than a second independently maintained active-preset variable.

This is a small but representative architectural transformation: one authoritative state change with several entry points, rather than several implementations that happen to update the same display.

**Beads:** `xmms-classic-gp9.4`, `xmms-classic-hij`, `xmms-classic-ji7`.

**Source:** original `xmms/main.c:3538–3705, 4313–4317`; Classic [main-loop implementation][idle], [playlist playback][playback], [processing pipeline][pipeline].

## 4. One output pipeline, multiple sinks

The original ALSA plugin had its own worker, buffering and device timing logic in `Output/alsa/audio.c`. Disk Writer separately handled effects, conversion, byte counting and synchronous file writes in `Output/disk_writer/disk_writer.c`. These two outputs represented different devices, but some of the work they performed was conceptually the same.

Classic moves the shared responsibilities into `Output/core`, linked into the built-in output plugins. This is not a new process and does not change the public Input-to-Output contract. It is a private reusable subsystem with explicit adapter interfaces.

```mermaid
flowchart TB
    INPUT["Input plugin: write_audio"] --> STAGE["Producer-side effect and conversion stage"]
    STAGE --> CORE["Output/core: ring · prebuffer · timing\npause · flush · drain · pump"]
    CORE --> OPS["OutputCoreOps: device operations"]
    OPS --> ALSA["ALSA adapter"] --> HW["Sound device"]
    OPS --> DISK["Disk Writer adapter"] --> WAV["WAV file"]
    TEST["Fake device / unit tests"] -. same pump_once .-> CORE
```

`OutputCoreOps` describes device operations such as writing a chunk, waiting for writable space, reopening a device and observing the amount of buffered data. `OutputCoreEffectOps` supplies the effect stage without introducing a dependency on the player plugin header. The shared core owns ring positions, pause and flush state, counters and the worker loop.

If a device accepts only part of a chunk, the shared pipeline advances the ring by exactly the accepted number of bytes. A failed device reopen or write follows the core's failure policy instead of leaving each adapter to invent its own. Disk Writer drains buffered data before finalizing the file; flushing after a seek is deliberately different from draining.

The most valuable testing boundary is `output_core_pump_once()`. The production worker uses this function, and a unit test can call it directly with a fake device and deterministic timing. Partial writes, back-pressure, output failure, pause and drain are therefore properties of the pipeline that can be tested without GTK or ALSA hardware.

This also shows the limit of the change: `Output/core` is a shared implementation for the built-in sinks, not a mandate that every third-party Output plugin must adopt it. Its ring still relies on a single-producer/single-consumer design. Device synchronization and soundness of cross-thread state remain important; avoiding an extra lock is not by itself a proof of race freedom.

### Finishing the audio is not the same as finishing playback

A common pipeline does not eliminate every device or decoder failure. The Beads history records three different failure modes that require different owners:

| Failure | Resolution and evidence |
| --- | --- |
| Partial device write | Advance by the accepted bytes; serialize device access in the adapter. [PR #38][pr38] covers the shared contract. |
| Device repeatedly returns zero bytes | Stop the pipeline and make drain report failure rather than wait forever. Both inline and threaded cases timed out before the fix and passed afterward. |
| Output clock catches up but `buffer_playing()` remains true | AAC and ffaudio use completion checks that account for the clock. [PR #241][pr241] and [PR #245][pr245] address related cases; a simulated stuck flag isolates the problem from hardware. |

An end-to-end fixture also verifies that the last PCM reaches the sink and that the playlist advances exactly once. Those checks distinguish sample delivery, device state and playlist transitions; a successful decode alone is insufficient. The legacy Solaris, BSD Sun, ESD and OSS sinks were removed during the modernization, leaving ALSA and Disk Writer as the built-in shared-pipeline adapters.

A separate improvement offers a precedent for the next responsiveness changes: Disk Writer used to query its own process through `xmms_remote_*` to choose a filename. [PR #45][pr45] replaced that round trip with local playlist access and a naming regression test. ALSA also gained configured mixer → `Master` → software-volume fallback, with failed probes remembered until configuration changes. Actual confined sound-card and mixer access still needs separate verification.

**Beads:** `xmms-classic-gp9.1`, `xmms-classic-gp9.10`, `xmms-classic-gp9.12`, `xmms-classic-tqz.29`, `xmms-classic-tqz.31`, `xmms-classic-tqz.32`, `xmms-classic-zvr`, `xmms-classic-6vc`.

**Source:** original `Output/alsa/audio.c:674–725, 865–903`; `Output/disk_writer/disk_writer.c:260–332`; [ADR 0004][adr4], [shared output implementation][output], [pump implementation][pump], [output regression tests][outputtest].

## 5. Consolidating audio decoding without discarding the plugin system

A different form of duplication exists at the beginning of the audio path. XMMS 1.2.11 shipped separate input implementations for MP3, Ogg Vorbis, WAV, CD audio, modules and tone generation. Each format-specific decoder could accumulate its own lifecycle, metadata, error-handling and streaming behavior. Adding a format then meant maintaining more than just another codec.

Classic's ffaudio migration introduces a common FFmpeg-based path, informed by the C implementation from Audacious Plugins 3.2.4. The imported upstream code and header remain separately identifiable for provenance; the project adapts the design to the XMMS Input interface and its own private FFmpeg helpers. It is not an Audacious player embedded inside XMMS.

### From separate codec projects to a common lifecycle

The initial plan was to add independent plugins for FLAC, Opus, WMA and Monkey's Audio, following the new AAC/ALAC plugin. The `xmms-classic-9bg` epic delivered useful foundations: an Input callback harness, optional FFmpeg dependency handling, bounded local probing, a decoder/seek helper and a shared File Info dialog. But the additional per-codec projects were superseded by the unified `xmms-classic-tqz` epic. Audacious Plugins 3.2.4 supplied a C reference implementation; its original core and header were preserved separately and its VFS adapter was deliberately excluded. The existing XMMS-specific helper and AAC worker pattern provided the actual integration seam.

This is a change in architectural direction, not a claim that the abandoned format tickets delivered their proposed decoders.

### The shared path and its limits

```mermaid
flowchart TB
    F["Local file or HTTP(S) URL"] --> P["ffaudio eligibility / format policy"]
    P --> IO["Local reader or cancellable network AVIO"]
    IO --> D["Private FFmpeg demux / decode / seek"]
    D --> DSP["Shared ReplayGain and applicable EQ"]
    DSP --> PCM["Native S16 mono/stereo PCM"] --> O["Existing XMMS Output interface"]
    F -. local-only metadata .-> M["Shared audio tags provider"]
    M --> INFO["File Info"]
    M --> ART["CoverViewerXP"]
```

The local-file format policy is intentionally narrower than everything FFmpeg can decode. At the reviewed revision it includes verified RIFF/WAVE variants, native FLAC, MP3, Ogg Vorbis, ADTS AAC, and AAC/ALAC in approved MP4-family containers. The currently documented decoder output is mono or stereo signed 16-bit PCM at the source sample rate. Ogg Opus, Ogg FLAC, multichannel files and arbitrary other FFmpeg formats are not automatically adopted.

The allowlist is backed by independent expected-format tables and generated fixtures. Tests cover combinations of container and codec rather than assuming that support for one implies support for every container carrying it. The suite checks decoded PCM against reference output, seeking, metadata, damaged or unusual files, channel limits and failure behavior. The MP3 EQ is compared with the legacy ten-band response. Separate tag-writing paths preserve existing user workflows without making the decoder responsible for every metadata edit.

As of this snapshot ffaudio remains opt-in; the older plugins have not all been retired. The first enabled claimant rule makes ownership significant not only for playback, but also for playlist metadata and File Info. An eventual default switch should follow compatibility, performance and workflow evidence. CD audio, module playback and tone generation are explicitly outside the general-decoder consolidation plan.

### One provider does not imply one playback policy

Playback eligibility, metadata extraction and artwork extraction have separate contracts. The private `libxmms-audio-tags.so` provider can inspect local Opus, WMA/ASF and APE files even though the corresponding ffaudio playback adoption remains open. It can extract embedded artwork from Ogg Opus and M4A without granting those formats automatic playback support. The default artwork input limits are 4 MiB and 4096 × 4096 pixels, with explicit image-header validation. These are not a bound on the entire decoded thumbnail cache. Existing native and external-image paths remain useful when the provider is unavailable.

Shared tag fields now include album artist, disc and composer. The independent MP3 ID3 and Vorbis comment writers preserve audio bytes and do not require routing a tag edit through the decoder. Shared ReplayGain behavior and MP3 equalizer response have regression fixtures, and new ffaudio preferences migrate legacy values without deleting old keys.

**Beads:** `xmms-classic-tqz.1`, `xmms-classic-tqz.12`, `xmms-classic-tqz.19`, `xmms-classic-tqz.20`, `xmms-classic-tqz.39`.

### Streaming is a cancellation problem as well as a codec problem

The legacy MP3 and Vorbis inputs included separate HTTP clients. Classic's ffaudio implementation adds a private HTTP/HTTPS transport behind custom FFmpeg AVIO callbacks. This decision followed a trial of FFmpeg's native protocol support: the project found that blocking DNS resolution could prevent bounded cancellation, and the default TLS behavior did not meet its requirements.

The replacement uses bounded nonblocking connection and read operations, explicit DNS handling, GIO/GnuTLS certificate and hostname validation, redirects, proxy support and configurable buffering. A playback worker opens network sources; stopping or unloading cancels its work and joins it before the module disappears. Local eligibility checks, metadata probes and artwork reads do not open a network connection.

The project's December 25 report records 39 passing loopback cases, including stalled DNS, headers and body reads, TLS rejection and cleanup. It does not prove interoperability with every public radio station. ICY metadata and automatic mid-stream reconnect are explicitly outside that transport decision; radio/Icecast/Shoutcast verification remains separate work.

### Why replacing the old decoders is still an open project

At extraction the decoder benchmark ticket `xmms-classic-tqz.15` was the only regular issue in progress across the exported database. [PR #232][pr232] recorded 96 legacy trials (16 warm-ups, 80 measured) at `4d2bfdd`; a comparable Vorbis baseline, compressed Snap footprint and explicit approval of performance budgets were outstanding. The open retirement tickets require more than a successful FFmpeg build:

| Candidate | What must be preserved before retirement |
| --- | --- |
| AAC (`tqz.24`) | ADTS, M4A, ALAC, File Info, benchmark and validation |
| WAV (`tqz.25`) | Extensible PCM, float, companded and 12-bit variants, malformed-header behavior |
| Vorbis (`tqz.26`) | ReplayGain, comment editing, booster settings, radio and staged package checks |
| mpg123 (`tqz.27`) | MPEG variants, EQ, ID3, VBR seeking, ICY and wider format review |

Further adoption of Ogg Opus, WMA/ASF and APE remains planned. Additional MPEG variants, AIFF, WavPack, Musepack, AC-3 and E-AC-3 are research and verification items, not advertised capabilities. Live radio still needs ICY title handling, bounded reconnect, pause, station switching and shutdown tests. The migration calls for reversible individual retirements, sanitizer and package verification, and a final combined check before requiring FFmpeg in standard builds. See [decoder benchmarks][bench] and the [migration plan][ffmigration].

**Source:** [ADR 0012][adr12], [ADR 0013][adr13], [ADR 0015][adr15], [migration and verified format limits][ffmigration], [production policy][ffpolicy], [PR #259][pr259], [PR #270][pr270].

## 6. GTK4, Wayland and the decision to keep skinned windows on X11

For an ordinary desktop application, moving to native Wayland might only involve updating the toolkit and removing direct X11 calls. XMMS is different. Its main window, equalizer and playlist can snap edge-to-edge, move as a group and retain the geometry dictated by a bitmap skin. CoverViewerXP extends the same arrangement with artwork and lyrics.

Standard Wayland top-level windows do not expose the unrestricted screen-coordinate placement model that the classic docking algorithm expects. The compositor owns their placement. Simply changing the display backend would therefore lose behavior the project explicitly wants to preserve.

XMMS Classic pins its skinned core to X11, including XWayland on a Wayland desktop. Preferences, About and hosted visualizations do not need that docking behavior. By giving these windows separate processes, Classic can choose a Wayland-first backend for them without changing the skinned player's backend.

This is an architectural decision, not a claim that Wayland is inherently slow. The separation makes it possible to isolate expensive rendering and auxiliary UI loops and retain classic docking at the same time. There are costs: extra processes, IPC, a more involved lifecycle, and compositor-controlled placement rather than a reliably centered transient Preferences window.

A concrete early porting failure made the backend boundary unavoidable: GTK selected Wayland before the legacy window-manager probe called X11 functions, causing a crash before a window appeared. The fix chose X11 before opening the display. Its regression test deliberately left `WAYLAND_DISPLAY` set, so the test would still reproduce an accidental backend selection. `wmxmms`, unlike the auxiliary GTK clients, remains an X11 dock application. The About interface uses `xmms-prefs` in its separate About mode.

**Beads:** `xmms-classic-vqj`, `xmms-classic-fuq.2`, `xmms-classic-xrd`, `xmms-classic-x9p`.

### Why not separate every window or plugin?

The traditional plugin ABI includes Configure and About callbacks. A conventional Input or General plugin is loaded inside the player and its dialog belongs to that address space. The Preferences client can request that the player open the dialog, but cannot invoke the callback from another process. Hosted visualization plugins instead use a distinct thin ABI and can open their own dialogs through the host.

CoverViewerXP remains an in-process General plugin because it participates in skin layout, coordinated movement and stacking. Moving it out simply to make the process diagram more uniform would make the docking contract harder to satisfy. This is an example of selecting process boundaries by responsibility rather than by window count.

### Keeping skin coordinates independent of the display

The GTK4 skin pipeline retains 1× skin-space geometry and paints onto Cairo surfaces. The main and equalizer normal surfaces are 275×116 skin pixels; the playlist has variable dimensions. Integer skin scale and monitor device scale are treated separately. Nearest-neighbor painting and inverse coordinate transforms preserve bitmap sharpness and correct hit regions. The playlist has a bitmap-font path of its own, so font scaling is not forced through the desktop theme.

The enlargement toggle is relative to the display-appropriate baseline, capped at 3×. This avoids interpreting a 2× HiDPI baseline as an explicit Double Size choice and shrinking the interface to 1× when enlargement is switched off.

The accepted [ADR 0016][adr16] extends the design further: preserve one layout across scales, distinguish exact edge contacts from near snapping, allow resize edges to align exactly, move attached neighbors without overlap and restore geometry across restarts. At this snapshot **that full behavior is specified, not implemented**. PR #298 is documentation-only, and implementation remains open under `xmms-classic-oz5`.

### Why an exact layout is harder than initial placement

A fresh profile can place the 275 × 116 player above the equalizer, a 275 × 232 cover panel beside them and a 550 × 232 playlist below. The core uses measured rectangles once windows map. The upgrade path places only a newly enabled cover panel and remembers that migration so it does not re-enable a plugin the user later disables.

But the ordinary cover grip starts at 230 skin units and increases height in steps of 29. It can reach 230 or 259, but skips the exact 232-unit height of the stacked player and equalizer. ADR 0016 specifies an edge-alignment override for the axis being dragged, without changing the other axis. It also specifies how the spanning playlist follows the taller column as the cover grows or shrinks, and how detached windows retain their independent positions. A five-pixel gap within a ten-pixel snap tolerance must remain a gap when changing scale. The acceptance tests call for 100 toggles and restart round trips. These are future requirements, not demonstrated behavior at `10a46375`.

The scale model must distinguish logical coordinates, device pixels and skin units: one recorded case requested 825 device pixels but GTK could express only 412 whole logical pixels at device scale two (824 device pixels). Geometry tests therefore need measured rectangles, not just requested sizes. Other fixes have addressed lost drag releases, focus and parent relationships, and keyboard shortcuts across panels. The reported Ubuntu compositor drag stall remains unconfirmed. The relative-enlargement decision is retained, but its original unchecked fresh-install default was superseded by a later change enabling enlargement by default.

**Beads:** `xmms-classic-1b8`, `xmms-classic-oz5.1.1`, `xmms-classic-oz5.1.3`, `xmms-classic-oz5.2.1`, `xmms-classic-oz5.2.2`, `xmms-classic-bjh`, `xmms-classic-7li`.

**Source:** original `xmms/dock.c`; [ADR 0006][adr6], [ADR 0008][adr8], [ADR 0010][adr10], [skinned windows][skins], [layout source][layout], [PR #298][pr298].

## 7. From a blocking socket to an isolated control path

The Unix socket is one of the most useful seams inherited from XMMS. External scripts and `wmxmms` could already control the running player without knowing how it rendered windows or decoded audio. Classic extended the same protocol to Preferences and hosted visualizations instead of introducing another local RPC system.

That decision exposed an old limitation under a new workload.

### Anatomy of a four-second freeze

In a December 26 reference experiment, a deliberately incomplete client connected and sent only the first byte of its request, then stopped sending for four seconds. The pre-refactoring socket reader waited for the remaining bytes before servicing other clients. CoverViewerXP was running inside the player but synchronously querying its own player through `xmms_remote_*` on the GTK thread. The reader's stall therefore propagated back into the core UI.

```mermaid
flowchart LR
    BAD["Incomplete client"] --> S["Blocking socket reader"]
    S --> WAIT["CoverViewerXP query waits"] --> UI["GTK cannot handle events"]
    DEC["Decoder"] --> BUF["Output buffer"] --> DEV["Discard sink continues"]
    HOST["Hosted visualizer"] --> S
```

The recorded player-tick gap was 3.894 seconds, the cover query took 3.878 seconds and a second client waited 4.001 seconds. The hosted visualizer missed three polls and exited. All 918 writes in that particular test met the discard sink's software timing budget. These were observations from a pre-fix build, not a benchmark of physical audio hardware.

The important lesson is not merely that a socket was slow. It is that an in-process component synchronously depended on its own process's control service, and a dependency in an apparently independent subsystem reached the only GTK thread. Process separation alone cannot repair such dependency cycles.

### What has landed

PR #287 introduced the nonblocking control reactor. Each accepted connection can accumulate a request independently. The implementation limits pending readers (64), caps request payloads at 1 MiB and gives an incomplete request a two-second deadline. A held client-registration connection is not treated as an ordinary unfinished request.

PR #291 added the reply outbox so GTK and command handlers do not synchronously write replies to a client that has stopped reading. It has bounded pending-byte budgets and write deadlines; the constants in `control_outbox.h` set 256 KiB per connection, 1 MiB total pending bytes and a two-second flush timeout. These are pending-output limits, not a claim that every legal protocol reply is capped at 256 KiB. Partial writes, expiry and connection ownership belong to the I/O layer.

PR #294 moved queue and acknowledgement policy into `control_dispatch.c` and tested the actual `controlsocket.c` wiring over real sockets. This preserves distinctions between an acknowledgement that work was queued, an acknowledgement that a playlist operation completed, an extended reply without an extra ACK, and a response that retains a registration connection. Treating every ACK as completion would quietly change the legacy protocol.

```mermaid
flowchart LR
    A["Client A · partial request"] --> REACTOR["poll-based reactor\nper-client framing + deadlines"]
    B["Client B · complete request"] --> REACTOR
    REACTOR --> DISPATCH["Command classification"]
    DISPATCH --> FAST["Eligible reader-side operations"]
    DISPATCH --> QUEUE["GTK-owned deferred commands"]
    FAST --> OUT["Bounded reply outbox"]
    QUEUE --> OUT
    OUT -->|nonblocking writes| B
```

### What is not yet solved

The current `ctrl_dispatch_drain()` still holds `packet_list_mutex` while executing queued handlers and can drain the whole list in one pass. Moving network writes away from GTK is significant, but a long handler or a large command burst can still monopolize that thread. Likewise, the current CoverViewerXP timer still performs synchronous remote queries. The reactor removes the original single incomplete-reader dependency, but the unnecessary local round trips remain; a comparable integrated post-change run is still outstanding.

A bounded dispatch design would detach a small batch under the lock, execute outside it, queue responses and return to the main context. It must preserve ordering, acknowledgement timing and wakeup correctness. A time budget between commands cannot preempt a plugin already executing. Main-loop fairness and reentrancy are design requirements rather than consequences of choosing a particular GLib API.

#### Why local calls must come first

The GTK4 port moved widget-touching playlist mutations (add, add URL, insert URL, delete and clear) onto the owner queue. A first-instance CLI invocation could send Clear to its own server before GTK started dispatching. Waiting for completion could deadlock; acknowledging immediately could let the next length query observe the old playlist. The port retained an early-dispatch exception to protect startup ordering.

The tracker therefore requires three changes before bounded owner dispatch (`xmms-classic-krf.4.3`): first-instance startup edits must run locally in order (`.3.1`), CoverViewerXP must consume local state rather than synchronously query its own server (`.3.3`), and Song Change must preserve each transition while remaining self-calls are audited (`.3.4`). Otherwise a handler can wait for the very owner executing it. This ordering is why the reactor and outbox can be delivered before the full dispatch redesign.

The longer-term protocol design on the existing architecture page proposes a capability-negotiated persistent v2 connection with explicit byte order, request IDs, bounded messages and revisioned state. Reconnection would distinguish a new core instance from the old one, reconcile snapshots and avoid blindly retrying non-idempotent operations such as Next. That is a proposal, not the current v1 wire format.

**Source:** [reference experiment][reference], [reactor][reactor], [reactor limits][reactorh], [outbox][outbox], [outbox limits][outboxh], [dispatch, lines 147–206][dispatch], [production socket][socket], [PR #287][pr287], [PR #291][pr291], [PR #294][pr294].

## 8. Giving the playlist one owner and the UI coherent state

The original `playlist.c` contained playlist operations, playback transitions, metadata reading and direct calls to the player and playlist windows. Classic separates these responsibilities into `playlist.c`, `playlist_playback.c`, `playlist_load.c`, `playlist_sort.c`, `playlist_info.c` and `playlist_api.c`. The model owns the list, shuffle list, queue, current entry and its lock. Views use copied row snapshots and publish viewport information rather than exposing their widgets to the get-info thread.

The view still calls the model directly for operations such as selecting or playing a track. In the reverse direction, `playlist_notify.c` and `playback_notify.c` mediate presentation updates and listener delivery on the main context. This is a narrower, more testable dependency than a general rule that every subsystem may call every window. The architecture docs acknowledge exceptions, including random-skin selection and opening the plugin's File Info dialog.

### A filename is not a playback identity

Consider three operations in quick succession:

```text
play A (identity 41) → play B (identity 42) → play A (identity 43)
```

A result containing the filename A could have come from either the first or third playback operation. If asynchronous work from the first operation completes late, comparing filenames alone cannot decide whether that result is current.

PRs #291 and #294 introduce explicit playback identity and state-token checks. First-party Input plugins capture `PlaybackIdentity {playback_id, epoch}` when playback starts and carry it into metadata and status callbacks. A distinct state token invalidates queued updates after relevant transitions such as a seek. The implementation checks identity and token coherently with playlist state before applying metadata. This also fixes a subtler issue: a persistent decoder worker must be allowed to deliver updates for a new track, and the first legitimate callback after a seek must not be rejected simply because the worker existed earlier.

Legacy Input vtables remain unchanged. A callback without a captured identity is validated against the identity current at call time; it cannot give the same retired-track protection as an explicitly identified first-party callback. That compatibility tradeoff is recorded in PR #294.

### Not all events have the same delivery rules

| Information | Appropriate rule |
| --- | --- |
| Transport actions | Ordered execution; do not combine two Next commands |
| Track transitions for side effects | Preserve transitions; a song-change hook cannot infer skipped events from the latest title |
| Display metadata or status | Replace obsolete pending state; validate identity/token |
| Playback position | Coalesce and rate-limit replaceable samples (current listeners: 10 Hz) |
| Visualization | Prefer the newest suitable frame over an accumulating backlog |

The present notification infrastructure implements important parts of this distinction. It should not be confused with a universal event bus: legacy General plugins and all control clients have not yet been migrated to a common event/subscription model.

### Three identities, three different lifetimes

| Identity | Purpose | Status |
| --- | --- | --- |
| Playlist entry ID | Resolve a row after sorting, editing or a refreshed search | Delivered |
| Playback ID/epoch and state token | Reject old-track and pre-seek queued updates, including repeated filenames | Delivered for explicitly identified callbacks |
| Core instance ID and state revision | Distinguish a replacement player on the same session socket and detect missed subscription changes | Proposed in `xmms-classic-krf.5.1` / `.5.4` |

These cannot substitute for one another. Replaying an entry creates a new playback identity; reconnecting to a new process may reuse a session number; seeking can invalidate pending state without creating a new playlist entry. The Beads review of `.3.5` explicitly qualified the legacy callback acceptance criterion because a reused worker and an obsolete worker cannot be distinguished reliably without a captured identity.

**Source:** [playlist architecture][playlistdocs], [playlist playback][playback], [notification implementation][notify], [listeners and identity][playnotify], [PR #291][pr291], [PR #294][pr294].

## 9. Preferences and CoverViewerXP: two different UI bottlenecks

### Preferences: remove waiting before reducing the work

In the original player Preferences was an in-process window. In Classic it is a client that loads plugin inventory and config over the existing protocol. The initial v1 design opened a fresh connection for each ordinary request. The previous architecture page documents a cold launch with 37 exchanges, including ping, registration, six plugin lists and 29 config reads, and a typical unchanged OK with 29 deferred setters/actions.

The December 26 menu-driven baseline measured a median 475.8 ms from the core interaction to usable controls and 485.3 ms to first completed paint. An unchanged OK waited a median 285.5 ms for its final apply reply; changed OK took 287.9 ms. Crucially, unchanged OK could send the redundant requests **without a settings-file write**. In these ten runs the changed-batch save itself took about 0.2 ms and Escape to exit took 2.9 ms. Graceful shutdown took a median 290.6 ms, including 290.2 ms of teardown. These separate observations show why request latency, disk work and shutdown must be measured independently. Launch stages overlap and include widget construction and process startup; they cannot all be attributed to IPC. The fast save on this host does not establish how a large playlist or slow filesystem behaves.

Two improvements are now merged. First, the client records a normalized baseline and only writes fields that have changed; an unchanged or reverted edit does not need to rewrite the settings. Plugin toggles remain immediate actions. Second, v1 registration, reads, polling, plugin operations and Apply/OK use asynchronous client requests, with deadlines and cancellation rather than waiting on the Preferences GTK thread. The code uses `GTask` workers and returns completion to the owning context.

These improvements address responsiveness and unnecessary writes without changing the public wire protocol. They do not establish the final cold-open or Apply latency. Tests distinguish unchanged OK, an edit reverted before Apply, Apply followed by OK and Cancel; failed reads must not become accidental edits. Two equalizer preset file settings still need a live core-owned representation so an unrelated save cannot undo a change (`xmms-classic-krf.2.2`). Grouped snapshots and transactional settings updates remain proposed. So does separating persistence from live acceptance: the current `save_config()` path still serializes the playlist, and the public design's intended single writer must account for remaining plugin-private file access.

The target architecture would validate a batch, update the live state, acknowledge acceptance and persist an immutable snapshot through an ordered writer. A successful live acceptance is not a durability guarantee. The design must report save failures, preserve the last valid config, handle conflicts and distinguish an accepted output selection from a safe transition to that output during playback.

### CoverViewerXP: avoid doing the same work every frame

The artwork and lyrics panel remains a classic in-process General plugin. It has already undergone a separate rendering optimization: thumbnail and icon caches, cached frame tiles, composed skin chrome, a persistent backing surface and dirty rectangles for title and lyric changes. The initial resize optimization coalesced grip motion through an idle callback, but that part was superseded by [PR #269][pr269] after GDK frame-timing warnings. At the reviewed revision, changed stepped sizes are applied synchronously during grip motion. Intermediate frames still reuse a bounded pre-reduced image; release applies the final size and restores full-quality scaling, and non-grip resizing uses a 120 ms settle timer. The correction also tested a release outside the window, ensuring that re-entering without a fresh press cannot continue resizing. See [current grip implementation][grip] and [settle path][settle].

PR #268 records the same 96-step headless resize sequence improving from a median of 1218.8 ms to 321.2 ms in its optimized harness, approximately a 3.8× speedup. That is a benchmark of the earlier coalesced implementation, not a measured speedup for the later synchronous grip implementation or a universal UI or playback speedup. The tracker records a subsequent benchmark build but no replacement paired medians. The retained caching and dirty-region changes are independently useful: title and lyric updates need not redraw unchanged cover artwork.

The source still shows `g_timeout_add(250, cvr_window_tick, st)` and remote calls for position, filename, title, playback time and other state in `cvr_dirty.c`. The next sensible step is to connect the panel to coherent local playback snapshots and notifications, then move cover discovery and decoding off GTK. The already-merged playback identity infrastructure provides a foundation for this, but the panel's migration is not complete.

A background cover result should be accepted only if the target panel still exists and the requested playback generation is current. Cancellation saves unnecessary work; an identity check prevents incorrect publication even if cancellation arrived too late. Worker teardown and callback disconnection must finish safely before unloading the plugin's shared object. Bound image size, cache capacity and worker concurrency rather than trading UI stalls for unbounded memory growth.

The panel's development also illustrates lifecycle ownership. Fresh-profile enablement superseded the original opt-in default. Closing the window now persistently disables the General plugin; fullscreen is session-only, and Escape first leaves fullscreen. Its own Settings dialog applies changes immediately, unlike staged ordinary Preferences fields. The four-item popover needed follow-up interaction and clipping fixes despite having a valid menu model. Proposed explicit LRCLIB lookup and Lyricsfile 1.0 YAML storage remain open; changing tracks must not initiate network lyrics retrieval. Existing local LRC editing remains part of the delivered functionality.

**Beads:** `xmms-classic-2nz`, `xmms-classic-1b8.2`, `xmms-classic-dny`, `xmms-classic-krf.3.3`, `xmms-classic-krf.10.1`, `xmms-classic-krf.10.2`, `xmms-classic-a4q`, `xmms-classic-9bg.7`.

**Source:** [Preferences measurements][prefmeasure], [async transport implementation][prefasync], [async window operations][prefwindow], [config persistence][config], [CoverViewerXP timer][cvrtick], [cover loading][cvrcovers], [PR #268][pr268], [PR #287][pr287], [PR #291][pr291].

## 10. Searching a 100,000-entry playlist without creating 100,000 widgets

A large playlist exposes costs that are almost invisible with a few albums. In the pre-fix reference experiment, Jump to File took 5.57 seconds to open with playback stopped and 7.24 seconds under combined playback and visualization load. The previous GTK4 implementation constructed individual result widgets on the main thread. Even a fast text search would not make that widget construction free.

The refactoring in PR #287 changes both computation and presentation. A single worker obtains a stable playlist snapshot, prepares and searches entries, sorts matches and discards superseded queries. The GTK4 interface uses a lazy `GtkListView` result model instead of eagerly building one widget per match. The UI submits a query and returns, allowing keyboard input to continue while search results are prepared.

```mermaid
flowchart LR
    K["User types"] --> Q["Latest query / generation"] --> W["One cancellable worker"]
    M["Playlist snapshot + stable entry IDs"] --> W
    W --> R["Prepared result model"] --> V["GtkListView · visible rows"]
    V --> A["Jump / Queue resolves ID to current position"]
```

A result's position in a sorted search list is not necessarily its current position in the underlying playlist. Stable entry IDs allow selection to survive refreshed results and let Jump or Queue resolve the current playlist position at activation. Playlist edits can refresh the result model without retaining stale row indices.

The post-change measurement on December 26 used a generated 100,000-entry playlist. Seven input callbacks had a maximum of 15 microseconds. The three-match query completed in 93.052 ms; refreshing to eight matches after playlist edits took 58.814 ms. These measurements demonstrate the new search behavior and separate the input callback from result completion. They do not establish a new dialog-opening time comparable to the old 7.24-second combined-load measurement; the test boundaries and workloads differ.

Other large-playlist operations still deserve the same scrutiny. Directory discovery, sorting, bulk imports and persistence can affect responsiveness even when search is asynchronous. The public design proposes preparing directory discoveries outside the owner loop and committing ordered batches instead of allowing nested event-loop iteration to invalidate insertion state. That is the open `xmms-classic-krf.9.2` design objective, including cancellation and concurrent search, playback completion and playlist edits during import.

**Source:** [reference workload][reference], [search preparation][jtfprepare], [search matching][jtfsearch], [lazy result model][jtfmodel], [post-change search measurement][jtfmeasure], [PR #287][pr287].

## 11. Visualizations should follow the sound, not hold it up

A visualization is a consumer of audio state, not a required part of audio delivery. The original XMMS `VisPlugin` interface already exposed time-related PCM delivery and callbacks for PCM and frequency data. It even cautioned plugin authors against time-consuming work in rendering callbacks.

Classic retains the in-process interface and adds `xmms-vis`, a separate generic visualization host. A new visualizer module exports `xmms_vis_client_info()` through the thin ABI in `libxmms/visclient.h`. The host owns the native window, frame clock and lifecycle of its module. The core owns enumeration, enabled state, spawning and teardown of hosted visualizers. Closing Preferences does not close the visualization host.

A polling worker requests a frame over the control socket and retains the latest reply in a one-slot mailbox. The GTK frame clock consumes the newest available reply. Rendering can use direct GL through the optional ABI extensions or a buffer presentation path; hidden or occluded windows need not keep performing visible rendering. A host can retry temporarily failed polls and exits if the core remains unreachable. A crash in a hosted GL visualizer is isolated from the main player process, although classic in-process visualizers still share that failure domain.

```mermaid
flowchart LR
    PCM["Decoder PCM"] --> FRAME["Core frame preparation"]
    CLOCK["Output position"] -. timing context .-> FRAME
    FRAME --> LEGACY["Classic analyzer / VisPlugin"]
    FRAME --> SOCK["CMD_VIS_FRAME"] --> POLL["Host polling worker"]
    POLL --> BOX["Latest-frame mailbox"] --> G["GTK frame clock"] --> GL["Direct GL or pixel presentation"]
```

The measurements reveal why frame delivery must be measured separately from rendering cost. In a software-GL baseline on December 26, Santa DJ's first direct GL callback took 639.577 ms. Later GL callbacks took a median 11.280 ms, yet the median interval between successive returns was 39.024 ms. The host replaced 123 pending replies before rendering consumed them. Offscreen EGL had a median observed pixel-change interval of 16.928 ms in its separate run. Neither run establishes physical screen refresh performance or a universal advantage for EGL over direct GL.

The existing architecture page proposes a stronger timing model: retain timestamped frames, select the newest frame not ahead of the output playback clock, invalidate stale data after seeking, reuse FFT results and provide a dedicated streaming path alongside legacy polling. Separately, use the display clock to advance animation. This addresses the fact that a decoder can produce samples ahead of the speakers, and the newest decoded frame is not necessarily the one currently audible. The complete timestamped-ring/streaming redesign is still a proposal; current v1 frame replies do not carry a frame identity sufficient to measure individual audio-to-pixel latency.

### Lifetime and rendering failures demonstrate the value of the boundary

The core's host manager distinguishes an ordinary host exit from a shutdown. During normal operation an exited visualizer is removed from the enabled set; on core shutdown hosts are reaped without clearing the persisted set. A failed restore is logged and skipped without losing the user's choice. Preferences observes that state rather than owning child processes (`xmms-classic-ji4`).

Classic Blur Scope once aborted the whole player on its second frame. The fixes flushed the Cairo surface before writing its pixels and guarded an out-of-bounds blur read. That is the failure domain a hosted visualizer avoids. The hosted Christmas scene instead supports direct GL, offscreen EGL and a CPU fallback when graphics or assets fail. A strict Snap incident showed why renderer selection is part of the process contract: a Cairo workaround for player menus reduced reported Santa DJ XDamage updates from 60 to 20 per second at a larger size; selecting GL only for the visualization process restored 60 in that setup ([PR #130][pr130]). This was a package-specific XDamage observation, not physical frame-presentation evidence.

The future visualization redesign includes asynchronous host teardown, sharing FFT conversions per selected frame, elapsed-time animation, caching settings outside paint, correctly handling late screen-inhibition replies and adapting optional effects to sustained render pressure. These workstreams can proceed independently of some transport changes, but the final release benchmark must cover them together. `xmms-classic-7n2` proposes a CPU-only JESS port through the same host ABI; it is not part of the delivered visualizer set at this revision.

**Beads:** `xmms-classic-ljm`, `xmms-classic-iyk`, `xmms-classic-5z0`, `xmms-classic-0fq`, `xmms-classic-3wh`, `xmms-classic-krf.11`, `xmms-classic-krf.12`.

**Source:** original `xmms/plugin.h:138–154`; [vis host ABI][visabi], [ADR 0007][adr7], [frame source][visframe], [visualizer measurement][vismeasure].

## 12. Modernizing the build and making architectural promises testable

XMMS 1.2.11 distributed Autoconf, Automake and Libtool inputs and generated files. Classic initially retained that build machinery while modernizing the code, then migrated incrementally to Meson and Ninja. On December 23, PR #243 completed the cutover after a dual-build validation period, removed obsolete Autotools machinery and switched the active development, packaging and CI paths to Meson.

The external SDK was deliberately preserved, including the `xmms-config` and `xmms.m4` compatibility helpers, pkg-config metadata, installed headers and `libxmms` ABI. These are useful examples of keeping a consumer-facing contract while replacing the machinery behind it.

### Compatibility is measured at the boundary

The migration changed classic plugin loading from the historical direct `dlopen()` description to GModule with eager, local binding. The tracker records 906 player exports matched across the loader migration, an unchanged prebuilt `libtonegen.so` fixture loaded in both builds, a new module resolving host symbols and a cleanup destructor called exactly once. A separate SDK comparison matched 143 `libxmms` exports, retained `libxmms.so.1` and compared ten headers. The counts are for the specific migration binaries, not a certification of arbitrary 2007 modules. These checks matter more than a claim that an implementation detail is unchanged.

Build profiles also isolate plugin categories (including `VisClient`), helper executables, runtime assets, temporary directories, settings and socket identities. Two development worktrees can run without accidentally using system plugin fixtures. This does not by itself solve concurrent edits by two installed players deliberately sharing a profile.

The [three-repetition parity comparison][parity] found Meson configure time at 0.16× the Autotools baseline, no-change builds at 0.20–0.23×, and clean builds at 0.83–0.94×. A shared-header rebuild, however, took 1.10–1.15× because test binaries participated in the graph. The migration also produced byte-identical repeated source archives during an offline release rehearsal. Thus the architecture improves build isolation, explicit dependencies and repeatability rather than promising every command is faster.

**Beads:** `xmms-classic-9bj.3.1`, `xmms-classic-9bj.3.2`, `xmms-classic-9bj.4.7`, `xmms-classic-9bj.4.8`, `xmms-classic-9bj.10.1`, `xmms-classic-9bj.10.2`, `xmms-classic-bli`.

The current tree provides focused C regression tests, GTK/X11 tests on private Xvfb displays, fixture-based audio verification, build and plugin inventory checks, lint/encoding guards, and packaging/release checks. The supported Linux packaging paths include DEB, AppImage and Snap. CI distinguishes minimal and FFmpeg-enabled builds; optional functionality must not silently expand the scope of a minimal build. The verification policy has also evolved: Clang remains a PR gate, with GCC scheduled nightly following PR #271.

Tests are most useful when they exercise the production path, not a separate approximation of it. PR #294 illustrates this by driving the real controlsocket dispatch wiring over sockets. The PR reports that deliberately removing the drain call causes the intended regression test to fail. Other tests can use the real output pump without a device, or compare the decoder against generated PCM fixtures without relying on personal media.

A test suite can establish ordering, ownership, cancellation and compatibility contracts. Performance measurements need an additional discipline: record the revision, workload, timing boundaries, environment and raw evidence. The project has introduced an opt-in JSONL tracer (`XMMS_TRACE`) for that purpose. With tracing disabled, it does not create a trace file. An interleaved ten-pair A/B study found median deltas of +0.33 ms for opening Preferences and +0.92 ms over twenty window toggles, within the variation of that experiment. This is evidence of low disabled overhead in those workloads, not a claim of literally zero runtime cost.

### Packaging is a runtime architecture test

A strict Snap required the core and its clients to agree on an abstract Unix socket. Binding alone was insufficient: confinement permitted `bind` but denied `listen` and `accept`. Adding the appropriate `network-bind` interface and checking the listening path fixed the live session; real socket tests cover filesystem and abstract addresses ([PR #92][pr92]). An AppImage sound failure was different: a host PipeWire defaults file overrode packaged Pulse configuration and selected an unavailable ALSA module. The regression verifies effective PCM and control defaults with and without a server ([PR #187][pr187]). Both incidents concern contracts between the program, its package and the host environment.

The build epic remains open after the completed Meson cutover. Flatpak, experimental Windows UCRT64 checks, portable host exports, linker and scheduling choices, signing and warning policies are evaluations, not claims of new supported platforms. A passing optional-feature build or successful rerun of an intermittent Xvfb test does not prove coverage of all required cases. The inventory and CI distinguish actual executed cases from intentional skips.

**Beads:** `xmms-classic-wxe`, `xmms-classic-t5h`, `xmms-classic-6ma`, `xmms-classic-9bj.12`, `xmms-classic-9bj.14`, `xmms-classic-dj1`, `xmms-classic-aec`.

**Source:** original `configure.in`, `Makefile.am`, `Makefile.in`; [Meson migration][buildmigration], [build/test architecture][buildtest], [testing guide][testing], [PR #243][pr243], [PR #271][pr271], [PR #279][pr279], [tracing overhead study][overhead].

## 13. What efficiency means for XMMS Classic

The point of these changes is not to maximize the number of threads or processes. Additional processes cost memory and startup time; locks and queues introduce synchronization overhead; asynchronous operations add cancellation and lifetime complexity. Efficiency comes from giving each kind of work a suitable owner, eliminating unnecessary work and limiting how much of the application can be held up by one operation.

The following measurements are useful because they establish separate costs rather than one meaningless overall speed score.

| Observation | Value | Interpretation |
| --- | --- | --- |
| Incomplete-client test, pre-fix player tick gap | 3.894 s | Demonstrated a dependency from control IPC to GTK |
| Pre-fix cold Preferences to usable controls (median, 10 runs) | 475.8 ms | Process launch, requests and UI construction combined |
| Pre-fix unchanged OK to final apply reply (median) | 285.5 ms | Redundant request exchanges, not necessarily disk writes; now avoided for unchanged edits |
| Pre-fix Jump to File, 100k entries, combined workload | 7.24 s | Demonstrated main-loop search/result construction bottleneck |
| Post-fix search callback max / three-match completion | 15 µs / 93.052 ms | Input submission and search completion measured separately |
| Cover resize harness, median before → after | 1218.8 → 321.2 ms | Earlier coalesced-resize revision, roughly 3.8× faster in that harness; not remeasured after PR #269 |
| Santa DJ software direct GL, first callback / later interval median | 639.577 / 39.024 ms | Startup and frame cadence remain distinct issues |

The pre-fix latency measurements come from instrumented Classic builds, **not** a benchmark of the original 2007 XMMS. The target-specific search test is not an apples-to-apples before/after dialog-opening comparison. The principal baseline runs used a Ryzen 5 3600, GTK 4.24.1, GLib 2.90.0 and isolated Xvfb displays; the large reference workload used a repeated synthetic WAV and a software discard sink. Some runs overlapped other workloads. Neither the traces nor the unit tests establish real-device underrun rates, physical display cadence or native Wayland performance.

Additional tracker evidence helps separate the costs: four of 401 player ticks in the desktop-input run exceeded 16 ms (maximum 17.648 ms), while all three requested 80-pixel drags completed. The software direct-GL run replaced 123 mailbox replies, versus seven in a separate EGL run; this counts producer/consumer imbalance, not physical dropped frames. The combined workload reported no late discard-sink writes, but a pilot was excluded after it stopped without sufficient diagnostics to distinguish input-injection failure from timeout. The manual hardware and live-radio validation tools do not remove the need to run them on real systems.

Trace thresholds in the responsiveness epic distinguish callback warnings over 8 ms, investigation over 16 ms, significant delays over 50 ms and severe delays over 100 ms. They are diagnostic thresholds, not universal UX guarantees. Event age, callback duration, redraw request, completed paint and physical presentation are different measurements: a short callback can follow a long queue wait.

### Targets and how to verify them

The existing public design proposes p95 below 50 ms for ordinary input feedback, p95 below 100 ms for usable Preferences and ordinary dialogs, and p99 below 200 ms for ordinary discrete actions. It asks for investigation of unexplained stalls over one second, at least 99% of intended frames on time for relevant continuous interactions, zero GUI-induced underruns under supported normal workloads, and below 1% of one CPU core across all XMMS processes when stopped and static (provisional idle target).

These are targets, not established guarantees. The reference idle CPU samples measured the stopped core alone, rather than every possible auxiliary process. Frame budgets depend on refresh rate: 16.67 ms at 60 Hz, 11.11 ms at 90 Hz, 8.33 ms at 120 Hz and 6.94 ms at 144 Hz.

To evaluate the transformation, repeat the same workloads before and after a change on pinned revisions. Test both isolated and combined playback, searching, artwork, dragging, Preferences and visualization. Use a deliberately slow sender and reader while issuing independent commands. Rapidly skip A → B → A and seek while metadata and artwork are pending. Check playback advance with windows hidden. On actual supported desktops, measure hardware audio underruns and compositor presentation separately from callback duration.

The repository includes reproducible harnesses:

```sh
just build
sh tools/measure-prefs.sh 10
python3 tools/measure-input.py
sh tools/measure-vis.sh
just test test-output-core test-playlist-model test-playlist-identity \
  test-ctrlsocket test-ctrlproto test-jtf-search test-jtf-search-ui
```

Consult the linked measurement reports for exact environment dependencies, isolated profiles, revision-specific options and the full combined-workload invocation. These commands are documented reproduction entry points, not a new run performed for this article.

## 14. The next architectural boundaries

The modernization is deliberately incremental. The current code, merged PRs and accepted design decisions establish a credible direction, but the distinction between foundation and finished subsystem matters.

| Workstream | State at the reviewed revision | Remaining direction |
| --- | --- | --- |
| Output architecture | Shared pipeline landed | Further device and concurrency validation |
| Unified Input | ffaudio opt-in path and HTTP(S) transport landed | Broader verified parity, radio workflows and staged legacy retirement |
| Auxiliary processes | Preferences/About and hosted visualizations landed | Reduce IPC cost and strengthen lifecycle/reconnection contracts |
| Control IPC | Reactor, outbox and ACK seam landed | Execute bounded batches outside queue lock; persistent v2 protocol is proposed |
| Playlist and playback | Notifications, identities and state tokens landed | Migrate more local consumers; further reduce GTK coupling |
| Preferences | Dirty-only edits and async v1 landed | Grouped reads, transactional edits and independent durable persistence proposed |
| CoverViewerXP | Cached rendering and resize optimization landed | Local notifications and background artwork work proposed |
| Jump to File | Worker search, lazy rows and stable entry IDs landed | Comparable combined-workload benchmarks; other bulk playlist paths |
| Visualization timing | Isolated host, polling worker and mailbox landed | Proposed output-clock-aligned frame ring, seek invalidation and streaming |
| Skinned geometry | GTK4 skin scaling/docking foundation landed | ADR 0016 exact-contact shared layout and resize snapping implementation open |

### The tracker establishes the actual scope

The responsiveness epic `xmms-classic-krf` contains 13 feature records and **49 implementation/measurement tasks**. At the synchronized extraction, **12 tasks were closed and 37 remained open**. The four baseline tasks are closed even though their parent feature record remains open. Two additional tasks for explicit decoder identity and production ACK coverage expanded the original 47-task design to 49. These are issue counts, not an estimate of percentage of engineering effort completed.

| Landed batch | Closed tasks | Architectural result |
| --- | --- | --- |
| [PR #279][pr279] (`10c9aa6`) | `.1.1`–`.1.4` | Trace Preferences, input and visualizers; combined reference run and disabled-overhead evidence |
| [PR #287][pr287] (`98a4517`) | `.2.1`, `.4.1`, `.9.1` | Dirty-only settings, independent request readers and virtualized worker search |
| [PR #291][pr291] (`1a776fe`) | `.2.3`, `.3.2`, `.4.2` | Async v1 Preferences, playback invalidation and bounded reply I/O |
| [PR #294][pr294] (`dc2be4d`) | `.3.5`, `.4.4` | Captured decoder identities and production socket ACK coverage |

All shortened IDs in this table and the roadmap below are relative to `xmms-classic-krf`.

### A dependency-driven roadmap

The next stage is not a set of interchangeable optimizations. Some changes establish preconditions that make others safe. The diagram below shows selected recorded dependencies and their convergence on integrated verification; the arrows into integrated verification summarize workstreams rather than asserting direct Dolt edges. It is not the complete Dolt graph or a claim of implementation.

```mermaid
flowchart TD
    BASE["Delivered: reactor, outbox, playback identity, traces"]
    START["Local startup edits .3.1"] --> DRAIN["Bounded owner dispatch .4.3"]
    COVER["Local cover updates .3.3"] --> DRAIN
    SONG["Ordered Song Change .3.4"] --> DRAIN
    BASE --> DRAIN
    BASE --> V2["v2 negotiation .5.1"]
    DRAIN --> MUX["Concurrent ordered requests .5.2"]
    V2 --> MUX
    SNAP["Grouped settings reads .6.1"] --> APPLY["Validated change set .6.3"]
    SAVE["Ordered durable writer .7.2"] --> APPLY
    BASE --> RING["Clock-aligned ring .11.1"]
    FFT["Shared frame conversions .11.2"] --> STREAM["Independent frame delivery .11.4"]
    SUB["Revision recovery .5.4"] --> STREAM
    DRAIN --> RELEASE["Integrated release comparison .13.2"]
    APPLY --> RELEASE
    STREAM --> RELEASE
```

First remove self-IPC cycles, then execute owner commands outside the queue lock. Protocol negotiation can begin using the delivered outbox, but multiplexed requests also need the owner-dispatch work to preserve dependency ordering. A lost response to Next is not proof that Next failed; a client must reconcile before repeating a non-idempotent action.

Configuration follows a second chain: a grouped read gives an editing baseline, and an ordered writer provides a durability path. Validating a change set can then merge unrelated edits, reject conflicts and acknowledge acceptance independently of the physical save. Failures remain visible even if the initiating Preferences window closes. Safe shutdown must account for those saves, dialog jobs, client presentation/lifetime and asynchronous child reaping.

Visualization follows a third chain. The captured playback identity gives the timestamped ring a basis for invalidation. A dedicated frame stream also needs shared frame conversions and recovery from missed revisions. Santa DJ animation based on elapsed time can advance without waiting for that stream, using its already measured baseline. The final comparison (`.13.2`) has 12 direct prerequisites in the tracker; an isolated benchmark cannot replace it.

### Remaining work grouped by outcome

| Outcome | Open tasks | Ticket suffixes | What the user should experience |
| --- | ---: | --- | --- |
| Preferences edit correctness | 1 | `.2.2` | Preset keys survive unrelated saves and restart |
| Local playback actions | 3 | `.3.1`, `.3.3`, `.3.4` | Ordered startup, coherent artwork, every Song Change action |
| Owner dispatch | 1 | `.4.3` | Command floods do not monopolize GTK |
| Control protocol and clients | 6 | `.5.1`–`.5.6` | Negotiation, request IDs, stable plugins, revision recovery and responsive dock client |
| Preferences exchanges | 4 | `.6.1`–`.6.4` | Batched reads, notification refresh, validated edits and lost-reply recovery |
| Saving and exit | 4 | `.7.1`–`.7.4` | Independent playlist saves, durable ordered writes, visible failures and bounded shutdown |
| Multiple players and outputs | 3 | `.8.1`–`.8.3` | Independent session playlists, stable active sink and conflict-safe settings |
| Desktop interactions | 4 | `.9.2`–`.9.5` | Cancellable bulk imports, bounded plugin probes, hidden-window playback and less polling |
| Artwork work | 2 | `.10.1`–`.10.2` | Background preparation, obsolete-result rejection and bounded thumbnails |
| Visualization delivery | 4 | `.11.1`–`.11.4` | Clock-aligned frames, shared calculations, host teardown and independent streaming |
| Santa DJ | 3 | `.12.1`–`.12.3` | Elapsed-time animation, nonblocking settings/inhibition, adaptive quality |
| Verification | 2 | `.13.1`–`.13.2` | Deterministic contract checks and comparable combined release measurements |
| **Total** | **37** | | Measurement-baseline feature has no open child tasks |

The full acceptance-condition table is retained in the [Beads evidence supplement][beads-evidence]. Other epics, including decoder retirement and ADR 0016 window geometry, are distinct from these 37 tasks. The responsiveness epic explicitly preserves the process split, classic plugin ABI, v1 clients, skin behavior and both Linux socket modes; it excludes a frontend rewrite and decoder retirement.

An additional open research epic (`xmms-classic-9oa`) compares Audacious 4.6.2 desktop and playback architecture, including a possible single native Wayland surface, background metadata and gain/EQ placement. These are research questions, not adopted decisions. The ffaudio import discussed earlier is from Audacious Plugins **3.2.4**, a separate historical source.

## Conclusion

The most useful part of the original XMMS architecture was its direct, comprehensible division of work: a playlist chooses a source, an Input plugin decodes it, an Output plugin delivers PCM, and independent extensions provide effects, visualization and control. That remains the heart of XMMS Classic.

The transformation is about making the boundaries around that heart more reliable. Shared output and input infrastructure removes repeated policy. Playlist snapshots and playback identities make concurrent changes easier to reason about. The control reactor and outbox prevent a slow peer from monopolizing socket I/O. Separate auxiliary programs let Wayland-native interfaces coexist with classic X11 docking. Cached rendering and virtualized search reduce work rather than merely moving it to another thread.

The success criterion is not whether the original C files have all been replaced. It is whether the player remains recognizably XMMS while its audio, controls and extensions become easier to maintain, verify and keep responsive on modern Linux desktops.

---

## Source notes and further reading

The historical baseline is the supplied `xmms-1.2.11.tar.gz` distribution (SHA-256 `3659739ce565228dd5625d60c02c77d2d93271eb3cf5263942ecfe8ec3c3643f`). Original file and line references above refer to the contents of that archive. Classic links are pinned to the reviewed `main` revision wherever possible, and PR links retain the implementation history. The existing website source was used for the motivation, original measurements and future design, with implementation status checked against the later merged changes. Repository-reported results have not been independently rerun for this article.

The [Beads evidence supplement][beads-evidence] summarizes the synchronized Dolt export: 434 regular issues (325 closed, 108 open and one in progress), 480 comments, latest update `2026-12-27T02:22:07Z`. This is a curated extraction, not a direct query of the live database by the article author. It supplies issue IDs, dependencies, acceptance conditions, implementation incidents and references. Its section numbers refer to revision 2 of this article. A closed ticket may indicate delivery, duplication or supersession; a merged documentation-only PR is not evidence that its design is implemented. To inspect an issue in a synchronized checkout, use `bd show xmms-classic-krf.4.3 --json` or `bd dep list xmms-classic-tqz.28`.

Start with the [existing architecture page](https://xmms-classic.github.io/architecture.html), the [developer architecture map][arch], [subsystem documentation][archindex] and [architecture decision records][adrs]. For the broader project history see [The story of XMMS](https://xmms-classic.github.io/history.html).

[arch]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/ARCHITECTURE.md
[archindex]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/architecture/README.md
[plugins]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/architecture/plugin-system.md
[external]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/architecture/external-control.md
[idle]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/xmms/mainwin_idle.c
[playback]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/xmms/playlist_playback.c
[pipeline]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/architecture/processing-pipeline.md
[adr4]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/adr/0004-output-core-owns-the-pipeline.md
[output]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/Output/core/output_core.c
[pump]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/Output/core/output_pump.c
[outputtest]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/tests/test-output-core.c
[adr12]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/adr/0012-unified-ffaudio-input.md
[adr13]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/adr/0013-ffaudio-format-support.md
[adr15]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/adr/0015-ffaudio-network-transport.md
[ffmigration]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/ffaudio-migration.md
[ffpolicy]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/Input/ffaudio/policy.c
[adr6]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/adr/0006-aux-windows-as-control-clients.md
[adr8]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/adr/0008-baseline-relative-skin-scale.md
[adr10]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/adr/0010-coverviewerxp-as-in-process-general-plugin.md
[adr16]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/adr/0016-shared-window-layout.md
[skins]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/architecture/skinned-windows.md
[layout]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/xmms/skinnedwin_layout.c
[reference]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/measurements/2026-12-26-reference.md
[reactor]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/xmms/control_reactor.c
[reactorh]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/xmms/control_reactor.h
[outbox]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/xmms/control_outbox.c
[outboxh]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/xmms/control_outbox.h
[dispatch]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/xmms/control_dispatch.c#L147-L206
[socket]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/xmms/controlsocket.c
[playlistdocs]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/architecture/playlist-and-streaming.md
[notify]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/xmms/playlist_notify.c
[playnotify]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/xmms/playback_notify.c
[prefmeasure]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/measurements/2026-12-26-prefs-menu-driven.md
[prefasync]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/prefs/prefs_client_async.c
[prefwindow]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/prefs/prefs_window_async.c
[config]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/xmms/mainwin_config.c
[cvrtick]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/General/coverviewerxp/cvr_dirty.c#L220-L309
[cvrcovers]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/General/coverviewerxp/cvr_covers.c
[jtfprepare]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/xmms/jtf_prepare.c
[jtfsearch]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/xmms/jtf_search.c
[jtfmodel]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/xmms/jtf_result_model.c
[jtfmeasure]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/measurements/2026-12-26-jtf-search.md
[visabi]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/architecture/vis-client-abi.md
[adr7]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/adr/0007-player-core-owns-the-vis-client-lifecycle.md
[visframe]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/xmms/vis_frame.c
[vismeasure]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/measurements/2026-12-26-visualizers.md
[buildmigration]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/BUILD-MIGRATION.md
[buildtest]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/architecture/build-and-test.md
[testing]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/TESTING.md
[overhead]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/measurements/2026-12-26-disabled-overhead.md
[adrs]: https://github.com/xmms-classic/xmms-classic/tree/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/adr
[pr243]: https://github.com/xmms-classic/xmms-classic/pull/243
[pr259]: https://github.com/xmms-classic/xmms-classic/pull/259
[pr268]: https://github.com/xmms-classic/xmms-classic/pull/268
[pr270]: https://github.com/xmms-classic/xmms-classic/pull/270
[pr271]: https://github.com/xmms-classic/xmms-classic/pull/271
[pr279]: https://github.com/xmms-classic/xmms-classic/pull/279
[pr287]: https://github.com/xmms-classic/xmms-classic/pull/287
[pr291]: https://github.com/xmms-classic/xmms-classic/pull/291
[pr294]: https://github.com/xmms-classic/xmms-classic/pull/294
[pr298]: https://github.com/xmms-classic/xmms-classic/pull/298
[beads-evidence]: xmms-classic-architecture-beads.md
[pr38]: https://github.com/xmms-classic/xmms-classic/pull/38
[pr41]: https://github.com/xmms-classic/xmms-classic/pull/41
[pr45]: https://github.com/xmms-classic/xmms-classic/pull/45
[pr92]: https://github.com/xmms-classic/xmms-classic/pull/92
[pr130]: https://github.com/xmms-classic/xmms-classic/pull/130
[pr187]: https://github.com/xmms-classic/xmms-classic/pull/187
[pr232]: https://github.com/xmms-classic/xmms-classic/pull/232
[pr241]: https://github.com/xmms-classic/xmms-classic/pull/241
[pr245]: https://github.com/xmms-classic/xmms-classic/pull/245
[pr269]: https://github.com/xmms-classic/xmms-classic/pull/269
[grip]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/General/coverviewerxp/cvr_resize.c#L53-L77
[settle]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/General/coverviewerxp/cvr_resize.c#L129-L143
[bench]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/ffaudio-benchmarks.md
[parity]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/parity-validation.md
