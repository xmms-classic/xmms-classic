# From XMMS 1.2.11 to XMMS Classic: rebuilding the architecture without losing the player

How can the music keep playing when the Pause button stops responding? In one test, all it took to freeze the windows in XMMS Classic was a program that connected to the player, sent a single byte and waited four seconds. During that pause, the player delivered every chunk of audio on time.

The clue was on the screen. The album art panel needed the current track's filename. Although the panel ran inside the player, it asked for the filename the same way an outside program would. Its request had to wait behind the unfinished message. While the panel waited for a reply, the player couldn't handle a mouse click.

To understand how those parts came to depend on each other, it helps to start in 2007. XMMS Classic builds on the C source of XMMS 1.2.11, the last release of the original X Multimedia System. It still loads classic skins, lets you dock the equalizer against the player and uses plugins to decode and play music. Each of those choices affects how the code fits together.

*This article describes [the code on 27 December 2026][snapshot]. Source links follow [the current version on `main`][main]. The measurements come from the linked experiments, some of which tested earlier versions.*

## 1. How the original XMMS worked

In 2007, XMMS used a toolkit called GTK+ 1.2 to build its windows and the X11 display system to show them. The main player, playlist and equalizer each had a window. A single running program, or **process**, managed all three, along with the settings and playback controls.

A process can run several sequences of instructions, called **threads**, at the same time. In XMMS, one thread handled window events. A decoder could run on another thread, reading a music file and turning it into a stream of numbers that represent the sound. This stream of audio samples is called **PCM**, short for pulse-code modulation.

### How plugins fit in

A developer could add support for a new audio format by writing a plugin, a piece of code the player loads at runtime. XMMS loaded each plugin from a shared library and asked it for a table of C functions the player could call. The [plugin interface][plugin-header] divided the work into five roles.

| Plugin type | What it does | Example |
| --- | --- | --- |
| Input | Recognizes a source, decodes it, reads track information and handles jumps in playback | Read an MP3 file from the two-minute mark |
| Output | Sends samples to a device or file and reports playback progress | Play through a sound card |
| Effect | Changes the samples before they reach the output | Add an echo |
| Visualization | Draws a picture from the samples or their frequencies | Display a spectrum analyzer |
| General | Adds features outside audio processing | Run a command when the song changes |

The player gave the Input plugin a pointer to the selected Output plugin's function table. Once the decoder had samples ready, it could call the output directly. It didn't have to wait for GTK to redraw the player.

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
        META["Track information thread"] --> PL
        S["Socket reader"] --> Q["Command queue"] --> UI
    end
    C["wmxmms / external scripts"] -->|Unix socket| S
    OUT --> D["Audio device or file"]
