# XMMS

A Linux multimedia audio player whose chrome is drawn from classic WinAmp
skins rather than from stock toolkit widgets.

## Language

**Supported audio format**:
A container and codec combination with verified playback under documented
limits, such as 16-bit little-endian PCM in RIFF/WAVE.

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

**Probing**:
The check that determines whether an input plugin can handle a file or
stream before XMMS chooses it for playback.

**Audio decoding**:
The conversion of an audio track into samples the player can process.

**Decoder instance**:
One decoder working on one open source. The same input plugin can have
separate instances for the current track and its possible successor.

**Audio pipeline**:
The path decoded frames take through processing and buffering to the
selected output. Compatible tracks can share a continuous pipeline.

**Playback capability**:
A feature available for a particular source, processing chain and output.
For example, a decoder may support seeking in a file but lack it on a
live stream.

**Audio frame**:
One sample from each channel at the same instant. A stereo frame contains
one left sample and one right sample.

**Native sample rate**:
The sample rate of the decoded track before the player resamples it.

**Negotiated output format**:
The sample representation, rate, channel layout and data arrangement
that the player and the selected output agree to use.

**Bit-perfect playback**:
Playback that preserves the decoded PCM sample values, order, channels
and rate through the player's output boundary. A system mixer or device
can still change the audio downstream.

**Playback**:
The session in which XMMS opens a track, processes its audio and sends it
to the selected output. The session includes pauses and seeks.

**Playback identity**:
What distinguishes one start of a track from every other start. A seek
preserves it, while replaying the same playlist entry creates a new one.
_Avoid_: playlist position, filename

**Playback revision**:
A version of the current playback that changes on seek. A position report
from before the seek belongs to the previous revision.

**Playback coordinator**:
The part of the player core responsible for deciding how playback responds
to user commands, decoder results and output progress.

**Playback snapshot**:
A consistent view of one playback at a particular moment, including its
identity, revision, state and position.

**Playback outcome**:
The single reason a playback ended, such as natural completion, a user
stop or an output failure.

**Retry**:
A listener's request to start a fresh playback of the entry that failed.
Automatic recovery continues the existing playback.

**Playlist recovery sequence**:
The run of automatic attempts to find a playable entry after a failure.
It ends on meaningful playback progress, natural completion, listener
intervention or exhaustion of the eligible entries.

**Seek target**:
The position requested by a listener or control client. The player may
still be establishing where playback can resume.

**Confirmed playback position**:
The position the player has established for the current playback
revision. After a seek it can differ from the requested target.

**Finite network media**:
A recording served over a network with a definite end. The player may
learn its duration or whether it supports seeking only after opening it.

**Live stream**:
An ongoing broadcast, such as an internet radio station. The station
can change the song title many times during one playback.

**Rebuffering**:
A temporary interruption while the player gathers enough audio to
resume after a shortage during playback.

**Decoder end of stream (EOF)**:
The point at which the decoder reaches the natural end of the current
source. The output may still hold audio from that source.

**Draining**:
The part of playback when decoding has finished but valid audio from
the track is still waiting for presentation. This can follow decoder
EOF or an error near the end of a track.

**Presentation position**:
The output's best estimate of which part of the audio the listener hears.
Audio waiting in a buffer is still ahead of this position.

**Lossless pause**:
A pause after which playback resumes at the first unplayed frame, without
skipping or repeating audio.

**Track boundary**:
The point in continuous audio where one track ends and the next begins.

**Successor**:
The playlist entry that would play next if the current track ended
naturally. With repeat enabled, the current entry can be its own successor.

**Next-track preparation**:
Opening a possible successor and decoding its first frames privately
while the current track plays. The choice can still change.

**Commitment point**:
The moment when withdrawing the successor's audio would also disrupt
the current track. The listener may still hear the current track.

**Queue reservation**:
A queued entry set aside for a committed transition. It stays in the
queue until presentation starts unless the listener removes it first.

**Track completion**:
The natural end of one playback when the output reaches the end of that
track's audio. The output may already hold frames from the next track.
_Avoid_: decoder EOF, stop

**Gapless playback**:
Continuous playback of consecutive tracks with no samples added or lost
at the transition. Silence recorded in either track is part of its audio.

**Gapless trimming**:
Removal of the leading delay and trailing padding introduced by encoding
a track. Silence in the original recording stays intact.

**Feature parity**:
Users can still perform the same tasks with their existing media and
settings, even when a different component provides a feature.

**Input plugin retirement**:
Removal of an input plugin once XMMS can provide all its user-facing
capabilities without it, including any tag editing and radio playback.

**Development profile**:
The persistent XMMS settings, playlists and player controls for manual
playback in one worktree. Rebuilding the player keeps the same profile.
_Avoid_: player session

