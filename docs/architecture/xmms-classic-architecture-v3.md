# XMMS Classic architecture

XMMS Classic is a GTK4 modernization of XMMS 1.2.11. It preserves the classic skinned player and its plugin-driven audio engine, while redesigning the boundaries between playback, the user interface, background work and external clients. This article explains the original architecture and the intended architecture of XMMS Classic after the ongoing redesign. It distinguishes existing foundations from target behavior; it is not a release checklist.

## 1. XMMS 1.2.11: the original architecture

XMMS 1.2.11 (2007) was a multithreaded C application using GTK+ 1.2 and X11. The main player, playlist editor, equalizer, Preferences and plugin dialogs lived in one process. The player owned the playlist, playback selection, configuration and plugin lifecycle. Decoding and buffered audio output were largely delegated to dynamically loaded plugins rather than implemented by the GUI.

![XMMS 1.2.11: one process contains the GTK main thread, authoritative state, metadata worker, socket reader and classic plugins. The decoder feeds the output plugin directly.](../../site/assets/images/architecture/legacy-xmms.svg)

*Figure 1. The original player. Dashed process boundary; separate boxes within it are logical components or execution contexts, not separate programs.*

### The plugin contract

The core discovered shared libraries and obtained C structures containing function pointers. When playback started, the playlist selected a filename, the input manager selected an enabled plugin through `is_our_file()`, injected the selected `OutputPlugin` pointer and called `play_file()`. The decoder called the output interface directly. This contract, rather than a centralized media framework, defined the audio engine.

| Plugin type | Responsibility |
| --- | --- |
| Input | Recognize and decode a source; handle transport, metadata and supported EQ controls. |
| Output | Accept PCM, call enabled effects, buffer samples, write to a device or file and report output time. |
| Effect | Transform PCM through callbacks invoked by the output path. |
| Visualization | Render timestamped PCM or frequency data, outside the primary audio path. |
| General | Extend the player's behavior, for example with remote controls or track-change actions. |

### Execution and control

GTK's main loop handled user input, drawing and periodic playback coordination, including end-of-track detection and advancement. Plugins could run decoder and output threads; the playlist also had a metadata-reading worker. External programs such as `wmxmms` used `libxmms` to send commands over a Unix-domain socket. Requests were read serially and owner-thread commands were deferred to the GTK loop.

This explains both a strength and a limitation of the design: buffered sound can keep playing while the UI is blocked, but operations that need the GTK thread—including selecting the next track—can be delayed. Shared mutable state, plugin callbacks and blocking I/O also make thread ownership and failure isolation difficult. Those are the problems the modernization addresses; moving audio out of the GUI is not a new invention in XMMS Classic.

## 2. XMMS Classic: the intended architecture

XMMS Classic retains a single authoritative player process. It is not a headless audio daemon with a separate skinned frontend, and it does not move every classic plugin into a sandbox. Instead, it gives the existing components clearer interfaces, moves expensive work away from UI event loops and uses separate processes where the desktop or plugin model benefits from them.

![Target XMMS Classic component model: the player contains IPC, bounded dispatch, UI, core state, jobs, persistence and the in-process audio pipeline. Preferences, external clients and hosted visualizers run separately.](../../site/assets/images/architecture/target-xmms-classic.svg)

*Figure 2. Intended architecture, combining implemented foundations with remaining target capabilities. The separate frame stream, shared frame history/cache, background directory discovery and transactional settings are target capabilities, not a claim of completed implementation.*

### Process boundaries and state ownership

| Process or component | Responsibility |
| --- | --- |
| `xmms-classic` | Owns playlist, playback, settings, plugin lifecycle and skinned windows; hosts classic in-process plugins. |
| `xmms-prefs` | Separate Preferences and About UI; reads and edits player settings through IPC. |
| `xmms-vis` | One hosted visualization per process; receives audio frames and renders independently. |
| CLI, `wmxmms`, scripts | External control clients; use the `libxmms` API or compatible wire protocol. |

The skinned main, playlist, equalizer and CoverViewerXP windows stay on X11 (XWayland on Wayland desktops) because classic docking requires explicit window positioning. Preferences and hosted visualizers do not need that geometry control and can use native Wayland. Plugin dialogs execute in the process that loaded the plugin. Separate helpers improve failure isolation, but a crash in an in-process plugin can still terminate the player.

### Control and state propagation

In-process UI and plugins should call local actions or receive notifications, not make blocking socket round trips to their own process. Stable playlist entry identities and playback-session identities allow workers to discard stale metadata or artwork after a track change. Ordered transitions support consumers such as Song Change; display state and position can instead be coalesced or rate-limited.

For external clients, a nonblocking reactor tracks incoming data and outgoing replies independently per connection. Requests requiring the GTK owner context enter an ordered, bounded dispatch queue; safe operations may run on the reader thread. The legacy v1 protocol remains available, while negotiated v2 connections provide explicit framing, request IDs and supported subscriptions with revisioned snapshots and recovery. Client adoption and further protocol integration are separate from server capability.

### Background work and persistence

Metadata extraction, image preparation and playlist search should run on workers, with results applied on the relevant owner context only if still valid. Large playlist views use virtualized rows; the intended import path separates file discovery from ordered playlist commits. Preferences uses asynchronous requests and tracks changed fields. The target settings boundary validates related changes together, reconciles concurrent edits and separates acceptance in memory from durable persistence. Ordered writes must not allow older snapshots to overwrite newer state. Playlist persistence is independent of ordinary configuration saves.