```

*The output calls the effects. The visualizer receives audio data with timing information so it can match the picture to the sound.*

The Window Maker dock app, `wmxmms`, already ran in its own process. It sent commands through a Unix socket, a channel that lets programs on the same computer exchange messages. A script could use the same channel to pause the music or ask which song was playing.

### What was worth keeping

Consider how the original player read a song title. Several threads could access the playlist, so the code used a lock to prevent one thread from changing the list while another was working on it. Reading a file could take a while. Holding that lock for the whole read would have made everyone else wait.

Instead, `playlist_get_info_entry()` copied the filename, released the lock and read the file. When it took the lock again, it checked whether the entry was still in the playlist. That last step mattered. The listener could have deleted the row during the read.

Other parts of the player were less careful. A decoder reporting a title could cause `playlist_set_info()` to update the main window directly. The call carried no record of which playback had produced the title. We'll see why that matters when a listener plays the same file twice.

### What a screenshot can tell you

The original player used GTK+ 1.2. To check the appearance of the GTK4 version during development, the team also kept a fixed copy of an intermediate GTK2 build. They compared the player, equalizer and playlist at three sizes, each in normal and collapsed mode. All [18 reference images][screenshots] matched.

Right-click still didn't work. The new mouse handler accepted only the left button. Once the menu opened, some commands failed because the code had added the `mw.` prefix to their names twice. The pictures verified the drawing. Finding the other bugs took a click.

## 2. Which parts run together today?

The main program, `xmms-classic`, still decides which track plays next. Closing the playlist window hides the list. It leaves the songs, the queue and the playing track alone.

Two kinds of window have moved into their own programs. `xmms-prefs` displays Preferences or About. Each `xmms-vis` process runs one visualization. Both can ask the player for information through the same socket that scripts use. The shared library `libxmms` supplies the functions for sending those requests.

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

Each program has its own memory and handles its own window events. If a visualization running in `xmms-vis` crashes, the player can carry on. A classic plugin loaded directly into the player shares its memory. A crash there can still stop the music.

### A separate file or a separate program?

The original `main.c` grew to 5,166 lines. Building the window, handling mouse input, setting volume and creating menus now live in separate files. They still run in the same process and can call each other's functions directly.

Moving Preferences to another process changed how the code works. For example, it used to be able to read a setting directly from the player's memory. Now it sends a request, waits for a reply and has to handle the possibility that the player quit in the meantime.

Here's where to start reading the code, depending on the question you have.

| Question | Where to look |
| --- | --- |
| Which song plays next? | [Playlist and playback][playlistdocs] |
| What happens when I click a button on a skin? | [Window drawing and input][skins] |
| How does the player find a decoder? | [Plugin loading and selection][plugins] |
| How do samples reach the sound card? | [Audio processing][pipeline] |
| How can another program pause playback? | [Remote control][external] |

## 3. From a double-click to the speakers

Double-click a playlist row. GTK delivers the click to the player, the [playlist code][playback] selects the entry and `input_play()` looks for a decoder. It asks each enabled Input plugin `is_our_file()` until one says yes. The player gives that plugin the active output and calls `play_file()`.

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

The exact order depends on the decoder. For example, the `ffaudio` plugin applies its volume adjustment and supported equalizer settings before it sends samples to the visualizer and output. The output can then add effects that you hear but the visualizer never sees.

### Why Pause can be late

GTK runs a loop that handles clicks, redraws and scheduled work. About every 10 milliseconds, a [player function][idle] gets a chance to check the playback time, handle errors, detect the end of the track and process waiting commands.

Suppose a plugin spends half a second looking for audio devices on the GTK thread. The loop can't interrupt the plugin to handle Pause. Meanwhile the output thread can keep feeding the sound card. If the song ends during that delay, the next song may start late because GTK also coordinates that change.

### The equalizer slider that changed nothing

In an earlier version, you could turn up the bass using a remote controller and watch the slider move on screen. The sound stayed exactly the same.

The command handler had updated the picture of the slider but skipped two steps. It didn't store the new value or call `input_set_eq()` to tell the decoder. Moving the same slider with the mouse took a different route through the code.

Today the slider, preset loader and remote controller all call the [same equalizer code][eq]. It limits the value to the allowed range, rounds it to a valid step, saves it, applies it to the decoder and redraws the control. The preset menu checks the actual values to decide which preset to mark. The [equalizer tests][eqtest] can check those changes without anyone having to judge the bass by ear.

## 4. What a sound card and a WAV file have in common

XMMS Classic comes with two outputs. ALSA, the Linux sound system, plays music through an audio device. Disk Writer saves it as a WAV file. Both need to apply effects, convert samples and keep track of how much audio they have written.

The original plugins each did that work themselves. Today they share [the code in `Output/core`][output]. Each plugin supplies a small set of functions, called an **adapter**, that tells the shared code how to write to that particular destination.

```mermaid
flowchart TB
    INPUT["Input plugin: write_audio"] --> STAGE["Apply effects and convert samples"]
    STAGE --> CORE["Output/core: buffer audio and track progress"]
    CORE --> OPS["OutputCoreOps: functions supplied by each adapter"]
    OPS --> ALSA["ALSA adapter"] --> HW["Sound device"]
    OPS --> DISK["Disk Writer adapter"] --> WAV["WAV file"]
    TEST["Tests with a simulated device"] -. same pump_once .-> CORE
