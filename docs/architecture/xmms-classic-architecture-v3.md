# XMMS Classic architecture

XMMS Classic is a Linux music player based on the C source of XMMS 1.2.11. Development of the original X Multimedia System ended with that release in 2007. Both players use plugins to decode music and send audio to a sound device or a file.

XMMS Classic keeps the playlist, playback controls and skinned windows in the main program. It uses GTK4 for the interface and runs Preferences and some visualizations in separate programs.

*Section 1 covers XMMS 1.2.11. The remaining sections describe [XMMS Classic on 27 December 2026][snapshot], with source links to [the current `main` branch][main]. The performance measurements are from XMMS Classic builds.*

## 1. How XMMS 1.2.11 worked

XMMS 1.2.11 used the GTK+ 1.2 toolkit and the X11 display system. The main window, playlist, equalizer and Preferences all ran in one **process**, a running program with its own memory. The windows shared the same playlist and settings.

The process divided the work among **threads** that could run at the same time. The GTK thread handled mouse clicks and keyboard input. A background thread read track titles and durations. Audio plugins could use their own threads to decode music and keep the sound card supplied with samples.

### Selecting a decoder and playing a track

XMMS 1.2.11 loaded plugins from shared libraries. Each plugin supplied a table of C functions that the player could call. Two types of plugin handled playback: an Input plugin read and decoded the music, and an Output plugin sent it to a device or file.

When a listener started a track, the playlist passed the filename to `input_play()`. This function asked each enabled Input plugin in turn whether it recognized the file. Once a plugin accepted the file, the player gave it a pointer to the selected Output plugin and called `play_file()`.

For an MP3 file, the Input plugin decoded the compressed audio into a sequence of samples. Each sample was a number representing the signal level at a particular instant. This representation is called **PCM**, short for pulse-code modulation. The decoder sent the samples directly to the Output plugin, which buffered them for the audio device or wrote them to a file.

The header `xmms/plugin.h` in the XMMS 1.2.11 source archive defined five plugin types.

| Plugin type | Role in XMMS 1.2.11 | Example |
| --- | --- | --- |
| Input | Decoded files, read track information and handled changes in playback position | Start decoding an MP3 file at the two-minute mark |
| Output | Sent samples to a device or file and reported playback progress | Play through a sound card |
| Effect | Modified samples when called by the Output plugin | Add an echo |
| Visualization | Drew a picture from samples or their frequencies | Display a spectrum analyzer |
| General | Added features outside audio processing | Run a command when the song changed |

```mermaid
flowchart LR
    subgraph P["XMMS 1.2.11 process · GTK+ 1.2 / X11"]
        direction TB
        UI["Player · playlist · EQ · Preferences"] --> PL["Playlist and playback coordination"]
        PL --> IN["Input plugin / decode thread"]
        IN --> OUT["Output plugin / device-specific buffering"]
        OUT --> FX["Effect callbacks"]
        IN -. timestamped PCM .-> V["Visualization plugin"]
        V --> UI
        META["Track information thread"] --> PL
        S["Socket reader"] --> Q["Command queue"] --> UI
    end
    C["wmxmms / external scripts"] -->|Unix socket| S
    OUT --> D["Audio device or file"]
```

*In XMMS 1.2.11 the Output plugin called the effects. The Input plugin could also supply samples with timestamps for visualizations.*

### Playback checks and remote commands

The GTK thread also coordinated track changes. XMMS 1.2.11 scheduled `idle_func()` to run every 10 milliseconds. It checked the playback position, updated the display and notified the playlist when a track ended. The playlist could then advance to the next entry or stop.

External programs communicated with the player through a **Unix socket**, a channel for exchanging messages on the same computer. The Window Maker dock app, `wmxmms`, used it to control playback from a separate process. Scripts could use it to pause playback or request the current song title.

The socket reader handled one complete request at a time. It queued commands that needed the GTK thread. The periodic `idle_func()` used `check_ctrlsocket()` to process those commands.

### Reading track information while the playlist changes

Several threads could access the playlist. A lock prevented one thread from changing the list while another was using it. Holding the lock while reading a song title from disk would have delayed playlist edits until the read finished.

The function `playlist_get_info_entry()` copied the filename, released the lock and read the file. Since the listener could delete the row during the read, the function checked that the entry still existed after it took the lock again.

Decoders could also report a title through `playlist_set_info()`, which updated the main window directly. The call didn't identify which play of a track produced the title. If the listener restarted the same song, the player couldn't distinguish an earlier update from a current one.

## 2. XMMS Classic and its client programs

The main XMMS Classic executable, `xmms-classic`, manages the playlist, playback queue, plugins and skinned windows. Closing the playlist window leaves the queue and current track unchanged.

XMMS Classic also uses two helper programs. `xmms-prefs` displays Preferences or About. Each `xmms-vis` process runs one visualization. Both use an extended version of the Unix socket protocol that XMMS 1.2.11 used for external controls. The shared library `libxmms` supplies the functions for sending requests to the player.

```mermaid
flowchart TB
    subgraph CORE["xmms-classic · X11 / XWayland"]
        direction TB
        UI["GTK4 skinned windows · menus · plugin dialogs"]
        CVR["CoverViewerXP · General plugin"]
        P["Playlist / playback / configuration"]
        N["Playlist and playback notifications"]
        S["Read requests · run commands · send replies"]
        IN["Input plugins"]
        OUT["Output plugins + shared Output/core"]
        V["Prepare visualization frames"]
        UI --> P
        P --> N --> UI
        P --> IN --> OUT
        IN --> V
        CVR -->|asks for track details| S
        S --> P
        S --> V
    end
    PREF["xmms-prefs · Preferences or About"] <-->|Unix socket| S
    HOST["xmms-vis · one visualization"] <-->|frame requests| S
    EXT["wmxmms · command line · other programs"] <-->|libxmms remote API| S
    OUT --> DEVICE["Audio device / WAV file"]
```

