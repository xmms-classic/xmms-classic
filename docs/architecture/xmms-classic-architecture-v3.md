# XMMS Classic architecture

XMMS Classic is a Linux music player based on XMMS 1.2.11, the final version of the original X Multimedia System. Both players use plugins to decode music and send audio to a sound device or a file.

XMMS Classic keeps the playlist, playback controls and skinned windows in the main program. It uses GTK4 for the interface and runs Preferences and some visualizations in separate programs.

## 1. How XMMS 1.2.11 worked

Released in 2007, XMMS 1.2.11 used the GTK+ 1.2 toolkit and the X11 display system. The main window, playlist, equalizer and Preferences all ran in one **process**, a running program with its own memory. The windows shared the same playlist and settings.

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

The exact order depends on the decoder. The [`ffaudio` plugin][ffplugin] sets aside samples for visualization after adjusting the volume and before applying the equalizer. It sends those samples to the visualizer first, then calls `write_audio()` with the audio for playback. The listener hears the equalizer and output effects, but neither changes the visualization.

### Playback controls and the GTK event loop

GTK runs a loop that handles clicks, redraws and scheduled work. XMMS Classic retains the 10 ms playback check from XMMS 1.2.11. Its [current implementation][idle] checks the playback time, handles errors, detects the end of the track and processes waiting commands.

The 10 ms interval determines when the function is eligible to run. If GTK is still processing another event, the playback check waits. The output thread can continue sending buffered samples to the sound card during that time. Starting the next track requires the GTK thread to run again.

### How GTK detects the end of a track

The `ffaudio` decoder thread in XMMS Classic sets a flag in the plugin when it reaches the end of the file. It then waits for a seek or a stop. The output worker can still have music left to play.

```mermaid
sequenceDiagram
    accTitle: Two playback checks after the last file read
    participant D as Decoder thread
    participant P as ffaudio plugin
    participant G as GTK thread
    D->>P: Set end-of-file flag
    Note over D: Wait for a command
    G->>P: Check playback time
    P-->>G: Still playing at 2:59
    G->>P: Check again
    P-->>G: Track finished (-1)
    Note over G: Start next track
```

Both playback checks run on the GTK thread. Its `input_get_time()` call reads the flag through the plugin's `get_time()` function without waking the decoder. While the output is still playing, the plugin returns the playback position in milliseconds. Once playback finishes, it returns `-1`. The [playlist code][playback] stops the old decoder and, if playback should continue, selects and starts the next track.

### Applying equalizer settings

The slider, preset loader and remote controller call the [same equalizer code][eq]. It clamps the value to −12 to +12 dB, stores full decimal precision and rounds only the slider knob position for display. It then calls `input_set_eq_db()` to update the decoder through its native decibel extension or legacy callback and redraws the control. The preset menu marks the preset that matches the current values within 0.001 dB per control.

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
```

### How the decoder and output worker share a buffer

During buffered playback, the decoder thread runs the output effects and writes the resulting samples to a **ring buffer**, an area of memory it shares with the output worker. The decoder advances the write position and the worker advances the read position. Each position wraps back to the beginning when it reaches the end of the buffer.

```mermaid
sequenceDiagram
    accTitle: A device accepts part of a block of audio
    participant D as Decoder thread
    participant B as Ring buffer
    participant W as Output worker
    D->>B: Store 4,096 bytes
    B->>W: 4,096 bytes available
    Note over D: Decode next block
    Note over W: Write 1,024 bytes
    W->>B: Advance by 1,024 bytes
    Note over B: 3,072 bytes left