```

Imagine the output has 4,096 bytes ready and the device accepts only 1,024. How much should the player remove from the buffer? If it removes all 4,096 bytes, the listener loses a piece of the song. If it removes none, the listener hears a piece twice.

The adapter reports the 1,024 bytes the device accepted. The shared code advances its read position by exactly that amount. The remaining 3,072 bytes stay ready for the next write. The buffer wraps around to the beginning when it reaches the end of its memory, which is why the code calls it a **ring buffer**.

### When is a track finished?

The decoder can finish reading a file while the speakers are still playing the last few notes. What the output should do with those notes depends on what happens next.

| Event | What the output should do |
| --- | --- |
| The track ends normally | Finish writing the buffered samples. The code calls this draining the buffer. Disk Writer can then finish the WAV file. |
| The listener jumps to another part of the song | Discard the old samples, or flush the buffer, so the listener hears the new position. |
| A device keeps accepting zero bytes | Report a failure so the player can stop waiting for a write that never finishes. |
| The playback clock reaches the end but the device still reports that it's playing | The AAC and `ffaudio` decoders also check the clock so a stuck status flag can't hold up the next track indefinitely. |

The output worker calls [`output_core_pump_once()`][pump] to do one round of work. The [tests][outputtest] call the same function with a simulated device. They can make it accept only part of a request, refuse a write or fail to reopen. A separate playback test checks that the last samples arrive and the playlist advances exactly once.

This [shared implementation][adr4] is a convenience for the built-in outputs. Other Output plugins can still manage their own buffers. Real sound cards also need separate tests, especially when a desktop package limits which devices or volume controls the player can access.

## 5. How one decoder plugin handles several formats

An MP3 decoder and a Vorbis decoder use different algorithms to recover the audio. Much of the code around those algorithms does the same job. Both plugins have to open files, handle Pause and Stop, jump to a time in the track, report errors and clean up when the user chooses another song.

The project originally planned a separate plugin for each new format. Work on AAC and ALAC showed how much code the plugins could share. The [resulting plugin, `ffaudio`][adr12], uses the FFmpeg libraries to read and decode several formats through the existing XMMS Input interface. Its design draws on the C implementation in Audacious Plugins 3.2.4.

```mermaid
flowchart TB
    F["Local file or HTTP(S) URL"] --> P["ffaudio checks the format"]
    P --> IO["Read from disk or a network connection that can be cancelled"]
    IO --> D["FFmpeg finds and decodes the audio track"]
    D --> DSP["Apply ReplayGain and supported EQ settings"]
    DSP --> PCM["16-bit mono or stereo PCM"] --> O["Existing XMMS Output interface"]
    F -. local files only .-> M["Read tags and artwork"]
    M --> INFO["File Info"]
    M --> ART["CoverViewerXP"]
