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
window of the vis client's own, rather than inside the player core.
_Avoid_: xmms-vis plugin (process name), external visualizer plugin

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
