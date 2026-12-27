# ADR 0010: CoverViewerXP is an in-process General plugin

Status: accepted; amended 2026-12-18 for opt-in LRCLIB retrieval and Lyricsfile YAML storage; amended 2026-12-25 for default enablement and the default window layout; amended 2026-12-25 for the context menu, always-skinned chrome, close lifecycle, and session-only fullscreen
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
user enables it in Preferences → General Plugins. (Enablement rule superseded
by the 2026-12-25 amendment.)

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
  online-fetch setting (default off) and explicitly triggers
  "Fetch lyrics from LRCLIB..." from the popup menu or lyrics editor. It
  never fetches automatically on track change. (Planned design: online
  fetching and its config key are not implemented in current code, and the
  config has no `lyrics_online_fetch` key.)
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

## Amendment 2026-12-25: CoverViewerXP enabled by default and the default window layout

Supersedes D1's rule that a fresh `enabled_gplugins` omits CoverViewerXP,
and the "disabled by default" plugin statement in the 2026-12-18 amendment.
LRCLIB retrieval stays opt-in and off by default (no online fetch action or
`lyrics_online_fetch` key is implemented in code; current lyrics support is
local `.lrc` only); this amendment changes only whether the plugin itself
loads and shows its window.

### Fresh installs and the default window layout

- A fresh install enables `libcoverviewerxp.so` from the start and uses the
  default window layout at skin scale `s` in skin units: main player at
  `(x, y)` (`275x116`), equalizer below it at `(x, y + 116s)` (`275x116`),
  CoverViewerXP to their right at `(x + 275s, y)` with initial skin size
  `275x232`, and playlist editor below both at `(x, y + 232s)` with
  `playlist_width = 550` and `playlist_height = 232`. The block is centered
  on the monitor and clamped to its workarea as before. CVR's generic
  `window_width`/`window_height` default stays `360x360` in `cvr_config.c`.
- Adjacent windows are edge-docked: window rectangles touch with 0 px gap
  and 0 px overlap. We do not overlap X11 windows to hide the dark band
  formed by two adjacent skins' bevel borders, because `is_docked()` in
  `dock.c` requires exact edge equality for group move and shade follow.
- Initial placement runs after `load_skin()` and after the core windows
  have been mapped and sized, using measured window positions and sizes
  rather than nominal `275*s` arithmetic alone. It aligns CVR's left edge to
  Main's right edge, CVR's top to Main's top, CVR's right edge to the
  playlist's right edge, and CVR's bottom to the playlist's top edge, then
  persists the resulting `window_x`, `window_y`, `window_width`, and
  `window_height` so CVR's skin-change tick does not reapply a stale size.

### Upgrading existing installs

- Migration is one-shot, guarded by a persisted marker
  (`coverviewerxp_default_applied=TRUE` under `[coverviewerxp]`) written
  through the core's `save_config()`. Once the marker is set, a missing
  `enabled_gplugins` key or a list without CoverViewerXP never triggers
  enablement again: `save_config()` deletes that key when no General
  plugins are enabled, so key absence alone would resurrect
  CoverViewerXP after the user disabled it.
- On upgrade we auto-enable CoverViewerXP once for every existing config
  that does not currently list `libcoverviewerxp.so` in `enabled_gplugins`,
  including users who previously closed it via its close button. Users who
  already have it enabled are never touched. Closing or disabling it after
  this one-time enable is honored permanently by the marker.
- Because this runs in the core's config loading, it applies identically
  across all three packaging formats with no `postinst` or launcher edits:
  `.deb` and AppImage upgrades share `~/.xmms/config`, and snap refreshes
  keep `XMMS_USER_DIR` at `$SNAP_USER_COMMON/.xmms` (gated by
  `tools/check-snap.sh`), so an existing config is present in all three.
  Release-version string comparisons are not used. LRCLIB retrieval remains
  opt-in and off by default (no online fetching is enabled or implemented).