```

### Why the file extension isn't enough

The **container** describes how a file stores its tracks and other information. The **codec** describes how the audio itself is encoded. An Ogg file can contain Vorbis, Opus or FLAC audio. Being able to read the Ogg container tells you very little about which of those tracks a player can play correctly.

At the time of this review, `ffaudio` is optional. Its [format checks][ffpolicy] accept tested varieties of WAVE, native FLAC, MP3, Ogg Vorbis, raw AAC in ADTS frames, and AAC or ALAC in selected MP4 containers such as M4A. It produces signed 16-bit mono or stereo samples at the source sample rate. Ogg Opus, Ogg FLAC and multichannel audio fall outside that list.

The first enabled plugin to recognize a file gets to handle it. Changing the default can therefore change how the playlist reads a title, which File Info dialog opens and how the equalizer sounds. The [format tests][adr13] generate files with known contents so they can compare decoded samples, check jumps to specific times and see how the plugin handles damaged files.

| Older plugin | What needs checking before it can retire |
| --- | --- |
| AAC | ADTS, M4A and ALAC playback, File Info and decoding speed |
| WAV | Unusual sample sizes, floating-point audio and malformed file headers |
| Vorbis | Volume adjustment, comment editing, internet radio and packaged builds |
| mpg123 | MPEG variants, equalizer response, ID3 tags and seeking in files whose bit rate changes |

The [migration plan][ffmigration] keeps the older plugins available while those checks continue. CD audio, tracker music and tone generation have separate jobs and stay outside this work.

### Reading the cover without playing the song

Try opening File Info on a local Opus file. XMMS Classic can read the title and embedded cover even when `ffaudio` would decline to play the track. The player uses a [separate library for tags and artwork][tags]. It can also read fields such as album artist, disc number and composer.

The library checks the image header before decoding. By default it accepts embedded images up to 4 MiB and 4096 × 4096 pixels. A compressed image can take much more memory once decoded, so the panel still needs to limit how many images it keeps.

MP3 and Vorbis have their own tag writers. Editing a title should leave the audio bytes untouched. Another shared feature, ReplayGain, reads loudness information so the player can adjust the volume when two recordings have very different levels.

### What happens if a radio station never answers?

Press Stop just after opening a station. The player might still be looking up its network address, connecting to the server or waiting for the first audio data. If any of those steps waits indefinitely, the button can appear to do nothing.

The team tried FFmpeg's built-in network support and found that a name lookup could hold up cancellation. They also needed explicit checks for the server's security certificate and hostname. The [network reader][adr15] now handles those steps and supplies bytes to FFmpeg through its custom input functions, called AVIO.

A worker opens the stream, follows redirects and handles proxy settings. Stop cancels the work. Before the player unloads the plugin, it waits for the worker to finish so the worker can't call code that has disappeared from memory. Checking a local file for tags or artwork never opens a network connection.

The project tested 39 cases against servers on the same machine, including stalled reads and invalid certificates. Live stations bring other problems, including changing song titles, dropped connections and switching stations while a reconnect is in progress. Those still need separate tests.

## 6. Why the skinned windows still use X11

Drag the main window until its bottom edge touches the equalizer. Now move the pair. XMMS needs to know where each window is on the screen and be able to place its neighbor at an exact position.

X11 gives applications that control. On a Wayland desktop, the **compositor**, the program that arranges windows and puts them on screen, decides where ordinary windows go. An application can't freely read and set their screen positions.

XMMS Classic therefore uses X11 for the skinned windows. On a Wayland desktop, XWayland provides that support. Preferences, About and separate visualizations don't need to dock, so [their programs][adr6] can use Wayland directly when it's available.

### Why a plugin dialog can open in a different program

Click Configure in Preferences and the dialog may belong to the main player. The plugin's Configure function lives in the program that loaded the plugin. Preferences sends that program a request to call it. A visualization running in `xmms-vis` can open its own dialog in the same way.

[CoverViewerXP][adr10], the panel that displays album art and lyrics, stays inside the player. It needs to move, resize and stack alongside the other skinned windows.

### How a click finds the right button at any size

The original player and equalizer each measure 275 × 116 pixels in a skin. Classic still draws them using those coordinates. At twice the size, a button 20 skin pixels from the left appears 40 pixels from the left on the enlarged image. The mouse handler divides by the same scale to work out which button the listener clicked.

The [drawing code][skins] enlarges the bitmap in whole steps to keep the edges sharp. The monitor can have its own scale as well. If the display already calls for a 2× skin, turning off enlargement should return to 2×. The [scale setting][adr8] uses that starting size and caps enlargement at 3×.

### The two missing pixels

On a fresh installation, the [layout code][layout] can stack the player and equalizer on the left and place a 275 × 232 cover panel on the right. Both columns are exactly 232 skin pixels tall. The 550 × 232 playlist fits underneath.

Now try to recreate that layout by dragging the corner of the cover panel. Its normal height starts at 230 and increases in steps of 29. The next size is 259. The grip skips 232 entirely.

The [proposed resizing rules][adr16] would let the dragged edge line up exactly with a neighbor while leaving the other dimension alone. They also distinguish windows that touch from windows a few pixels apart. Changing the scale should preserve a deliberate gap. These rules still need implementation and tests across resizing, repeated scale changes and restarts.

## 7. How one byte froze the player

The test at the start of this article used the same Unix socket as the dock app and command-line controls. A program requesting something over that socket is called a **client**. The player acts as the server.

The old server read one request to completion before moving on to the next client. The test client sent the first byte of a request and went silent. The server waited for the rest of the message.

At the time, CoverViewerXP asked the server for track information every quarter of a second. It made those calls on the GTK thread and waited for the answers. As soon as the next request went out, the player couldn't handle clicks or redraw its windows.

```mermaid
flowchart LR
    BAD["Incomplete client request"] --> S["Socket reader waits for the rest"]
    S --> WAIT["CoverViewerXP waits for a reply"] --> UI["GTK cannot handle events"]
    DEC["Decoder"] --> BUF["Output buffer"] --> DEV["Test output keeps receiving samples"]
    HOST["Separate visualizer"] --> S
