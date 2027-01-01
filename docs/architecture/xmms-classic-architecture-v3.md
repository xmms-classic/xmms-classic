# XMMS Classic architecture

XMMS Classic is a GTK4 modernization of XMMS 1.2.11 that keeps the classic skinned player, its plugin-based audio engine and the `xmms-classic` executable as the owner of playlist, playback, settings and plugin state. Preferences and hosted visualizers run as separate helper programs. On top of these foundations, the player uses local notifications, nonblocking client I/O, time-bounded main-context command batches and off-main-loop persistence to keep windows responsive during background work.

## 1. How XMMS 1.2.11 worked

XMMS 1.2.11 (2007) was a multithreaded C application using GTK+ 1.2 and X11. The main player, playlist editor, equalizer, Preferences and plugin dialogs lived in one **process**, a running program with its own memory. A **thread**, an independent execution path inside that process, ran the GTK loop, decoded files, fed the sound card or read track metadata. The windows shared one playlist and one configuration.

![XMMS 1.2.11: one process contains the GTK main thread, shared state, metadata worker, socket reader and plugins. A decoder feeds the output plugin directly and supplies PCM to the core visualization queue.](../../site/assets/images/architecture/legacy-xmms.svg)

*Figure 1. In XMMS 1.2.11 the process boundary (dashed outline) enclosed every window and plugin. Decoders wrote to the output plugin directly; visualizations received PCM or frequency blocks dispatched through the core.*

### The plugin contract

The core loaded shared libraries and read C structures of function pointers. When playback started, the playlist supplied a filename, the input manager tried enabled Input plugins with `is_our_file()`, stored the chosen `OutputPlugin` pointer on the input plugin and called `play_file()`. The decoder turned compressed data into **PCM**, signed sample values representing the signal at successive instants, and passed PCM to the Output plugin through `write_audio()`. The Output plugin invoked enabled Effect plugins, buffered samples and wrote them to a device or file.

