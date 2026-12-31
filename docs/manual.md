# XMMS — X Multimedia System (User Manual)

> **Original authors: Peter Alm, Thomas Nilsson, Olle Hällnäs, Håvard Kvålen — © 1997–2004.**
>
> This is the original XMMS manual, preserved and converted to Markdown for
> reference. The original `http://www.xmms.org` website and its bug tracker are
> no longer online, so some links below are unavailable; where possible they
> have been annotated. Build instructions specific to this GTK4 fork live in the
> main [`README.md`](../README.md).

---

## Table of Contents

1. [Disclaimer](#1-disclaimer)
2. [Installation](#2-installation)
   - [2.1 Basic Installation](#21-basic-installation)
   - [2.2 Borderless Installation](#22-borderless-installation)
   - [2.3 Skin Installation](#23-skin-installation)
3. [Documentation](#3-documentation)
   - [3.1 Controlling XMMS](#31-controlling-xmms)
     - [3.1.1 Key bindings](#311-key-bindings)
   - [3.2 Playlist Editor](#32-playlist-editor)
   - [3.3 Equalizer](#33-equalizer)
     - [3.3.1 Gain format, backup and recovery](#331-gain-format-backup-and-recovery)
     - [3.3.2 Downgrading](#332-downgrading)
   - [3.4 Menu](#34-menu)
   - [3.5 Preferences](#35-preferences)
     - [3.5.1 Audio I/O Plugins](#351-audio-io-plugins)
     - [3.5.2 Effect Plugins](#352-effect-plugins)
     - [3.5.3 General Plugins](#353-general-plugins)
     - [3.5.4 Visualization Plugins](#354-visualization-plugins)
     - [3.5.5 Options](#355-options)
     - [3.5.6 Fonts](#356-fonts)
     - [3.5.7 Title](#357-title)
   - [3.6 Plugins](#36-plugins)
     - [3.6.1 Input plugins](#361-input-plugins)
       - [3.6.1.1 Cd Audio Player](#3611-cd-audio-player)
       - [3.6.1.2 Mikmod player](#3612-mikmod-player)
       - [3.6.1.3 MPEG Layer 1/2/3 player](#3613-mpeg-layer-123-player)
       - [3.6.1.4 Tone Generator](#3614-tone-generator)
       - [3.6.1.5 Ogg Vorbis player](#3615-ogg-vorbis-player)
       - [3.6.1.6 FFmpeg Audio Player](#3616-ffmpeg-audio-player)
     - [3.6.2 Output plugins](#362-output-plugins)
       - [3.6.2.1 Disk Writer](#3621-disk-writer)
       - [3.6.2.2 ALSA Output](#3622-alsa-output)
     - [3.6.3 Effect plugins](#363-effect-plugins)
       - [3.6.3.1 Echo](#3631-echo)
       - [3.6.3.2 Extra Stereo](#3632-extra-stereo)
       - [3.6.3.3 Voice removal](#3633-voice-removal)
     - [3.6.4 General plugins](#364-general-plugins)
       - [3.6.4.1 IRman Control](#3641-irman-control)
       - [3.6.4.2 Joystick Control](#3642-joystick-control)
       - [3.6.4.3 Song Change](#3643-song-change)
       - [3.6.4.4 CoverViewerXP](#3644-coverviewerxp)
     - [3.6.5 Visualization plugins](#365-visualization-plugins)
       - [3.6.5.1 Blur scope](#3651-blur-scope)
       - [3.6.5.2 OpenGL Spectrum analyzer](#3652-opengl-spectrum-analyzer)
       - [3.6.5.3 Simple Spectrum analyzer](#3653-simple-spectrum-analyzer)
       - [3.6.5.4 Santa DJ Visualization](#3654-santa-dj-visualization)
4. [Command Line Options](#4-command-line-options)
5. [Features](#5-features)
   - [5.1 Supported File formats](#51-supported-file-formats)
   - [5.2 Supported Features](#52-supported-features)
6. [Obtaining XMMS](#6-obtaining-xmms)
7. [Misc](#7-misc)
   - [7.1 Shoutcast support](#71-shoutcast-support)
   - [7.2 Tips and tricks](#72-tips-and-tricks)
8. [Bugs](#8-bugs)
9. [Contact](#9-contact)

---

## 1. Disclaimer

We are not liable for any damage caused by the use of this program.

XMMS is NOT a port of windows95's WinAmp. We just borrowed the GUI! :)

---

## 2. Installation

> **Note:** The dependency list below reflects the original GTK1-era XMMS. This
> GTK4 fork requires **GTK 4 ≥ 4.10** and **GLib ≥ 2.0** instead of the GTK1
> libraries mentioned here. See the [Building from source](../README.md#building-from-source)
> section of the main `README.md` for current build instructions. The historical
> text is preserved for reference.

These libraries were needed to compile the original XMMS:

- gtk/glib 1.2.2 or better — `ftp://ftp.gtk.org/pub/gtk/v1.2/` *(GTK1, obsolete)*

For libc5 users, you also needed:

- GNU gettext (libc provides gettext; catalogs are built with Meson's i18n module)
  `ftp://prep.ai.mit.edu/pub/gnu/gettext/gettext-0.10.tar.gz`
- linuxthreads 0.71 — originally `http://www.xmms.org/files/libc5/linuxthreads.tar.gz` *(no longer available)*
- Thread safe Xlibs (at least aware) — originally `http://www.xmms.org/files/libc5/XFree86-3.3-libs.tar.gz` *(no longer available)*

If you want XMMS to play mod/s3m/med and formats supported by mikmod, install
libmikmod before configuring with Meson:

- <http://www.ibiblio.org/pub/linux/apps/sound/libs/>

For the OpenGL plugin you'll need Mesa 3.0 or better:

- <http://www.mesa3d.org/>

Ogg Vorbis playback uses the FFmpeg Audio Player. The retained Vorbis comment
editor needs libogg and libvorbis from:

- <https://www.xiph.org/> *(the original `vorbis.com` download page has moved to xiph.org)*

### 2.1 Basic Installation

```sh
cd xmms-classic
meson setup build --prefix=/usr/local
meson compile -C build
sudo meson install -C build
```

This will put the binary in `/usr/local/bin` and plugins in
`/usr/local/lib/xmms/`.

### 2.2 Borderless Installation

As far as I know most WM's accept GTK decoration hints so it will not have
borders. But some WM's can't handle this so you have to set it manually.

**AfterStep 1.0** `~/.steprc`

```
Style "XMMS_Player" NoTitle, NoHandles
Style "XMMS_Playlist" NoTitle, NoHandles
Style "XMMS_Equalizer" NoTitle, NoHandles
```

**AfterStep 1.4** `~/GNUstep/Library/AfterStep/database`

```
Style "XMMS_Player" NoTitle, NoHandles
Style "XMMS_Playlist" NoTitle, NoHandles
Style "XMMS_Equalizer" NoTitle, NoHandles
```

**Fvwm's** `~/.fvwm95rc`

```
Style "XMMS_Player" NoTitle
Style "XMMS_Playlist" NoTitle
Style "XMMS_Equalizer" NoTitle
```

**CTWM's** `~/.ctwmrc` — `NoTitle` and `NoBorder` sections:

```
NoTitle {
    "xmms"
}

NoBorder {
    "xmms"
}
```

### 2.3 Skin Installation

For authors and developers, the hard file and layout requirements are documented
in [Architecture: Skins](architecture/skins.md).

XMMS will create a drawer called `~/.xmms/Skins/` in which you just unarchive
the skins the same way as you do for WinAmp.

However, you don't need to unarchive them since XMMS supports archived skins.
XMMS currently reads the following formats: zip, wsz, tar, tar.gz and tar.bz2.

Just copy the archive to one of the skin paths and XMMS will take care of the
rest.

In order to support zipped skins you need `unzip`. The snap and AppImage
bundle it.

If you do not wish to have `unzip` in your path, then set the variable
`UNZIPCMD` to the directory in which you keep the unzip command.

Use **ALT+S** when using XMMS to bring up the skin selector. XMMS will remember
which skin you had loaded when you start XMMS the next time (saved in
`~/.xmms/config`). In the skin selector you have an option to use random skin on
play, this will pick a random skin on song change.

XMMS looks for skins in these directories:

```
<prefix>/share/xmms/Skins
~/.xmms/Skins
```

or you can set the variable `SKINSDIR` to another location of your choice.

For bash:

```sh
export SKINSDIR=/path/to/Skins:/more/paths/to/other/locations/of/Skins
```

For csh:

```sh
setenv SKINSDIR /path/to/Skins:/more/paths/to/other/locations/of/Skins
```

---

## 3. Documentation

This file is the primary documentation for XMMS. *(The original
`http://www.xmms.org/docs/readme.php` is no longer online.)*

### 3.1 Controlling XMMS

When you start up XMMS, you will get a console very similar to that of WinAmp.

- On the top is the window title bar. To the right you will see 3 buttons:
  - Left button will minimize XMMS.
  - Middle button will make XMMS only display the title bar.
  - Right button will end the XMMS session.
- The area in the upper left part displays the following:
  - Play state: Paused, Stopped, or Playing
  - Time elapsed in the current song or if you click on it, the reversed.
  - Spectrum analyzer of the sound being played. Right mouse click will bring up
    the Visualization menu. Left mouse button will change the analyzer to an
    oscilloscope and/or none.
- To the right of the Spectrum analyzer is the title of the file being played.
  This also contains the length of the song being played, as well as its
  position in the [unsorted] playlist. Right clicking in this window will bring
  up a new menu with some more options that are self explaining.
- In the left part of the Spectrum analyzer you'll have letters (at least if you
  use the default skin) **O A I D V**. Left mouse clicking on these will open up
  menus or perform actions.
  - **O** : Options menu
  - **A** : Always on top
  - **I** : File info box
  - **D** : Toggle enlarged window size
  - **V** : Visualization menu
- Underneath the track title are the following static informational data:
  - bit rate in KBps (usually 128 or 112)
  - Sample Rate in KHz (usually 44)
  - Stereo or Mono channel mixing
- Underneath the informational data are a few controls you can play with:
  - The first slider controls the volume
  - The second slider controls the balance between speakers
  - The button marked "EQ" loads up the graphic equalizer
  - The button marked "PL" loads up the playlist editor
  - The LARGE slide bar moves from left to right as the song plays. You can drag
    this to jump to another location in the current file.
- On the bottom of the console are the standard buttons you would see on a CD
  player: Previous track, Play, Pause, Stop, Next track, eject, shuffle and
  repeat.
  - The eject button doesn't REALLY eject, of course. :) It opens up the file
    requester. The File Requester builds a playlist for the current XMMS
    session. You can use it to load files, add files to the list, or load all
    mp3s in a directory.
  - The shuffle button randomizes the sequence of the playlist.
  - The repeat button when enabled makes the playlist loop when it reaches the
    end of the playlist.

The read-only File Info dialog used by the shared FFmpeg inputs lists Artist,
Album Artist, Title, Album, Disc, Track, Year, Genre, Composer and Comment,
along with technical information. Missing fields stay blank. Disc shows only
the leading disc number, not the total. Album artist, disc and composer do not
add title format placeholders; the fields in section 3.5.7 are unchanged. The
MP3 File Info editor keeps its existing editable tag fields.

#### 3.1.1 Key bindings

**Global:** (Main, Equalizer and Playlist window)

| Key | Action |
| --- | --- |
| `z` | Previous song |
| `x` | Play |
| `c` | Pause |
| `v` | Stop |
| `b` | Next song |
| `l` | Play file (brings up the Load file(s) dialog) |
| `j` | Jump to file (in the existing playlist) |
| `r` | Toggle Repeat |
| `s` | Toggle Shuffle |
| `Shift+l` | Play directory (brings up the Add Directory dialog) |
| `Ctrl+l` | Play location (url) |
| `Ctrl+p` | Preferences dialog |
| `Ctrl+v` | Visualization plugin dialog |
| `Ctrl+r` | Time remaining |
| `Ctrl+a` | Always on top |
| `Ctrl+w` | Winshade mode |
| `Ctrl+d` | Toggle enlarged window size |
| `Ctrl+e` | Easy move |
| `Ctrl+j` | Jump to time |
| `Ctrl+z` | Start of list |
| `Ctrl+n` | No Playlist Advance |
| `Ctrl+3` | File info dialog |
| `Ctrl+Alt+w` | Toggle Equalizer winshade mode |
| `Shift+Ctrl+w` | Toggle Playlist winshade mode |
| `Alt+w` | Toggle mainwindow |
| `Alt+e` | Toggle playlist window |
| `Alt+g` | Toggle equalizer window |
| `Alt+s` | Skin selector |

**Main window:**

| Key | Action |
| --- | --- |
| `Arrow up` | Volume up 2% |
| `Arrow down` | Volume down 2% |
| `Arrow right` | Skip 5 seconds forward in song |
| `Arrow left` | Skip 5 seconds back in song |

**Playlist window:**

| Key | Action |
| --- | --- |
| `Arrow up` | Up one step in playlist |
| `Arrow down` | Down one step in playlist |
| `Delete` | Remove selected songs from playlist |
| `Ctrl+Delete` | Keeps the selected tracks and removes the rest |
| `Q` | Queue/Dequeue the tracks selected |
| `Shift+Q` | Clear the queue list |
| `Alt+Q` | Queue manager |
| `Page Up` | Move one page up |
| `Page Down` | Move one page down |
| `Home` | Go to the first song |
| `End` | Go to the last song |
| `Enter` | Play selected song |
| `Insert` | Add file dialog |
| `Shift+Insert` | Add directory dialog |
| `Alt+Insert` | Add url dialog |
| `Mouse wheel` | Scroll the list (three entries per notch) |

**Equalizer shade mode:**

| Key | Action |
| --- | --- |
| `Arrow up` | Volume up 2% |
| `Arrow down` | Volume down 2% |
| `Arrow right` | Balance 4% to right |
| `Arrow left` | Balance 4% to left |

### 3.2 Playlist editor

To access the Playlist editor, select the button labeled "PL" on the right side
of the XMMS console.

This will bring up the actual playlist window. Here you'll find 5 buttons. All
of these buttons can be held down to bring up an extra menu. From left to right:

- **file +** : will add a file to current playlist; held down mode you'll have 2
  extra options
  - **dir** : will let you pick a directory (recursive)
  - **url** : will let you add a url for streaming
- **file -** : will delete the highlighted file; held down mode you'll have 3
  more options
  - **crop** : delete all files except the highlighted in the list
  - **all** : delete all files in the list
  - **misc** : *** NOT FUNCTIONAL ***
- **sel all** : select all files in current playlist; held down mode you'll have
  2 extra options
  - **sel zero** : select none
  - **inv sel** : invert your selection
- **misc opts** : held down you'll have 2 extra options
  - **fileinfo** : opens the file info dialog.
  - **sort** : release button on this will bring up another menu with sort
    options
- **load list** : will let you pick a playlist to load; held down you'll have 2
  extra options
  - **save** : will let you save your playlist
  - **new** : will empty the playlist and let you create a new playlist

If you want to select/deselect files in the file requester/playlist editor, use
`Ctrl` for files and `Shift` for blocks of files. You can also browse the
playlist using the cursor keys and `Enter` to select a song. Pressing the delete
button will remove the song from the playlist. If your mouse is equipped with a
mouse wheel, you can use this to scroll up and down.

### 3.3. Equalizer

To access the Equalizer, select the button labeled "EQ" on the right side of the
XMMS console.

That will bring up the Equalizer window. It looks like an equalizer on a stereo
and behaves like one as well. Press the button labeled **ON** to enable the use
of the equalizer; once you've turned it on you use it as a normal equalizer.

The preamp and ten band controls set gain in decibels (dB). Each control covers
−12 dB to +12 dB, and zero dB leaves the level unchanged. The preamp applies
its gain to the whole signal; each band boosts or cuts around its labelled
frequency.

Dragging a slider moves the knob over 50 pixels at 0.48 dB per pixel. The knob
position is rounded for display while the stored gain keeps its precision, and
drag positions 24 through 26 snap to 0 dB. Clicking away from the knob keeps
the pointer's grab offset. The mouse wheel and the equalizer keyboard keys
change the stored gain by 0.96 dB per step. Moving a control shows signed gain
feedback to one decimal place in the main window, for example
`EQ: 1KHZ: +3.0 DB` or `EQ: PREAMP: -1.0 DB`. The graph draws the requested
band curve and a separate preamp line.

The frequency labels run from 31.25 Hz to 16 kHz in octave steps: 31.25, 62.5,
125, 250 and 500 Hz, then 1, 2, 4, 8 and 16 kHz. These are nominal band
frequencies. While a decoder with native equalizer support is playing and
reports its own reference, feedback uses that reference instead: the MP3
decoder's spectral bins depend on the sample rate, while FFmpeg uses the
nominal octave centres. Stopped playback and legacy decoders use the nominal
labels.

If the playing input plugin does not implement equalization, moving a control
still updates the saved curve, but feedback begins `EQ UNAVAILABLE:` and the
audio passes through unchanged. Input plugins without equalization bypass it.
When playback is stopped, feedback shows the nominal label without the
unavailable warning. The equalizer remains input-side; see section 3.6.1.3 and
section 3.6.1.7 for the decoding plugins that apply it.

The current curve and active state are saved in `~/.xmms/config` when you close
XMMS. Named presets are kept in `~/.xmms/eq.preset`, and auto-load presets in
`~/.xmms/eq.auto_preset`. You can have your own presets for different songs
using the "Preset" button. XMMS can also import and export Winamp preset files.

If you have not saved any preset library yet, XMMS starts with 17 Winamp preset
curves seeded from the verified Winamp 5.111 Build 143 library, in the Winamp
group with their historical names. Once seeded, these are ordinary user
presets: edits and deletions persist, and a deleted seed is not recreated.
Saving or importing presets creates `~/.xmms/eq.preset`, which takes precedence
over the fresh seed. An existing saved library, including an older Dave King
conversion, is converted as user data and is not replaced by the new seed. The
historical Dave King curves are used only to recognise and group older
ungrouped presets that match its rounded values.

If **Auto** is enabled, XMMS will try to load equalizer presets like this:

1. Look for a preset file in the directory of the file we are about to play.
2. Look for a directory preset file in the same directory.
3. Look for a preset saved with the "auto-load" feature.
4. Finally, try to load the "default" preset.

Empty or invalid auto-load preset files are skipped so that loading continues
to the next candidate.

The **preset** button will open up a menu with the following options:

**Load**

- **Preset** : Will open a window with all available presets.
- **Auto-load preset** : Will open a window with all available auto-load presets.
- **Default** : Will load the default preset.
- **Zero** : Will reset the equalizer to zero.
- **From file** : Will load from a `.preset` file.
- **From WinAMP EQF file** : Will load from a WinAMP equalizer file. If you
  choose a library file only the first entry will be loaded.

**Import**

- **WinAMP presets** : Imports the presets contained in a WinAMP equalizer
  library file (often named `WINAMP.q1`) and adds all the entries to the Preset
  window.

**Save**

- **Preset** : Lets you name the current preset and save it.
- **Auto-load preset** : Saves the current settings as a preset for the song
  currently playing.
- **Default** : Saves the default value for the equalizer.
- **From file** : Saves the current settings in a preset file.
- **From WinAMP EQF file** : Exports the current settings to a file readable by
  WinAMP.

**Delete**

- **Preset** : Lets you delete a preset from the list.
- **Auto-load preset** : Lets you delete an auto-load preset from the list.

**Configure Equalizer** : Change the default names of directory based preset
files.

Winamp files are validated in full before anything changes: the header and
every record must be valid, including all eleven gain bytes in every record.
Loading a library applies only the first record, importing adds the whole
collection, and exporting writes one record when the chosen name ends in
`.eqf` in any letter case. Winamp byte 31 represents 0 dB; other bytes map
linearly from +12 dB (byte 0) to −12 dB (byte 63). Export clamps to ±12 dB,
encodes zero as byte 31, and rounds other gains to the nearest representable
byte with ties away from zero.

#### 3.3.1 Gain format, backup and recovery

Current configuration and preset stores use decibels and carry explicit format
markers: `equalizer_gain_format=db-v1` in the `[xmms]` section of `config`, and
`GainFormat=db-v1` in the `[Presets]` section of `eq.preset` and
`eq.auto_preset`. Standalone preset files use `GainFormat=db-v1` in their
`[Equalizer preset]` section.

A file without a marker is read as legacy XMMS units. Each value is multiplied
by 20 × log10(2) / 10 (about 0.60206) and clamped to −12 to +12 dB. Saved gains
keep full stored precision and are written with nine significant digits. A
legacy value at the ±20 endpoint clamps to ±12 dB and loses about 0.0412 dB
when converted back to legacy units.

Before XMMS Classic first migrates an existing application-owned file
(`config`, `eq.preset` or `eq.auto_preset`), it copies the original once to
`<file>.pre-db-v1.bak`. The backup is created only when that path is absent and
is never overwritten by later saves. Migrated files are replaced atomically.
Writers sharing one profile coordinate through a file lock so a newer curve is
not overwritten; a conflicting edit keeps the saved curve, emits an opt-in
debug diagnostic and reconciles the accepted curve into live state without a
dialog or warning. If creating the backup or replacing the file fails, XMMS
reports the error, leaves the original in place and keeps using the converted
values in memory. The migration is retried later and can also be triggered on
shutdown.

Configuration and preset writes run off the GTK and audio threads. Successful
merges and same-setting conflicts are quiet and produce only debug diagnostics;
a real save or journal failure remains a visible error with Retry. Newer edits
replace pending writes, and a pending failure is reported when XMMS closes.
When a file carries an unknown format marker, such as `future-v2`, XMMS warns,
leaves the affected gains and marker untouched, and still saves unrelated
settings. A preset store with an unknown marker is not rewritten automatically.
A damaged preset store keeps its valid entries in memory, including entries
after a missing index slot, ignores damaged records, and is not migrated
automatically.

Standalone `.preset` files are converted in memory when loaded; only an explicit
save replaces one. A partial standalone preset changes only the controls it
contains, while a preset containing an invalid gain is rejected. Invalid
individual gains in `config` are ignored with a warning and treated as zero dB.

#### 3.3.2 Downgrading

Older XMMS Classic versions do not understand the `db-v1` marker and read the
stored numbers as legacy XMMS units. A curve saved in decibels therefore sounds
different in an older version and can be overwritten if that version saves its
own configuration. The player does not convert files back automatically.

To roll back to a pre-migration version, quit XMMS and restore the
`.pre-db-v1.bak` copies over `config`, `eq.preset` and `eq.auto_preset` where
backups exist. Remove files created after migration if they are not restored
from a backup. External `.preset` files that were converted only on explicit
save are not backed up automatically, so keep copies before overwriting them.

The legacy control-socket and input-plugin APIs keep their old units and are
clamped to ±12 dB, so a remote client that writes +20 reads back about
+19.9316. The input plugin structure layout and existing exports are unchanged;
the bundled MP3 and FFmpeg plugins add the optional native decibel extension
declared in the installed `xmms/plugin.h` header.

### 3.4 Menu

There are several menu hot spots on the XMMS window. One place is at the left
hand side of the visual window described in section 3.1. If you click the right
mouse button in the main window, the menus will also pop up (same as clicking
the button on the top left corner).

### 3.5 Preferences

Use the menu to open **Options / Preferences** or press `Ctrl+P` to bring the
preferences dialog up.

The first three tabs are for different types of plugins; the plugins' specific
configuration and usage will be explained in the plugins section of this manual.

#### 3.5.1 Audio I/O Plugins

In the **Audio I/O** tab you control the heart of XMMS, which would be the Input
and Output plugins.

In the **Input plugins** part you can disable/enable and configure the available
plugins. The list box displays the name of the plugin, its file name and
"(disabled)" if you have disabled the plugin.

The **Output Plugin** is where you tell XMMS how it should play the audio back.
Today you can only have one Output Plugin active at a time. So you can't both
listen to the music through ALSA and save the music to disk with Disk
Writer.

#### 3.5.2 Effect Plugins

Effect plugins can alter the sound in different ways.

#### 3.5.3 General Plugins

General plugins are mostly for controlling XMMS. Tick a plugin's checkbox to
enable it and untick it to disable it; `enabled_gplugins` in the `[xmms]`
section of `config` records the enabled plugin module names, and when the
last General plugin is disabled the key is omitted from disk.

CoverViewerXP is enabled by default on fresh installs and is enabled once on
existing configurations by a one-time upgrade step. Unticking it here (or
closing its window with its close button) keeps it disabled on later runs. See
[3.6.4.4 CoverViewerXP](#3644-coverviewerxp).

#### 3.5.4 Visualization Plugins

The **Visualization** tab controls which visual effects you want to see when
XMMS is playing your music. See section [3.6.5](#365-visualization-plugins) for
the plugins shipped with XMMS.

#### 3.5.5 Options

Here you change most of XMMS's behavior and settings.

- **Read info on** — tells XMMS when to load the information from the files in
  your playlist. **Demand** will load the information when the files are visible
  in the playlist. **Load** will load the information when you add the file to
  the playlist. Having Load turned on when loading a 6000 song playlist might
  not be a good idea. If both options are turned off XMMS will only load the
  information when the song is currently playing.
- **Convert %20 to space** — This will convert `%20` to ` ` when the filename is
  displayed in the playlist. (`%20` is what browsers use instead of space)
- **Convert underscore to space** — This will display ` ` instead of `_` in the
  playlist.
- **Dim titlebar when inactive** — Will tell XMMS to use the dimmed titlebar
  from the current skin when the window is inactive.
- **Sort "jump to file" alphabetical** — Will sort the 'Jump to file' dialog
  (available by pressing `j`) in alphabetical order instead of the order it's in
  the playlist.
- **Use realtime priority when available** — This works only if XMMS is run as
  root or is setuid as root. It will allow XMMS to get all the CPU power it
  needs, and can greatly improve the playback on slower systems. NOTE: The 'Disk
  Writer' plugin will NOT work with this option enabled; also you need to restart
  XMMS in order for this to make a change.
- **Pause between song for [ ] seconds** — Will make a defined pause between
  each song.
- **Show windowmanager decorations** — Enables the windowmanager borders around
  XMMS.
- **Mouse Wheel adjust Volume by (%)** — If you have a mouse with a wheel, you
  can change how much of the volume to be changed when you move it up or down.
- **Allow multiple instances** — This will allow you to start more than one
  XMMS. You have to quit XMMS before this change takes effect.
- **Always show clutterbar** — Will make the OAIDV part of the main window be
  displayed all the time.
- **Save window positions** — Will save the main window's position on the screen
  instead of letting the windowmanager choose location.
- **Show numbers in playlist** — Enables the display of the internal track
  number in the playlist.
- **Equalizer enlargement linked** — Will enlarge the Equalizer together with
  the player when the size toggle is enabled.
- On desktops that report a HiDPI scale through `Xft.dpi` (150% or more),
  XMMS starts scaled up automatically so the skinned windows stay
  readable where the compositor leaves XWayland unscaled. The same
  happens on displays whose resolution is well above QHD (2560x1440) —
  for example a 32" 4K monitor (doublesize) or an 8K panel (triple
  size) — even when no DPI is reported. The automatic scale is
  whichever signal is stronger: the screen size relative to 2560x1440
  (rounded to the nearest supported scale of 1x, 2x, or 3x), or
  `Xft.dpi` relative to 96 DPI. Set `skin_autoscale=FALSE` in the
  `[xmms]` section of `~/.xmms/config` to disable both automatic
  signals (for example under KWin, which already upscales X11 windows
  itself), or set `skin_scale=<coefficient>` to choose the size
  yourself: `skin_scale=1.0` keeps the classic size on a large screen,
  values from 1.5 select doublesize (550x232), values from 2.5 select
  triple size (825x348), and `0` (the default) restores the automatic
  choice. This scale is the baseline: the Ctrl+D toggle and Options menu
  item enlarge the windows by one supported step above it, labelled
  **Double size** at a 1× baseline and **Triple size** at a 2× baseline;
  at a 3× baseline the item is disabled as **Maximum size**. The toggle
  choice is saved as `skin_enlarge` and never shrinks the windows below
  the display-appropriate baseline. To keep a non-default baseline across
  restarts, set `skin_scale` — note that XMMS rewrites its config on exit,
  so edit it while XMMS is not running. The legacy `doublesize` key is
  kept for configs with `skin_autoscale=FALSE` and no `skin_scale`.
  `window_scale` in the same section records the integer scale that produced
  the saved window positions; XMMS writes it on exit and uses it to keep
  docked windows aligned after a scale change. The main player, playlist,
  equalizer (when enlargement is linked), and saved CoverViewerXP positions
  are all rescaled to the new scale on startup. It is bookkeeping, not a
  user setting.
  A fresh install (no `config` in the XMMS user directory yet) starts with
  `doublesize=FALSE`, `skin_autoscale=TRUE`, `skin_scale=0`, and
  `skin_enlarge=TRUE`. Automatic scale picks the baseline from display size
  and DPI, and `skin_enlarge=TRUE` raises it one step above that baseline,
  capped at 3×. A typical 1080p desktop therefore opens at 2× rather than
  classic 1×, and a display whose baseline is already 2× or 3× opens at 3×.
  The first session
  opens the four-window Default window layout described in
  [3.6.4.4](#3644-coverviewerxp): main player above the equalizer on the left,
  CoverViewerXP to their right, and the playlist editor spanning below both
  columns. Existing configs are never rewritten with these fresh defaults,
  and subsequent runs restore saved positions rather than the first-run
  layout. With players sharing one profile, saving Enlarge changes the shared
  choice for the next launch without moving another running player's windows;
  its later unrelated save or exit keeps the newer deliberate choice.
- **Smooth title scroll** — Makes the title scroll go smoother.
- **Snap window at [ ] pixels** — Tells XMMS how close you can position the
  three windows until they dock / snap together with each other.
- **Use "\\" as a directory delimiter** — This will come in handy if you are
  using playlist files from a windows player, so XMMS will treat `\` as `/`.
- **Use meta data in playlists** — When enabled, all playlists will be saved
  with the configured 'Title' string for quick loading of information when you
  load a playlist.

#### 3.5.6 Fonts

Here you can change the fonts XMMS uses.

- **Use fontsets** — Will enable the usage of multi-byte charsets.
- **Playlist** — Lets you choose what font XMMS should use for the playlist.
  The default is the native 6x12 `fixed` bitmap font, rendered crisp at
  every pixel. The text size can additionally be scaled with
  `playlist_font_scale` in the `[xmms]` section of `~/.xmms/config`: a
  percentage applied to the chosen font's size **on top of the skin
  scale**, clamped to 25–400. Without a configured value, XMMS derives
  the percentage that keeps the font at that native size (100 at 1x, 50 at
  2x, 34 at 3x) and recomputes it when the skin scale changes, so the skin
  paint does the enlarging and every glyph stays crisp; a value present in
  the config is used as written, and `100` reproduces the ladder GTK2
  drew. Percentages that do not land on a real
  font size rewrite the font's XLFD name and the in-process
  bitmap-font loader rescales the glyphs to match
  ([ADR-0002](adr/0002-playlist-text-own-bitmap-font.md)), which can
  look soft, because bitmap fonts render best at integer multiples of
  their native size; `90` is one visible step smaller and still clean,
  and from 200 percent up the ladder snaps to the 10x20 HiDPI font
  instead of resampling. It only applies to fonts whose full X font name
  specifies a size, and takes effect at startup, after applying the
  Preferences dialog, and when the skin scale changes.
- **Use X font** — Makes XMMS use a font for the scrolling title in the main
  window.

#### 3.5.7 Title

The **Title format:** box allows you to alter in which order the information
about the current song is displayed.

Example: `%p - %t (%a) [%y]` will display something like
`Laibach - Alle Gegen Alle (Nato) [1994]`

Available fields are:

| Field | Meaning | Example |
| --- | --- | --- |
| `%p` | Artist | Laibach |
| `%a` | Album | Nato |
| `%g` | Genre | Electronic |
| `%f` | File name | laibach-allegegenalle |
| `%F` | File path | /home/thomas/mp3 |
| `%e` | File extension | mp3 |
| `%t` | Track name | Alle Gegen Alle |
| `%n` | Track number | 6 |
| `%d` | Date | ??? |
| `%y` | Year | 1994 |
| `%c` | Comment | Cover of D.A.F |

These fields make use of normal `printf(3)` formatting codes.

Examples:

- `%0.3n` — Will pad the track number with 0's until it's 3 chars long.
- `%30p` — Prefix-pads the artist name to 30 chars length with spaces.
- `%-30` — Same as previous, but suffix instead.
- `%-30.30p` — Suffix-pad to 30 chars and "cut" to 30 too.

### 3.6 Plugins

Plugins are what makes XMMS work. By moving most of the code out of XMMS and
into a plugin architecture it's possible to change almost everything in XMMS.
There are today 5 different types of plugins. Only a few plugins are distributed
with XMMS; you used to be able to find a lot more on `http://www.xmms.org/`
*(no longer online)*.

#### 3.6.1 Input plugins

The input plugins are what you use to play mp3, mod, wav and even movies with.

##### 3.6.1.1 Cd Audio Player

Before I explain the usage we better have a look on the configuration first.

**Device tab**

- **Device**
  - **Device** — The actual device of your CD-ROM unit. On my system I use
    `/dev/cdrom` which is a symlink to `/dev/hdc`.
  - **Directory** — This is where XMMS will "hijack" the file requester and
    present the content of the CD. On my system I have it set to `/mnt/cdrom`,
    but if you're using some sort of automounter or similar I suggest you change
    it to something like `/mnt/audio_cd` and make sure the directory exists.
- **Play mode**
  - **Analog** — Analog playback requires that you have a cable connected between
    the CD-ROM and the soundcard. Also it will not be passed through any effect
    or visualization plugins.
  - **Digital audio extraction** — This allows XMMS to pass the sound data
    through the effect and visualization plugins.
- **Volume control** — This section is only active when you're using analog
  playback.
  - **No mixer** — You can't control the volume at all.
  - **CDROM drive** — The volume is controlled directly on the CDROM; not all
    drives support this though.
- **Check drive** — Makes a rudimentary check if everything is properly
  configured.
- **Remove drive** — If you have more than 1 drive configured this will remove
  the current one.
- **Add drive** — If you have more than 1 drive on your system you can add
  another to the plugin settings.

**CD Info tab**

- **CDDB** — CDDB is used to get track information for your CD from a CDDB
  compatible database.

  You can set the environment variable `XMMS_CDDB_CLIENT_NAME` to change how
  XMMS presents itself to the CDDB server. Default value is `XMMS 1.2.8`.

  > ℹ️ The original default server `freedb.freedb.org` shut down in 2020.
  > Point this at a working CDDB/FreeDB-compatible server (e.g. a Gnudb mirror)
  > if you want online lookups.

  - **Use CDDB** — Enable CDDB use.
  - **Show network window** — Will open up a window containing useful debug
    information when XMMS tries to do a CDDB lookup.
  - **Get server list** — Press this button to get a list of alternative servers
    from the server you've configured below.
  - **CDDB server** — The CDDB server XMMS will use; default was
    `freedb.freedb.org`.

- **Track names**
  - **Override generic titles** — By enabling this, the plugin will ignore the
    'Title' settings from XMMS (section 3.5.6).
  - **Name format** — Works as explained in section 3.5.7 but you only have 4
    available variables:

    | Field | Meaning |
    | --- | --- |
    | `%p` | Performer/Artist |
    | `%t` | Track name |
    | `%a` | Album |
    | `%n` | Track number |

**Using the CD Audio Player plugin**

Now to add your CDROM tracks to the playlist. Insert an audio CD into the CDROM
drive and press the Eject button. Go to the directory which you defined earlier
(`/mnt/cdrom`) and you should see a list of tracks. They will be named
`Track XX.cda`; select the tracks you want to play and press OK. If you had
chosen an Internet database and the CD exists in it, XMMS will now display the
tracks you have chosen with their names according to the 'Name format'
configuration.

Now, that wasn't hard now was it?

##### 3.6.1.2 Mikmod player

This plugin will play numerous older "module" formats supported by the MikMod
library (`libmikmod`). MikMod can be found at
<http://www.ibiblio.org/pub/linux/apps/sound/libs/> and you'll need 3.1.6 or
better to be able to build this plugin.

In the first configuration tab you can choose in which quality mikmod should
play the modules. If you have an older soundcard you might want to change the
defaults to match your card. If the modules are played in what seems to be half
speed change 'Resolution' to 8 bit.

In the **Options** tab you have five options:

- **Look for hidden patterns in modules** can be used to play "patterns" which
  exist in the modules, but wouldn't be called when played. (Since most module
  formats decide on a pattern basis which the next pattern should be, you can
  "hide" smaller tunes within a larger module.)
- **Use surround mixing** will as hinted turn on some mixing that gives you a
  surround effect. This is however only usable if you're playing the module in
  stereo.
- **Force volume fade...** will fade out the music when the module reaches its
  end.
- **Use interpolation** can enhance the sound of the samples contained in the
  modules, unless you're really out for that old crispy retro feeling. :)
- **Default panning separation** — "The original Amiga formats had an implicit
  channel allocation (because the Amiga's hardware had same), 100% left or 100%
  right depending on the track number (left right right left, or right left left
  right, I forget). That sounded OK when they were written because most monitors
  had only a single speaker, and the flash monitors didn't separate the speakers
  more than about a foot, but when you try something like that with your
  speakers in opposite corners of the room it drives you to distraction. That
  control lessens the annoyance for file formats that don't specify the
  balance." — Simon Hosie

##### 3.6.1.3 MPEG Layer 1/2/3 player

The main reason why this player exists today is mp3 files, so what could be
better than a plugin that plays them?

It's based off the mpg123 engine and handles MPEG Layer 1/2/3 files and VBR
(variable bit rate) MP3 files. It applies the equalizer to Layer III audio and
reports sample-rate-dependent frequency references for its spectral bins.

The first configuration tab is just like the MikMod one, and again, if you have
an older soundcard and the music is going half speed, change the 'Resolution'
setting.

In the **Options** section you can tell XMMS how to handle the files you feed
it. You can tell the plugin to detect files by extension, content and both. The
reason why this option exists is to make XMMS less demanding when you add a lot
of MP3 files with the extension `.mp3`. If you use both then XMMS will first
look at the extension and then try to detect by content. This is useful if you
have CDs with music that aren't correctly named.

In the **streaming** tab you can choose a **Buffer size** in kilobytes which
XMMS will keep while streaming. This ranges from 4 → 4096 kb (which should be
sufficient for most people). The **Pre-buffer** value is how much of the buffer
XMMS should fill before starting to play the stream. (0%–90%)

I'll let Chad Armstrong describe the two following options:

> "As streaming becomes more popular, there is rising demand for better
> information about the current track being played. This 'Now Playing'
> information (also known as 'Title Streaming') allows for more information to
> be passed back to the listener. In the past, there was a method started by the
> Shoutcast group, which embedded this information in the stream itself. The mp3
> standard was never designed to allow for text information to be interleaved
> with audio data, and it is this design which can cause errors in playback. The
> Icecast Team has taken this data completely out of the mp3 data, and has
> provided it in a side channel (via UDP)." — Chad Armstrong (icemonk)

You're better off having both these options enabled. :)

In the **Title** tab you can change the way XMMS presents the mp3 files to the
playlist.

ID3 is data stored in the mp3 file and can include Artist, Album etc. If you
uncheck **Use ID3 tags** XMMS will display the filename instead of the ID3
information.

ID3V2 allows for a lot of extra data to be stored in the mp3 file, and doesn't
suffer from the limitations of ID3V1. XMMS supports the same tag fields that are
available in ID3V1 but not the extra ID3V2 frames. The 'file info' editor
displays and saves title, artist, album, comment, year, track and genre for an
ID3V2.3 or ID3V2.4 tag. XMMS preserves unknown ID3V2 frames and the audio data
while updating a tag. Files without an ID3V2 tag use an ID3V1 tag when the
fields fit. Turn on **Disable ID3V2 tags** to view and edit legacy ID3V1
metadata instead.

**Override generic titles** is used if you do not want to use the generic titles
defined in the preferences. See section 3.5.7.

The **ID3 format:** box allows you to alter in which order the information about
the current song is displayed.

Example: `%p - %t (%a) [%y]` will display something like
`Laibach - Alle Gegen Alle (Nato) [1994]`

Available fields are:

| Field | Meaning | Example |
| --- | --- | --- |
| `%p` | Artist | Laibach |
| `%a` | Album | Nato |
| `%f` | File name | laibach-allegegenalle |
| `%F` | File path | /home/thomas/mp3 |
| `%e` | File extension | mp3 |
| `%t` | Track name | Alle Gegen Alle |
| `%n` | Track number | 6 |
| `%y` | Year | 1994 |
| `%g` | Genre | Electronic |
| `%c` | Comment | Cover of D.A.F |

##### 3.6.1.4 Tone Generator

Will generate a sinus tone or a mix of several sinus tones. To use it add a
URL: `tone://frequency1;frequency2;frequency3;...`

Example: `tone://2000` will play a 2000 Hz tone.

Example: `tone://2000;2005` will play a 2000 Hz tone and a 2005 Hz tone at the
same time. Notice the 5 Hz beats between the two tones.

The use of this baffles me, but at least I can use it to annoy my neighbor's
dog.

##### 3.6.1.5 Ogg Vorbis Player

Ogg Vorbis playback is provided by the FFmpeg Audio Player. The legacy Vorbis
input plugin is retired; its editable File Info dialog remains available for
local Ogg Vorbis files. See <https://www.xiph.org/> for format information.

##### 3.6.1.6 FFmpeg Audio Player

The ffaudio input plugin plays supported local audio formats, including WAV
PCM, extensible PCM, float, A-law and μ-law files, and HTTP/HTTPS radio streams
through the shared decoder and effects pipeline. It replaces the retired Wave
player input. WAV files now use the plugin's equalizer instead of reporting
`EQ UNAVAILABLE:`.
Network playback validates TLS certificates and hostnames, follows bounded
redirects, honours the configured proxy and optional proxy authentication,
and uses the configured buffer and pre-buffer sizes. Cancellation stops a
stalled startup or read promptly. Selection and metadata lookups never open
the network. Its configuration window has three tabs:

- **Streaming.** Buffer size and pre-buffer, proxy host, port and optional
  authentication, and stream-to-disk saving settings.
- **Title.** **Override generic titles** and the **Title format** used for
  playlist and playback titles. File Info remains a read-only view for most
  formats; local Ogg Vorbis uses the retained editable comment dialog.
- **ReplayGain.** Clipping prevention, ReplayGain enable and track/album
  mode, and the 6 dB booster with limiting.

The plugin applies the classic equalizer with independent filter history per
channel and nominal octave frequency labels. The equalizer sliders and preamp
stay in the classic Equalizer window; the plugin dialog does not replace them.
Settings are saved in the `ffaudio` section of `~/.xmms/config`. Existing
`vorbis` and `MPG123` plugin settings are copied into that section when keys
are missing and are left untouched, preserving rollback settings. Disabling
this plugin in the Audio I/O preferences lets another enabled input plugin
claim the file; after AAC, WAV and Vorbis retirement no legacy fallback plugin
exists for those formats.

#### 3.6.2 Output plugins

This type of plugin is what is used to send the audio data to your soundcard or
alternative devices.

##### 3.6.2.1 Disk Writer

The **Disk Writer** plugin will only output the music into a `.wav` file in the
**Path** you set in its configuration window.

##### 3.6.2.2 ALSA Output

Undocumented.

#### 3.6.3 Effect plugins

Effect plugins can alter the sound of the music you are listening to.

##### 3.6.3.1 Echo

Adds an echo effect to the audio.

In the configuration you can change **Delay**, **Feedback**, **Volume** and
enable **Surround Echo**.

##### 3.6.3.2 Extra Stereo

Enhances the stereo effect on the audio.

In the configuration screen you can choose intensity.

##### 3.6.3.3 Voice removal

A simple voice removal plugin, no configuration.

#### 3.6.4 General plugins

Mostly used for controlling XMMS and passing data to other programs.

##### 3.6.4.1 IRman Control

With this plugin you can use a remote control compatible with IRman to control
XMMS. To set the functions on the remote control, open the configuration screen
and choose on which device the IRman is on. Press the function you want to
assign and then press the button on the remote which you want it to use for the
current function.

**Device**

- **Device** — The serial device your IRman is plugged into.
  (COM1 = `/dev/ttyS0`, COM2 = `/dev/ttyS1`)
- **IR code length** — Undocumented.

**Controls**

- **Play – Repeat** — These will effectively press the appropriate corresponding
  button in XMMS and cause that action to immediately take effect.
- **+100** — Allows you to specify a number between 100 & 199. To properly enter
  one of these numbers, you first press the corresponding button on your remote
  control for the +100 action. Then within 2 seconds, you must press the next
  number and so on.

  Example: To enter 115 you press the +100 button, then within 2 seconds press
  the 1 button, then within 2 seconds press the 5 button.

- **Playlist** — This tells the XMMS IRman plugin that you are about to enter a
  number for the playlist you'd like to load. You have 2 seconds after pressing
  the corresponding playlist button on your remote control to enter the
  appropriate number.
- **0–9** — These are used to either jump to a certain track number in a loaded
  playlist, or to load a specific playlist. To jump to a track, simply press the
  corresponding number and it will begin playing the specified track number. To
  enter numbers larger than 9, you have 2 seconds between each number press to
  enter the next number.

  Example: To jump to track 54, you must press the 4 button within 2 seconds
  after pressing the 5 button.

**Playlists: 0–99**

Here you may specify up to 100 different playlists you have already saved on
your hard drive. Simply type in the absolute path to the playlist (`.m3u`) file
for as many entries as you need. The number associated with the path you specify
is the number that you will use to load that playlist.

Example: To load playlist number 0, you first press the corresponding
"playlist" button on your remote control, then within 2 seconds you must press
the 0 button.

##### 3.6.4.2 Joystick Control

This plugin allows you to control XMMS from a joystick. The configuration is
rather straight forward and since I don't have a joystick, I'll leave it up to
you to figure it out.

##### 3.6.4.3 Song Change

This plugin will run a defined program each time you change song in XMMS.

In the configuration you can define what will happen when the song changes or
when the Playlist reaches the end.

Available information you might want to pass to the program:

| Field | Meaning |
| --- | --- |
| `%F` | frequency (in hertz) |
| `%c` | number of channels |
| `%f` | filename (full path) |
| `%l` | length (in milliseconds) |
| `%n` | name |
| `%r` | rate |
| `%s` | name |
| `%t` | playlist position |

Example: `echo "%n" >>~/xmms_log` will fill your `~/xmms_log` file with all the
songs you have listened to.

##### 3.6.4.4 CoverViewerXP

CoverViewerXP shows the current track's album art and local `.lrc` lyrics in a
WinAmp-style window that is always drawn with the active XMMS skin and
follows the player's skin and skin scale. It
reads embedded cover art and cover images from the cover directory (default
`~/.xmms/Covers/`), and displays and edits `.lrc` files in the lyrics directory
(default `~/.xmms/Lyrics/`). Both directories follow `XMMS_USER_DIR` when that
variable is set. Right-click inside the window for its menu, or press `l` to
toggle lyrics, `f` for fullscreen, and `Space` to pause or resume playback.

###### Configuration file locations

All package formats store player settings in `config` inside the XMMS user
directory:

- `.deb` packages and the AppImage use `~/.xmms/config`.
- The Snap sets `XMMS_USER_DIR` to `$SNAP_USER_COMMON/.xmms`, so its settings
  live at `~/snap/xmms-classic/common/.xmms/config` for a normally installed
  snap and survive snap refreshes.
- Setting `XMMS_USER_DIR` overrides `~/.xmms` for custom or test runs.

###### Default enablement and one-time upgrade enablement

CoverViewerXP is no longer disabled by default:

- On a fresh install with no `config` yet, `libcoverviewerxp.so` is included
  in `enabled_gplugins` and loaded through the normal General plugin loader.
  Fresh configuration also records
  `coverviewerxp_default_applied=TRUE` under `[coverviewerxp]`.
- When an existing installation upgrades to this release, its first launch
  with a config that lacks `coverviewerxp_default_applied=TRUE` records that
  marker and adds `libcoverviewerxp.so` to `enabled_gplugins` unless it is
  already listed. This happens once even if you closed CoverViewerXP in an
  older release. Users who already have it enabled are not placed or resized
  by the upgrade step, and their other settings are left alone.
- The migration runs inside the player's config loading on every package
  format. It does not use `postinst` scripts, launcher wrappers, or release
  version comparisons. It works the same for `~/.xmms/config` (`.deb` and
  AppImage) and `$SNAP_USER_COMMON/.xmms/config` (snap refresh), because all
  three go through `XMMS_USER_DIR` / `~/.xmms`. Each separate config
  directory gets its own one-time enablement. If two installations share one
  config directory, whichever launches first records the marker and the
  other does not repeat the migration. If CoverViewerXP was not built or its
  module is absent, the `enabled_gplugins` entry is ignored harmlessly.

###### The context menu

Right-click inside the window opens a standard GTK4 popup menu anchored at
the pointer position. It has exactly four items, grouped with separators:

- **Manage covers…** opens the cover manager for the cover directory.
- **Edit lyrics…** opens the lyrics editor for the current track.
- **Fullscreen** toggles fullscreen and shows a checkmark while active.
- **Settings…** opens the CoverViewerXP Settings dialog.

The menu deliberately carries no transport controls, no display toggles, and
no hide entry. Playback transport lives on the main player, the bottom
control bar, media keys, and `Space`, and persistent display options belong
in the Settings dialog.

###### Skinned chrome

CoverViewerXP is always drawn with the active XMMS skin, like the main,
equalizer, and playlist windows; it has no unskinned mode. The old
"Disable skin" option and its `skinned=` config key are gone. A leftover
`skinned=` line in an existing `[coverviewerxp]` config section is ignored
with no migration, and the window renders skinned either way.

###### Closing and disabling

- To disable CoverViewerXP, press `Escape` while the window is windowed, or
  click the window's close button (or close the window through the window
  manager). Both paths run the same disable as unticking **CoverViewerXP**
  in Preferences → General Plugins, and all of them save `config`. Since
  `coverviewerxp_default_applied` is already `TRUE`, a disable stays
  honored on later launches even when disabling all General plugins removes
  the `enabled_gplugins` key from disk. To turn it back on later, tick
  **CoverViewerXP** in Preferences → General Plugins. A manual re-enable
  opens at its saved position and size (or the generic default `360x360` skin
  units if none was saved), not the first-run layout.
- There is no session-only hide. The former **Hide CoverViewerXP** menu
  entry is gone, because a window hidden until restart had no way back.
- Pressing `Escape` while fullscreen exits fullscreen first; a second press
  disables the plugin.
- Minimizing or hiding the main player does not hide CoverViewerXP. Turning on
  **Show windowmanager decorations** (`show_wm_decorations=TRUE`) still
  disables dock-follow.

###### Fullscreen is a session-only mode

Fullscreen is temporary and never saved to `config`. Toggle it with `f`,
double-click on the title band, or the menu's checkable Fullscreen item;
`Escape` or `f` exits. The `[coverviewerxp] fullscreen` config key is no
longer read or written, so a leftover `fullscreen=` line in an existing
config is ignored harmlessly and the next launch always opens the window at
its saved position and size.

###### The Settings dialog

The Settings dialog opens from the context menu's **Settings…** item or from
Preferences → General Plugins → Configure. Every change applies
immediately. Checkboxes and the slideshow interval apply and save the
moment you change them, folder **Browse** applies when you pick a
directory, and text entries apply on `Enter` or when the entry loses
focus. A single **Close** button replaces the old Apply/Close pair, so
closing the dialog never discards anything and there is no unapplied state
to lose.

Settings labels follow the glossary:

- **Show cover index strip** toggles the cover index strip (never "picture
  index").
- **Hide when no cover is available** hides the window while the current
  track has no cover image and shows it again when one is found.
- **Show transport buttons** toggles the bottom control bar.

There is no skinned or fullscreen checkbox; chrome is always skinned and
fullscreen is a session-only mode.

###### Slideshow and cover advance

Slideshow is off by default, so clicking the cover advances to the next
image by hand. Tick **Slideshow** in Settings to have CoverViewerXP advance
automatically every **Slideshow interval (seconds)** (1 to 60, default 3);
the arrow keys and `z`/`b` also move between images.

###### The Default window layout on first run

A fresh profile opens four windows in the Default window layout (main,
equalizer, CoverViewerXP, and playlist editor are all visible):

- The main player sits directly above the equalizer on the left
  (`equalizer_visible=TRUE`, `playlist_visible=TRUE`).
- CoverViewerXP sits to the right of the main player and equalizer and spans
  both of their heights, with an initial skin size of `275x232` skin units.
  The generic non-layout default `360x360` in `cvr_config` is unchanged and
  still applies when no saved size exists outside the layout passes.
- The playlist editor sits below both columns, left-aligned with the main
  player, with `playlist_width=550` and `playlist_height=232` (skin units).

Adjacent windows are Edge-docked: their window rectangles touch with 0 px gap
and 0 px overlap, so WinAmp group docking moves the touching windows together.
(The thin dark line where two windows meet is the skins' own border bevel art,
not a gap or overlap.) The whole block is centered on the monitor and clamped
to its workarea. Final positions and CoverViewerXP's size are computed from
measured window rectangles after the skin is loaded and the windows are mapped
and sized, then saved to `config` (`player_x/y`, `equalizer_x/y`,
`playlist_x/y/width/height`, and `[coverviewerxp]` `window_x`, `window_y`,
`window_width`, `window_height`).

Sizes above are in unscaled skin units. Multiply by the runtime skin scale
`s` for device pixels (`275x232` at scale 2 is `550x464` px). Because fresh
defaults enable both `skin_autoscale=TRUE` and `skin_enlarge=TRUE`, the
runtime scale is at least the display baseline scale (typically 2 on a 1080p
desktop and 2 or 3 on high-resolution or high-DPI displays). Placement runs
after startup scaling settles, so CoverViewerXP stays flush with the columns
it spans.

###### Placement after a one-time upgrade enablement

Only a profile that was auto-enabled by the one-time upgrade migration gets
one-time placement on that launch. Main player, equalizer, and playlist
positions, sizes, and visibility are never moved, resized, or toggled by it.

- When saved CoverViewerXP geometry is missing or invalid, CoverViewerXP is
  set once to `275x232` skin units and positioned from the measured player
  windows after startup layout and skin load. Usable saved coordinates and
  dimensions are left unchanged. A leftover `fullscreen=` key under
  `[coverviewerxp]` is ignored; fullscreen is a session-only window mode and
  is never saved to config.
- Candidate positions are tried on the workarea of the monitor containing the
  main player, in this order:
  1. Immediately right of the top-row cluster and top-aligned with the main
     player. The cluster ends at the equalizer's right edge if the equalizer
     sits horizontally beside the main player, or at the main player's right
     edge otherwise.
  2. Immediately below the visible playlist editor (or below the lowest of
     main/equalizer when the playlist is hidden), left-aligned with the main
     player.
  3. Immediately left of the main player, top-aligned with it.
- Candidates 1-3 must lie completely inside the workarea without overlapping
  any visible main player, equalizer, or playlist window. If none fits cleanly,
  XMMS picks the candidate with the largest on-screen workarea intersection
  and clamps CoverViewerXP inside that workarea, allowing overlap only as this
  last-resort fallback. The chosen position and size are saved, so the next
  launch opens there without running upgrade placement again. Otherwise
  saved CoverViewerXP `window_x`/`window_y` stay absolute across skin scale,
  DPI and restart changes.

###### Resizing by the grip

Drag the bottom-right resize grip to resize CoverViewerXP. Widths snap to
steps of 25 from base 250 and heights to steps of 29 from base 230 in unscaled
skin units, with a minimum size of `250x230`. Programmatic first-run and upgrade
placement can set `275x232` directly; once you drag the grip vertically, the
height snaps back to the `230 + 29k` grid (for example 230 or 259). Sizes are
applied directly during pointer motion, so resizing does not flood stderr with
`gdk_frame_timings_throttling_hint` warnings, and the cover settles to a crisp
scaled render after the drag ends. Releasing the button outside the window,
gesture cancellation, or leaving the window during an active drag ends the
resize cleanly, so later mouse motion inside the window cannot resize it
without a fresh grip press.

###### Online lyrics and LRCLIB

CoverViewerXP's lyrics support in current builds is local-only: it reads and
saves `.lrc` files under `~/.xmms/Lyrics/` and never contacts LRCLIB or any
other online lyrics service. Online LRCLIB retrieval is planned as an opt-in
feature that stays off by default and runs only on an explicit user action;
there is no `lyrics_online_fetch` key in current code and enabling the plugin
by default does not enable any network lyrics fetching.

#### 3.6.5 Visualization plugins

Eye candy plugins.

##### 3.6.5.1 Blur scope

A simple blurring oscilloscope. In the configuration you can change the color
with the standard GTK color dialog.

##### 3.6.5.2 OpenGL Spectrum analyzer

Displays a rotating spectrum analyzer disc. In the configuration you can enable
3DFX fullscreen mode. If you have a DRI enabled version of XFree it will display
it windowed but captures the mouse (at least on my system). To leave fullscreen
mode press the `Escape` key on your keyboard.

The `z x c v b` keys are bound to the same as in the main window of XMMS. Use
the arrow keys to change the X and Z axis, and `Q` + `W` to change the Y axis.

Pressing `Enter` will change back to the default settings.

On a Wayland session, prefer the vis host plugin. It is installed as
`libopengl_spectrum_vis.so` under the `VisClient` directory of the XMMS plugin
tree and runs in its own process through `xmms-vis`, so a graphics driver crash
cannot take playback down with it. Start it with
`xmms-vis --plugin <path-to-libopengl_spectrum_vis.so>`. The vis host plugin
renders through EGL, has no 3DFX fullscreen mode, and toggles compositor
fullscreen with `F11` or `Alt+Enter` (`Escape` leaves fullscreen).

##### 3.6.5.3 Simple Spectrum analyzer

Displays the oh-so-standard green-yellow-red spectrum bars. No configuration.

##### 3.6.5.4 Santa DJ Visualization

Santa DJ runs in `xmms-vis`. The LED sign scrolls the current track from
right to left. The desk shows the frequency spectrum, and the tree lights
and ceiling spotlights react to the music.

Under **Scene**, **Santa tobacco pipe** and **Strobe lights on strong beats**
are on by default. Turn off the strobe option to keep the moving beams
without the flashes.

Under **Fullscreen**, **Keep screen awake** is on by default. In fullscreen
it prevents the screen saver or screen blanking on Wayland and X11 desktops
that support idle inhibition. Turning the option off saves the preference
and releases the inhibition immediately.

Use `F11` or `Alt+Enter` to toggle fullscreen and `Escape` to leave fullscreen.
The plugin's About dialog also lists these shortcuts.

---

## 4. Command Line Options

`xmms-classic --help` will produce:

```
Usage: xmms-classic [options] [files] ...

Options:
--------

  -h, --help                    Display this text and exit.
  -n, --session                 Select XMMS session (Default: 0)
  -r, --rew                     Skip backwards in playlist
  -p, --play                    Start playing current playlist
  -u, --pause                   Pause current song
  -s, --stop                    Stop current song
  -t, --play-pause              Pause if playing, play otherwise
  -f, --fwd                     Skip forward in playlist
  -e, --enqueue                 Don't clear the playlist
  -Q, --queue                   Add file(s) to playlist and queue

  -S, --toggle-shuffle[=SWITCH] Toggle the 'shuffle' flag.
  -R, --toggle-repeat[=SWITCH]  Toggle the 'repeat' flag.
  -A, --toggle-advance[=SWITCH] Toggle the 'no playlist advance' flag.

                                SWITCH may be either 'on' or 'off'

  -m, --show-main-window        Show the main window.
  --show-all-windows            Bring all XMMS Classic windows to the front.
  --show-skinned-windows        Bring the skinned windows to the front.
  -i, --sm-client-id            Previous session ID
  -v, --version                 Print version number and exit.
  -q, --quit                    Close remote session.
```

The launcher context menu also exposes **Show All Windows** and **Show
Skinned Windows** actions. Show All Windows brings the three skinned windows,
open visualizations, CoverViewerXP, and open Preferences or About windows to
the front. Show Skinned Windows only brings the player, playlist, and
equalizer windows to the front.

> ℹ️ The original `Report bugs to http://bugs.xmms.org` line is no longer valid.
> For this fork, please report bugs at
> <https://github.com/xmms-classic/xmms-classic/issues>.

You can specify files on the command line, e.g:

```
xmms-classic file1.mp3 file2.mp3 file3.mp3
xmms-classic *.mp3
xmms-classic playlist.m3u   (note: playlists must be named .m3u)
```

If you do this while XMMS is running, the current playlist will be cleared and
the files/playlist specified on the command line will be used instead.

To keep the current playlist intact use the `-e` option. For more information
type `man xmms-classic`.

---

## 5. Features

### 5.1 Supported File formats

- OGG Vorbis
- MP2 and MP3 streams
- WAV/AU samples

Module formats:

```
mod, xm, s3m, med, it
669, amf, dsm, far
gdm, imf, m15, mtm
stm, stx, ult, uni
```

Others:

- CD audio
- shout/icecast

### 5.2 Supported Features

- Seeking in files
- Volume/Balance
- Shuffle play
- Repeat play
- Playlist editor
- Spectrum Analyzer
- One Line mode à la WinShade in WinAmp
- Oscilloscope
- Timer Elapsed/Timer Remaining
- Plug-in system Output/Input/Effect/General/Visualization
- Equalizer
- Enlarged window size option (Double/Triple size)
- WinAmp 2.0 skin support (can use `wsz` files)
- GTK Requesters (with theme support)
- Streaming/Shoutcast(1.0/1.1)/Icecast support
- Auto remove borders if the WM has support for it
- Gnome/AfterStep/WindowMaker dock app
- Fast jump in playlist
- Scroll wheel support
- Save to wav option
- Saves http streams to HD
- HTTP authentication
- Plays MPEG layer 1/2/3 also wav and formats supported by mikmod
- Compiles and works on other UNIX's
- Proxy authentication support

---

## 6. Obtaining XMMS

> ℹ️ The original `http://www.xmms.org/download.php` page and its FTP mirrors
> are no longer available. This fork is distributed exclusively via its GitHub
> repository: **<https://github.com/xmms-classic/xmms-classic>**.

Original distribution channels (now defunct):

- <http://www.xmms.org/download.php> *(offline)*
- `ftp://ftp.xmms.org/pub/xmms/` *(offline)*
- `ftp://ftp.sunet.se/pub/multimedia/xmms/` *(offline)*

Skins made by Linux users were originally found at:

- <http://www.xmms.org/skins.php> *(offline)*
- <http://themes.freshmeat.net/browse/966/> *(offline)*

---

## 7. Misc

### 7.1. Shoutcast support

To make Netscape use XMMS on Shoutcast streams you just have to load up Netscape
and choose **view/preferences/Navigator/applications**, add a new handler:

- set mimetype: `audio/x-scpls`
- set application: `xmms-classic %s`

hit the OK button and off you go!

And for mp3 streams:

- Set mimetype: `audio/x-mpegurl`
- Set suffix: `m3u`
- Set application: `xmms-classic %s`

### 7.2. Tips and Tricks

If you have a windows partition with WinAmp installed, a good idea would be to
set the `SKINSDIR` variable to that dir.

XMMS features some command line options like next/previous songs; those things
can be bound to a key. I use AfterStep and the useless window keys for this.
Here is an example from my `.steprc`:

```
Key     Meta_R  A       N       Exec "xmms" xmms-classic -r
Key     Menu    A       N       Exec "xmms" xmms-classic -f
```

If you want all your mp3's in one playlist an easy way is:

```sh
locate .mp3 > /path/to/playlistname
```

(considering you have a fairly recent `updatedb` — don't blame us if `locate`
doesn't find the file you downloaded 3 minutes ago)

---

## 8. Bugs

There are no known bugs at this time, but if you do find one, please report it.

> ℹ️ The original `http://bugs.xmms.org` tracker is no longer online. For this
> fork, please report bugs at
> **<https://github.com/xmms-classic/xmms-classic/issues>**.

---

## 9. Contact

> ℹ️ The original `@xmms.org` contact addresses below are no longer active. The
> original XMMS developers have long since moved on. For this fork, please use
> the [GitHub issue tracker](https://github.com/xmms-classic/xmms-classic/issues). The
> historical contacts are preserved here to credit the original team:

| Name | Role | Historical address |
| --- | --- | --- |
| Peter Alm | developer | `peter at xmms.org` |
| Håvard Kvålen | developer | `havardk at xmms.org` |
| Thomas Nilsson | docs, support | `thomas at xmms.org` |
| Olle Hällnäs | docs, support | `olle at xmms.org` |

Developing several features in parallel? See [docs/parallel-development.md](parallel-development.md) for the per-worktree workflow.