```

The [experiment][reference] recorded a 3.894-second gap between player updates. The cover panel spent 3.878 seconds waiting, and a second client waited 4.001 seconds. A separate visualizer missed three replies and quit.

All 918 audio writes reached the test output on time. That output checked timing and discarded the samples. It showed that the audio thread kept working, though it couldn't tell us what a physical sound card would have done.

### How the player handles a slow client now

The server keeps a separate record of the bytes it has received from each client. It uses `poll()`, an operating system call that tells it which connections are ready. If client A has sent one byte and client B has sent a complete request, the server can handle B while it waits for A. This style of event loop is often called a **reactor**.

Sending replies needs the same care. A client can send a valid command and then stop reading. The player puts the reply in an **outbox**, a queue of bytes waiting to go out. The network code sends as much as the connection will accept and keeps track of the rest. GTK can return to handling clicks.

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

### What does a successful reply mean?

Some commands get an acknowledgement as soon as the player puts them in a queue. Others get one only after the work finishes. A command that returns data may need no extra acknowledgement at all. Changing the timing would break programs that rely on the old behavior.

Take a startup command that clears the playlist and then asks how many tracks remain. If Clear replies too soon, the count can still include the old tracks. If it waits for GTK to finish, but the program hasn't started its GTK loop yet, startup can wait forever. The current [command handler][dispatch] makes an exception for early startup. A simpler design would let the first player edit its own playlist directly.

The [socket tests][sockettests] run commands through the real server and check the order of the replies. The next problem is how much work GTK takes on at once. It can still work through the entire list of waiting commands while holding a lock. Taking a few commands, releasing the lock and then running them would give mouse and keyboard events a chance between batches.

## 8. How the player knows which song an update belongs to

Suppose a listener starts song A, skips to B and returns to A. The decoder takes a while to report the title of the first song. By the time the result arrives, the filename matches the song on screen again. Should the player accept it?

```text
Play A (41) → Play B (42) → Play A (43)
```

The result belongs to play 41. The listener is on play 43. A filename comparison would miss the difference.

Classic assigns an ID each time playback starts. The built-in decoders keep that ID and a second value called an epoch, together named `PlaybackIdentity`. When a decoder sends a title or status update, the [playback code][playnotify] checks that the pair still matches the current playback.

Jumping to another point in a song raises a similar problem. The track is the same, but an update waiting in a queue may describe a moment before the jump. The player changes a separate value, called a **state token**. An update carrying the old token is now out of date.

| Question | Value that answers it |
| --- | --- |
| Where did this playlist row go after a sort? | The entry ID stays with the row. |
| Is this still the same play of that song? | The playback ID and epoch identify that particular play. |
| Was the update waiting before the listener jumped ahead? | The state token changes when earlier updates become invalid. |

An older plugin can still call the original functions without supplying a playback ID. In that case the player can check which track is current when it receives the call. It can't always tell which track the plugin was working on when it started. The [identity tests][identitytests] cover the stronger checks available to plugins that supply the ID.

### When is it safe to skip an update?

The playlist keeps the list, queue, shuffle order and current entry together. A window can ask for a **snapshot**, a copy of the rows as they looked at one moment. It can draw those rows without holding the playlist lock. When the list changes, [notifications][notify] tell the window to refresh.

Some parts of the player need every update. Others only need the latest value.

| If several updates arrive together | What to keep |
| --- | --- |
| The user presses Next twice | Both commands, in order. |
| The Song Change plugin runs a command for each track | Every track change, even if a song played only briefly. |
| A label shows the current title | Only the latest valid title. |
| A progress bar shows the current position | A recent sample. Current listeners get up to ten updates per second. |
| A visualizer draws a frame | The most recent frame that matches what the listener can hear. Section 11 explains the timing work still needed. |

## 9. Why Preferences and album art felt slow

### Preferences sent settings that hadn't changed

Open Preferences, change nothing and press OK. An early version still sent as many as 29 requests to the player. Opening the window had already taken 37 exchanges, including six plugin lists and 29 settings. Each ordinary request opened a fresh connection.

In [ten runs from the player menu][prefmeasure], the median time to usable controls was 475.8 ms. The first completed paint took 485.3 ms. After an unchanged OK, the last reply took another 285.5 ms. With edits, it took 287.9 ms.

It was tempting to blame the time spent saving the file. Yet an unchanged OK could send all those messages without writing a file at all. In the runs with edits, the save itself took about 0.2 ms on that machine.

Preferences now remembers the values it loaded and [sends only the changes][prefwindow]. Change a setting and put it back, and there's nothing to send for that field. A setting that failed to load must also stay out of the edits. Enabling or disabling a plugin still takes effect immediately.

The [request code][prefasync] uses `GTask`, a GLib helper that lets a worker wait for the reply and gives the result back to the window's thread. The window can keep responding while the request is in progress. These changes remove unnecessary messages and waiting on the GTK thread. A new set of comparable runs is needed to put a number on the improvement.

### When does a setting become permanent?

The player can start using a setting before it has saved it to disk. If it crashes in between, the setting disappears on restart. That's why an incoming reply that says an edit took effect can't also promise that the file is safe.

Today [saving the configuration][config] also writes the playlist. Two settings for equalizer preset files can still get overwritten by a later save. The proposed design would read related settings together, check a group of edits for conflicts and let one worker save copies in order. If a save fails, the player should keep the last good file and report the problem even if Preferences has already closed.

### CoverViewerXP kept drawing the same pixels

The cover panel had a different problem. When a lyric changes, most of the window looks exactly as it did a moment earlier. Drawing the album cover again wastes work.

CoverViewerXP now keeps thumbnails, icons and parts of the skin in memory. It also keeps a copy of the assembled window image. When the title changes, the panel can redraw just the rectangle containing the title.

During a resize, the panel scales a smaller copy of the artwork. The [grip handler][grip] applies each new size as the mouse moves. Releasing the mouse restores full-quality scaling. For other kinds of resizing, the [panel waits 120 ms][settle] for the size to settle.

An [earlier resize experiment][resize-study] timed the same 96 steps before and after an optimization. The median fell from 1,218.8 ms to 321.2 ms. That version combined several mouse movements before resizing. When that approach caused warnings about frame timing, the panel went back to applying each new size immediately. The team hasn't repeated the comparison with the current code.

There's still work to do. The [panel's timer][cvrtick] asks the player for the filename, title and position every 250 ms. The socket changes in section 7 keep a half-written request from blocking all other readers. They still leave the panel asking its own process for information it already has.

The plan is to give the panel a local snapshot and [load artwork][cvrcovers] on a worker. Before showing a result, GTK would check that the panel is still open and that the playback ID still matches. Even if a worker finishes too late to cancel, a cover from play 41 should never appear on play 43.

## 10. Searching 100,000 tracks without building 100,000 rows

Open Jump to File before typing anything and every song can be a match. An early GTK4 version created a separate row of controls for every result. With 100,000 entries, the [test dialog][reference] took 5.57 seconds to open with playback stopped and 7.24 seconds with playback and a visualizer running.

Even an instant text search would have left GTK with 100,000 rows to build. The fix had to change both the search and the way the results appeared.

```mermaid
flowchart LR
    K["User types"] --> Q["Keep the latest query"] --> W["One search worker"]
    M["Playlist snapshot and entry IDs"] --> W
    W --> R["Matching entries"] --> V["GtkListView builds visible rows"]
    V --> A["Jump or Queue finds the entry by ID"]