```

In this example, the [output worker][pump] offers the device 4,096 bytes, but the device accepts only 1,024. The worker advances the read position by that amount so the next write starts at the first byte the device hasn't accepted. Meanwhile, the decoder can fill the space the worker has freed.

### Handling the end of a track, seeking and errors

The decoder can reach the end of a file while the output still has samples in its buffer. The player needs to distinguish normal completion from a change in playback position or a device failure.

| Event | What the output should do |
| --- | --- |
| The track ends normally | Finish writing the buffered samples. The code calls this draining the buffer. Disk Writer can then finish the WAV file. |
| The listener jumps to another part of the song | Discard the old samples, or flush the buffer, so the listener hears the new position. |
| A device keeps accepting zero bytes | Report a failure so the player can stop waiting for a write that never finishes. |
| The playback clock reaches the end but the device still reports that it's playing | The AAC and `ffaudio` decoders also check the clock so a stuck status flag can't hold up the next track indefinitely. |

The output worker calls [`output_core_pump_once()`][pump] to do one round of work. The [shared implementation][adr4] is optional for other Output plugins, which can manage their own buffers.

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

The `ffaudio` plugin uses its own [network reader][adr15] to look up server addresses and check the certificate and hostname for HTTPS connections. It supplies bytes to FFmpeg through a set of input functions called AVIO.

A worker opens the stream, follows redirects and handles proxy settings. Stop cancels the work. Before the player unloads the plugin, it waits for the worker to finish so the worker can't call code that has disappeared from memory. Checking a local file for tags or artwork never opens a network connection.

The [remaining radio work][ffmigration] includes reading song titles as the station updates them and reconnecting automatically when a stream drops.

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

The [planned resizing rules][adr16] would let a dragged edge line up with a neighbor without changing the other dimension. The [planned window restoration rules][adr17] would preserve the same layout across scale changes and restarts, including deliberate gaps between windows.

## 7. Handling requests over the control socket

XMMS Classic acts as a server on a Unix socket. Programs that send requests to it, such as the dock app and command-line controls, are called **clients**. The server reads each command, runs it or queues it for GTK, and sends the appropriate reply.

### How XMMS Classic handles connections

The server keeps a separate record of the bytes it has received from each client. It uses `poll()`, an operating system call that tells it which connections are ready. If client A has sent part of a request, the server can still handle a complete request from client B.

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

When a client sends Pause, the socket reader puts the command in a queue for the GTK thread. The reader sends one acknowledgement through the outbox. It confirms that the command entered the queue. GTK can apply Pause before or after the client receives that reply.

```mermaid
sequenceDiagram
    accTitle: A remote client receives a reply before playback pauses
    participant C as Client
    participant R as Socket reader
    participant G as GTK thread
    C->>R: Send Pause
    R-)G: Queue Pause
    R-->>C: Command queued
    Note over G: Check the queue
    Note over G: Pause playback
```

Clear works differently. The command-line startup code can clear the playlist and then ask how many tracks remain. The player acknowledges Clear after the edit so the count reflects the change. Before GTK starts processing the queue, the [command handler][dispatch] lets the reader make the edit itself. Commands that return data can send a single reply without a separate acknowledgement.

GTK can process the entire queue of waiting commands while holding a lock. During that time, mouse and keyboard events have to wait. Any change to how GTK schedules this work must preserve the [order of replies][sockettests].

## 8. Matching updates to the current track

XMMS Classic assigns a new ID each time playback starts, even when the listener plays the same file twice. For example, if the listener skips from song A to song B and then returns to A, the two plays of A have different IDs.

```mermaid
flowchart TB
    FIRST["Song A · ID 41"] --> NEXT["Song B · ID 42"] --> CURRENT["Song A · ID 43"]
    FIRST -.-> LATE["Late title for ID 41"]
    LATE --> DROP["Discard: current ID is 43"]
    CURRENT --> TITLE["Title for ID 43"] --> SHOW["Display the current title"]
```

The built-in decoders store the playback ID and a second value, called an epoch, together in `PlaybackIdentity`. When a decoder sends a title or status update, the [playback code][playnotify] checks that the pair still matches the current playback. It discards an update for ID 41 even though the filename matches the track playing under ID 43.

Jumping to another point in a song raises a similar problem. The track is the same, but an update waiting in a queue may describe a moment before the jump. The player changes a separate value, called a **state token**. An update carrying the old token is now out of date.

| Value | Purpose |
| --- | --- |
| Playlist entry ID | Identifies a row even if sorting moves it to another position. |
| Playback ID and epoch | Identify a particular play of the song, including a repeat of the same file. |
| State token | Identifies updates that became obsolete after a change such as a seek. |

XMMS Classic also accepts calls through the older Input plugin interface, which has no playback ID parameter. In that case the player can check which track is current when it receives the call. It can't always tell which track the plugin was working on when it started. The [identity tests][identitytests] cover the stronger checks available to plugins that supply the ID.

### Playlist snapshots and notifications

The playlist keeps the list, queue, shuffle order and current entry together. A window can ask for a **snapshot**, a copy of the rows as they looked at one moment. It can draw those rows without holding the playlist lock. When the list changes, [notifications][notify] tell the window to refresh.

### Filling in a missing title

As in XMMS 1.2.11, the [playlist information thread][info] in XMMS Classic copies a filename while it holds the playlist lock. It releases the lock before asking an Input plugin to read the file, so the listener can still edit the playlist.

```mermaid
sequenceDiagram
    accTitle: Updating a playlist row after reading the file
    participant P as Playlist
    participant I as Playlist worker
    participant G as GTK thread
    P->>I: Copy of filename
    Note over I: Read file tags
    I->>P: Check entry still exists
    I->>P: Store title and length
    I-)G: Queue a refresh
    Note over G: Redraw playlist