- Upgrade placement leaves main, equalizer, and playlist positions, sizes,
  and visibility untouched. Every user auto-enabled by the migration gets
  the same placement once: initial skin size `275x232` (overwriting any
  stale CVR size or position from earlier runs, since old coordinates can
  sit off-screen or on top of the playlist) and a position computed after
  playlist and equalizer creation and startup resnap, skipped when
  `fullscreen=TRUE` is saved. Candidate positions on the workarea of the
  monitor containing the main window, in priority order: (1) immediately
  right of the top-row cluster (right of the equalizer if it sits beside
  Main, else right of Main), top-aligned with Main; (2) immediately below
  the visible playlist (or below Main/EQ if the playlist is hidden),
  left-aligned with Main; (3) immediately left of Main. Candidates 1-3
  must fit in the workarea without overlapping main, equalizer, or
  playlist. If none fits, pick the candidate with the largest on-screen
  area and clamp CVR inside the workarea, allowing overlap only as a last
  resort. Users who already had CVR enabled keep their saved position and
  size.
- CVR's saved `window_x`/`window_y` join the existing `saved_window_scale`
  startup rescale alongside main, equalizer, and playlist positions (CVR
  size already scales because it is stored in skin units). [ADR 0017](0017-window-position-restoration.md)
  preserves absolute desktop positions across scale changes instead.

### Unchanged behavior and trade-offs

- Manual grip resize keeps `CVR_WIDTH_STEP` (25 from 250) and
  `CVR_HEIGHT_STEP` (29 from 230). Initial `275x232` is applied
  programmatically and is exact on first placement, but a later manual
  height drag snaps to `230` or `259`. [ADR 0016](0016-shared-window-layout.md)
  revisits this limitation and specifies when resize snapping takes priority.
- Escape / "Hide CoverViewerXP" still hides only until the next launch,
  the close button still disables the plugin, hiding or minimizing Main
  does not hide CVR, and `show_wm_decorations=TRUE` still disables
  dock-follow.
- Rejected: moving or reflowing Main/EQ/PL on upgrade (clobbers custom
  layouts), permanently skipping users who closed an older CoverViewerXP
  (they would miss current CoverViewerXP improvements without knowing to
  opt in), package-script or release-version upgrade triggers (fragile
  across `.deb`, AppImage, and snap), preserving stale prior CVR rectangles
  on auto-enabled upgrades, overlapping X11 windows for cosmetic bevel
  alignment, and changing the global CVR default size from `360x360`
  (unnecessary for users opening it later).
- Tests that launch with a fresh `XMMS_USER_DIR` pin `enabled_gplugins` (or
  an explicit test config) unless they are testing default enablement.
  Seeded non-fresh configs that expect CoverViewerXP off must also write
  `coverviewerxp_default_applied=TRUE` so one-time migration skips them.
  `docs/manual.md`, `CHANGELOG.md`, `GLOSSARY.md`, and packaging/smoke gates
  are updated alongside the code.

## Amendment 2026-12-25: context menu, always-skinned chrome, close lifecycle, session-only fullscreen, and dead code

This amendment records the reversal of two bullets in the previous 2026-12-25
amendment and the simplification of CoverViewerXP's window behavior
(`xmms-classic-dny`). The superseded bullets are the "Unchanged behavior and
trade-offs" claim that Escape and "Hide CoverViewerXP" hide the window only
until the next launch, and the upgrade-placement rule that skips placement
when `fullscreen=TRUE` is saved. Neither holds anymore. There is no
session-only hide, and fullscreen is no longer read from config, so it can
never gate placement.

### Context menu

- The right-click menu is a standard `GtkPopoverMenu` backed by a `GMenu`
  model and a stateful `GSimpleActionGroup` (`cvr_menu_model.c`,
  `cvr_menu.c`), anchored at the pointer position. It has exactly four
  items, grouped with separators: **Manage covers…** (`cvr_manager_show`),
  **Edit lyrics…** (`cvr_editor_show`), **Fullscreen** (checkable, with a
  real checkmark), and **Settings…** (`cvr_dialogs_settings`). The lyrics
  group reserves room for the future opt-in "Fetch lyrics from LRCLIB..."
  action from `xmms-classic-a4q`.
- Transport controls (Play/Pause, Stop, Previous, Next), Minimize/Show XMMS,
  the persistent display toggles, and "Hide CoverViewerXP" are removed from
  the menu. Playback transport stays on the main player, the bottom bar,
  media keys, and `Space`; display toggles belong in the Settings dialog.
  The old flat-button menu builder and `MenuActionKind` dispatch are
  deleted, along with the unused `cvr_transport_show_xmms`.