Each program has its own memory and handles its own window events. If a visualization running in `xmms-vis` crashes, the player can continue playing. Plugins loaded directly into `xmms-classic` share its memory, so a crash in one of those plugins can stop the player.

### Organizing code into files and processes

XMMS Classic organizes window creation, mouse input, volume control and menus into separate C files. The code in these files runs in the same process and can call functions in the other files directly.

Preferences illustrates what changes when code runs in a separate process. In XMMS 1.2.11, Preferences could read settings directly from the player's memory. In XMMS Classic, `xmms-prefs` requests the settings over the socket and has to handle the possibility that the player exits before replying.

| Task | Source guide |
| --- | --- |
| Select the next song | [Playlist and playback][playlistdocs] |
| Handle a click on a skinned button | [Window drawing and input][skins] |
| Find a decoder | [Plugin loading and selection][plugins] |
| Send samples to the sound card | [Audio processing][pipeline] |
| Pause playback from another program | [Remote control][external] |

## 3. Track selection and playback

XMMS Classic retains the decoder selection rule from XMMS 1.2.11. When a listener double-clicks a row, the [playlist code][playback] selects the entry and calls `input_play()`. The first enabled plugin whose `is_our_file()` function accepts the file gets the track. The [XMMS Classic plugin header][plugin-header] defines the functions the player and plugins use to communicate.

The decoder usually starts a worker thread. It reads the file in chunks, converts the music to PCM and passes the samples to the output. The output keeps some samples ready in a **buffer**, an area of memory from which the device can draw while the decoder works on the next chunk.

```mermaid
flowchart LR
    A["GTK receives a double-click"] --> B["Select track and Input plugin"] --> C["Decode audio"]
    C --> E["Adjust EQ and volume if supported"]
    E --> T["PCM samples"] --> F["Apply output effects and convert samples"] --> R["Buffer samples"] --> D["Device or file"]
    T -.-> V["Audio samples with timestamps"]
    D -. playback position .-> V
    V -.-> U["Built-in or separate visualizer"]
```

The exact order depends on the decoder. For example, the `ffaudio` plugin applies its volume adjustment and supported equalizer settings before it sends samples to the visualizer and output. Effects applied later by the output are audible but absent from the visualization.

### Playback controls and the GTK event loop

GTK runs a loop that handles clicks, redraws and scheduled work. XMMS Classic retains the 10 ms playback check from XMMS 1.2.11. Its [current implementation][idle] checks the playback time, handles errors, detects the end of the track and processes waiting commands.

The 10 ms interval determines when the function is eligible to run. If a plugin spends half a second looking for audio devices on the GTK thread, the next playback check and any pending clicks have to wait. The output thread can continue sending buffered samples to the sound card during that time. Starting the next track requires the GTK thread to run again.

### Applying equalizer settings

In an earlier XMMS Classic build, adjusting the equalizer remotely moved the slider on screen without changing the sound. The mouse handler stored the new value and called `input_set_eq()` to update the decoder. The remote command handler only redrew the slider.

The slider, preset loader and remote controller now call the [same equalizer code][eq]. It limits the value to the allowed range, rounds it to a valid step, stores it, updates the decoder and redraws the control. The preset menu uses the current values to decide which preset to mark. The [equalizer tests][eqtest] cover this shared code.

## 4. Shared audio output for ALSA and Disk Writer

XMMS Classic comes with two outputs. ALSA, the Linux sound system, plays music through an audio device. Disk Writer saves it as a WAV file. Both need to apply effects, convert samples and keep track of how much audio they have written.

In XMMS 1.2.11, ALSA and Disk Writer implemented those steps separately. In XMMS Classic, they share [the code in `Output/core`][output]. Each plugin supplies a small set of functions, called an **adapter**, that tells the shared code how to write to that particular destination.

```mermaid
flowchart TB
    INPUT["Input plugin: write_audio"] --> STAGE["Apply effects and convert samples"]
    STAGE --> CORE["Output/core: buffer audio and track progress"]
    CORE --> OPS["OutputCoreOps: functions supplied by each adapter"]
    OPS --> ALSA["ALSA adapter"] --> HW["Sound device"]
    OPS --> DISK["Disk Writer adapter"] --> WAV["WAV file"]
    TEST["Tests with a simulated device"] -. same pump_once .-> CORE
```

The shared code stores samples in a **ring buffer**. When the read or write position reaches the end of the allocated memory, it wraps back to the beginning.

A device may accept only part of a write. For example, if the output offers 4,096 bytes and the device accepts 1,024, the adapter reports 1,024. The shared code advances the read position by that amount, leaving 3,072 bytes for the next write. Advancing too far would drop samples. Advancing too little would repeat them.

### Handling the end of a track, seeking and errors

The decoder can reach the end of a file while the output still has samples in its buffer. The player needs to distinguish normal completion from a change in playback position or a device failure.

| Event | What the output should do |
| --- | --- |
| The track ends normally | Finish writing the buffered samples. The code calls this draining the buffer. Disk Writer can then finish the WAV file. |
| The listener jumps to another part of the song | Discard the old samples, or flush the buffer, so the listener hears the new position. |
| A device keeps accepting zero bytes | Report a failure so the player can stop waiting for a write that never finishes. |
| The playback clock reaches the end but the device still reports that it's playing | The AAC and `ffaudio` decoders also check the clock so a stuck status flag can't hold up the next track indefinitely. |