```

One worker [prepares a copy of the playlist][jtfprepare], [finds and sorts matches][jtfsearch] and drops searches that a newer query has replaced. While it works, GTK can accept the next keystroke. A [list of results][jtfmodel] supplies entries to `GtkListView`, which creates controls only as it needs them for display.

Suppose the third result is track 842. Someone inserts an album at the top of the playlist before you press Jump. Track 842 is now a different song. The result keeps the entry ID, so Jump can look up the new position of the song you selected. Queue uses the same lookup.

In a [later test with 100,000 entries][jtfmeasure], the slowest of seven keystroke handlers took 15 microseconds to submit a search. A query with three matches finished in 93.052 ms. After playlist edits, refreshing the results to show eight matches took 58.814 ms.

Those numbers time different things. The earlier test started when the user opened the dialog. The later one measured typing and waiting for results in an open dialog. To measure how much faster the dialog opens, we'd need to repeat the first test.

## 11. Keeping visualizations in time with the music

Imagine the sound card has reached 1,000 ms in a song. The decoder has already supplied samples for 990, 1,010 and 1,030 ms. If a visualizer draws the newest samples, it can show the next beat before you hear it. Of the three available frames, 990 ms is the closest one that isn't ahead of the speakers.

Two clocks matter here. The **playback clock** tells us which part of the music is audible. The **display clock** tells us when the window can draw another frame.

### How the player delivers frames today

Classic visualizers run inside the player. They receive samples or frequency data through the `VisPlugin` interface. A newer visualizer can run in `xmms-vis`, a program that opens a window, loads one module and [calls its drawing functions][visabi].

```mermaid
flowchart LR
    PCM["Decoder PCM"] --> FRAME["Player prepares a frame"]
    CLOCK["Playback position"] -. timing .-> FRAME
    FRAME --> LEGACY["Classic analyzer or VisPlugin"]
    FRAME --> SOCK["CMD_VIS_FRAME"] --> POLL["Worker requests a frame"]
    POLL --> BOX["Keep one reply"] --> G["GTK schedules a redraw"] --> GL["Draw with OpenGL or display pixels"]