The [plugin header](https://github.com/xmms-classic/xmms-classic/blob/main/xmms/plugin.h) defined five plugin categories.

| Plugin type | Role in XMMS 1.2.11 |
| --- | --- |
| Input | Recognized and decoded files or streams, handled seek, pause and stop, read track metadata and exposed equalizer callbacks. |
| Output | Accepted PCM, called effect callbacks, buffered samples, wrote to an audio device or file and reported output time. |
| Effect | Modified PCM samples through `mod_samples` when invoked by the Output plugin. |
| Visualization | Rendered blocks of PCM or frequency magnitudes supplied by the core. `VisPlugin` callbacks took sample arrays without timestamps; timestamps were used inside the core's queue. |
| General | Added features off the PCM path, such as dock-app helpers or track-change actions. |

### Playback checks and remote commands

The GTK thread originally scheduled `idle_func()` every 10 ms. It queried `input_get_time()`, updated the time display, handled end of track and processed deferred socket commands. Decoder threads, plus device output threads where a plugin used one, kept feeding buffered audio to the sound card while GTK was busy, but advancing to the next track still needed the GTK thread to run. Today the heartbeat is 10 Hz and display/visualizer work runs on separate gated cadences described below.

External programs communicated over a Unix-domain socket. `wmxmms`, the Window Maker dock app, linked `libxmms` and called `xmms_remote_*()` functions that spoke this protocol. The socket reader handled one request at a time and queued commands that needed the GTK thread. Decoder title callbacks such as `playlist_set_info()` did not carry a playback identity, so a late title from an earlier play of the same file could overwrite the current title.

### Reading track information while the playlist changes

`playlist_get_info_entry()` copied a filename while holding the playlist lock, released the lock before reading tags from disk and took the lock again to verify that the playlist entry still existed before storing the result. That avoided holding the playlist lock across file I/O.

## 2. How XMMS Classic works today

XMMS Classic builds with Meson and Ninja and keeps the C plugin table interfaces while adding separate processes and stronger ownership rules. Its main executable, `xmms-classic`, is still one authoritative player process rather than a headless audio service with a remote frontend. The comparison below contrasts shipped behavior, not planned changes.

| Architectural concern | XMMS 1.2.11 | XMMS Classic today |
| --- | --- | --- |
| Desktop UI | GTK+ 1.2 on X11; all windows in one process | GTK4; skinned windows pinned to X11/XWayland, Preferences and `xmms-vis` Wayland-first |
| Plugin model | In-process C function tables | Classic tables preserved; additive callbacks and separate vis-host modules |
| Audio output | Device-specific buffering and effect calls | ALSA and Disk Writer adapters over shared `Output/core` |
| Core state | Shared playlist and direct callbacks | Local startup and panel updates, explicit playback identity, snapshots and ordered transitions |
| External control | Serial socket reader and deferred commands | Nonblocking reactor and outbox, time-bounded main-context batches, v1 and negotiated v2 |
| Background work | Plugin threads and metadata thread | Cancellable search, off-GTK cover decoding and bounded dialog probes |
| Settings and playlists | Direct edits and coupled saves | Async batched snapshot and apply, ordered atomic settings writes, per-session playlist autosave |
| Visualization | In-process `VisPlugin` renderers | In-process `VisPlugin` plus `xmms-vis` hosts, PCM ring with audible-time selection and shared FFT cache |

### Process boundaries, windows and plugin dialogs

![XMMS Classic process model: the player process contains IPC, owner dispatch, GTK4 UI, core state, background jobs, persistence, plugin audio and the PCM ring. xmms-prefs, external clients and xmms-vis processes sit outside it. Planned items are marked on the diagram.](../../site/assets/images/architecture/target-xmms-classic.svg)

*Figure 2. Processes and components in the current player. Solid borders and arrows mark implemented paths. Dashed amber arrows and amber "planned" notes mark remaining work, including the dedicated frame stream and cross-instance settings merge.*

| Process | Responsibility |
| --- | --- |
| `xmms-classic` | Owns playlist, playback, settings, plugin lifecycle and the main, playlist, equalizer and CoverViewerXP windows. Hosts classic Input, Output, Effect, General and `VisPlugin` plugins in-process. |
| `xmms-prefs` | Separate Preferences window, with About as a sidebar page rather than a separate window. Reads and applies settings through IPC. |
| `xmms-vis` | Runs one hosted vis-client module per process, such as the OpenGL Spectrum client or Santa DJ. Polls frames from the player and draws on `GdkFrameClock`. |
| `wmxmms`, CLI tools, scripts | External control clients linking `libxmms` or speaking the socket wire protocol. |

Classic docking lets the main window and equalizer drag as a pair and needs exact screen coordinates. Wayland's **compositor** (the desktop program that positions windows) does not let ordinary clients read and set window positions. `xmms-classic` therefore calls `gdk_set_allowed_backends("x11")`, so its four skinned windows and its in-process plugin dialogs run on X11 or XWayland. `xmms-prefs` and `xmms-vis` allow `wayland,x11` and run natively on Wayland desktops today, with X11 fallback.

Plugin dialogs run in the process that loaded the plugin. Core plugin Configure and About dialogs open inside `xmms-classic`, so a core plugin crash can terminate the player. Configure and About for a vis-host module run in a short-lived `xmms-vis` child process on Wayland when available. Slow device or file probes from first-party dialogs use shared worker limits (two active probes and eight queued) with cancellation on close and worker teardown before unloading a plugin module.

The [window layout rules](https://github.com/xmms-classic/xmms-classic/blob/main/docs/adr/0016-shared-window-layout.md) and [position restoration rules](https://github.com/xmms-classic/xmms-classic/blob/main/docs/adr/0017-window-position-restoration.md) are implemented. Main, equalizer, playlist and cover windows share one saved layout across skin scale changes and restarts. Skinned drawing uses baseline-relative integer scaling (275 × 116 skin pixels, total scale capped at 3×), reaches exact dock seams during grip resize and restores saved positions unless they are off-screen.

### The audio pipeline

The core still selects an Input plugin by `is_our_file()`, injects the chosen `OutputPlugin` and calls `play_file()`, as documented in the [processing pipeline reference](https://github.com/xmms-classic/xmms-classic/blob/main/docs/architecture/processing-pipeline.md). Decoder work runs on plugin-owned threads. The exact DSP and visualization tap order depends on the decoder: `ffaudio` applies ReplayGain volume gain, taps samples for visualization, applies the equalizer and then calls `write_audio()`.

![Audio and visualization paths: file or stream, input plugin with decode and gain or EQ, write_audio, effect and conversion stage, ring buffer, output worker and ALSA or Disk Writer sink. Below, a decoder PCM tap feeds the PCM ring, audible-time frame selection and the current and planned consumers.](../../site/assets/images/architecture/audio-pipeline.svg)

*Figure 3. Solid lines show implemented audio and visualization paths. The decoder tap feeds the implemented PCM ring and frame selector. Only the dashed branch to a dedicated frame stream is planned.*

Equalizer sliders, presets and remote requests share `eq_state.c` ([ADR 0019](https://github.com/xmms-classic/xmms-classic/blob/main/docs/adr/0019-equalizer-gain-in-decibels.md)). Values are clamped to -12 to +12 dB with non-finite inputs rejected, stored at full decimal precision and rounded only for the slider knob position. Updates go to the decoder through `input_set_eq_db()` using its native decibel extension or legacy callback.

### Shared output processing

Only ALSA and Disk Writer ship as Output plugins. Both use `Output/core`, a device-independent library for effect and format conversion on the producer side, a ring buffer and an output worker thread, following [ADR 0004](https://github.com/xmms-classic/xmms-classic/blob/main/docs/adr/0004-output-core-owns-the-pipeline.md). Device-specific adapters implement `OutputCoreOps`. Other Output plugins are not required to use this library.

A **ring buffer** is a fixed area of memory with a write position advanced by the producer and a read position advanced by the consumer. When the worker offers 4,096 bytes to the device and the device accepts 1,024, the worker advances the read position by only 1,024 so 3,072 bytes remain queued for the next write. Seek flushing is adapter-specific: ALSA resets the ring and discards queued samples, while Disk Writer's flush callback is currently a no-op. Disk Writer explicitly drains the ring (`output_core_drain()`) before closing the WAV file; ALSA stops and closes its device through `output_core_stop()`. Decoders that want clean end-of-track completion, such as `ffaudio`, check whether output samples are still playing before reporting the track finished.

### How the decoder and output worker share a buffer

During playback the decoder thread converts samples and runs producer-side output stages before writing into the shared ring. The output worker on its own thread waits for ring work, device readiness or an explicit core wake, then takes bytes from the read end and writes them to the ALSA device or WAV sink at whatever rate the sink accepts. The two threads synchronize on ring positions rather than on GTK. Because buffered samples can still be sounding after the decoder reaches the last input byte, end-of-track detection has to watch output state, not just decoder end-of-file.

### One decoder for several formats

The `ffaudio` Input plugin is enabled by default in standard Meson builds, which require FFmpeg 6.1 or newer; `-Dffaudio=disabled` builds a minimal tree without FFmpeg linkage. It [allowlists formats](https://github.com/xmms-classic/xmms-classic/blob/main/Input/ffaudio/policy.c) after probing both container and codec: RIFF/WAVE PCM variants (u8, s16/s24/s32 LE, f32/f64 LE, A-law, mu-law, MP2 and MP3 in WAV), native FLAC, MPEG audio (Layers I-III), Ogg Vorbis and Opus, AAC or ALAC in MP4/M4A, ADTS AAC, AIFF/AIFC PCM, WavPack, Musepack SV7/SV8, AC-3, E-AC-3, Monkey's Audio APE 3.80-3.99, and ASF/WMA v1/v2. The legacy AAC, WAV, mpg123 and Vorbis input plugins are removed from the current tree, so WAV, AAC/ALAC/ADTS, MPEG and Vorbis playback use ffaudio, while the Vorbis comment editor is retained inside the ffaudio File Info path. It produces signed 16-bit mono or stereo PCM at the source sample rate. Ogg FLAC, MOV/QuickTime brands, signed 8-bit or big-endian RIFX WAV, multichannel audio and the excluded codec variants are outside this list.

ASF/WMA playback covers WMA v1 and v2 with validated ASF header objects,
rejected content encryption objects and rejected video streams. WMA Pro,
Lossless and Voice remain metadata-only and multichannel ASF is rejected.

A shared [tag and artwork reader](https://github.com/xmms-classic/xmms-classic/blob/main/docs/audio-tags.md) reads metadata independently of which plugin plays the file. It can read an Opus title and embedded cover independently of the playback plugin. Before decoding embedded images it checks headers and accepts up to 4 MiB compressed and 4096 × 4096 pixels. MP3 and Vorbis tag writers leave audio bytes untouched.

For network streams, `ffaudio` uses its own [AVIO network reader](https://github.com/xmms-classic/xmms-classic/blob/main/docs/adr/0015-ffaudio-network-transport.md) on a worker for DNS lookup, TCP connection, HTTPS certificate and hostname checks, redirects and proxy settings, supplying bytes to FFmpeg through callbacks. Stop cancels lookup and connection stages as well as streaming, and unload joins the worker before the plugin library can be closed.

### Playback checks and GTK scheduling today

`main.c` registers `idle_func()` on a 100 ms (10 Hz) `g_timeout_add()` heartbeat. It checks playback position and errors through `input_get_time()`, handles end of track and pause-between-songs countdowns, and notifies position listeners at the documented 10 Hz cadence, keeping those checks active when windows are hidden or minimized. Displayed time, progress and countdown refresh at 4 Hz (250 ms), and `mainwin_idle.c` caches the rendered values so unchanged displays perform no string formatting or heap allocation. A separate 33 ms (~30 Hz) timer calls `input_update_vis()` only while playing and an in-process consumer is visible or enabled; it is removed when visualization is off, hidden, stopped or unconsumed. Skinned windows no longer repaint unconditionally on every tick: painting runs on dirty state and visible animation uses `GdkFrameClock`.

Control-socket commands that touch playlist or UI state are detached from the dispatch list under its mutex and executed on the bound main context without holding the queue lock. Each turn runs within an 8 ms budget (`XMMS_CTRL_DISPATCH_BUDGET_US`) and reschedules itself if more commands remain, letting input and painting run between batches.

### How GTK detects the end of a track

While `input_get_time()` returns a position in milliseconds, `idle_func()` treats the track as playing. In `ffaudio`, the decoder thread sets its `eof` flag when it reaches the end of the file and then waits for seek or stop. `ffaudio_time()` continues returning output time while `buffer_playing()` says the output still has samples to play and the output clock has not passed the written sample count. Once playback finishes it returns `-1`; an output failure returns `-2`.

On `-1`, `idle_func()` runs `playlist_eof_reached()` after any configured pause-between-songs countdown. That function stops the old decoder and advances or stops according to playlist and repeat settings. On `-2`, `idle_func()` reports the output failure and stops playback. Both paths run on the GTK thread and do not need to wake the decoder thread to inspect its flag.

### Matching updates to the current track

XMMS Classic separates three identities so stale work cannot overwrite current state. A playlist entry ID identifies a row across sorting and moves. A playback identity (playback ID plus epoch) identifies one start of playback, so playing A, then B, then A again gives the second A a fresh identity. A state token invalidates updates that were queued before a position change such as a seek. First-party input plugins capture the playback identity at start and pass it with metadata and status updates; legacy plugins without identity parameters are checked against the playback current when the callback runs.

In-process UI does not make socket round trips to its own process for ordinary updates. First-instance command-line file additions run directly against local playlist and playback functions before the main loop starts; invocations targeting an existing session still go over the socket. CoverViewerXP consumes local playback state notifications and rate-limited position updates, and receives metadata, cover and lyrics prepared off GTK while keeping the prior image or a placeholder until the new one is ready. Results from superseded tracks are rejected, including A-to-B-to-A skips. Song Change actions run from an ordered local log of start, stop and end transitions rather than polling title strings.

### Filling in a missing title

The playlist get-info thread copies the filename under the playlist lock (`PL_LOCK`) and releases it before asking an Input plugin to probe the file. After the read finishes it takes the lock again, checks that the playlist entry still exists, stores title and length only for a surviving entry, releases the lock and posts a refresh to GTK. Playlist widgets read consistent row snapshots without holding the playlist lock while drawing. Playback-time decoder titles travel through the playback-identity-checked notification path described above.

### Playlist search today

Jump to File runs one cancellable worker that searches a playlist copy and sorts matches, discarding work when a newer query replaces it. Matches keep their playlist entry IDs and feed a virtualized `GtkListView` model, so GTK builds widgets only for visible rows. Activating Jump or Queue resolves the current row position by entry ID: inserting ten tracks above row 842 shifts its position to 852 without making the result point at the wrong song.

### Control socket and external protocol today

The control server keeps a nonblocking reactor on its reader thread. Per-client read state and deadlines mean a client that sends half a request or stops reading replies does not stall other clients. Replies go into a bounded outbox (256 KiB per connection, 1 MiB total, two-second flush timeout) and are written outside GTK and queue locks; at most 64 clients are pending. Both filesystem AF_UNIX sockets and strict Snap abstract sockets sit behind the same transport seam in `libxmms` and the server.

Inline read-only getters and `CMD_VIS_FRAME` can be answered on the reader thread under their own locks. Model and UI commands go to the main-context dispatch described above. See the [external control reference](https://github.com/xmms-classic/xmms-classic/blob/main/docs/architecture/external-control.md) for frame layouts and command codes.

### Command order and acknowledgements

Version 1 (v1) framing keeps native-layout requests and its distinct reply semantics. Enqueue acknowledgements (for example for Pause) confirm that the command entered the owner queue before GTK has necessarily run `input_pause()`. Completion acknowledgements for deferred playlist edits are sent after the edit commits, so a client that clears the playlist and then asks for the entry count cannot read the pre-clear count. Extended queries send one reply without a separate acknowledgement, and retained registration connections have their own lifetime rules. Production ordering tests exercise these paths through the real socket and dispatch code.

Version 2 (v2) runs over the same socket transport with negotiated capabilities, explicit little-endian framing, fixed-width fields, length limits and a fresh per-start instance identity. Client request IDs let independent requests overlap and match replies that arrive out of order, while dependent operations stay ordered (including the `CMD_SYNC` barrier). Replies distinguish rejection, disconnection and unknown outcome so a client can reconcile an uncertain command such as Next instead of blindly sending it twice.

Clients can subscribe by interest to playback state and position updates. A subscription starts from a revisioned snapshot without a snapshot-to-notification gap, resynchronizes after a revision gap, reconnects after temporary loss, drops data when a different core instance claims the same session number and handles in-band shutdown notification. `wmxmms` consumes the v2 playback/volume/position subscription on a background worker and runs its transport, window, playlist, seek, track-length and volume requests through asynchronous workers. Consecutive pending volume changes coalesce to the final value while button commands stay ordered, and legacy cores use the same workers over asynchronous v1 one-shots. `xmms-prefs` and `xmms-vis` use v1 framing on nonblocking one-shot sockets, with additive batched commands for snapshots and apply.

### Preferences and persistence today

`xmms-prefs` loads one coherent settings snapshot and one batched plugin-list response asynchronously instead of issuing per-field reads, and moves v1 startup, polling, plugin actions and writes off its GTK thread with deadlines and cancellation. It keeps a local baseline of loaded values after normalization and tracks edits against that baseline. Apply applies pending edits, OK applies and closes, and Cancel discards them. Unchanged OK, edit-then-revert and OK after a successful Apply perform zero writes. Explicit plugin enable/disable actions remain immediate.

A second launch of `xmms-prefs` does not create a second window. The helper registers its `preferences` identity with an `inband` capability and stays connected. A later launch asks the core with `CMD_CLIENT_SHOW` to present that helper on the requested page (default Preferences, About or Visualization, delivered as `CMD_CLIENT_PRESENT`) and exits. The core coalesces concurrent show requests into one pending launch, sends an in-band `CMD_SHUTDOWN_EVENT` with the reason during orderly exit and closes the registration socket as the fallback, and uses legacy signal presentation when a client does not advertise in-band support.

Ordinary edits are submitted together as one `CMD_CONFIG_APPLY` batch carrying baseline values. The core validates the whole batch before changing live state, merges unrelated concurrent changes, reports per-setting apply conflicts to the client, applies only affected effects and acknowledges acceptance in memory before scheduling persistence. [Saving configuration](https://github.com/xmms-classic/xmms-classic/blob/main/xmms/config_persist.c) runs off GTK through one ordered writer using a same-directory temporary file, checked write and sync, and atomic replacement that preserves permissions. Newer edits stay pending while an older write finishes. Equalizer curve and preset stores also use ordered atomic background writes, with a one-time `.pre-db-v1.bak` backup before legacy migration. Merge-time conflicts during persistence are quiet opt-in debug diagnostics and reconcile accepted curves on the main loop; save and journal failures stay actionable errors.

Playlist persistence is separate: a dedicated `playlist-persist` thread writes debounced snapshots only when playlist contents, stored track metadata (when playlist metadata persistence is enabled) or the metadata format change. Changing an unrelated setting never walks or rewrites the playlist. If a settings or journal save fails, applied values remain active in memory, the player keeps reporting the failure after Preferences closes, transient failures retry with bounded backoff and a manual retry path remains available without discarding newer edits. Successful merges do not interrupt playback or show a conflict window.

Player instances on separate socket sessions also keep their saved playlists and window placement independent. Session 0 (the primary instance) uses `xmms.m3u` and the existing configuration keys; secondary instances persist their own playlist files and placement keys so restarts or exit order do not overwrite the primary's playlist and geometry.

### Keeping visualizations in time with the music today

XMMS Classic keeps the in-process `VisPlugin` ABI and adds the separate [vis-host interface](https://github.com/xmms-classic/xmms-classic/blob/main/docs/architecture/vis-client-abi.md). The player core owns vis-host lifecycle ([ADR 0007](https://github.com/xmms-classic/xmms-classic/blob/main/docs/adr/0007-player-core-owns-the-vis-client-lifecycle.md)): it lists installed modules, starts `xmms-vis` processes with session and module arguments and stops them. Disabling a hosted visualizer sends `SIGTERM` and returns to GTK immediately; the child watch reaps the process asynchronously and an escalation timeout sends `SIGKILL` only to a child that lingers. Stopping hosts keep their identity, so a rapid re-enable starts a fresh host and a late exit cannot clear it. A crash in `xmms-vis` does not bring down playback, whereas an in-process `VisPlugin` crash can.

The core pushes decoded PCM into a fixed 2,048-slot timestamped ring (`vis_frame.c`) with no per-chunk heap allocation, only while a consumer is active: a visible built-in visualizer, an enabled in-process `VisPlugin`, or an active control-frame poll or stream client. With no consumer, decoder chunks skip conversion, zeroing and ring insertion, and native S16 input writes directly from the interleaved buffer. Seek, stop and playback start clear the ring so frames from an earlier position cannot be selected. To choose a frame, the core takes playback time from `input_get_time()` and selects the newest frame timestamped at or before that audible time by binary search over a maintained timestamp-sorted slot index, kept ordered by binary-search insertion on every push including out-of-order timestamps. Frequency transforms (fast Fourier transform, FFT) and format conversions are computed once for the selected frame and cached by frame serial, shared between in-process visualizers and socket frame requests.

Delivery uses two compatibility paths. For in-process plugins, the gated visualizer timer passes `input_get_time()` into `input_update_vis()` at about 30 Hz while a consumer is visible, and plugins receive untimestamped PCM or frequency arrays on that timer. For `xmms-vis`, a worker prefers the dedicated v2 `CMD_VIS_STREAM` stream: the core schedules latest-frame events from its reactor deadlines, bounded per connection, and the worker writes each frame into one pending slot. Older cores and cores without the stream capability fall back to stateless `CMD_VIS_FRAME` polling, which serves the same audible-time-selected frame from the shared cache.

### When two frames arrive between redraws

If the polling worker receives frame B before the `xmms-vis` GTK thread has taken frame A, it overwrites `app->pending` with B. The window's `GdkFrameClock` tick callback takes whichever frame is pending when the tick runs and marks the slot empty. Intermediate frames are dropped at the consumer instead of queuing a backlog or slowing the audio thread. Redraw is driven by the window frame clock while Santa DJ's animation advances by elapsed frame-clock time between audio arrivals.

Santa DJ is a vis-host module running inside `xmms-vis`, not an in-process `VisPlugin` and not its own dedicated process. Its animation continues on both direct OpenGL and the offscreen fallback when audio updates arrive late, suspends unnecessary drawing while hidden and resumes without replaying stale beats.

## 3. Planned work

Everything in this section is planned rather than current behavior, including items already in progress on separate branches. Tracker issues and acceptance criteria stay in Beads; the ADRs named below record the architecture decisions that change.

### Control clients, presentation and shutdown

In-band presentation, page selection and orderly shutdown for registered Preferences clients are implemented, and the dock no longer blocks GTK on socket requests. Further protocol work extends subscriptions and error recovery where needed and tightens reconciliation for lost replies to multi-section or non-unique-key settings batches.

Normal player shutdown still needs one explicit sequence. The core should quiesce new commands and stop new work, notify clients, cancel pending background work and refuse callbacks after plugin close or unload. It must protect modules from unloading while workers still reference them, finish critical pending saves while keeping GTK responsive, and surface unresolved persistence errors before normal exit, using bounded escalation for any child processes that do not exit.

### Shared settings, outputs and player instances

Preferences refreshes enabled and selected plugin state from core notifications when the core supports plugin-state subscriptions, preserves pending selections, resynchronizes after revision gaps or reconnects, and keeps polling legacy cores. The player core retains lifecycle ownership under ADR 0007.

Shared settings are common across running instances: concurrent edits merge without losing unrelated fields or overwriting newer values. Separate saved playlists and placement per session are already in place. Output selection keeps an explicit pending state: choosing a new output marks it pending until the next playback start while volume, pause, seek and timing continue on the active output. Initialization failure is reported separately with an explicit recovery path, and the player never silently redirects audio to another sink such as Disk Writer.

### Directory import and remaining interaction costs

Playlist search already runs on a worker, but adding a large directory still needs an import path that separates background file discovery from ordered playlist commits. A worker would discover files while the core appends small ordered batches, yielding between batches to cancellation, manual edits, input and track changes and avoiding nested main-context dispatch. Further UI work targets dragging and menu input under load and tighter bounds on CoverViewerXP thumbnail and resize costs.

### Santa DJ under load

Santa DJ already animates by elapsed frame time, but fullscreen and keep-awake handling still need work. Planned changes remove periodic file reads from painting, make keep-awake acquisition and release asynchronous with cached preferences updated safely, and handle late desktop replies after rapid fullscreen changes or window close. Rendering should reduce optional Santa DJ work only under sustained frame pressure, preserve full-quality output under normal conditions and restore it on recovery on both direct OpenGL and fallback paths, without moving OpenGL calls off their owner context.

### Dedicated visualization delivery

Audible-time selection, shared FFT caching and the dedicated v2 visualization stream are implemented. Hosted frames bypass repeated `CMD_VIS_FRAME` polling on capable cores, the latest frame replaces older pending frames with bounded buffering, and stream writes stay independent of the command outbox. Stale serials and timestamps, title revisions, reconnection and core replacement are handled by both stream ends; legacy polling remains the fallback. The exception is recorded in [ADR 0006](https://github.com/xmms-classic/xmms-classic/blob/main/docs/adr/0006-aux-windows-as-control-clients.md) without changing process, display or configuration ownership or ADR 0007's player-owned client lifecycle.

### Remaining decoder and streaming migration

`ffaudio` migration continues only where parity is demonstrated. The legacy AAC, WAV, mpg123 and Vorbis plugin removal changes are integrated on the current branch with rollback revision `669e4b298ad1d0599a8e0f7c76f03fe2ff3a94d9`; they are not presented as release-approved while the open gates remain. Vorbis retains its comment editor with recorded legacy ReplayGain/booster parity, the equalizer coverage change, the Ogg HTTP startup fix and rollback revision in [the Vorbis retirement report](https://github.com/xmms-classic/xmms-classic/blob/main/docs/measurements/2026-12-31-vorbis-retirement.md); AAC, WAV and mpg123 have the recorded parity evidence in [ffaudio-migration.md](https://github.com/xmms-classic/xmms-classic/blob/main/docs/ffaudio-migration.md#aac-retirement-evidence), including the [MPEG equalizer comparison](https://github.com/xmms-classic/xmms-classic/blob/main/docs/measurements/2026-12-31-mpg123-eq-parity.md). Open release gates are explicit human sign-off of the proposed benchmark budgets, explicit approval of the changed mpg123 preset equalizer response, post-retirement native, Debian, Snap and AppImage package validation (the recorded package evidence predates these retirements), and live Icecast/Shoutcast validation. WMA in ASF and Monkey's Audio are supported through `ffaudio`; network streaming covers ICY titles and bounded reconnect. CD audio, MikMod tracker playback and tone generation keep their own Input plugins outside `ffaudio` replacement scope under [ADR 0012](https://github.com/xmms-classic/xmms-classic/blob/main/docs/adr/0012-unified-ffaudio-input.md). Decoder retirement is gated on that evidence and approval, not on format allowlisting alone.

### Responsiveness and release targets

The redesign's numeric budgets are acceptance targets, not guarantees measured for the current build on every desktop. Planned release gates target p95 below 50 ms for button, keyboard, menu, playback and search feedback and below 100 ms for a usable Preferences window, Apply, OK, Cancel and ordinary dialogs, with p99 below 200 ms for ordinary discrete actions. Any unexplained interaction stall over one second is to be investigated.

Under combined load (100,000 playlist entries, playback, Santa DJ, cover art and lyrics, rapid search and scrolling, dragging, resizing, Preferences edits and a stalled socket peer), targets are at least 99% on-time intended frames for sustained drag, resize, scroll and visualization, zero GUI-induced audio underruns and a provisional stopped idle CPU use below 1% of one core. Deterministic correctness tests belong in normal CI; statistical timing gates belong on documented reference hardware in controlled release runs, backed by automated architecture checks so self-IPC, unbounded waits and stale-result regressions are caught early.