The output worker calls [`output_core_pump_once()`][pump] to do one round of work. The [tests][outputtest] call the same function with a simulated device. They can make it accept only part of a request, refuse a write or fail to reopen. A separate playback test checks that the last samples arrive and the playlist advances exactly once.

This [shared implementation][adr4] is a convenience for the built-in outputs. Other Output plugins can still manage their own buffers. Real sound cards also need separate tests, especially when a desktop package limits which devices or volume controls the player can access.

## 5. How one decoder plugin handles several formats

XMMS 1.2.11 used separate Input plugins for MP3 and Ogg Vorbis. The decoding algorithms differed, but both plugins had to open files, handle Pause and Stop, jump to a time in the track, report errors and clean up when the user chose another song.

XMMS Classic keeps those plugins available and offers [`ffaudio`][adr12] as an optional alternative. It uses the FFmpeg libraries to read and decode several formats through a single Input plugin. Its design draws on the C implementation in Audacious Plugins 3.2.4.

```mermaid
flowchart TB
    F["Local file or HTTP(S) URL"] --> P["ffaudio checks the format"]
    P --> IO["Read from disk or a network connection that can be cancelled"]
    IO --> D["FFmpeg finds and decodes the audio track"]
    D --> DSP["Apply ReplayGain and supported EQ settings"]
    DSP --> PCM["16-bit mono or stereo PCM"] --> O["XMMS Classic Output plugin"]
    F -. local files only .-> M["Read tags and artwork"]
    M --> INFO["File Info"]
    M --> ART["CoverViewerXP"]
```

### Checking the container and codec

The **container** describes how a file stores its tracks and other information. The **codec** describes how the audio itself is encoded. An Ogg file can contain Vorbis, Opus or FLAC audio, so the plugin checks both the container and the codec before accepting the file.

The [format checks in `ffaudio`][ffpolicy] accept tested varieties of WAVE, native FLAC, MP3, Ogg Vorbis, raw AAC in ADTS frames, and AAC or ALAC in selected MP4 containers such as M4A. The plugin produces signed 16-bit mono or stereo samples at the source sample rate. Ogg Opus, Ogg FLAC and multichannel audio fall outside that list.

The first enabled plugin to recognize a file gets to handle it. Changing the default can therefore change how the playlist reads a title, which File Info dialog opens and how the equalizer sounds. The [format tests][adr13] generate files with known contents so they can compare decoded samples, check jumps to specific times and see how the plugin handles damaged files.

| XMMS Classic plugin | Checks required before `ffaudio` can replace it |
| --- | --- |
| AAC | ADTS, M4A and ALAC playback, File Info and decoding speed |
| WAV | Unusual sample sizes, floating-point audio and malformed file headers |
| Vorbis | Volume adjustment, comment editing, internet radio and packaged builds |
| mpg123 | MPEG variants, equalizer response, ID3 tags and seeking in files whose bit rate changes |

The [migration plan][ffmigration] keeps the older plugins available while those checks continue. CD audio, tracker music and tone generation have separate jobs and stay outside this work.

### Reading the cover without playing the song

XMMS Classic uses a [separate library for tags and artwork][tags]. It can read the title and embedded cover from a local Opus file even when `ffaudio` declines to play the track. Other supported fields include album artist, disc number and composer.

The library checks the image header before decoding. By default it accepts embedded images up to 4 MiB and 4096 × 4096 pixels. A compressed image can take much more memory once decoded, so the panel still needs to limit how many images it keeps.

MP3 and Vorbis have their own tag writers. Editing a title should leave the audio bytes untouched. Another shared feature, ReplayGain, reads loudness information so the player can adjust the volume when two recordings have very different levels.

### Cancelling a network request

When a listener stops a radio stream, the player may still be looking up the station's network address, connecting to the server or waiting for the first audio data. Stop needs to cancel the operation at any of those stages.

During tests of FFmpeg's built-in network support in XMMS Classic, a server name lookup could delay cancellation. The `ffaudio` plugin now uses its own [network reader][adr15] to handle name lookups and check the server's security certificate and hostname. It supplies bytes to FFmpeg through a set of input functions called AVIO.

A worker opens the stream, follows redirects and handles proxy settings. Stop cancels the work. Before the player unloads the plugin, it waits for the worker to finish so the worker can't call code that has disappeared from memory. Checking a local file for tags or artwork never opens a network connection.

The XMMS Classic network tests covered 39 cases against servers on the same machine, including stalled reads and invalid certificates. Changing song titles, dropped connections and station switching during a reconnect still need separate tests with live stations.

## 6. Why the skinned windows still use X11

XMMS Classic retains the window docking behavior of XMMS 1.2.11. The main window and equalizer can move as a pair. To keep their edges aligned during a drag, the player needs to read and set the position of each window on the screen.

X11 gives applications that control. On a Wayland desktop, the **compositor**, the program that arranges windows and puts them on screen, decides where ordinary windows go. An application can't freely read and set their screen positions.

XMMS Classic therefore uses X11 for the skinned windows. On a Wayland desktop, XWayland provides that support. Preferences, About and separate visualizations don't need to dock, so [their programs][adr6] can use Wayland directly when it's available.

### Why a plugin dialog can open in a different program

The program that loads a plugin also runs its Configure function. When the listener clicks Configure in Preferences, the main player receives a request to open the dialog for a plugin it loaded. A visualization running in `xmms-vis` can open its own dialog in the same way.

[CoverViewerXP][adr10], the panel that displays album art and lyrics, stays inside the player. It needs to move, resize and stack alongside the other skinned windows.