```

A worker in `xmms-vis` repeatedly requests a [frame from the player][visframe]. It has space for one waiting reply. When a newer reply arrives, it replaces the previous one. When GTK is ready to draw, it picks up the latest reply. A slow visualizer can skip frames without building up a queue of old pictures.

The [player starts and stops these programs][adr7]. Closing Preferences leaves them running. Closing a visualization normally removes it from the list to open next time. Quitting the entire player preserves that list so the same visualizations can return on restart.

The separate process also limits the damage a drawing bug can do. A bug in the classic Blur Scope visualizer once stopped the entire player on its second frame. A similar crash in a separate host would close that visualization.

### Why a frame that takes 11 ms to draw can arrive every 39 ms

In a [Santa DJ test][vismeasure] using software rendering, the first OpenGL drawing call took 639.577 ms. Later calls took a median of 11.280 ms. Yet the median time between one call finishing and the next finishing was 39.024 ms. Timing only the drawing code misses the time between calls.

The worker also replaced 123 waiting replies before GTK picked them up. That counts how often new data replaced old data in memory. It can't tell us how many pictures the monitor displayed.

The proposed design would keep a short history of frames with timestamps and use the playback clock to choose among them, as in the 990 ms example. Seeking would clear old frames. Visualizers that need the same frequency calculation could share the result, and a dedicated stream could deliver frames without a fresh request for each one. The display clock could keep the animation moving between audio updates.

## 12. How the build and tests protect older plugins

XMMS 1.2.11 used Autotools, Make and Libtool to build the player. In December 2026, XMMS Classic [finished moving to Meson and Ninja][buildmigration]. For a plugin author, the important question was whether a plugin built before the change would still load.

Two projects can agree on a function's name and still disagree on how arguments or C structures are laid out in memory. The rules compiled programs use to call each other make up the **application binary interface**, or ABI. Keeping that interface compatible lets an existing plugin call the player without recompiling.

The team compared 906 functions and other names the player made available to plugins during the move to GLib's module loader. They loaded the same prebuilt tone generator in both builds and checked that cleanup ran exactly once. A separate comparison checked 143 names in `libxmms`, ten public header files and the library name `libxmms.so.1`.

Those checks cover the binaries tested. A plugin from 2007 that opens a GTK1 dialog still depends on GTK1, even if its audio functions match the current player perfectly.

### What changed for developers

Separate build directories let two copies of the player use their own plugins, settings and sockets. A developer can test a decoder without accidentally loading the system copy. The [test suite][testing] can use generated music files, simulated devices and private X11 displays to reproduce problems on a machine without a sound card or desktop session.

In the [build comparison][parity], configuring Meson took about 16% of the time Autotools took. Rebuilding with no changes took 20% to 23% of the old time. Changing a shared header took 10% to 15% longer because the new build also rebuilt test programs that depended on it.

### Why the installed package needs its own tests

A Snap build once created its socket successfully, but the package's security rules prevented the player from listening for and accepting connections. Testing only the socket creation missed the problem. The package needed permission to listen, and the test needed a second program to connect.

An AppImage had a different failure. The host's PipeWire configuration changed which ALSA module the player tried to use. The module it selected wasn't available inside the package. Checking the effective audio settings with and without a running sound server helped catch that problem.

The [build and test guide][buildtest] explains how the project checks plugin lists and packages alongside tests of the C code.

## 13. How to measure responsiveness

If a click spends 300 ms waiting for GTK and its handler runs in 2 ms, a timer inside the handler reports 2 ms. The listener has already waited more than 300 ms, and the window may still have to redraw.

That's why the project records several moments for the same action. Each answers a different question.

| Question | What to time |
| --- | --- |
| Was the player too busy to accept a click? | From the input event to the start of its handler |
| Did the handler do too much work? | From the start of the function until it returns |
| When could the listener use Preferences? | From the menu action until the controls accept input |
| How long did it take to draw the change? | From the redraw request until GTK finishes painting |
| Did playback suffer? | Check whether the audio device ran out of samples while the user interacted with the player |

The optional `XMMS_TRACE` setting records events with timestamps, one JSON record per line. With tracing disabled, the player creates no trace file. A [comparison of ten paired runs][overhead] found median differences of 0.33 ms when opening Preferences and 0.92 ms over twenty window toggles. Both were within the variation seen in that test.

### What the numbers can tell us

Most of the December tests used a Ryzen 5 3600, GTK 4.24.1, GLib 2.90.0 and Xvfb, which simulates an X11 display in memory. The combined workload used a repeated test WAV file and an output that checked write timing. These experiments help locate delays inside XMMS Classic. They don't measure a monitor's refresh rate, a real device running out of audio or the speed of the original 2007 player.

The project has proposed a target of visible feedback within 50 ms for 95% of ordinary input events. In measurement reports, that's a **95th percentile**, or p95, below 50 ms. Other proposed targets include usable dialogs within 100 ms at p95 and ordinary actions within 200 ms at p99. These are goals to test.

For continuous motion the budget depends on the screen. At 60 Hz there's about 16.67 ms between frames. At 120 Hz there's only 8.33 ms. The goal is to deliver at least 99% of intended frames on time and avoid running out of audio because the interface is busy. Another goal is to use less than 1% of one CPU core across all XMMS processes when stopped and idle.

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

## 14. What still needs to change

The player can now read a second client's request while the first client is silent. Preferences can wait for a reply without freezing its own window. Search can prepare thousands of matches without asking GTK to create thousands of controls. Some of the remaining changes depend on the order in which the work happens.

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

### Let the player read its own state directly

Before GTK starts taking commands in small batches, the player needs to stop sending itself requests that only GTK can answer. Startup edits can happen locally. CoverViewerXP can read a snapshot. Song Change needs a notification for every track transition so that a quick skip doesn't suppress an action.

The next version of the control protocol could keep one connection open and give each request an ID. Client and server would agree on which features they support. Independent requests could overlap, while related ones, such as Clear followed by a playlist count, would still run in order. Existing clients would keep using the current protocol.

What if the connection drops just after you press Next? The player may already have advanced. Repeating the command could skip a second song. The client would need to recognize a restarted player, ask for the current state and check what happened before trying again.

### Keep settings and playlists safe

Reading related settings together gives Preferences a record of what the user saw before editing. The player could compare that copy with its current values, preserve unrelated changes and report conflicting edits. Saving in order would keep an older copy from overwriting a newer one.

Two running players should also keep separate playlists. Changing the selected output should have a predictable effect on a playing track, and quitting should give the player a chance to finish important saves and report failures.

### Keep expensive work out of the window loop

Large directory imports can use the same idea as search. A worker discovers files, then the player adds them in small, ordered groups. Between groups it can handle a cancellation, a playlist edit or the end of a track. Artwork loading and slow plugin checks need similar care.

Visualizations need a way to recover missed updates before they can rely on a continuous stream of frames. Other changes can happen independently. For example, Santa DJ could advance its animation according to elapsed time so that a slow frame doesn't slow the music's apparent tempo.

The final test is to run these features together. A search that feels instant in an empty player may behave differently while the player is loading artwork, decoding music and drawing a visualization.

## Conclusion

The original XMMS made a useful choice when it let the decoder send samples straight to the output. That choice explains why the audio kept moving during the four-second pause in the interface.

The other half of the story was a request for a filename. A panel running inside the player had to wait behind another program to find out what the player was already playing. The server now handles those connections independently. Giving the panel the current track directly would remove the reason for that request in the first place.

That distinction is useful whenever a player feels slow. Follow one action, identify which thread is waiting, and check whether it already has the information it needs.

---

## Source notes and further reading

For the current implementation, start with the [developer's architecture guide][arch] and the [guides to individual parts of the player][archindex]. The [design decisions][adrs] explain why the project chose particular approaches. Some decisions describe work still to come. The [decoder benchmarks][bench] and [responsiveness measurements][measurements] record the versions and workloads behind the numbers.

The historical comparison uses the XMMS 1.2.11 source archive, particularly `xmms/plugin.h`, `xmms/input.c`, `xmms/playlist.c`, `xmms/controlsocket.c` and the ALSA and Disk Writer plugins. The archive's SHA-256 checksum is `3659739ce565228dd5625d60c02c77d2d93271eb3cf5263942ecfe8ec3c3643f`. For the history of the player and its forks, see [The story of XMMS](https://xmms-classic.github.io/history.html).

[snapshot]: https://github.com/xmms-classic/xmms-classic/tree/10a46375fef16d0d1f2019819eb3fb97200c8cd0
[main]: https://github.com/xmms-classic/xmms-classic/tree/main
[plugin-header]: https://github.com/xmms-classic/xmms-classic/blob/main/xmms/plugin.h
[screenshots]: https://github.com/xmms-classic/xmms-classic/tree/main/tests/baselines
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
