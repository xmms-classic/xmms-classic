# ADR 0010: CoverViewerXP is an in-process General plugin

Status: accepted; amended 2026-12-18 for opt-in LRCLIB retrieval and Lyricsfile YAML storage
Date: 2026-12-18
Decides: the legacy XMMS CoverViewerXP plugin is integrated as an in-process
GTK 4 General plugin with a classic skinned cover and lyrics window, local
only data paths, no new runtime dependencies, and no Python, Perl, or shell
script payload
Relates to: ADR 0006, ADR 0008, `General/coverviewerxp/`,
`docs/adr/0006-aux-windows-as-control-clients.md`

## Context

CoverViewerXP is a classic XMMS General plugin by Eric "Caligari" Villani
(2003-2004), released under GPL-2.0-or-later. The original tarball targets
GTK 1.2, shells out to `system()` for path handling and skin extraction, and
bundles Python 2 and Perl scripts that scraped obsolete cover and lyrics
websites.

XMMS Classic is a single-process GTK 4 player with a classic plugin ABI. Its
three skinned windows stay on an X11 backend for docking and snapping, while
new auxiliary windows such as Preferences and the visualizer client run as
out-of-process control clients under ADR 0006. CoverViewerXP's defining
behaviour is a custom-drawn WinAmp-style window that follows the current XMMS
skin and snaps to the player, so moving it into a native Wayland control
client would lose the behaviour the plugin is meant to preserve.

## Decision

### D1. In-process General plugin

CoverViewerXP is implemented under `General/coverviewerxp/` as
`libcoverviewerxp.so`, installed beside the other General plugins and loaded
through `get_gplugin_info()`. It is built and installed normally but is not
listed in a fresh `enabled_gplugins` value, so it stays disabled until the
user enables it in Preferences → General Plugins.

### D2. Local-only feature set

The port keeps local cover discovery, embedded cover art, slideshow, current
skin rendering, docking and snapping, fullscreen, the picture index, transport
controls, local cover management, and local `.lrc` lyrics display and editing.
The internet cover and lyrics scrapers, upload flow, browser launching, and
external script helpers are removed. The port is pure C using GTK 4, GLib/GIO,
GdkPixbuf, libxmms, and existing zlib support; it adds no new dependency and
invokes no shell commands.

Lyrics use the hybrid LRC policy: timed files synchronize and auto-scroll,
untimed files display statically, metadata and offset tags are parsed, and the
raw `.lrc` editor preserves timestamps. The LRC parser uses GLib only.

### D3. Modern private paths with runtime overrides

Cover images default to `~/.xmms/Covers/` and lyrics to `~/.xmms/Lyrics/`,
resolved through `xmms_user_path()` so `XMMS_USER_DIR` redirects the strict
snap to `$SNAP_USER_COMMON/.xmms`. Runtime assets install under
`$(datadir)/xmms/coverviewerxp/` and resolve through the `XMMS_DATA_DIR`
override used by the AppImage, with a source-tree fallback for uninstalled
runs. Plugin settings use the `coverviewerxp` config section with
`snake_case` keys. Legacy `~/.covers`, `~/.lyrics`, and `$(datadir)/coverviewer/`
paths are not retained.

## Rejected alternatives

1. **Out-of-process control client** — rejected because the skinned docking
   and snapping window depends on the player core's X11 backend, and the
   plugin's enable/disable flow belongs in the General plugin list.
2. **Vendored legacy GTK 1 module** — rejected because the player is GTK 4,
   the old ABI cannot run in the core's widget tree, and the bundled scripts
   and shell-outs are unmaintained and unsafe.
3. **Keeping the Python/Perl scrapers rewritten in C** — rejected because the
   target sites are obsolete, the scrapers add network and parsing risk, and
   the user-approved scope is local-first.

## Consequences

- Enabling the plugin shares the player process with cover and LRC parsing;
  the risky shell-outs and network scripts are gone and file operations go
  through GLib/GIO.