```

The thread takes the lock again before checking the entry. If the listener deleted the row, the thread discards the result. Otherwise it stores the new information, releases the lock and asks GTK to refresh the playlist.

### Tracking every song change

A title label only needs the latest valid title. The Song Change plugin has a different requirement. It runs a command for each track change, so it needs every transition in order. XMMS Classic records each start, stop and end transition locally and queues them for Song Change in order, including a track that starts and ends before the previous update is handled. See [remote control][external] for the listener and action boundary.

## 9. Preferences and album artwork

In XMMS Classic, Preferences requests information from the player over the control socket. Preferences runs in `xmms-prefs` and has its own GTK thread. CoverViewerXP runs on the main player's GTK thread and consumes local playback notifications, so its track, position and button updates do not query the socket.

### Reading and editing settings

When Preferences opens, it requests the plugin lists and current settings. The [request code][prefasync] uses `GTask`, a GLib helper that lets a worker wait for the reply and returns the result to the window's thread. The window can keep responding while the request is in progress.

Preferences remembers the values it loaded and [sends only the changes][prefwindow]. It skips fields that the user restored to their original values and fields that failed to load. Enabling or disabling a plugin takes effect immediately.

### Applying and saving settings

The player can apply a setting in memory before saving it to disk. If the player exits unexpectedly between those steps, the change is lost on restart. XMMS Classic [saves the configuration][config] and the default playlist separately: unrelated settings saves do not walk or rewrite the playlist, while playlist edits and a change to the metadata format schedule an ordered background save. Equalizer configuration and preset stores use ordered background writes with atomic replacement, a one-time `.pre-db-v1.bak` backup before legacy migration, and a shared profile lock that preserves newer curves.

### Redrawing the cover panel

CoverViewerXP keeps thumbnails, icons and parts of the skin in memory, along with a copy of the assembled window image. When the title or a line of lyrics changes, the panel can redraw just the rectangle containing that text and reuse the existing artwork.

During a resize, the panel scales a smaller copy of the artwork. The [grip handler][grip] applies each new size as the mouse moves. Releasing the mouse restores full-quality scaling. For other kinds of resizing, the [panel waits 120 ms][settle] for the size to settle.

CoverViewerXP receives the current metadata, playlist-list changes, playback-state changes and rate-limited position updates through local notifications. The panel's timer handles title scrolling and slideshow timing, not socket requests, so title and position cannot come from different tracks.

## 10. Searching large playlists

An empty query in Jump to File matches the entire playlist. XMMS Classic uses a background thread to search the list and lets GTK create controls only for the rows it needs to display.

```mermaid
flowchart LR
    K["User types"] --> Q["Keep the latest query"] --> W["One search worker"]
    M["Playlist snapshot and entry IDs"] --> W
    W --> R["Matching entries"] --> V["GtkListView builds visible rows"]
    V --> A["Jump or Queue finds the entry by ID"]
```

One worker [copies the playlist][jtfprepare], [finds and sorts matches][jtfsearch] and drops searches that a newer query has replaced. While it works, GTK can accept the next keystroke. The worker's results populate a [list model][jtfmodel] that supplies entries to `GtkListView`.

Each result keeps the playlist entry ID. For example, inserting ten tracks at the top of the playlist moves the song at position 842 to position 852. Jump and Queue look up the current position by ID when the user activates the result.

## 11. Keeping visualizations in time with the music

The **playback clock** reports which part of the music is audible. The **display clock** determines when the window can draw another frame. Since the decoder works ahead of the sound card, the most recently decoded samples can represent music that hasn't played yet.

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

### When two frames arrive between redraws

A worker in `xmms-vis` repeatedly requests a [frame from the player][visframe] over the control socket. The worker and the GTK thread in `xmms-vis` share [space for one frame][visworker]. If the worker receives frame B before GTK takes frame A, it replaces A with B.

```mermaid
sequenceDiagram
    accTitle: The visualizer skips a frame
    participant W as Polling worker
    participant S as Shared slot
    participant G as GTK thread
    W->>S: Store frame A
    W->>S: Replace A with B
    S->>G: Frame B
    Note over G: Draw frame B
