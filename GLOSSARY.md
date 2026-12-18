# XMMS

A Linux multimedia audio player whose chrome is drawn from classic WinAmp
skins rather than from stock toolkit widgets.

## Language

**Skin**:
The set of bitmaps and layout data that determines a window's appearance.
_Avoid_: theme, look-and-feel

**Skinned window**:
A window whose chrome is drawn from a skin — the main player, the playlist
editor, and the equalizer.
_Avoid_: main window (ambiguous), themed window

**Widget list**:
The set of interactive regions inside a skinned window.
_Avoid_: control list, hit area

**Pixel parity**:
Byte-identical rendered output between a build and its committed
baseline. Held as an acceptance bar for the three skinned windows.
_Avoid_: visual parity, looks the same

**Player core**:
The process that runs playback, loads the plugins, and owns the three
skinned windows.
_Avoid_: server, daemon, backend

**Control socket**:
The per-session AF_UNIX socket on which the player core serves commands
to control clients.
_Avoid_: session socket, IPC socket

**Control client**:
A separate process that drives or observes the player core over the
control socket, such as the wmxmms dock app, the preferences client, or
a vis client.
_Avoid_: remote, frontend

**Vis plugin**:
A visualizer loaded into the player core through the in-process plugin
ABI.
_Avoid_: visualization plugin (ambiguous with vis client)

**Vis client**:
A control client that fetches visualization frames over the control
socket and renders them in its own windows.
_Avoid_: external visualizer

**Vis host plugin**:
A visualizer plugin loaded and rendered inside the vis client, in a
window of the vis client's own, rather than inside the player core. Each
lives in `vis/plugins/<snake_case_name>/` and installs flat as
`lib<name>_vis.so` under `VisClient`.
_Avoid_: xmms-vis plugin (process name), external visualizer plugin

**Keep screen awake**:
The Santa DJ option, on by default, that prevents the desktop's idle screen
saver or blanking while the Santa DJ visualization is fullscreen. Turning it
off is remembered for later runs.
_Avoid_: disable screensaver, prevent sleep, keep alive

**CoverViewerXP plugin**:
The optional in-process General plugin that displays local album art and
lyrics in a classic skinned window, with opt-in LRCLIB retrieval when
enabled.
_Avoid_: cover plugin, CoverViewer

**Cover directory**:
The directory where the user keeps album cover images, defaulting to
`~/.xmms/Covers/`.
_Avoid_: image directory, album art folder

**Lyrics directory**:
The directory where CoverViewerXP stores local lyrics files, defaulting to
`~/.xmms/Lyrics/`.
_Avoid_: lyrics folder, lyric cache

**LRC file**:
A `.lrc` file in the lyrics directory holding timed or untimed lyrics in
the legacy line-timestamp format. Existing LRC files remain readable and
editable.
_Avoid_: lyrics XML, lyric text, `.lrs` file

**Lyricsfile**:
A UTF-8 YAML document conforming to the Lyricsfile 1.0 format, stored as a
`.lyricsfile.yaml` file in the lyrics directory. It holds track metadata,
synced lines with optional end times and word timings, plain lyrics, and
an instrumental flag. New stored lyrics use this format.
_Avoid_: lyrics YAML, LRC YAML, `.lrs` file

**LRCLIB retrieval**:
The optional, opt-in CoverViewerXP action that fetches lyrics from the
LRCLIB service over the network and saves them as a Lyricsfile. It is
disabled by default and runs only on an explicit user request.
_Avoid_: online lyrics sync, automatic lyrics download

**Synced lyrics**:
Lyrics whose timestamps select and auto-scroll the current line during
playback, whether from LRC time tags or Lyricsfile `lines`. Files without
timestamps display as static lyrics.
_Avoid_: timed lyrics highlighting when referring to the display state

**Skin scale**:
The integer multiplier (1×–3×) applied to skinned window layout, drawing,
and hit regions.
_Avoid_: zoom, resolution

**Baseline scale**:
The skin scale selected from an explicit user setting or the display's
resolution and DPI. It is the size skinned windows use unless the user
deliberately enlarges them.
_Avoid_: default double size, normal mode

**Enlarged windows**:
The state where skinned windows use one skin-scale step above the
baseline scale.
_Avoid_: double-size mode

**Release version**:
The SemVer `MAJOR.MINOR.PATCH` version XMMS Classic assigns to its own
releases, beginning at 0.1.0; before 1.0, PATCH carries fixes and MINOR carries
features or breaking changes.
_Avoid_: fork version, upstream version

**Upstream baseline**:
XMMS 1.2.11, the last original XMMS release, kept as provenance for this
preservation fork rather than as part of XMMS Classic's version sequence.
_Avoid_: parent version

**Release tag**:
The annotated `vMAJOR.MINOR.PATCH` Git tag on `main` that identifies a release
version and is validated by the release workflow.
_Avoid_: version tag

**Draft release**:
A GitHub Release whose notes and assets can still be edited or replaced; its
release tag and version remain mutable until publication.
_Avoid_: pre-release

**Published release**:
A GitHub Release after manual publication; its tag, version, notes, and assets
are immutable release history.
_Avoid_: final release, live release

**Unpublished release tag**:
A release tag whose GitHub Release has not been published, including one with
no Release yet; the documented exception that may be deleted or force-updated
to reuse its version.
_Avoid_: draft tag