### Always-skinned chrome

- CoverViewerXP is unconditionally drawn with the active XMMS skin, like
  the main, equalizer, and playlist windows. `CvrConfig.skinned`, its
  default, config read/write, and the Settings checkbox are removed;
  existing `skinned=` lines in user configs are ignored with no migration.
- All unskinned rendering branches go away: the non-scaled `cvr_draw_paint`
  production path (production always paints scaled; the non-scaled painter
  is test-only), the text-glyph `paint_buttons` path, the unskinned button
  layout and hit rects (including the stale hit loop that matched invisible
  button rects over the cover index strip), and the non-skinned theme,
  scale, resize, title, dirty-rect, and thumbnail paths. Helper signatures
  drop their constant-skinned parameters.
- `cvr_frame_paint` and `paint_tile` live only in
  `tests/cvr_chrome_fixture.h`, their sole caller, so production frame
  drawing no longer carries the test oracle.

### Close lifecycle

- Closing the window (close-request path) and pressing `Escape` outside
  fullscreen both run the same `cvr_request_disable()` as unticking the
  plugin in Preferences → General Plugins. The choice is remembered in
  `config`; after the one-time default-enablement marker is recorded, a
  later disable stays honored. `Escape` in fullscreen exits fullscreen
  first; a second press disables.
- The hide-until-restart path (`gtk_widget_set_visible(window, FALSE)` with
  no way back) is gone, and so is the "Hide CoverViewerXP" menu entry. The
  only ways to remove the window are the reversible disable paths above.

### Fullscreen is session-only

- Fullscreen is a memory-only window mode. The `[coverviewerxp] fullscreen`
  config key is no longer read or written, its Settings checkbox and the
  restore-on-create branch are removed, and the core
  `read_saved_fullscreen` helper and the `fullscreen=TRUE` upgrade-placement
  skip (`xmms/cvr_upgrade_layout.c`, `xmms/cvr_default.c`) are deleted with
  their tests. A leftover `fullscreen=` key in an existing config is
  ignored harmlessly.
- Toggle fullscreen with `f`, double-click on the title band, or the menu's
  checkable Fullscreen item; `Escape` or `f` exits. Because the mode is
  never saved, the next launch always opens the window at its saved
  position and size, so fullscreen no longer affects upgrade placement.

### Settings dialog and slideshow default

- The Settings dialog applies every change immediately: checkboxes and the
  slideshow interval spin button apply and save at once, folder Browse
  applies on selection, and text entries apply on Enter or focus-out. A
  single Close button replaces Apply/Close; closing never discards applied
  changes and no unapplied state exists. The dialog is reachable from the
  context menu's Settings… item in addition to Preferences → General
  Plugins → Configure. Labels follow the glossary: "Show cover index strip"
  and "Hide when no cover is available".
- `slideshow` defaults to `FALSE` in `cvr_config.c`. The opt-in checkbox,
  timer, and interval remain. With the default config, clicking the cover
  advances to the next image by hand.
- The bottom control bar and its "Show transport buttons" setting are
  unchanged.

### Dead code removal

- Write-only `CvrState.position_ms` and `CvrState.editor_buffer` are
  removed; `CvrState.playing` and its no-visual-change redraw trigger are
  removed.
- The unreachable already-created branch in `cvr_window_create` is removed.
- The extra `cvr_paint_backing` wrapper layer is collapsed.
- Unused `xmms/skinnedwin.h` and `xmms/vis.h` includes are removed from the
  plugin; the two headers now live in `xmms/main.h`, whose types
  (`SkinnedWindow`, `VisType`) they serve.
- Kept on purpose: `CvrTrackInfo.year`, `album_artist`, `disc`, and
  `composer` (ADR 0014 and `xmms-classic-9bg.7`), `CvrLrc.tags` (ADR 0010
  D2 and `xmms-classic-a4q`), the native ID3/FLAC/Ogg parsers and provider
  precedence, and the core default-enablement and upgrade-placement
  migrations (minus the fullscreen skip).