### Scaling skin images and mouse coordinates

In XMMS 1.2.11, the main window and equalizer each measured 275 × 116 skin pixels at normal size. XMMS Classic uses the same coordinates when drawing a scaled skin. At twice the size, a button 20 skin pixels from the left appears 40 pixels from the left on the enlarged image. The mouse handler divides by the same scale to work out which button the listener clicked.

The [drawing code][skins] enlarges the bitmap in whole steps to keep the edges sharp. The monitor can have its own scale as well. If the display already calls for a 2× skin, turning off enlargement should return to 2×. The [scale setting][adr8] uses that starting size and caps enlargement at 3×.

### Aligning windows during a resize

On a fresh installation, the [layout code][layout] can stack the player and equalizer on the left and place a 275 × 232 cover panel on the right. Both columns are exactly 232 skin pixels tall. The 550 × 232 playlist fits underneath.

Dragging the corner of the cover panel uses a different sizing rule. The minimum height is 230 skin pixels and each step adds 29. The first two available heights are 230 and 259, so the listener can't reproduce the initial height of 232 by dragging.

The [proposed resizing rules][adr16] would let the dragged edge line up exactly with a neighbor while leaving the other dimension alone. They also distinguish windows that touch from windows a few pixels apart. Changing the scale should preserve a deliberate gap. These rules still need implementation and tests across resizing, repeated scale changes and restarts.

## 7. Handling requests over the control socket

XMMS Classic acts as a server on a Unix socket. Programs that send requests to it, such as the dock app and command-line controls, are called **clients**. The server reads each command, runs it or queues it for GTK, and sends the appropriate reply.

### Incomplete requests in an earlier XMMS Classic build

Like XMMS 1.2.11, earlier XMMS Classic builds read a complete request from one client before serving the next. In a [test of XMMS Classic on 26 December 2026][reference], a client sent the first byte of a request and waited four seconds. Other clients had to wait for the server to finish reading that request.

In that test, CoverViewerXP requested track information over the same socket every 250 ms. The panel ran inside the player and waited for each reply on the GTK thread. During that wait, GTK couldn't process clicks or redraw the windows.

```mermaid
flowchart LR
    BAD["Incomplete client request"] --> S["Earlier XMMS Classic socket reader waits for the rest"]
    S --> WAIT["CoverViewerXP waits for a reply"] --> UI["GTK cannot handle events"]
    DEC["Decoder"] --> BUF["Output buffer"] --> DEV["Test output keeps receiving samples"]
    HOST["Separate visualizer"] --> S
```

The cover panel waited 3.878 seconds for a reply. The gap between GTK playback checks was 3.894 seconds. A second client waited 4.001 seconds, and a separate visualizer exited after three missed replies.

The test used a simulated output that recorded write times and discarded the samples. It recorded no late writes during the delay. The test didn't measure playback on a physical audio device.

### How XMMS Classic now handles connections

The current server keeps a separate record of the bytes it has received from each client. It uses `poll()`, an operating system call that tells it which connections are ready. If client A has sent one byte and client B has sent a complete request, the server can handle B while it waits for A. This style of event loop is often called a **reactor**.

A client can also send a valid command and then stop reading. The player puts the reply in an **outbox**, a queue of bytes waiting to go out. The socket code sends as much as the connection will accept and keeps track of the rest. GTK can process other events while the reply is pending.

```mermaid
flowchart LR
    A["Client A · partial request"] --> REACTOR["Check which connections are ready"]
    B["Client B · complete request"] --> REACTOR
    REACTOR --> DISPATCH["Choose where to run the command"]
    DISPATCH --> FAST["Handle on the reader thread"]
    DISPATCH --> QUEUE["Queue for GTK"]
    FAST --> OUT["Queue replies"]
    QUEUE --> OUT
    OUT -->|send when ready| B
```

The player limits how much data it keeps for slow clients and how long it waits.

| What the player is waiting for | Limit |
| --- | --- |
| [Incoming requests][reactorh] | Up to 64 pending readers, 1 MiB of data per request and two seconds to finish an incomplete request |
| [Outgoing replies][outboxh] | Up to 256 KiB waiting per connection, 1 MiB waiting in total and two seconds to finish sending |

The outgoing limits count bytes still waiting to go out. A larger reply can pass through as the client reads it. A connection that a client keeps open to stay registered also has different rules from an unfinished request.

### Command order and acknowledgements

Some commands get an acknowledgement as soon as the player puts them in a queue. Others get one only after the work finishes. A command that returns data may need no extra acknowledgement at all. Changing the timing would break programs that rely on the old behavior.

For example, the command-line startup code can clear the playlist and then ask how many tracks remain. If the server acknowledges Clear before the edit takes effect, the count can include the old tracks. Waiting for GTK to complete the edit can also block startup if the GTK loop hasn't started yet. The current [command handler][dispatch] makes an exception for early startup.

The [socket tests][sockettests] run commands through the real server and check the order of the replies. The next problem is how much work GTK takes on at once. It can still work through the entire list of waiting commands while holding a lock. Taking a few commands, releasing the lock and then running them would give mouse and keyboard events a chance between batches.

## 8. Matching updates to the current track

In XMMS 1.2.11, a decoder could report a title after the listener had changed tracks, and the update didn't identify the playback that produced it. XMMS Classic assigns a new ID each time playback starts, even when the listener plays the same file twice:

```text
Play A (41) → Play B (42) → Play A (43)
```

A late title update from playback 41 refers to the same file as playback 43. Checking the ID lets XMMS Classic discard the earlier update.

The built-in decoders store the playback ID and a second value, called an epoch, together in `PlaybackIdentity`. When a decoder sends a title or status update, the [playback code][playnotify] checks that the pair still matches the current playback.