**MCP profile**:
The persistent XMMS settings, playlists and player controls for GTK
inspection in one worktree. Resetting this profile leaves the development
profile intact.

**Test profile**:
Temporary XMMS settings, playlists and player controls for one automated
test. A test can run several players in the same test profile.

**Build profile**:
A named set of choices for compiling and checking XMMS. Several build
profiles can share one worktree's development profile.

**Shared setting**:
A preference with one saved value for all players using the same profile.
Running players can differ in when they adopt that value.

**Preference edit**:
A deliberate change to a setting through XMMS or a control client.
Automatic display scaling and saving an unchanged preference on exit
do not count as edits.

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
The in-process General plugin that displays local album art and local `.lrc`
lyrics in a classic skinned window, enabled by default on fresh installs and
enabled once on existing configs by a one-time migration. Its close button or
Escape outside fullscreen disables it, as does the General Plugins toggle,
and that choice is remembered on later runs. LRCLIB retrieval remains opt-in
and off by default.
_Avoid_: cover plugin, CoverViewer

**CoverViewerXP context menu**:
The right-click menu of CoverViewerXP, containing only cover management,
lyrics actions (editing, plus opt-in LRCLIB retrieval once implemented),
fullscreen, and settings. Playback transport and persistent display options
do not belong in it.
_Avoid_: transport menu, popup button list

**Default window layout**:
The edge-docked arrangement with the main player above the equalizer on the
left, CoverViewerXP (`275x232` skin units) to their right, and the playlist
editor (`550x232` skin units) below both columns, centered in the primary
monitor's desktop work area. It applies on first run and on each entry into
enlarged windows, where visible windows take their default slots without
visibility changes and the prior baseline arrangement is restored on exit.
Upgrade auto-enablement instead uses one-time adjacent placement that leaves
main, equalizer, and playlist positions, sizes, and visibility unchanged.
_Avoid_: cover grid, snapped layout

**Edge-docked**:
The state of two skinned windows that share a length of edge with no gap
or overlap. A single shared corner does not count.
_Avoid_: overlapping snap, visually flush

**Edge-docked group**:
A set of visible skinned windows connected by shared edges, directly or
through other visible windows. Dragging the player moves its group;
dragging another member moves that window independently.
_Avoid_: snapped panels

**Detached window**:
A skinned window with no edge-docked neighbors.
_Avoid_: floating panel

**Grab point**:
The point on a skinned window where the user began a drag. Its position
within the window stays fixed even when a boundary stops the window.
_Avoid_: current pointer position

**Desktop reservation**:
An area the desktop environment sets aside for its own use, such as a
taskbar or dock. A reservation can cover all or part of a monitor edge.
_Avoid_: panel space, screen margin

**Desktop work area**:
The space on a monitor available to application windows after accounting
for desktop reservations.
_Avoid_: screen size, desktop bounds

**Oversized group**:
An edge-docked group whose windows cannot all fit within the available
desktop work areas at their current sizes and relative positions.
_Avoid_: oversized layout

**Boundary override**:
Permission to cross desktop work area boundaries for one move or resize
gesture, requested by holding Shift when the gesture begins.
_Avoid_: disabling snapping

**Move snapping**:
Alignment of a moving skinned window or edge-docked group with a nearby
window edge or desktop work area boundary.
_Avoid_: docking, drag limit

**Resize snapping**:
Alignment of a dragged window edge with a nearby window edge or the
boundary of the desktop work area.
_Avoid_: resize step

**Shared window layout**:
The user's baseline-scale arrangement of skinned windows across application
restarts. It is preserved while enlarged windows shows the Default window
layout and restored when an in-session enlargement ends.
_Avoid_: per-scale layout

**Intended position**:
The last desktop position deliberately chosen by the user for a skinned
window or edge-docked group.
_Avoid_: saved recovery position

**Recovery position**:
The temporary position of a skinned window or edge-docked group whose
intended position is inaccessible.
_Avoid_: moved window position

**Accessible window**:
A skinned window with enough draggable title-bar area inside an available
monitor work area to bring it back.
_Avoid_: reachable window, visible window

**Window recovery**:
Placing an inaccessible window or edge-docked group in an accessible
position without discarding its intended position.
_Avoid_: window reset

**Cover viewer chrome**:
The skinned furniture drawn around CoverViewerXP's content area from the
active skin: pledit frame bands, the title band, the bottom control bar,
the maximize/restore toggle, the close button, the resize grip, and the lyrics
scroll thumb on the right border. It is always active; CoverViewerXP has no
unskinned mode.
_Avoid_: cover window skin, cover frame decoration