- The plugin follows the player's current skin after the core initializes
  skins, and redraws when the skin changes.
- Debian, Snap, and AppImage need no new build or runtime packages; their
  gates check the installed plugin and asset paths and the existing path
  overrides.
- `XMMS_USER_DIR` remains the single knob for Snap versus host `~/.xmms`
  state, and `XMMS_DATA_DIR` remains the AppImage asset knob.

## Amendment 2026-12-18: opt-in LRCLIB retrieval

The local-only and no-new-runtime-dependency decisions above are amended
for optional online lyrics retrieval from LRCLIB (`xmms-classic-a4q`).

- CoverViewerXP may call LRCLIB over HTTPS only when the user enables the
  `lyrics_online_fetch` setting (default off) and explicitly triggers
  "Fetch lyrics from LRCLIB..." from the popup menu or lyrics editor. It
  never fetches automatically on track change.
- Retrieved lyrics are saved as normal UTF-8 `.lrc` files under
  `~/.xmms/Lyrics/` and loaded by the existing view and editor. Synced
  lyrics are preferred, plain lyrics are the fallback, and instrumental or
  unmatched tracks write nothing.
- `libsoup-3.0` and `json-glib-1.0` become build and runtime dependencies,
  with the Debian and Snap packaging lists updated accordingly. Network
  work stays asynchronous on the main context, failures appear in the
  editor status line, and local lyrics or unsaved editor text are replaced
  only after explicit confirmation.
- All other decisions in this ADR stand: in-process GTK 4 C plugin,
  disabled by default, modern private paths and runtime overrides, local
  cover behavior, and no shell-outs or legacy script payloads.

## Amendment 2026-12-18: Lyricsfile YAML storage

This amendment supersedes the storage format and dependency parts of the
previous amendment (`xmms-classic-a4q`).

- Newly fetched and newly saved lyrics use the Lyricsfile 1.0 YAML format
  (https://github.com/tranxuanthang/lyricsfile/blob/main/SPECIFICATION.md)
  stored as `~/.xmms/Lyrics/<artist> - <title>.lyricsfile.yaml`. Existing
  `.lrc` files stay readable and editable in place; lookup prefers
  `.lyricsfile.yaml` then `.lrc`, editor saves stay in the opened format,
  and no silent migration occurs.
- A valid raw LRCLIB `lyricsfile` is stored verbatim to preserve word
  timings, metadata, comments, and unknown fields. When it is missing or
  invalid, a spec-compliant Lyricsfile is generated from
  `syncedLyrics`/`plainLyrics`. Generated YAML omits invented `end_ms` and
  `words`, does not synthesize `plain` from `lines`, and writes
  instrumental results as `metadata.instrumental: true` rather than writing
  nothing.
- The viewer renders line-level synced lyrics, untimed `plain` text, or the
  instrumental state. Word timings and `end_ms` are parsed and preserved
  but word-by-word highlighting is deferred. The editor edits raw YAML with
  live validation and refuses to save invalid documents.
- `libfyaml` becomes a build and runtime dependency alongside `libsoup-3.0`
  and `json-glib-1.0`, with Debian and Snap packaging updated. Use
  libfyaml's core document/emitter API with strict validation (UTF-8,
  single mapping document, exact version `"1.0"`, required metadata,
  duplicate-key and custom-tag rejection, size and depth limits).
- The LRCLIB client uses a 10 s timeout, `Accept: application/json`, typed
  error classification, `Retry-After` reporting, and no automatic retry
  loop for the single interactive fetch. It keeps the v1 `/api/get` and
  `/api/search` endpoints.
- All other decisions in this ADR stand, including the explicit opt-in
  fetch action, disabled-by-default setting, asynchronous main-context
  work, overwrite confirmation, editor status reporting, and the rest of
  the plugin's local behavior.