Jumping to another point in a song raises a similar problem. The track is the same, but an update waiting in a queue may describe a moment before the jump. The player changes a separate value, called a **state token**. An update carrying the old token is now out of date.

| Value | Purpose |
| --- | --- |
| Playlist entry ID | Identifies a row even if sorting moves it to another position. |
| Playback ID and epoch | Identify a particular play of the song, including a repeat of the same file. |
| State token | Identifies updates that became obsolete after a change such as a seek. |

XMMS Classic also accepts calls through the older Input plugin interface, which has no playback ID parameter. In that case the player can check which track is current when it receives the call. It can't always tell which track the plugin was working on when it started. The [identity tests][identitytests] cover the stronger checks available to plugins that supply the ID.

### Which updates need to arrive in order

The playlist keeps the list, queue, shuffle order and current entry together. A window can ask for a **snapshot**, a copy of the rows as they looked at one moment. It can draw those rows without holding the playlist lock. When the list changes, [notifications][notify] tell the window to refresh.

Some parts of the player need every update. Others only need the latest value.

| If several updates arrive together | What to keep |
| --- | --- |
| The user presses Next twice | Both commands, in order. |
| The Song Change plugin runs a command for each track | Every track change, even if a song played only briefly. |
| A label shows the current title | Only the latest valid title. |
| A progress bar shows the current position | A recent sample. Current listeners get up to ten updates per second. |
| A visualizer draws a frame | The most recent frame that matches what the listener can hear. Section 11 explains the timing work still needed. |

## 9. Preferences and album artwork

In XMMS Classic, Preferences and CoverViewerXP both request information from the player over the control socket. Preferences runs in `xmms-prefs` and has its own GTK thread. CoverViewerXP runs on the main player's GTK thread, so a delay in the panel can also delay playback controls.

### Reducing the number of settings requests

An earlier version of `xmms-prefs` used 37 exchanges with the player to open Preferences, including requests for six plugin lists and 29 settings. Each ordinary request opened a fresh connection. Pressing OK without making any changes typically sent another 29 requests.

In [ten runs of that version on 26 December 2026][prefmeasure], the median time from opening Preferences through the menu to usable controls was 475.8 ms. The first completed paint took 485.3 ms. After pressing OK, the median wait for the last reply was 285.5 ms without edits and 287.9 ms with edits.

With no edits, the client could send those requests without triggering a file write. In the runs with edits, saving the file took about 0.2 ms on that machine.

Preferences now remembers the values it loaded and [sends only the changes][prefwindow]. It skips fields that the user restored to their original values and fields that failed to load. Enabling or disabling a plugin still takes effect immediately.

The [request code][prefasync] uses `GTask`, a GLib helper that lets a worker wait for the reply and gives the result back to the window's thread. The window can keep responding while the request is in progress. These changes remove unnecessary messages and waiting on the GTK thread. A new set of comparable runs is needed to put a number on the improvement.

### Applying and saving settings

The player can apply a setting in memory before saving it to disk. If the player exits unexpectedly between those steps, the change is lost on restart. A reply confirming that a setting took effect therefore needs to distinguish that step from a successful save.

In XMMS Classic, [saving the configuration][config] also writes the playlist. Two settings for equalizer preset files can still get overwritten by a later save. The proposed design would read related settings together, check a group of edits for conflicts and let one worker save copies in order. If a save fails, the player should keep the last good file and report the problem even if Preferences has already closed.

### Redrawing the cover panel

CoverViewerXP keeps thumbnails, icons and parts of the skin in memory, along with a copy of the assembled window image. When the title or a line of lyrics changes, the panel can redraw just the rectangle containing that text and reuse the existing artwork.

During a resize, the panel scales a smaller copy of the artwork. The [grip handler][grip] applies each new size as the mouse moves. Releasing the mouse restores full-quality scaling. For other kinds of resizing, the [panel waits 120 ms][settle] for the size to settle.

An [earlier XMMS Classic resize experiment][resize-study] timed the same 96 steps before and after an optimization. The median fell from 1,218.8 ms to 321.2 ms. The optimized version combined several mouse movements before resizing. That approach caused frame timing warnings, so the current panel applies each new size immediately. The published timings cover only the earlier implementation.