```

The player continues sending audio to the device while the visualizer waits for its next redraw.

The [player starts and stops these programs][adr7]. Closing Preferences leaves them running. Closing a visualization normally removes it from the list to open next time. Quitting the entire player preserves that list so the same visualizations can return on restart.

## 12. Build tools and plugin compatibility

XMMS Classic uses [Meson and Ninja][buildtest] to build the player, its helper programs, `libxmms` and the plugins. At startup, the player uses GLib's module loader to open [plugin libraries][plugins] and retrieve their function tables.

For a compiled plugin to work, the player and plugin must agree on how to pass function arguments and lay out C structures in memory. These rules form the **application binary interface**, or ABI. Keeping that interface compatible lets an existing plugin call the player without recompiling.

Plugins also depend on libraries they use directly. A plugin built for XMMS 1.2.11 that opens a GTK+ 1.2 dialog still needs that toolkit, even if its audio functions match the XMMS Classic interface.

## 13. XMMS Classic implementation status

| Area | In the current player | Remaining work |
| --- | --- | --- |
| Audio | ALSA and Disk Writer share the output code. The optional `ffaudio` plugin handles several formats. | Verify playback, seeking, tags and equalizer behavior for each format before replacing individual decoders. |
| Skinned windows | The windows dock and scale. The cover panel resizes in fixed steps. | Let a dragged edge align with a neighboring window and preserve the layout across scale changes and restarts. |
| Remote commands | The socket reader handles connections independently. GTK wakes for bounded command batches and yields to input and painting. Startup edits, cover panel updates and Song Change transitions are local. | Validate sustained multi-client load across the desktop. |
| Track updates | Built-in decoders identify each playback. The cover panel receives metadata, position, list and state notifications; Song Change receives ordered transitions. | None in this area. |
| Preferences | The settings window waits for replies on a worker and sends only changed fields. | Check related edits together, detect conflicts and save changes in order. |
| Playlists | Jump to File searches a copy of the playlist on a worker. | Scan directories in the background and add files in small groups. |
| Visualizations | Each `xmms-vis` process requests frames and keeps the latest reply. | Select frames by playback time and deliver them over a dedicated stream. |

## 14. Implementing the remaining changes

GTK wakes for bounded command batches and returns to window events between them. Startup edits, cover panel updates and Song Change transitions use local APIs. Work on settings and visualizations can proceed separately.

```mermaid
flowchart TD
    DRAIN["Run a few commands per turn"] --> MUX["Overlap independent requests and preserve command order"]
    V2["Agree on supported commands"] --> MUX
    SNAP["Read related settings together"] --> APPLY["Check edits together"]
    SAVE["Save changes in order"] --> APPLY
    FFT["Share frequency calculations"] --> STREAM["Send frames on a separate stream"]
    RING["Select frames by playback time"] --> STREAM
    SUB["Recover missed updates"] --> STREAM
    MUX --> RELEASE["Test the changes together"]
    APPLY --> RELEASE
    STREAM --> RELEASE