The central rule is that GTK must not wait on avoidable I/O or expensive computation. It still owns UI operations and coordinates playback today; a dedicated non-GTK playback state machine is not established by the current design documents. The redesign is intended to keep the owner loop responsive rather than promise that arbitrary plugin callbacks can never block it.

## 3. The audio pipeline

The audio data plane is deliberately distinct from control and rendering. The core selects the input and output plugins; the input plugin decodes encoded audio to PCM and applies supported decoder-side gain or EQ. The output path transforms and buffers samples, and the output worker consumes them at the sink's pace. The exact DSP and visualization tap order depends on the input plugin.

![Audio and visualization paths: decoder to PCM interface, effects and conversion, ring buffer, output worker and sink. A separate timestamped visualization tap uses the output clock to select an audible frame.](../../site/assets/images/architecture/audio-pipeline.svg)

*Figure 3. Audio processing with the intended visualization timing model. The shared output implementation is present; the dashed visualization path depicts the target history and frame-selection mechanism.*

### Shared output processing

The shipped ALSA and Disk Writer plugins share `Output/core`, a device-independent library implementing effects integration, buffering, timing and output-worker behavior. Device-specific adapters supply operations through `OutputCoreOps`; the shared code is not itself a separately running service and does not require every third-party output plugin to use it. Partial writes advance the buffer only by accepted bytes; normal completion drains queued samples, while seeking discards obsolete samples.

The optional `ffaudio` input plugin uses FFmpeg for several tested formats. It consolidates repeated decoder work without replacing the classic input/output contract. Older and specialist input plugins remain available; migration depends on format, metadata, EQ, seeking and streaming parity.

### Visualization timing

Decoded samples can be ahead of audible playback. The target model retains a bounded history of timestamped PCM or derived FFT frames, selects the most recent eligible frame using the output clock, and renders at the display clock. Seeking invalidates old data. Slow visualization consumers should drop obsolete frames rather than backpressure the audio producer. Existing `VisPlugin` callbacks and current hosted-frame polling are compatibility paths; dedicated streaming is intended to remove repeated frame-request overhead.

## 4. What changes, and what stays

| Architectural concern | XMMS 1.2.11 | XMMS Classic target |
| --- | --- | --- |
| Desktop UI | GTK1 / X11; all player windows in one process | GTK4; X11 skinned shell, separate Wayland-first helpers |
| Plugin model | In-process C function tables | Preserve classic contracts where practical; additive extensions and hosted visualization interface |
| Audio output | Device-specific pipelines | Shared pipeline for shipped outputs, thin adapters |
| Core state | Shared state and direct callbacks | Local actions, identity-aware notifications and snapshots |
| External control | Serial socket handling and deferred requests | Independent I/O, bounded owner dispatch, v1 compatibility and negotiated v2 |
| Background work | Plugin workers and metadata thread | Bounded, cancellable or supersedable jobs; validate results before publication |
| Settings | Direct edits and coupled saves | Async client, validated edits, ordered persistence and explicit durability semantics |
| Visualization | In-process rendering from supplied samples | Legacy renderers plus isolated hosts, audible-time selection and dedicated delivery |

Classic plugin interfaces and Winamp 2.x skin compatibility are design constraints, not a promise that every unmodified GTK1 binary plugin will load or render correctly on GTK4. Codec choice, audio effects and external control remain extensible.

## 5. Source guide and design references

Use the subsystem documents for exact APIs, threading rules, protocol formats and current limitations. Use ADRs for accepted architectural decisions and the implementation and tests to verify progress. The overview above describes the intended shape, so unfinished changes do not have to be rewritten into the narrative after each individual merge.

| Topic | Repository reference |
| --- | --- |
| System-level map | [Architecture and dependency rules](https://github.com/xmms-classic/xmms-classic/blob/main/docs/ARCHITECTURE.md) |
| Plugin contract | [Plugin system](https://github.com/xmms-classic/xmms-classic/blob/main/docs/architecture/plugin-system.md) · [C interface](https://github.com/xmms-classic/xmms-classic/blob/main/xmms/plugin.h) |
| Audio and decoder migration | [Processing pipeline](https://github.com/xmms-classic/xmms-classic/blob/main/docs/architecture/processing-pipeline.md) · [ffaudio migration](https://github.com/xmms-classic/xmms-classic/blob/main/docs/ffaudio-migration.md) |
| IPC and notifications | [External control](https://github.com/xmms-classic/xmms-classic/blob/main/docs/architecture/external-control.md) · [Control dispatch](https://github.com/xmms-classic/xmms-classic/blob/main/xmms/control_dispatch.c) |
| Desktop and playlist | [Skinned windows](https://github.com/xmms-classic/xmms-classic/blob/main/docs/architecture/skinned-windows.md) · [Playlist and streaming](https://github.com/xmms-classic/xmms-classic/blob/main/docs/architecture/playlist-and-streaming.md) |
| Visualization | [Hosted visualization ABI](https://github.com/xmms-classic/xmms-classic/blob/main/docs/architecture/vis-client-abi.md) · [Plugin developer guide](https://github.com/xmms-classic/xmms-classic/blob/main/docs/vis-host-plugins.md) |
| Decisions and verification | [ADRs](https://github.com/xmms-classic/xmms-classic/tree/main/docs/adr) · [Testing](https://github.com/xmms-classic/xmms-classic/blob/main/docs/TESTING.md) |