**Cover index strip**:
The row of cover thumbnails along the bottom of CoverViewerXP that selects a
cover image from the current cover set when more than one image is available.
_Avoid_: thumbnail bar, index strip (unqualified), picture index

**Hide when no cover is available**:
The CoverViewerXP setting, off by default, that hides its window while the
current track has no cover image and shows it again when one is found.
_Avoid_: auto-hide, enable auto-hide, disable auto-hide

**Cover resize step**:
The increment in unscaled skin units for a CoverViewerXP grip drag when
resize snapping does not apply.
_Avoid_: smooth resize, snap size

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
A UTF-8 YAML document conforming to the Lyricsfile 1.0 format, planned for
storage as a `.lyricsfile.yaml` file in the lyrics directory by ADR 0010's
2026-12-18 amendment. Current builds do not implement Lyricsfile storage and
read and save `.lrc` files only.
_Avoid_: lyrics YAML, LRC YAML, `.lrs` file

**LRCLIB retrieval**:
The planned optional, opt-in CoverViewerXP action that would fetch lyrics
from the LRCLIB service over the network on an explicit user request. It is
off by default and not implemented in current builds: there is no online
fetch action and no `lyrics_online_fetch` config key in code, and default
plugin enablement never turns on online fetching.
_Avoid_: online lyrics sync, automatic lyrics download

**Synced lyrics**:
Lyrics whose timestamps select and auto-scroll the current line during
playback. Current builds read timestamps from LRC time tags; Lyricsfile
`lines` timestamps belong to the planned Lyricsfile format. Files without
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

**Equalizer gain**:
The boost or cut requested for the preamp or one frequency band, measured
in decibels (dB) from −12 to +12. Zero dB leaves the level unchanged at
that control.
_Avoid_: slider position

**Nominal band frequency**:
The reference frequency that identifies an equalizer band. The frequency
range affected during playback depends on the decoder and sample rate.
_Avoid_: measured center frequency

**Legacy XMMS unit**:
The historical measure of equalizer gain in XMMS. Ten units double the
amplitude, a gain of about 6.02 dB.
_Avoid_: dB when quoting a legacy value

**Equalizer curve**:
The preamp gain and the gains of all ten frequency bands taken together.
A curve can be active without having been saved as a preset.

**Preset store**:
The player's collection of equalizer presets and auto presets, kept in the
user's `eq.preset` and `eq.auto_preset` files and seeded from Winamp presets
on first run.
_Avoid_: preset library, equalizer database

**Preset**:
A named equalizer curve in the preset store, applied from the equalizer
panel on demand.
_Avoid_: equalizer preset, EQ preset

**Auto preset**:
A preset bound to a track by its file name and applied by auto-load when
that track plays.
_Avoid_: auto-load preset (that names the menu action, not the data),
track preset

**Default preset**:
The preset carrying the reserved name "Default"; auto-load's final
fallback when nothing more specific matches.
_Avoid_: factory preset (it is user-editable), initial preset

**Preset file**:
An on-disk file holding a single equalizer curve that auto-load reads
before consulting the preset store: a file named after the playing track
plus the configured preset extension, or a directory preset file with a
fixed name configured in preferences.
_Avoid_: preset store file (the store's own files), config preset

**Auto-load**:
The mechanism that applies an equalizer curve automatically when a track
starts. Resolution order: preset file for the track, directory preset
file, auto preset, Default preset. Enabled by the equalizer's AUTO button.
_Avoid_: autoload, auto preset (the data, not the mechanism)

**Winamp EQF file**:
The binary equalizer-format file written by Winamp, recognizable by its
"Winamp EQ library file" header, loadable as a single curve or importable
in bulk into the preset store.
_Avoid_: winamp preset (ambiguous with the store's Winamp seeding), EQF

**Preset group**:
A named, flat label a preset carries. Every preset belongs to exactly one
group or to none; groups do not nest. New presets start ungrouped.
_Avoid_: category, folder, subdirectory

**Ungrouped**:
Carrying no preset group; the state of every preset until the user moves
it into a group.
_Avoid_: default group, root group

**Winamp seed**:
The 17 starting curves decoded from the verified Winamp preset bytes.
Once added to the preset store, each is an ordinary user-editable preset.
Dave King's historical rounded curves are kept only for matching old groups.
_Avoid_: factory presets

**Winamp group**:
The preset group the Winamp seed lands in. An ordinary group with no
special status: it can be renamed, emptied or deleted like any other.
_Avoid_: system group, classic group, built-in presets

**Agent tooling**:
Scripts, tests, skills, and local developer commands that help agents or
developers inspect, check, or prepare changes without building, testing,
packaging, or enforcing XMMS Classic itself.
_Avoid_: tooling (unqualified), agent infrastructure
