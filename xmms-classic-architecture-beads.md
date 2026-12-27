# XMMS Classic architecture: evidence from Beads

Companion to [From XMMS 1.2.11 to XMMS Classic](xmms-classic-architecture-v2.md), 27 December 2026. The article reviews [`main` at `10a46375`](https://github.com/xmms-classic/xmms-classic/commit/10a46375fef16d0d1f2019819eb3fb97200c8cd0). Section numbers below refer to that draft.

**CoverViewerXP applies grip motion synchronously at the reviewed revision.** The earlier resize benchmark in §9 measured a version that still combined motion events in an idle callback. The tracker also explains why §14's proposed change to GTK command dispatch depends on three other changes: local startup edits, local CoverViewerXP updates and ordered Song Change actions.

| Article sections | Jump to evidence |
| --- | --- |
| §§1–2 | [GTK migration and pixel parity](#two-reference-points) · [Module boundaries](#how-the-boundaries-emerged) |
| §§3–5 | [Equalizer state](#a-remote-eq-change-that-moved-only-the-knob) · [Output failures](#why-the-shared-output-pipeline-needed-two-kinds-of-failure-test) · [Format support](#the-abandoned-plan-for-one-plugin-per-codec) · [Decoder retirement](#what-blocks-decoder-retirement) |
| §§6–8 | [Window geometry](#why-first-placement-can-succeed-when-a-drag-cannot) · [Control dispatch](#the-startup-exception-explains-the-order-of-the-redesign) · [Identity](#three-identities-that-should-stay-distinct) |
| §§9–11 | [Preferences](#what-the-preferences-baseline-actually-timed) · [CoverViewerXP](#coverviewerxp-change-history) · [Search](#search-at-100000-entries) · [Visualizers](#visualization-lifetime-and-frame-delivery) |
| §§12–13 | [Plugin compatibility](#the-plugin-loader-changed-too) · [Build comparison](#evidence-behind-the-cutover) · [Packaging](#packaging-is-part-of-the-runtime-contract) · [Measurement limits](#measurement-limits) |
| §14 | [Closed tasks](#twelve-closed-tasks-by-merge) · [Open tasks](#all-37-open-tasks-by-feature) · [Dependencies](#why-the-work-is-ordered-this-way) · [Research](#further-research-and-provenance) |

## What to change in the article

| Section | Suggested wording | Evidence |
| --- | --- | --- |
| §1, migration history | The historical comparison starts with GTK+ 1.2. The team tested the GTK4 port against a frozen GTK2 build, `gtk2-reference` at `5f67e1a`. The two comparisons answer different questions. | `xmms-classic-eid`, `xmms-classic-pzb`, `xmms-classic-a66` |
| §§2 and 6, process diagram | About is a page in `xmms-prefs`. The Window Maker dock client `wmxmms` runs separately and still needs X11. Wayland-first applies to Preferences and the visualization host. | `xmms-classic-c6w`, `xmms-classic-3m0`, `xmms-classic-b5z`, `xmms-classic-x9p` |
| §§3 and 4, end of track | The decoder can finish, the output clock can reach the last sample, and the output can still report that it is playing. AAC and ffaudio gained clock-based completion checks for this case. | `xmms-classic-tqz.31`, `xmms-classic-tqz.32`, `xmms-classic-tqz.29` |
| §5, format support | Reading tags, extracting a picture and claiming playback are separate decisions. For example, the private provider can read tags and artwork from Ogg Opus while ffaudio playback of Ogg Opus remains open. | `xmms-classic-tqz.1`, `xmms-classic-tqz.12`, `xmms-classic-tqz.6` |
| §§9 and 13, unchanged OK | Before dirty tracking, unchanged OK could send a long sequence of requests **without writing the settings file**. The measured delay was in completing the exchanges. | `xmms-classic-krf.1.1`, `xmms-classic-krf.2.1`, [menu-driven measurements][prefs] |
| §9, resize | Grip motion applies a changed, stepped window size immediately. Intermediate frames reuse a reduced image. Release applies the final position and restores full-quality scaling. Other size changes use a settle timer. | `xmms-classic-2nz.3` in [PR #268][268], then `xmms-classic-1b8.2` in [PR #269][269]; [motion and release][grip], [timer][settle] |
| §14, source caveat | A separate review of Beads found 49 tasks under the responsiveness epic. Twelve were closed and 37 remained open. All four measurement tasks were closed. The integrated release comparison was still open. | `xmms-classic-krf`, `xmms-classic-krf.1`, `xmms-classic-krf.13.2`. [Full status map](#twelve-closed-tasks-by-merge) |

## Scope and source conventions

The synchronized Dolt export contained **434 regular issues** and **480 comments**. There were 325 closed issues, 108 open and one in progress. The latest issue update was `2026-12-27T02:22:07Z`, just after the merge of PR #298. The tracker and Git have separate histories. These are tracker states at extraction, with the article's commit as the cutoff for implementation claims.

This file groups the relevant decisions, incidents, acceptance criteria, dependencies and reported results. It omits administrative exchanges, personal details, branch cleanup, unrelated website edits and agent workflow tickets. Each code-formatted issue ID can be looked up in the project database, for example:

```sh
bd show xmms-classic-1b8.2 --include-comments
bd show xmms-classic-krf.4.3 --json
bd dep list xmms-classic-tqz.28
```

"Closed" can mean delivered, duplicated, replaced or folded into another change. The notes below identify those distinctions. Open work describes intended behavior or an investigation. Test results and timings come from the tickets and linked reports. They were not rerun for this supplement.

## §§1–2. What the port preserved

### Two reference points

The review of the 1.2.11 tarball checked 13 historical claims. Its correction concerned binary compatibility: GTK1 dialog code in plugins and the shared C structure layouts both matter. The later port used a different reference. It captured the main window, playlist and equalizer at three scales, each normal and shaded, giving 18 GTK2 reference images. Both the reference self-check and the GTK4 comparison passed all 18. The team later removed the GTK2 harness and kept the images byte-for-byte. `xmms-classic-eid`, `xmms-classic-x9u`, `xmms-classic-pzb`, `xmms-classic-a66`, `xmms-classic-mnl`, `xmms-classic-fuq.4`.

Matching pixels still left a player with dead right-clicks. GTK4's click gesture listened to button 1 by default, so button 3 never reached the shared event adapter. Once that worked, review exposed a second fault: a doubled `mw.` action prefix left visible menu items inert. The port also found window positions overwritten while unmapped and incorrect initial toggle states. The closing report records 270 passing checks and one environment-limited smoke item on both builds. Session restoration and the old video-mode path lacked runtime coverage on that host. `xmms-classic-zig`, `xmms-classic-kcn`, `xmms-classic-gh9`, `xmms-classic-pzb`.

| Porting decision | Evidence in the tracker |
| --- | --- |
| Keep one frontend. Replace offscreen pixmaps with a 1× Cairo composition. Convert gestures and controllers to the fields the old controls use in `WidgetEvent`. | `xmms-classic-96c`, `xmms-classic-9hg`, `xmms-classic-zb4`, `xmms-classic-nt4`, `xmms-classic-trq`, `xmms-classic-kzl` |
| Load BDF and PCF bitmap glyphs in process. Preserve the playlist's font sizing independently of stock GTK text. | `xmms-classic-nki`, `xmms-classic-8ty` |
| Port widgets in `libxmms`, ordinary dialogs and the plugins' own Configure/About callbacks. The use of `GtkFileDialog` set the GTK floor at 4.10. | `xmms-classic-59s`, `xmms-classic-s9m`, `xmms-classic-6iz`, `xmms-classic-6iz.1`, `xmms-classic-6iz.2`, `xmms-classic-6iz.3`, `xmms-classic-g74` |
| Keep X11 integration explicit for shape masks, docking, window classes, launcher icons and dock reparenting. | `xmms-classic-gh9`, `xmms-classic-aj3`, `xmms-classic-1yc`, `xmms-classic-3m0` |

### How the boundaries emerged

The first refactoring series began with 51 oversized files totaling 49,902 lines. After nine changes the exception list held 35 files totaling 27,929 lines. Those are counts **on the exception list**. Moving code into smaller modules also removes lines from that count. `xmms-classic-ug0`, `xmms-classic-6w9`.

The 5,166-line `main.c` split separated window construction, controls, menus and volume handling. A follow-up made widget state private. Shared window code then moved role-specific behavior out of a large set of boolean flags. One menu declaration began supplying actions, shortcuts and initial state, so startup no longer had to replay callbacks. `xmms-classic-ug0.1`, `xmms-classic-cca`, `xmms-classic-ug0.2`, `xmms-classic-gp9.2`, `xmms-classic-gp9.5`.

Other changes separated filesystem and parsing helpers, preset storage, plugin pages, playlist presentation, output timing, the v1 wire codec and end-to-end test support. The next review tested where callers still had to know too much, including the order of EQ updates and who could hold the playlist lock. `xmms-classic-ug0.3`, `xmms-classic-ug0.4`, `xmms-classic-ug0.5`, `xmms-classic-ug0.6`, `xmms-classic-ug0.7`, `xmms-classic-ug0.8`, `xmms-classic-ug0.9`, `xmms-classic-gp9`.

## §§3–4. Audio, control and completion

### A remote EQ change that moved only the knob

`CMD_SET_EQ_BAND` could move a slider without updating configuration or calling `input_set_eq`. The listener heard the old response until the next drag. The fix put clamping, snapping, configuration, applying the change and redrawing behind one state interface for slider, preset and socket callers. `test-eq-state` exercises the commit path. The DSP still belongs to the relevant audio code. `xmms-classic-gp9.4`, [PR #41](https://github.com/xmms-classic/xmms-classic/pull/41).

The preset menu later dropped its separately tracked active preset. It derives the check mark from current values quantized to slider positions. Group-aware saves add `Grouped=1` so a user who dissolves the Winamp group does not get it back on every launch. The store also initializes missing fields in partial files. `xmms-classic-hij`, `xmms-classic-ji7`, `xmms-classic-8zj`, `xmms-classic-3gi`, `xmms-classic-3gi.1`, `xmms-classic-3gi.2`, `xmms-classic-3gi.3`.

### Why the shared output pipeline needed two kinds of failure test

The first extraction shared the ring and timing. After Solaris, BSD Sun, ESD and OSS were removed, the remaining ALSA and Disk Writer adapters shared the pump and producer-side effect stage. Disk Writer's migration went into the same change. Removing the old sinks and private conversion code superseded a separate conversion cleanup. `xmms-classic-ug0.6`, `xmms-classic-gp9.7`, `xmms-classic-gp9.1`, `xmms-classic-gp9.8`, `xmms-classic-gp9.9`, `xmms-classic-gp9.11`.

| Symptom | Which owner can resolve it? | Regression evidence |
| --- | --- | --- |
| A device accepts part of a chunk. | The pump advances by the accepted bytes. ALSA protects device access separately. A deferred flush waits for the worker; stop joins it before closing. | `xmms-classic-gp9.1`, [PR #38](https://github.com/xmms-classic/xmms-classic/pull/38) |
| A device repeatedly accepts zero bytes. The ring never empties. | A zero or negative `write_chunk` result stops the pipeline. Drain reports whether it emptied the ring. Disk Writer can warn about an incomplete file. | `xmms-classic-gp9.12`. Both inline and threaded cases hit a two-second timeout before the fix and passed afterward. |
| The clock has caught up but `buffer_playing()` stays true. | The decoder's completion check can use the clock. AAC and ALSA were addressed in PR #241, ffaudio in PR #245. A simulated stuck flag isolates this from a specific device. | `xmms-classic-tqz.31`, `xmms-classic-tqz.32`, `xmms-classic-3xx.2`. The host test also checks final PCM and exactly one advance to the second track, `xmms-classic-tqz.29`. |

Disk Writer once queried its own process through `xmms_remote_*` just to choose a filename. [PR #45](https://github.com/xmms-classic/xmms-classic/pull/45) used the local playlist and pinned the naming rules in `test-disk-writer-naming`. This is an earlier example of the change now proposed for CoverViewerXP. `xmms-classic-gp9.10`.

ALSA also learned to try the configured mixer element, then `Master`, then software volume. It remembers a failed probe until configuration changes. Strict Snap access to the card and mixer, plus a GIO mount-information warning, remain separate open reports. `xmms-classic-zvr`, `xmms-classic-6vc`.

## §5. What ffaudio supports

### The abandoned plan for one plugin per codec

The original codec epic delivered the Input harness and title helpers, optional FFmpeg libraries, bounded local probing, decoding, seeking, the AAC/MP4 module and a shared read-only File Info dialog. The test drove the actual `InputPlugin` callbacks. A selected but missing module failed; an intentionally omitted build could skip. `xmms-classic-9bg.9`, `xmms-classic-9bg.4`, `xmms-classic-9bg.4.1`, `xmms-classic-9bg.4.2`, `xmms-classic-9bg.4.3`, `xmms-classic-9bg.4.4`, `xmms-classic-9bg.4.5`, `xmms-classic-9bg.4.6`, `xmms-classic-9bg.2`.

The closure of `xmms-classic-9bg` records a change in direction. Separate FLAC, Opus, WMA and APE modules were dropped in favor of `xmms-classic-tqz`. The project verified the Audacious Plugins 3.2.4 source, kept the imported C core and header byte-identical and excluded its VFS adapter. The XMMS implementation reused the private FFmpeg code and AAC worker pattern. `xmms-classic-tqz.2`, `xmms-classic-tqz.3`, `xmms-classic-tqz.4`.

| Former plan | Successor at the article revision |
| --- | --- |
| `xmms-classic-9bg.1` | `xmms-classic-tqz.5` closed. Native FLAC joined WAV, with tags, File Info and per-open probe limits. |
| `xmms-classic-9bg.3` | `xmms-classic-tqz.6` open. Ogg Opus needs discrimination from Vorbis, pre-skip, end trim, gain and chained-stream tests. |
| `xmms-classic-9bg.5` | `xmms-classic-tqz.7` open. WMA in ASF needs variant, native tag, encryption and video-stream checks. |
| `xmms-classic-9bg.6` | `xmms-classic-tqz.8` open. Monkey's Audio needs version, bit-depth, APEv2 and invalid-header coverage. |
| `xmms-classic-9bg.8` | `xmms-classic-tqz.9` open. The complete package and format matrix goes beyond the enabled/minimal jobs already delivered by `xmms-classic-tqz.16`. |

### Playback, tags and artwork have different limits

- **Playback.** The production table declares container/codec pairs and structural constraints. Tests maintain independent expectations so a mistaken entry cannot also generate its own passing test. A report of 12 rejected files in a 38-file M4A collection led to generated variations. Harmless trailing data, damaged required boxes and a stuck sink after successful decoding need different tests. `xmms-classic-tqz.30`, `xmms-classic-tqz.29`, `xmms-classic-tqz.37`, `xmms-classic-tqz.18`.
- **Sound and editing.** [PR #259](https://github.com/xmms-classic/xmms-classic/pull/259) covered MP3 band and preamp response, Ogg Vorbis gain, AAC/ALAC and the separate ID3 and Vorbis comment writers. Parity includes bypass, avoiding double gain, preserving audio bytes during tag changes and retaining booster preferences. [PR #270](https://github.com/xmms-classic/xmms-classic/pull/270) added one-time migration of legacy Vorbis and mpg123 preferences while keeping the old keys. `xmms-classic-tqz.10`, `xmms-classic-tqz.11`, `xmms-classic-tqz.19`, `xmms-classic-tqz.20`, `xmms-classic-tqz.17`.
- **Tags.** The private `libxmms-audio-tags.so` provider can inspect Opus, M4A AAC/ALAC, ADTS AAC, ASF/WMA and APE locally. Linkage checks kept FFmpeg out of the host and CoverViewerXP. ADR 0014 added `album_artist`, `disc` and `composer` to the internal tag structures and displays. Duplicate MP4 and ASF keys have byte-level fixtures. `xmms-classic-tqz.1`, `xmms-classic-tqz.39`.
- **Pictures.** The provider checks PNG, JPEG, GIF and BMP headers with default limits of 4 MiB and 4096 × 4096 pixels. It can extract Ogg Opus and MP4/M4A pictures. Existing external and native ID3, FLAC and Ogg discovery paths still matter when the provider is absent. These input limits do not bound the whole decoded thumbnail cache. `xmms-classic-tqz.12`, `xmms-classic-krf.10.2`.
- **Lyrics.** `xmms-classic-9bg.7` remains open for end-to-end display and lyrics matching with artist, title, album, track number and year, including missing-provider and filename fallback. It depends on `xmms-classic-a4q`, which proposes explicit, opt-in LRCLIB retrieval and Lyricsfile 1.0 YAML for new saves. Existing `.lrc` files would remain editable. Changing tracks would never initiate a network lookup.

### Network and probe boundaries

`xmms-classic-tqz.13` records 39 loopback cases and a review fix for Stop racing with Open. The custom AVIO callback must return `AVERROR_EOF` at end of stream. Returning zero can leave the caller waiting. The tests exercise failed probes, teardown, blocked reads, redirects, proxies and certificate rejection. `xmms-classic-tqz.14` is still open for Icecast/Shoutcast: ICY titles, unknown duration, disabled seeking, bounded reconnects, pause, switching stations and shutdown in native and staged builds.

A noisy MP4 demuxer and an unsafe duration conversion are different issues. `xmms-classic-tqz.40` routed FFmpeg messages through GLib debug logging and pinned behavior for missing or zero timescales. `xmms-classic-tqz.38` still calls for the probe decoder's packet time base, safe duration and bitrate conversions, and a reproducible `EAGAIN` case before changing packet retry. `xmms-classic-tqz.21` asks for separate evidence on MP2, Layer I, MPEG in WAV, AIFF, WavPack, Musepack SV7/SV8, AC-3 and E-AC-3.

### What blocks decoder retirement

`xmms-classic-tqz.15` was the **only issue in progress**. [PR #232](https://github.com/xmms-classic/xmms-classic/pull/232) delivered [96 legacy trials][bench], 16 warm-ups and 80 measured trials at `4d2bfdd`. Provisional stop targets of 250 ms locally and one second over the network passed in that experiment. A comparable Vorbis baseline, compressed Snap footprint and explicit approval of performance budgets remained outstanding. The earlier seven unpaced trials per decoder in `xmms-classic-tqz.2` used a different setup.

| Open retirement | Required comparison and remaining dependencies |
| --- | --- |
| AAC, `xmms-classic-tqz.24` | ADTS, M4A, ALAC and File Info. The only open direct blocker was the benchmark. Local sanitizer and package checks still apply. |
| WAV, `xmms-classic-tqz.25` | Extensible PCM, float, companded and 12-bit samples, malformed header values. Same open blocker as AAC. Neither local retirement requires radio parity. |
| Vorbis, `xmms-classic-tqz.26` | Gain, comment writing, booster and radio. Also awaits radio, sanitizer and staged package work. |
| mpg123, `xmms-classic-tqz.27` | MPEG layers, EQ, ID3, VBR seeking and ICY. Adds the wider format review to the Vorbis prerequisites. |

The plan calls for one reversible change per retirement. `xmms-classic-tqz.41`, `xmms-classic-tqz.42` and `xmms-classic-tqz.43` group format work, validation and retirement. `xmms-classic-tqz.22`, `xmms-classic-tqz.23` and `xmms-classic-tqz.34` cover sanitizer failures, shipped codecs and licenses, and extended nightly stress. The final verification, `xmms-classic-tqz.28`, also depends on the shared probes and CoverViewerXP consumer. Making FFmpeg required in standard builds belongs to that transition.

## §6. Geometry and desktop behavior

The original launch crash happened before a window appeared: GTK chose Wayland, then the window-manager probe used X11 functions. The fix selected X11 before opening the display. The launch test deliberately kept `WAYLAND_DISPLAY` set. Removing it would have hidden the failure. A separate build-tree investigation distinguished the supported launcher from directly invoking a Libtool binary that could resolve the system GTK2 library. `xmms-classic-vqj`, `xmms-classic-fuq.2`, `xmms-classic-xrd`.

### Why first placement can succeed when a drag cannot

Fresh profiles put the 275 × 116 player over the equalizer, with a 275 × 232 CoverViewerXP alongside and a 550 × 232 playlist below. The core measures mapped rectangles after loading the skin. On upgrade, one-time placement moves only the newly enabled cover panel. A persisted marker protects a subsequent user decision to disable it. `xmms-classic-1b8`, `xmms-classic-1b8.1`, `xmms-classic-1b8.3`, `xmms-classic-1b8.4`, `xmms-classic-1b8.5`.

The grip starts at 230 skin units and advances by 29. Its next height is **259**, skipping the exact **232** produced by two stacked windows. [PR #298][298] closed only `xmms-classic-oz5.1.2`, the decision record and vocabulary. The four implementation tickets under `xmms-classic-oz5` remain open:

| Open feature | Concrete acceptance example |
| --- | --- |
| Shared layout, `xmms-classic-oz5.1` | `xmms-classic-oz5.1.1`: preserve exact contacts through 100 toggles at 1×/2× and 2×/3×. A 5 px gap stays detached even within a 10 px snap distance. `xmms-classic-oz5.1.3`: distinguish deliberate placement from temporary work-area adjustments, including after restarting at another scale. |
| Grip snapping, `xmms-classic-oz5.2` | `xmms-classic-oz5.2.1`: allow a nearby edge to override one axis of the step grid. `xmms-classic-oz5.2.2`: as the cover goes 232 → 259 → 230 → 232, a spanning playlist should follow the taller column, then touch both again. |

The scale history explains why these tests use measured rectangles. A shape mask once clipped the player to its upper-left quarter. Another bug treated saved device positions as 1× coordinates. With a surface scale of two, a requested 825 device pixels was observed as 412 whole GTK logical pixels, or 824 device pixels. Exact seams must account for rounding. `xmms-classic-4or`, `xmms-classic-0g4`, `xmms-classic-1ul`, `xmms-classic-ewb`, `xmms-classic-s3m`, `xmms-classic-obn`.

The persisted enlargement choice is relative to the display baseline. A later change enabled it on fresh installs, so the original unchecked default in the design ticket is historical. `xmms-classic-dfb`, `xmms-classic-4yb`, `xmms-classic-3dq`.

### Focus, stacking and drag state

The player now owns panel registration. It restores parent and focus relationships when windows are recreated and leaves the cover without a parent when the player is deliberately hidden. A separate lost-release fix stops movement on cancellation, unmap or removal. The team reproduced movement on hover after a missed release. It could reproduce split stacking under Openbox and Fluxbox, but the 80 px drags still completed. The reported Ubuntu stall remains unconfirmed. `xmms-classic-abn`, `xmms-classic-ltt`, `xmms-classic-0j3`, open `xmms-classic-bjh` and `xmms-classic-7li`.

Keyboard shortcuts once depended on which panel had focus. The playlist and EQ consumed unhandled keys. The fix installed accelerators on all three original panels and let unhandled events propagate. Cascading playlists and main menus share flyout behavior; a window-manager test also caught pre-map popup placement being overwritten. `xmms-classic-ftm`, `xmms-classic-7zc`, `xmms-classic-u2j`, `xmms-classic-q3i`.

## §§7–8. Why command delivery and playback identity matter

### The startup exception explains the order of the redesign

The GTK4 port moved five widget-touching playlist mutations onto the owner queue: add, add URL, insert URL, delete and clear. The CLI could issue Clear to its own server **before the main loop started**. If the caller waited for completion, nobody could drain the queue. If the server acknowledged immediately, a following length query could see the old playlist. The port recorded an early-dispatch exception. This is the historical rationale for moving first-instance startup mutations to local calls while preserving remote targeting of another player. `xmms-classic-zxd`, `xmms-classic-ug0.7`, `xmms-classic-krf.3.1`.

The auxiliary-process split added plugin enumeration and control, settings, frame requests and registration in [PR #49](https://github.com/xmms-classic/xmms-classic/pull/49). Preferences, the generic host and the OpenGL Spectrum port followed separately. Registration suppresses duplicates and leaves a connection open for liveness. An ordinary v1 frame query carries the requested PCM or frequency channels and permits an empty result. `xmms-classic-x9p.1`, `xmms-classic-x9p.2`, `xmms-classic-x9p.3`, `xmms-classic-x9p.4`.

| v1 exchange | What a client can infer |
| --- | --- |
| Enqueue acknowledgement | The server queued the command. The client cannot assume it has run. |
| Playlist completion acknowledgement | The mutation has run. A dependent query can follow it. |
| Extended reply | The reply completes the exchange. An extra empty ACK would corrupt the contract. |
| Successful retained registration | The connection remains live. Treating it as an unfinished request would evict a healthy client. |

The old ordering test reproduced the rules in test code. `xmms-classic-krf.4.4` instead exercised the production reader and owner through real sockets. This protects the distinction above even if dispatch moves off the timer. The reactor and outbox handle partial request and reply progress separately. `xmms-classic-krf.4.1`, `xmms-classic-krf.4.2`, [PR #294][294].

### Three identities that should stay distinct

| Identity | Failure prevented | State |
| --- | --- | --- |
| Playlist entry ID | A search result moves after sorting or editing. Jump and Queue resolve the entry's current position. | Delivered, `xmms-classic-krf.9.1` |
| Playback identity and state token | A late update for the first A in A → B → A, or work queued before a seek, overwrites current state. | Delivered, `xmms-classic-krf.3.2`, `xmms-classic-krf.3.5` |
| Core instance ID and revision | A replacement player reuses the same socket session, or a subscriber misses a revision. | Proposed, `xmms-classic-krf.5.1`, `xmms-classic-krf.5.4` |

The callback review explicitly changed an acceptance criterion. A legacy worker reused across tracks and a late worker from an old track can look identical without a captured identity. Rejecting both would lose valid metadata. The chosen fallback checks the identity current when the call arrives. First-party decoders pass the captured identity, including through HTTP helper threads. A persistent worker and the first fresh post-seek callback are regression cases. `xmms-classic-krf.3.5`.

The playlist split also moved `PL_LOCK`, raw lists and queue access behind an internal header. The painter, queue manager, deletion flow and Jump to File use copied rows. Selected-row moves go through model operations. A test can paint a snapshot without a window. `xmms-classic-ug0.9`, `xmms-classic-gp9.6`, `xmms-classic-gp9.3`.

## §§9–10. Preferences, artwork and search

### What the Preferences baseline actually timed

In ten [menu-driven runs][prefs], changing "Smooth title scroll" led to one changed batch per run. Its median Apply interval was **287.9 ms**, next to **285.5 ms** for unchanged OK. Escape to exit took **2.9 ms**. The changed batch save took about **0.2 ms**. During graceful shutdown the median total was **290.6 ms**, of which **290.2 ms** was teardown. Those observations separate repeated requests, saving and shutdown on that machine. They cannot establish how a large playlist or slow filesystem behaves. `xmms-classic-krf.1.1`.

The epic's 37 cold-open exchanges and typical 29 unchanged setters were a static count at `46a2552`. Its illustrative 10–25 ms per deferred exchange was an assumption. The later client compares normalized values with successful reads, advances its baseline on acceptance and keeps explicit plugin toggles immediate. Unchanged OK, edit then revert, Apply then OK and Cancel are separate zero-write cases. Async v1 adds cancellation and deadlines. Neither change resolves the two preset file keys that still need live Auto-load behavior across an unrelated save and restart. `xmms-classic-krf`, `xmms-classic-krf.2.1`, `xmms-classic-krf.2.3`, open `xmms-classic-krf.2.2`.

### CoverViewerXP change history

Three batches explain the current behavior: rendering in `xmms-classic-2nz`, first-run placement and grip handling in `xmms-classic-1b8`, then settings and lifecycle in `xmms-classic-dny`. The last batch also removed a timer-triggered redraw when playback state changed without changing any pixels (`xmms-classic-dny.6`).

| Change | What survived into the reviewed design |
| --- | --- |
| Original port, `xmms-classic-yfm` | Native C General plugin with local covers and `.lrc` lyrics. Its original disabled default was superseded by `xmms-classic-1b8.1`. |
| Skinned panel, `xmms-classic-wpp`, `xmms-classic-wpp.1`, `xmms-classic-wpp.3`, `xmms-classic-wpp.4`, `xmms-classic-wpp.5`, `xmms-classic-wpp.6` | Playlist bitmap tiles, scrolling title, transport controls, grip and lyrics thumb. Artwork baked into filler tiles made some skins repeat decorations. Isolating tiles before scaling prevented separator bleed. `xmms-classic-9n8`, `xmms-classic-193`, `xmms-classic-080`. |
| Rendering, `xmms-classic-2nz.1`, `xmms-classic-2nz.2`, `xmms-classic-2nz.3`, `xmms-classic-2nz.4` | Thumbnail reuse by path and physical dimensions, cached icon and frame tiles, composed chrome, retained painting and dirty title/lyric regions. [PR #268][268] reported 1218.8 → 321.2 ms median for 96 headless resize steps. |
| Grip correction, `xmms-classic-1b8.2` | [PR #269][269] removed idle coalescing after GDK frame-timing warnings. XTest drove an actual grip drag and release outside the window. Re-entering without a fresh press must leave size unchanged. The ticket records a benchmark build, without a replacement before/after median. |
| Lifecycle, `xmms-classic-8qg`, `xmms-classic-dny.1`, `xmms-classic-dny.3`, `xmms-classic-dny.4`, `xmms-classic-dny.5`, `xmms-classic-dny.7` | Always skinned. Fullscreen lasts for the session. Escape leaves fullscreen; windowed Escape and Close disable the plugin persistently. Its own Settings dialog applies edits immediately, unlike ordinary staged Preferences fields. |
| Menu, `xmms-classic-dny.2`, `xmms-classic-uan` | A four-item `GtkPopoverMenu` replaced the flat buttons. The follow-up fixed activation and clipping. A menu model alone did not establish that a user could select every action. |

The cover's player queries, image discovery and thumbnail work have separate open tickets. A local playback notification can remove a socket wait while leaving image decoding on GTK. A worker can remove that decoding while still publishing obsolete art. The proposed checks cover rapid skips, selection changes on one track, an empty playlist and unload. The old image or a placeholder stays visible until a current result arrives. `xmms-classic-krf.3.3`, `xmms-classic-krf.10.1`, `xmms-classic-krf.10.2`.

### Search at 100,000 entries

The earlier refactor separated matching and keyboard behavior from the dialog. [PR #287][287] added one cancellable worker, latest-query replacement, lazy `GtkListView` rows and refresh after playlist edits. [The measurement][jtf] records a maximum input callback of 15 µs, 93.052 ms to three matches and 58.814 ms to eight after edits. The [pre-change reference][reference] measured trigger to mapped dialog, 5,566 ms alone and 7,237 ms combined. A speedup ratio between those measurements would mix different operations. `xmms-classic-gp9.3`, `xmms-classic-krf.9.1`.

The proposed directory importer gives traversal bulk priority. It would submit ordered batches and let the owner return to GTK between them. Running a nested main loop in the middle of an insertion lets a second edit invalidate the first operation's assumptions. Cancellation, concurrent search, playback completion and edits during import are the open tests. `xmms-classic-krf.9.2`.

## Visualization lifetime and frame delivery

The distinction in §11 between closing Preferences and closing a visualizer also affects the next launch. The core scans and validates hosted modules. Preferences lists them, and enabling one starts a host for that session and plugin. A host exit during normal operation removes it from the enabled set. On core shutdown the player reaps hosts without erasing the set. During restore, a missing module or failed spawn is logged and skipped while the choice remains available for a later launch. The visible Preferences page polls for changes. `xmms-classic-ji4`, `xmms-classic-ji4.1`, `xmms-classic-ji4.2`, `xmms-classic-ji4.3`, `xmms-classic-ji4.4`.

Three incidents illustrate different failure boundaries:

- A classic Blur Scope render could abort the whole player on its second frame. The fix flushed the Cairo surface before writing pixels. A separate guard-page test caught an out-of-bounds blur read. The built-in analyzer also needed an explicit redraw request after changing pixels. `xmms-classic-ljm`, `xmms-classic-iyk`, `xmms-classic-5z0`. `xmms-classic-709` duplicates the analyzer report.
- The hosted Christmas scene can fall back from direct GL to offscreen EGL and then to a CPU placeholder when rendering or assets fail. Shared GL/EGL helpers followed a second working host plugin. Build-tree asset resolution mattered even when module discovery succeeded. `xmms-classic-0fq`, `xmms-classic-0fq.1`, `xmms-classic-0fq.2`, `xmms-classic-0fq.3`, `xmms-classic-0fq.4`, `xmms-classic-0fq.5`, `xmms-classic-0fq.6`, `xmms-classic-0fq.7`, `xmms-classic-9pu`.
- A Snap launcher workaround selected Cairo to fix menus. On the reported XWayland setup, Santa DJ window updates fell from 60 to 20 per second when enlarged from 960 × 540 to 2880 × 1620. Selecting GL for the visualization process alone restored 60 through 3840 × 2160. This was an XDamage observation on that package, separate from the article's software-GL trace. `xmms-classic-4c0`, `xmms-classic-3wh`, [PR #130](https://github.com/xmms-classic/xmms-classic/pull/130).

Two rendering tests used very different hardware. `xmms-classic-ztn` reproduced scene artifacts with a 16-bit framebuffer and addressed projection and GLES precision. `xmms-classic-c7f` recorded roughly 0.30 → 0.18 ms render time at 960 × 720 in an RTX 3060 EGL harness and checked title changes across skip and stop. That timing excludes the rest of the host's frame interval.

The keep-awake fix corrected the portal argument signature and accepted KDE's successful empty results. It retained the request so it could be closed on release. Late replies after a rapid fullscreen toggle are part of the open asynchronous redesign. `xmms-classic-d8i`, `xmms-classic-krf.12.2`.

`xmms-classic-7n2` proposes a CPU-only JESS port that supplies RGBA frames to the host and uses its frame clock. Optional key and action callbacks would require an ABI extension. This is a proposed use of the host, outside the delivered visualizer set.

## §12. What the build migration proved

### The plugin loader changed too

The old `dlopen` description in §1 is historical. Classic moved classic plugin loading to GModule with eager, local binding. The migration compared **906 player exports** before and after, loaded an unchanged prebuilt `libtonegen.so` fixture in both builds, tried a new module using host symbols and checked that cleanup ran the destructor once. The SDK comparison separately matched **143 `libxmms` exports**, retained `libxmms.so.1` and compared ten headers. These counts cover different binaries at migration time. They establish compatibility for specific fixtures, without certifying arbitrary GTK1 modules. `xmms-classic-9bj.3.1`, `xmms-classic-9bj.3.2`, `xmms-classic-9bj.4.7`, `xmms-classic-9bj.4.8`.

The selected build profile supplies category directories, including `VisClient` alongside the five classic categories. The team tested two worktrees with system plugin fixtures present. Helper and asset discovery also had to follow the selected build. `xmms-classic-9bj.3.3`, `xmms-classic-9bj.3.4`, `xmms-classic-9bj.4.1`, `xmms-classic-9bj.4.2`, `xmms-classic-9bj.4.3`, `xmms-classic-9bj.4.4`, `xmms-classic-9bj.4.5`, `xmms-classic-9bj.4.6`.

### Evidence behind the cutover

The earlier worktree experiments timed compilation separately from execution. For `test-xentry`, compilation took 598–636 ms and execution took 11 ms. Private profiles and temporary directories let two players use separate settings and control sockets. A shared scheduler bounded concurrent jobs, and the CI split let the archive check run alongside the ordinary build. Developer profile isolation does not settle the open question of two installed players intentionally sharing a profile. `xmms-classic-bli.1`, `xmms-classic-bli.2`, `xmms-classic-bli.3`, `xmms-classic-bli.4`, `xmms-classic-bli.6`, `xmms-classic-krf.8.3`.

| Step | What the tickets established |
| --- | --- |
| Baseline and setup | Inventory and timing came before compiler changes. Meson introduced one out-of-tree project and explicit feature probes. `xmms-classic-9bj.1.1`, `xmms-classic-9bj.1.2`, `xmms-classic-9bj.2.1`, `xmms-classic-9bj.2.2`. |
| Executed tests | The inventory checks actual results, required cases and skips. Opt-in ffaudio can be skipped in a default profile. A passing invocation alone does not establish decoder coverage. `xmms-classic-9bj.5.1`, `xmms-classic-9bj.5.2`, `xmms-classic-t3i`, `xmms-classic-tqz.33`. |
| Isolation | Bounded build scheduling, private displays, optional GTK inspection, distinct sanitizer profiles, coverage and audio flag comparisons. `xmms-classic-bli`, `xmms-classic-9bj.6.1`, `xmms-classic-9bj.6.2`, `xmms-classic-9bj.7.1`, `xmms-classic-9bj.7.2`, `xmms-classic-9bj.7.3`. |
| Distribution | Staged and relocated installs, offline source archive without Git, runtime and SDK DEBs, AppImage and strict Snap. Earlier missing test sources and assumptions about `.git` explain why the archive is built and tested again. `xmms-classic-9zf`, `xmms-classic-rnq`, `xmms-classic-9bj.8.1`, `xmms-classic-9bj.8.2`, `xmms-classic-9bj.8.3`, `xmms-classic-9bj.8.4`, `xmms-classic-9bj.8.5`, `xmms-classic-9bj.8.6`. |
| Release | Shared version, experimental then required dual builds, checksums, SPDX and provenance for verified artifacts, separate temporary nightlies. `xmms-classic-9bj.9.1`, `xmms-classic-9bj.9.2`, `xmms-classic-9bj.9.3`, `xmms-classic-9bj.9.4`, `xmms-classic-9bj.9.5`. |
| Parity and switch | [PR #238](https://github.com/xmms-classic/xmms-classic/pull/238) recorded parity and a release rehearsal without publication. [PR #243](https://github.com/xmms-classic/xmms-classic/pull/243) switched builds and checked the instructions in clean clones. `xmms-classic-9bj.10.1`, `xmms-classic-9bj.10.2`, `xmms-classic-9bj.11.1`, `xmms-classic-9bj.11.2`. |

The [three-repetition comparison][parity] gives a useful counterexample to a blanket build-speed claim. Meson consumed 0.16× the baseline configure time, 0.20–0.23× for a no-change build and 0.83–0.94× for a clean build. A shared-header rebuild took **1.10–1.15×** because test binaries joined the build graph. The team recorded that exception. The release rehearsal produced byte-identical repeated source archives. Local Clang steps were skipped on that host; dual-compiler CI passed. Later `xmms-classic-uqx` moved GCC to nightly, and `xmms-classic-3xx.1` narrowed documentation-only checks.

### Packaging is part of the runtime contract

Moving Preferences changed translation inputs too. The catalog refresh moved extraction to `prefs/`; another audit found eight omitted source files. The encoding work checked all 55 compiled translations after normalization and verified identical bitmap glyph coordinates for all byte values with signed and unsigned `char`. `xmms-classic-os2`, `xmms-classic-1y2`, `xmms-classic-lec`, `xmms-classic-s2h`.

In a strict Snap, the core and clients needed a shared abstract Unix address. Binding succeeded, yet clients still could not connect. The confinement profile allowed `bind` but denied `listen` and `accept`. Adding `network-bind` and checking `listen` fixed the live session. Both the filesystem and abstract modes now have real socket tests. `xmms-classic-wxe`, `xmms-classic-t5h`, [PR #92](https://github.com/xmms-classic/xmms-classic/pull/92).

The AppImage could contain ALSA and still fail to open sound. A host PipeWire defaults file overrode the packaged Pulse configuration, directing ALSA to a module missing inside the image. The package regression checks the effective PCM and control defaults with and without a server. The reporter confirmed playback on the patched image. `xmms-classic-6ma`, [PR #187](https://github.com/xmms-classic/xmms-classic/pull/187).

The build epic `xmms-classic-9bj` remains open beyond the completed cutover. `xmms-classic-9bj.12` includes Flatpak, experimental Windows UCRT64 checks and portable host exports (`xmms-classic-9bj.12.1`, `xmms-classic-9bj.12.2`, `xmms-classic-9bj.12.3`). `xmms-classic-9bj.14` groups linker choices, adaptive scheduling, signing and warning policy (`xmms-classic-9bj.12.4`, `xmms-classic-9bj.12.5`, `xmms-classic-9bj.12.6`, `xmms-classic-9bj.13`). These are open evaluations.

## Measurement limits

The results in §13 come from different experiments. The following details affect which comparisons are valid.

| Evidence | What the run can establish |
| --- | --- |
| [Desktop input][input], `xmms-classic-krf.1.2` | Three 80 px cover drags completed with the player visible, partly covered or hidden. Of 401 player ticks, four exceeded 16 ms; the maximum was 17.648 ms. This leaves the original Ubuntu compositor report unresolved. |
| [Visualizers][vis], `xmms-classic-krf.1.3` | The software direct-GL run replaced 123 pending replies; the separate EGL run replaced seven. Mailbox replacements count producer/consumer imbalance. They cannot measure physical display drops. |
| [Combined workload][reference], `xmms-classic-krf.1.4` | Nine reported runs completed. One excluded control pilot stopped after the search marker without enough diagnostics to separate timeout from failed input injection. The bounded four-second peer reproduced the socket dependency. No late discard-sink writes were observed. Hardware underruns remain unmeasured. |
| Local and hardware checks, `xmms-classic-tqz.35`, `xmms-classic-tqz.36` | The read-only library scanner, explicit ALSA checks and opt-in live radio tooling landed. Hardware verification remains manual. Personal libraries and reports stay local. |
| GUI test reliability, `xmms-classic-dj1`, `xmms-classic-dj1.1`, `xmms-classic-5s6`, `xmms-classic-aec` | Lost Xvfb displays and a silent Clang bare-launch failure remain open investigations. A successful rerun does not explain the original failure. |

The responsiveness epic proposes callback warnings above 8 ms, investigation above 16 ms, significant delays above 50 ms and severe delays above 100 ms, with tighter sensitivity on faster displays. These are diagnostic thresholds. The user-facing targets concern input feedback, usable windows, visible frames and audio continuity. A short callback can follow a long wait in a queue. The trace therefore distinguishes event age, work time, draw requests, paint and observable presentation. `xmms-classic-krf`, `xmms-classic-krf.13.1`, `xmms-classic-krf.13.2`.

## §14. Responsiveness status and dependencies

`xmms-classic-krf` contains 13 open feature records and 49 tasks. The feature records group work. Counting them as unfinished implementation tasks would inflate the total. The four baseline tasks are closed even though their parent remains open. The original design numbered 47 tasks; explicit decoder identity and production ACK coverage brought the tracker total to 49.

### Twelve closed tasks, by merge

| Merge | Closed tickets | Result |
| --- | --- | --- |
| [#279][279] `10c9aa6` | `xmms-classic-krf.1.1`, `xmms-classic-krf.1.2`, `xmms-classic-krf.1.3`, `xmms-classic-krf.1.4` | Preferences, desktop and visualization tracing; combined reference run, privacy and [disabled overhead][overhead]. |
| [#287][287] `98a4517` | `xmms-classic-krf.2.1`, `xmms-classic-krf.4.1`, `xmms-classic-krf.9.1` | Dirty-only Preferences, independent request readers, cancellable search and lazy rows. |
| [#291][291] `1a776fe` | `xmms-classic-krf.2.3`, `xmms-classic-krf.3.2`, `xmms-classic-krf.4.2` | Asynchronous v1 Preferences, playback notifications and invalidation, bounded reply outbox. |
| [#294][294] `dc2be4d` | `xmms-classic-krf.3.5`, `xmms-classic-krf.4.4` | Explicit Input callback identities and tests of production ACK behavior. |

### All 37 open tasks, by feature

Every entry in the right column describes planned work. The dependencies below the table explain which changes can proceed independently.

| Feature | Open tasks and acceptance conditions |
| --- | --- |
| `xmms-classic-krf.1` Measurements | No open child tasks. The final comparison belongs to the release feature. |
| `xmms-classic-krf.2` Preferences edits | `xmms-classic-krf.2.2` Make preset filename and extension live in the core; verify Auto-load, failed reads, unrelated saves and restart. |
| `xmms-classic-krf.3` Local playback | `xmms-classic-krf.3.1` Run first-instance startup edits locally in order. `xmms-classic-krf.3.3` Deliver local state and position to CoverViewerXP, disconnect on unload. `xmms-classic-krf.3.4` Preserve every Song Change action, including repeated tracks and stop, and audit remaining self-calls. |
| `xmms-classic-krf.4` Dispatch | `xmms-classic-krf.4.3` Wake the owner, detach work under lock, execute outside it and yield after a measured budget. Preserve active EOF checks and responsiveness under a flood. |
| `xmms-classic-krf.5` Control clients | `xmms-classic-krf.5.1` Negotiate framed v2 with capabilities, length limits, byte order and fresh instance identity. `xmms-classic-krf.5.2` Match concurrent replies by ID, order dependent edits and resolve unknown outcomes before replay. `xmms-classic-krf.5.3` Use stable plugin IDs while translating v1 indices. `xmms-classic-krf.5.4` Subscribe without a snapshot gap and recover missed revisions or restarts. `xmms-classic-krf.5.5` Present the requested page and shut down in band without duplicates. `xmms-classic-krf.5.6` Keep `wmxmms` interactive, preserve final volume and button order, support async v1 fallback. |
| `xmms-classic-krf.6` Preferences exchanges | `xmms-classic-krf.6.1` Load one settings snapshot and batched lists. `xmms-classic-krf.6.2` Refresh plugin state on notifications while preserving edits and legacy polling. `xmms-classic-krf.6.3` Validate an entire change set, merge unrelated edits, report conflicts and schedule one save. `xmms-classic-krf.6.4` Reconcile a lost Apply reply or Cancel during acceptance without repeating effects. |
| `xmms-classic-krf.7` Saving and exit | `xmms-classic-krf.7.1` Keep playlist serialization out of unrelated settings saves. `xmms-classic-krf.7.2` Use an ordered writer, checked same-directory temporary file, sync and atomic replacement; retain newer pending edits. `xmms-classic-krf.7.3` Report failures after Preferences closes, retry with bounded backoff and allow manual recovery. `xmms-classic-krf.7.4` Stop admitting work, notify clients, cancel, resolve critical saves, protect unloading code and reap children. |
| `xmms-classic-krf.8` Multiple players and outputs | `xmms-classic-krf.8.1` Reserve the default playlist for the primary instance; test secondary lists and placement in both exit orders. `xmms-classic-krf.8.2` Keep volume, pause, seek and time on the active sink until the next playback start. Report failure without silently selecting Disk Writer. `xmms-classic-krf.8.3` Merge concurrent shared settings while protecting local state and same-key conflicts. |
| `xmms-classic-krf.9` Desktop | `xmms-classic-krf.9.2` Import ordered batches without nested GTK dispatch. `xmms-classic-krf.9.3` Bound plugin dialog probes, diagnose slow callbacks and reject results after unload. `xmms-classic-krf.9.4` Paint visible changes and preserve playback advance with every window hidden. `xmms-classic-krf.9.5` Reduce pointer queries and timers without losing deliberate hover delays, keyboard navigation or docking. |
| `xmms-classic-krf.10` CoverViewerXP | `xmms-classic-krf.10.1` Prepare covers, metadata and lyrics off GTK; reject obsolete results. `xmms-classic-krf.10.2` Bound shared thumbnail work and failures across the strip and manager, preserve settled quality on remap. |
| `xmms-classic-krf.11` Visualization delivery | `xmms-classic-krf.11.1` Select the newest due frame from a fixed timestamped ring without per-chunk allocation or audio waits. `xmms-classic-krf.11.2` Share conversions and FFT work per requested format and frame. `xmms-classic-krf.11.3` Stop and reap hosts asynchronously with bounded escalation. `xmms-classic-krf.11.4` Stream latest frames independently of commands while retaining v1 polling. |
| `xmms-classic-krf.12` Santa DJ | `xmms-classic-krf.12.1` Animate by elapsed time without replaying old beats. `xmms-classic-krf.12.2` Cache settings outside paint and handle delayed portal replies. `xmms-classic-krf.12.3` Reduce optional effects under sustained pressure and restore quality on recovery on both GL paths. |
| `xmms-classic-krf.13` Verification | `xmms-classic-krf.13.1` Exercise deterministic checks for self-IPC, wrong-context work, blocking calls and queue limits. `xmms-classic-krf.13.2` Repeat the integrated workload, compare tails, frames, underruns and idle CPU, verify compatibility and report exceptions. |

### Why the work is ordered this way

1. **Startup and plugins precede owner dispatch.** The outbox prerequisite is closed. `xmms-classic-krf.4.3` still depends on `xmms-classic-krf.3.1`, `xmms-classic-krf.3.3` and `xmms-classic-krf.3.4`. A handler that synchronously calls back into the same owner can still block even when socket I/O is nonblocking.
2. **Negotiation can start before multiplexing.** `xmms-classic-krf.5.1` depends on the completed outbox. `xmms-classic-krf.5.2` needs both negotiation and the owner change. A lost reply to Next may mean the track already advanced. Reconnecting alone cannot settle that question.
3. **Accepting edits and persisting them are distinct.** `xmms-classic-krf.6.3` depends on grouped reads and the ordered writer. Acceptance can precede durability. A later write failure must remain visible even after the client exits. `xmms-classic-krf.7.4` also waits for child shutdown, presentation control, save recovery and plugin dialog lifetime handling.
4. **The renderer and transport can evolve separately.** The clock-aligned ring depends on delivered playback identity. Independent streaming needs shared conversions and subscription recovery. Santa DJ's elapsed-time animation depends on the recorded baseline and can proceed before streaming.
5. **The release comparison is still open.** `xmms-classic-krf.13.2` has 12 direct prerequisites. A successful isolated search or renderer test cannot certify the combined workload. The epic retains the process split, classic plugin ABI, v1 clients, skin behavior and both Linux socket modes. It excludes a frontend rewrite and decoder retirement.

## Further research and provenance

`xmms-classic-9oa` is an open comparison with Audacious 4.6.2. Its desktop group `xmms-classic-9oa.8` covers Snap runtimes, plugin selection, skin previews and a possible single native Wayland surface (`xmms-classic-9oa.1`, `xmms-classic-9oa.2`, `xmms-classic-9oa.3`, `xmms-classic-9oa.4`). Its playback group `xmms-classic-9oa.9` covers gain/EQ placement, background metadata and radio (`xmms-classic-9oa.5`, `xmms-classic-9oa.6`, `xmms-classic-9oa.7`). These are research questions. The earlier C ffaudio import used Audacious Plugins **3.2.4**.

The [public architecture page](https://xmms-classic.github.io/architecture.html) originated as an explanation of the responsiveness plan (`xmms-classic-87g`, `xmms-classic-2ws`). Later edits added C examples, the one-track walkthrough, process diagrams and the stalled-client explanation (`xmms-classic-e8s`, `xmms-classic-tvw`, `xmms-classic-v9k`, `xmms-classic-bri`, `xmms-classic-s7d`). The historical framing and source check followed in `xmms-classic-x9u` and `xmms-classic-eid`. `xmms-classic-isg` and `xmms-classic-tlj` document the separate [history article](https://xmms-classic.github.io/history.html). These publication tickets establish where the narrative came from. The implementation tickets and measurements above establish what had changed by the reviewed revision.

[grip]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/General/coverviewerxp/cvr_resize.c#L53-L77
[settle]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/General/coverviewerxp/cvr_resize.c#L129-L143
[prefs]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/measurements/2026-12-26-prefs-menu-driven.md
[input]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/measurements/2026-12-26-input.md
[reference]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/measurements/2026-12-26-reference.md
[jtf]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/measurements/2026-12-26-jtf-search.md
[vis]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/measurements/2026-12-26-visualizers.md
[overhead]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/measurements/2026-12-26-disabled-overhead.md
[bench]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/ffaudio-benchmarks.md
[parity]: https://github.com/xmms-classic/xmms-classic/blob/10a46375fef16d0d1f2019819eb3fb97200c8cd0/docs/parity-validation.md
[268]: https://github.com/xmms-classic/xmms-classic/pull/268
[269]: https://github.com/xmms-classic/xmms-classic/pull/269
[279]: https://github.com/xmms-classic/xmms-classic/pull/279
[287]: https://github.com/xmms-classic/xmms-classic/pull/287
[291]: https://github.com/xmms-classic/xmms-classic/pull/291
[294]: https://github.com/xmms-classic/xmms-classic/pull/294
[298]: https://github.com/xmms-classic/xmms-classic/pull/298