The [panel's timer][cvrtick] still requests the filename, title and position over the socket every 250 ms. Because these are separate requests, a track change between replies can leave the panel with the title of one song and the filename of another.

The plan is to give the panel a local snapshot and [load artwork][cvrcovers] on a worker. Before showing a result, GTK would check that the panel is still open and that the playback ID still matches. Even if a worker finishes too late to cancel, a cover from play 41 should never appear on play 43.

## 10. Searching large playlists

An empty query in Jump to File matches the entire playlist. An earlier XMMS Classic build created a row of controls for every match on the main thread, including rows outside the visible area. In a [test of that build with 100,000 entries][reference], the dialog took 5.57 seconds to open with playback stopped and 7.24 seconds with playback and a visualizer running.

```mermaid
flowchart LR
    K["User types"] --> Q["Keep the latest query"] --> W["One search worker"]
    M["Playlist snapshot and entry IDs"] --> W
    W --> R["Matching entries"] --> V["GtkListView builds visible rows"]
    V --> A["Jump or Queue finds the entry by ID"]
```

XMMS Classic now uses one worker to [prepare a copy of the playlist][jtfprepare], [find and sort matches][jtfsearch] and drop searches that a newer query has replaced. While it works, GTK can accept the next keystroke. A [list of results][jtfmodel] supplies entries to `GtkListView`, which creates controls only as it needs them for display.

Each result keeps the playlist entry ID. For example, inserting ten tracks at the top of the playlist moves the song at position 842 to position 852. Jump and Queue look up the current position by ID when the user activates the result.

In a [test of the worker-based search with 100,000 entries][jtfmeasure], the slowest of seven keystroke handlers took 15 microseconds to submit a search. A query with three matches finished in 93.052 ms. After playlist edits, refreshing the results to show eight matches took 58.814 ms.

The later test measured searches in an open dialog. Comparing opening times would require repeating the earlier test under the same conditions.

## 11. Keeping visualizations in time with the music

The **playback clock** reports which part of the music is audible. The **display clock** determines when the window can draw another frame. Since the decoder works ahead of the sound card, the most recently decoded samples can represent music that hasn't played yet.

For example, at a playback position of 1,000 ms, a visualizer might have frames for 990, 1,010 and 1,030 ms. The frame at 990 ms is the most recent one that doesn't run ahead of the audio.

### How XMMS Classic delivers frames

XMMS 1.2.11 loaded visualization plugins into the player process and sent them samples or frequency data through the `VisPlugin` interface. XMMS Classic still supports that interface. It also supports a second interface for visualizations that run in `xmms-vis`, a separate program that opens a window, loads one module and [calls its drawing functions][visabi].

```mermaid
flowchart LR
    PCM["Decoder PCM"] --> FRAME["Player prepares a frame"]
    CLOCK["Playback position"] -. timing .-> FRAME
    FRAME --> LEGACY["In-process analyzer or VisPlugin"]
    FRAME --> SOCK["CMD_VIS_FRAME"] --> POLL["Worker requests a frame"]
    POLL --> BOX["Keep one reply"] --> G["GTK schedules a redraw"] --> GL["Draw with OpenGL or display pixels"]
```

A worker in `xmms-vis` repeatedly requests a [frame from the player][visframe]. It has space for one waiting reply. When a newer reply arrives, it replaces the previous one. When GTK is ready to draw, it picks up the latest reply. A slow visualizer can skip frames without building up a queue of old pictures.

The [player starts and stops these programs][adr7]. Closing Preferences leaves them running. Closing a visualization normally removes it from the list to open next time. Quitting the entire player preserves that list so the same visualizations can return on restart.

In an earlier XMMS Classic build, a drawing error in Blur Scope stopped the player on the second frame because the plugin ran in the player process. A similar crash in `xmms-vis` would close only that visualization.

### Drawing time and time between frames

In an [XMMS Classic test of Santa DJ][vismeasure] using software rendering, the first OpenGL drawing call took 639.577 ms. Later calls took a median of 11.280 ms. The median time between one call finishing and the next finishing was 39.024 ms. Timing only the drawing code misses the time between calls.

The worker also replaced 123 waiting replies before GTK picked them up. That counts how often new data replaced old data in memory. It can't tell us how many pictures the monitor displayed.

The proposed design would keep a short history of frames with timestamps and use the playback clock to choose among them, as in the 990 ms example. Seeking would clear old frames. Visualizers that need the same frequency calculation could share the result, and a dedicated stream could deliver frames without a fresh request for each one. The display clock could keep the animation moving between audio updates.

## 12. Build tools and plugin compatibility

XMMS 1.2.11 used Autotools, Make and Libtool. XMMS Classic initially used the same tools and [switched to Meson and Ninja][buildmigration] in December 2026. The compatibility tests compared XMMS Classic builds from before and after the changes.

For a compiled plugin to work, the player and plugin must agree on how to pass function arguments and lay out C structures in memory. These rules form the **application binary interface**, or ABI. Keeping that interface compatible lets an existing plugin call the player without recompiling.

When XMMS Classic switched to GLib's module loader, the compatibility tests compared 906 functions and other names the player made available to plugins. The tests loaded the same prebuilt tone generator in both XMMS Classic builds and checked that cleanup ran exactly once. A separate comparison checked 143 names in `libxmms`, ten public header files and the library name `libxmms.so.1`.

Those checks cover the binaries tested. A plugin built for XMMS 1.2.11 that opens a GTK+ 1.2 dialog still depends on that toolkit, even if its audio functions match the XMMS Classic interface.

### What changed for developers

Separate build directories let two copies of the player use their own plugins, settings and sockets. A developer can test a decoder without accidentally loading the system copy. The [test suite][testing] can use generated music files, simulated devices and private X11 displays to reproduce problems on a machine without a sound card or desktop session.

The [build comparison][parity] used both build systems on XMMS Classic. Configuring Meson took about 16% of the time Autotools took. Rebuilding with no changes took 20% to 23% of the old time. Changing a shared header took 10% to 15% longer because the new build also rebuilt test programs that depended on it.

### Why the installed package needs its own tests

An earlier Snap package of XMMS Classic let the player create its socket but prevented it from listening for and accepting connections. Testing only the socket creation missed the problem. The package needed permission to listen, and the test needed a second program to connect.

In an XMMS Classic AppImage, the host's PipeWire configuration changed which ALSA module the player tried to use. The module it selected wasn't available inside the package. Checking the effective audio settings with and without a running sound server helped catch that problem.

The [XMMS Classic build and test guide][buildtest] describes the checks for installed plugins, packaged builds and the C code.

## 13. How to measure responsiveness

The XMMS Classic measurements distinguish time spent waiting for GTK from time spent running a function. For example, if a click waits 300 ms and its handler runs in 2 ms, a timer inside the handler reports only 2 ms. The listener has already waited more than 300 ms, and the window may still have to redraw.

| Measurement | What to record |
| --- | --- |
| Time waiting for GTK | From the input event to the start of its handler |
| Time in the handler | From the start of the function until it returns |
| Time to open Preferences | From the menu action until the controls accept input |
| Drawing time | From the redraw request until GTK finishes painting |
| Audio interruptions | Whether the audio device ran out of samples while the user interacted with the player |

The optional `XMMS_TRACE` setting records events with timestamps, one JSON record per line. With tracing disabled, the player creates no trace file. A [comparison of ten paired runs][overhead] found median differences of 0.33 ms when opening Preferences and 0.92 ms over twenty window toggles. Both were within the variation seen in that test.

### Test conditions and proposed targets

Most of the December 2026 tests used a Ryzen 5 3600, GTK 4.24.1, GLib 2.90.0 and Xvfb, which simulates an X11 display in memory. The combined workload used a repeated test WAV file and an output that checked write timing. These experiments measured delays within XMMS Classic. They didn't measure physical display timing, real audio hardware or XMMS 1.2.11 performance.

One proposed target for XMMS Classic is visible feedback within 50 ms for 95% of ordinary input events. In measurement reports, that's a **95th percentile**, or p95, below 50 ms. Other proposed targets include usable dialogs within 100 ms at p95 and ordinary actions within 200 ms at p99.

For continuous motion the budget depends on the screen. At 60 Hz there's about 16.67 ms between frames. At 120 Hz there's only 8.33 ms. The goal is to deliver at least 99% of intended frames on time and avoid running out of audio because the interface is busy. Another goal is to use less than 1% of one CPU core across all XMMS Classic processes when stopped and idle.

### Repeating an experiment

Run the same actions on the same machine before and after a change. Try the individual actions first, then combine them. For example, start playback, open the cover panel, run a visualizer and search a large playlist. Leave a socket request unfinished and check whether a second client can pause the player. Then hide the windows and check that the next track starts.

The [measurement reports][measurements] describe the test environments and options. These commands build the player, run several measurements and exercise the relevant tests:

```sh
just build
sh tools/measure-prefs.sh 10
python3 tools/measure-input.py
sh tools/measure-vis.sh
just test test-output-core test-playlist-model test-playlist-identity \
  test-ctrlsocket test-ctrlproto test-jtf-search test-jtf-search-ui
```

## 14. Planned changes to XMMS Classic

As of 27 December 2026, XMMS Classic handles socket connections independently but can still process the entire queue of waiting commands in one turn of the GTK loop. The proposed change to smaller batches depends on changes to startup, CoverViewerXP and the Song Change plugin.

```mermaid
flowchart TD
    BASE["Completed: independent socket reads, queued replies, playback IDs and tracing"]
    START["Apply startup edits locally"] --> DRAIN["Run a few commands per turn"]
    COVER["Give the cover panel local updates"] --> DRAIN
    SONG["Deliver every Song Change event"] --> DRAIN
    BASE --> DRAIN
    BASE --> V2["Agree on supported commands"]
    DRAIN --> MUX["Overlap independent requests and preserve command order"]
    V2 --> MUX
    SNAP["Read related settings together"] --> APPLY["Check edits together"]
    SAVE["Save changes in order"] --> APPLY
    BASE --> RING["Select frames by playback time"]
    FFT["Share frequency calculations"] --> STREAM["Send frames on a separate stream"]
    SUB["Recover missed updates"] --> STREAM
    DRAIN --> RELEASE["Test the changes together"]
    APPLY --> RELEASE
    STREAM --> RELEASE
```

### Local playback updates and remote commands

Before GTK starts taking commands in small batches, the player needs to stop sending itself requests that only GTK can answer. Startup edits can happen locally. CoverViewerXP can read a snapshot. Song Change needs a notification for every track transition so that a quick skip doesn't suppress an action.

The next version of the control protocol could keep one connection open and give each request an ID. Client and server would agree on which features they support. Independent requests could overlap, while related ones, such as Clear followed by a playlist count, would still run in order. Existing clients would keep using the current protocol.

If the connection drops after a client sends Next, the player may already have advanced. Repeating the command could skip a second song. On reconnecting, the client would need to check whether the player restarted and which track is current before deciding whether to retry.

### Saving settings and playlists

Reading related settings together gives Preferences a record of what the user saw before editing. The player could compare that copy with its current values, preserve unrelated changes and report conflicting edits. Saving in order would keep an older copy from overwriting a newer one.

Two running players should also keep separate playlists. Changing the selected output should have a predictable effect on a playing track, and quitting should give the player a chance to finish important saves and report failures.

### Background work and visualization timing

The proposed directory import would use a worker to discover files, then let the player add them in small, ordered groups. Between groups the player could handle a cancellation, a playlist edit or the end of a track. Artwork loading and slow plugin checks need similar care.

Visualizations need a way to recover missed updates before they can rely on a continuous stream of frames. A separate proposal for Santa DJ would calculate the animation position from elapsed time. If drawing a frame took longer than expected, the next frame would show the position for the current time.

Testing these changes together requires repeating the same workload before and after each change. The combined test should measure search response, drawing time and audio delivery while the player decodes music, loads artwork and runs a visualization.

---

## Source notes and further reading

For XMMS Classic, start with the [developer's architecture guide][arch] and the [guides to individual parts of the player][archindex]. The [design decisions][adrs] cover both implemented and proposed changes. The [decoder benchmarks][bench] and [responsiveness measurements][measurements] record the XMMS Classic versions and workloads behind the numbers.

The historical comparison uses the XMMS 1.2.11 source archive, particularly `xmms/plugin.h`, `xmms/input.c`, `xmms/playlist.c`, `xmms/controlsocket.c` and the ALSA and Disk Writer plugins. The archive's SHA-256 checksum is `3659739ce565228dd5625d60c02c77d2d93271eb3cf5263942ecfe8ec3c3643f`. For the history of the player and its forks, see [The story of XMMS](https://xmms-classic.github.io/history.html).

[snapshot]: https://github.com/xmms-classic/xmms-classic/tree/10a46375fef16d0d1f2019819eb3fb97200c8cd0
[main]: https://github.com/xmms-classic/xmms-classic/tree/main
[plugin-header]: https://github.com/xmms-classic/xmms-classic/blob/main/xmms/plugin.h
[arch]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/ARCHITECTURE.md
[archindex]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/architecture/README.md
[plugins]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/architecture/plugin-system.md
[external]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/architecture/external-control.md
[idle]: https://github.com/xmms-classic/xmms-classic/blob/main/xmms/mainwin_idle.c
[playback]: https://github.com/xmms-classic/xmms-classic/blob/main/xmms/playlist_playback.c
[pipeline]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/architecture/processing-pipeline.md
[eq]: https://github.com/xmms-classic/xmms-classic/blob/main/xmms/eq_state.c
[eqtest]: https://github.com/xmms-classic/xmms-classic/blob/main/tests/test-eq-state.c
[adr4]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/adr/0004-output-core-owns-the-pipeline.md
[output]: https://github.com/xmms-classic/xmms-classic/blob/main/Output/core/output_core.c
[pump]: https://github.com/xmms-classic/xmms-classic/blob/main/Output/core/output_pump.c
[outputtest]: https://github.com/xmms-classic/xmms-classic/blob/main/tests/test-output-core.c
[adr12]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/adr/0012-unified-ffaudio-input.md
[adr13]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/adr/0013-ffaudio-format-support.md
[adr15]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/adr/0015-ffaudio-network-transport.md
[ffmigration]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/ffaudio-migration.md
[ffpolicy]: https://github.com/xmms-classic/xmms-classic/blob/main/Input/ffaudio/policy.c
[tags]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/audio-tags.md
[adr6]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/adr/0006-aux-windows-as-control-clients.md
[adr8]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/adr/0008-baseline-relative-skin-scale.md
[adr10]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/adr/0010-coverviewerxp-as-in-process-general-plugin.md
[adr16]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/adr/0016-shared-window-layout.md
[skins]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/architecture/skinned-windows.md
[layout]: https://github.com/xmms-classic/xmms-classic/blob/main/xmms/skinnedwin_layout.c
[reference]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/measurements/2026-12-26-reference.md
[reactorh]: https://github.com/xmms-classic/xmms-classic/blob/main/xmms/control_reactor.h
[outboxh]: https://github.com/xmms-classic/xmms-classic/blob/main/xmms/control_outbox.h
[dispatch]: https://github.com/xmms-classic/xmms-classic/blob/main/xmms/control_dispatch.c
[sockettests]: https://github.com/xmms-classic/xmms-classic/blob/main/tests/test-ctrlserver-dispatch.c
[playlistdocs]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/architecture/playlist-and-streaming.md
[notify]: https://github.com/xmms-classic/xmms-classic/blob/main/xmms/playlist_notify.c
[playnotify]: https://github.com/xmms-classic/xmms-classic/blob/main/xmms/playback_notify.c
[identitytests]: https://github.com/xmms-classic/xmms-classic/blob/main/tests/test-playlist-identity.c
[prefmeasure]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/measurements/2026-12-26-prefs-menu-driven.md
[prefasync]: https://github.com/xmms-classic/xmms-classic/blob/main/prefs/prefs_client_async.c
[prefwindow]: https://github.com/xmms-classic/xmms-classic/blob/main/prefs/prefs_window_async.c
[config]: https://github.com/xmms-classic/xmms-classic/blob/main/xmms/mainwin_config.c
[cvrtick]: https://github.com/xmms-classic/xmms-classic/blob/main/General/coverviewerxp/cvr_dirty.c
[cvrcovers]: https://github.com/xmms-classic/xmms-classic/blob/main/General/coverviewerxp/cvr_covers.c
[grip]: https://github.com/xmms-classic/xmms-classic/blob/main/General/coverviewerxp/cvr_resize.c
[settle]: https://github.com/xmms-classic/xmms-classic/blob/main/General/coverviewerxp/cvr_resize.c
[resize-study]: https://github.com/xmms-classic/xmms-classic/pull/268
[jtfprepare]: https://github.com/xmms-classic/xmms-classic/blob/main/xmms/jtf_prepare.c
[jtfsearch]: https://github.com/xmms-classic/xmms-classic/blob/main/xmms/jtf_search.c
[jtfmodel]: https://github.com/xmms-classic/xmms-classic/blob/main/xmms/jtf_result_model.c
[jtfmeasure]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/measurements/2026-12-26-jtf-search.md
[visabi]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/architecture/vis-client-abi.md
[adr7]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/adr/0007-player-core-owns-the-vis-client-lifecycle.md
[visframe]: https://github.com/xmms-classic/xmms-classic/blob/main/xmms/vis_frame.c
[vismeasure]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/measurements/2026-12-26-visualizers.md
[buildmigration]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/BUILD-MIGRATION.md
[buildtest]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/architecture/build-and-test.md
[testing]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/TESTING.md
[overhead]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/measurements/2026-12-26-disabled-overhead.md
[measurements]: https://github.com/xmms-classic/xmms-classic/tree/main/docs/measurements
[adrs]: https://github.com/xmms-classic/xmms-classic/tree/main/docs/adr
[bench]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/ffaudio-benchmarks.md
[parity]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/parity-validation.md