```

### Local playback updates and remote commands

The main player applies its own startup playlist edits directly. A command-line invocation that finds an existing player still sends commands to that player over the socket.

CoverViewerXP reads the filename, title and playback position from local notifications. Before displaying updated artwork, GTK checks that the panel is still open and the playback ID still matches. Song Change receives a notification for each track transition, even when the listener skipped several tracks in quick succession.

With those local requests removed, GTK can take a few commands from the queue, release the lock and run them in order. It can then process input and redraw windows before taking the next batch.

The next version of the control protocol could keep one connection open and give each request an ID. Client and server would agree on which features they support. Independent requests could overlap, while related ones, such as Clear followed by a playlist count, would still run in order. Existing clients would keep using the current protocol.

If the connection drops after a client sends Next, the player may already have advanced. Repeating the command could skip a second song. On reconnecting, the client would need to check whether the player restarted and which track is current before deciding whether to retry.

### Saving settings and playlists

Preferences would read related settings together and keep a copy of the values the user saw. When the user applies an edit, the player could compare that copy with its current values, preserve unrelated changes and report conflicts.

One worker would save changes in order so an older copy couldn't overwrite a newer one. The player would report separately when an edit took effect in memory and when it reached disk. If a save failed, the last good file would remain available. Each running player would keep its own playlist and finish pending saves before quitting.

### Background work and visualization timing

The proposed directory import would use a worker to discover files, then let the player add them in small, ordered groups. Between groups the player could handle a cancellation, a playlist edit or the end of a track.

For visualizations, XMMS Classic would keep a short history of frames with timestamps. At a playback position of 1,000 ms, for example, it would choose a frame marked 990 ms over one marked 1,010 ms. Seeking would clear the history so a frame from the previous position couldn't appear after the jump.

The player could share frequency calculations among visualizers and send frames over a dedicated stream. A visualizer that missed updates would need a way to resume at the current playback position.

### Checking the changes together

The [test suite][testing] checks individual behaviors such as the order of command replies and the handling of late decoder updates. To verify the changes together, a test would switch tracks during a playlist search while the player loads artwork and runs a visualization. The controls should respond throughout the search, the audio device should receive samples on time and the title and artwork should match the new track.

[plugin-header]: https://github.com/xmms-classic/xmms-classic/blob/main/xmms/plugin.h
[plugins]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/architecture/plugin-system.md
[external]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/architecture/external-control.md
[idle]: https://github.com/xmms-classic/xmms-classic/blob/main/xmms/mainwin_idle.c
[playback]: https://github.com/xmms-classic/xmms-classic/blob/main/xmms/playlist_playback.c
[ffplugin]: https://github.com/xmms-classic/xmms-classic/blob/main/Input/ffaudio/plugin.c
[pipeline]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/architecture/processing-pipeline.md
[eq]: https://github.com/xmms-classic/xmms-classic/blob/main/xmms/eq_state.c
[adr4]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/adr/0004-output-core-owns-the-pipeline.md
[output]: https://github.com/xmms-classic/xmms-classic/blob/main/Output/core/output_core.c
[pump]: https://github.com/xmms-classic/xmms-classic/blob/main/Output/core/output_pump.c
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
[adr17]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/adr/0017-window-position-restoration.md
[skins]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/architecture/skinned-windows.md
[layout]: https://github.com/xmms-classic/xmms-classic/blob/main/xmms/skinnedwin_layout.c
[reactorh]: https://github.com/xmms-classic/xmms-classic/blob/main/xmms/control_reactor.h
[outboxh]: https://github.com/xmms-classic/xmms-classic/blob/main/xmms/control_outbox.h
[dispatch]: https://github.com/xmms-classic/xmms-classic/blob/main/xmms/control_dispatch.c
[sockettests]: https://github.com/xmms-classic/xmms-classic/blob/main/tests/test-ctrlserver-dispatch.c
[playlistdocs]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/architecture/playlist-and-streaming.md
[notify]: https://github.com/xmms-classic/xmms-classic/blob/main/xmms/playlist_notify.c
[info]: https://github.com/xmms-classic/xmms-classic/blob/main/xmms/playlist_info.c
[playnotify]: https://github.com/xmms-classic/xmms-classic/blob/main/xmms/playback_notify.c
[identitytests]: https://github.com/xmms-classic/xmms-classic/blob/main/tests/test-playlist-identity.c
[prefasync]: https://github.com/xmms-classic/xmms-classic/blob/main/prefs/prefs_client_async.c
[prefwindow]: https://github.com/xmms-classic/xmms-classic/blob/main/prefs/prefs_window_async.c
[config]: https://github.com/xmms-classic/xmms-classic/blob/main/xmms/mainwin_config.c
[grip]: https://github.com/xmms-classic/xmms-classic/blob/main/General/coverviewerxp/cvr_resize.c
[settle]: https://github.com/xmms-classic/xmms-classic/blob/main/General/coverviewerxp/cvr_resize.c
[jtfprepare]: https://github.com/xmms-classic/xmms-classic/blob/main/xmms/jtf_prepare.c
[jtfsearch]: https://github.com/xmms-classic/xmms-classic/blob/main/xmms/jtf_search.c
[jtfmodel]: https://github.com/xmms-classic/xmms-classic/blob/main/xmms/jtf_result_model.c
[visabi]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/architecture/vis-client-abi.md
[adr7]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/adr/0007-player-core-owns-the-vis-client-lifecycle.md
[visframe]: https://github.com/xmms-classic/xmms-classic/blob/main/xmms/vis_frame.c
[visworker]: https://github.com/xmms-classic/xmms-classic/blob/main/vis/main.c
[buildtest]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/architecture/build-and-test.md
[testing]: https://github.com/xmms-classic/xmms-classic/blob/main/docs/TESTING.md
