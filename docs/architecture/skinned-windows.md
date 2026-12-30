# Skinned windows

The skinned windows are the main player, the playlist editor, and the
equalizer. They share one shell and one sizing model. This document describes
how their size is chosen, how a scale change is applied to GTK and X11, how
skin pixels reach the screen, and which invariants maintainers must preserve.

For WinAmp 2 skin files and sprite coordinates see [Skins](skins.md). For the
rest of the UI map see [UI interaction](ui-interaction.md). The sizing policy
is recorded in [ADR-0008](../adr/0008-baseline-relative-skin-scale.md).

Primary sources:

| Area | Files |
| --- | --- |
| Shared shell, surface, masks, scale application | [`xmms/skinnedwin.c`](../../xmms/skinnedwin.c), [`xmms/skinnedwin.h`](../../xmms/skinnedwin.h), [`xmms/skinnedwin_layout.c`](../../xmms/skinnedwin_layout.c) |
| Dirty paint scheduling | [`xmms/skinnedwin_paint.c`](../../xmms/skinnedwin_paint.c) |
| Role-specific chrome rules | [`xmms/skinnedwin_chrome.c`](../../xmms/skinnedwin_chrome.c) |
| Player window | [`xmms/mainwin_create.c`](../../xmms/mainwin_create.c), [`xmms/mainwin_view.c`](../../xmms/mainwin_view.c), [`xmms/mainwin_controls.c`](../../xmms/mainwin_controls.c), [`xmms/mainwin_window.c`](../../xmms/mainwin_window.c) |
| Playlist window | [`xmms/playlistwin.c`](../../xmms/playlistwin.c), [`xmms/playlistwin_content.c`](../../xmms/playlistwin_content.c), [`xmms/playlistwin_input.c`](../../xmms/playlistwin_input.c) |
| Equalizer window | [`xmms/equalizer.c`](../../xmms/equalizer.c), [`xmms/equalizer_window.c`](../../xmms/equalizer_window.c) |
| Skin masks and drawing helpers | [`xmms/skin.c`](../../xmms/skin.c), [`xmms/widget.c`](../../xmms/widget.c), [`xmms/util_scale.c`](../../xmms/util_scale.c) |
| Docking and position snapping | [`xmms/dock.c`](../../xmms/dock.c) |
| Scale policy, menu, config | [`xmms/main.c`](../../xmms/main.c), [`xmms/mainwin_config.c`](../../xmms/mainwin_config.c), [`xmms/mainwin_menu.c`](../../xmms/mainwin_menu.c), [`xmms/mainwin_menu_table.c`](../../xmms/mainwin_menu_table.c) |

## 1. Shared window shape

Each skinned window is a `GtkWindow` containing one `GtkDrawingArea`.
`SkinnedWindowSpec` describes the window: title, class hint, role, mask kind,
skin dimensions, current scale callback, visibility/shade/position fields,
cairo surface, widget list, paint callbacks, and lifecycle hooks.
`skinnedwin_create()` builds the shell, allocates the 1x cairo surface, and
registers the window with `dock.c`.

Chrome differences that depend on the window's role live in
`skinnedwin_chrome.c` and are selected by `SkinnedRole`, not by per-call checks
in the window modules. The three roles are:

| Role | Window | Skin geometry at 1x | Notes |
| --- | --- | --- | --- |
| `SKINNED_ROLE_PLAYER` | main player | 275x116, shade height 14 | Has the `region.txt` `[Normal]` and `[WindowShade]` masks |
| `SKINNED_ROLE_EQUALIZER` | equalizer | 275x116, shade height 14 | Has the `region.txt` `[Equalizer]` and `[EqualizerWS]` masks |
| `SKINNED_ROLE_PLAYLIST` | playlist | `cfg.playlist_width` x `cfg.playlist_height`, shade height 14 | Width changes in 25 px steps from 275; height changes in 29 px steps from 116 |

A skin scale multiplies the skin geometry, so a window is
`skin_width * effective_scale` by `skin_height * effective_scale` device
pixels. Windowshade uses `14 * effective_scale`. The playlist stores its
unscaled width and height in `cfg.playlist_width` and `cfg.playlist_height`, so
playlist resizing and saved playlist sizes remain independent of the current
scale.

| Window | 1x | 2x | 3x |
| --- | --- | --- | --- |
| Main player / equalizer, normal | 275x116 | 550x232 | 825x348 |
| Main player / equalizer, windowshade | 275x14 | 550x28 | 825x42 |
| Playlist, example 300x232 unscaled | 300x232 | 600x464 | 900x696 |

## 2. Baseline scale vs enlarged windows

The player has two separate concepts:

- **Baseline scale** is the skin scale (1x to 3x) chosen for the display or by
  an explicit user setting. It is the normal size of the skinned windows.
- **Enlarged windows** means the user asked for one additional skin-scale step
  above that baseline.

The baseline is computed once at startup in `startup_skin_scale()` and stored
in `cfg.skin_baseline_scale`. The precedence is:

| Order | Condition | Baseline |
| --- | --- | --- |
| 1 | `skin_scale >= 1.0` | `util_skin_scale_for_coefficient(skin_scale)` rounds the coefficient to 1x, 2x, or 3x |
| 2 | `skin_autoscale` is true (default) | `util_skin_scale_for_display(width, height, dpi)` takes the stronger of screen resolution relative to 2560x1440 and `Xft.dpi / 96`, rounds to 1x, 2x, or 3x |
| 3 | neither of the above | legacy `doublesize` boolean supplies 1x when false or 2x when true |

Autoscale uses the first monitor geometry and the X resource manager's
`Xft.dpi` value (96 when absent). Examples: 1920x1080 at 96 DPI selects 1x,
3840x2160 at 96 DPI selects 2x, 7680x4320 selects 3x, and 1920x1080 at 192 DPI
selects 2x.

The effective scale is then:

```text
effective = min(3, baseline + (skin_enlarge ? 1 : 0))
cfg.doublesize = effective - 1
```

`cfg.skin_enlarge` is the persisted boolean for the user's enlargement choice;
an absent key defaults false, while a fresh install seeds it true. `cfg.doublesize`
is a derived effective integer (`0`, `1`, or `2` corresponding to 1x, 2x, or
3x) consumed by drawing and input code. It is not the toggle state and must
not be treated as a boolean.

### The size control

The Options menu item and `Ctrl+D` switch `skin_enlarge`. `mainwin_set_enlarged()`
updates the choice, recomputes the effective scale, and calls
`skinnedwin_set_scale_all(new_scale)`. The control is labelled from the
baseline:

| Baseline | Control label | Unchecked | Checked |
| --- | --- | --- | --- |
| 1x | `Double size` | 1x | 2x |
| 2x | `Triple size` | 2x | 3x |
| 3x | `Maximum size` (disabled) | 3x | 3x |

The toggle never shrinks the windows below the baseline. On a 4K display with
a 2x baseline, unchecking the control returns to 2x, not 1x. Classic 1x on a
large display is an explicit choice through `skin_scale=1.0` in the config.
The D clutterbar indicator and `menurow` reflect `skin_enlarge`, matching the
menu checkbox.

### Defaults and persistence

A fresh install writes `doublesize=FALSE`, `skin_autoscale=TRUE`,
`skin_scale=0`, and `skin_enlarge=TRUE`. It starts one step above the automatic
baseline with the toggle checked: doublesize on a 1080p desktop whose baseline
is 1x, triple size on 4K, and capped triple size on 8K.

On exit, `save_config()` writes:

- `skin_enlarge`: the relative enlargement choice. A deliberate Ctrl+D, menu,
  or Preferences change records its edit order when accepted; a running peer
  updates the shared choice without resizing its own windows.
- `skin_scale` and `skin_autoscale`: the baseline inputs.
- `doublesize`: `TRUE` when `cfg.skin_baseline_scale > 1`, kept for legacy
  opt-out configs. With `skin_autoscale=FALSE` and no `skin_scale`, startup
  reads this bit as the baseline, preserving the old size of configs that
  opted out of autoscale.
- `window_scale`: `cfg.doublesize + 1` for normal saves, or the baseline scale
  during the temporary enlarged view, because saved positions are baseline
  coordinates.

The persisted `doublesize` and `window_scale` values are automatic derived
bookkeeping. Their merge never claims deliberate edit priority or raises a
conflict. Existing autoscale configs ignore the saved `doublesize` bit for the
toggle. They keep their display-selected baseline with enlargement off unless
`skin_enlarge=TRUE` is present. The `eq_doublesize_linked` preference controls
whether the equalizer follows the player's effective scale. When it is
disabled, the equalizer stays at 1x instead of following player enlargement.
Enabling the preference rescales the equalizer to the player's current scale.

## 3. Applying a scale change

`skinnedwin_set_scale_all(new_scale)` in `skinnedwin_layout.c` owns a runtime
scale change. Ctrl+D, the Options item, and the menu-row button all reach it
through `mainwin_set_enlarged()`. As amended in
[ADR 0016](../adr/0016-shared-window-layout.md), entering and leaving enlarged
windows behave asymmetrically:

**Entering enlarged windows** (`new_scale > old_scale`):

1. Snapshot each window's current position and the playlist and CoverViewerXP
   skin-unit sizes into `cfg.enlarge_saved_*`, and set
   `cfg.enlarge_view_active`. The old per-scale target cache is dropped with
   `window_layout_forget_scale()`.
2. Set `cfg.doublesize = new_scale - 1`, apply `550x232` to the playlist's
   skin-unit size with `playlistwin_apply_size()`, and scale main, linked
   equalizer, and playlist windows. Hidden, shaded, and unlinked-equalizer
   states are unchanged.
3. Compute Default window layout slots with `window_layout_default_slots()`
   centered on the primary monitor work area (`window_startup_workarea(NULL)`)
   and fit visible windows' touching groups into that work area. Move all
   existing windows to their slots; the playlist and CoverViewerXP get
   `550x232` and `275x232` skin units. Visibility never changes.

**Leaving enlarged windows** (`new_scale < old_scale`):

- After an in-session entry, clear `cfg.enlarge_view_active` first so normal
  persistence resumes, restore the saved playlist skin size, and apply the
  snapshot rectangles and CoverViewerXP skin sizes through `sw_apply_layout()`.
  This restores the exact pre-entry positions and sizes regardless of moves or
  resizes made while enlarged.
- In a process launched with `skin_enlarge` already set (no snapshot), scale
  current groups down with `window_geometry_scale_layout()`, fit work areas,
  and apply.

**During the temporary enlarged view:**

- `window_positions_record_configure()` and `window_positions_record_move()`
  update only display coordinates, leaving Intended positions, monitor hints,
  and recovery fields untouched. `skinnedwin_layout_sync()` skips per-scale
  cache updates.
- A core window shown after entry moves to its default slot offset from the
  main player's current position via `skinnedwin_layout_place_shown()`.
- `save_config()` and `cvr_config_save()` write the protected baseline
  positions, baseline playlist and CoverViewerXP sizes, `position_meta`
  recovery fields, and `window_scale = cfg.skin_baseline_scale`, because saved
  positions are baseline-scale coordinates.

`skinnedwin_set_scale()` is the single-window form used for the equalizer and
preferences updates. It resizes through `dock_resize()`, updates GTK's default
size, reapplies the shape mask, and forces a redraw.

### Window manager geometry

`dock_resize()` and its `dock_window_resize()` helper update dock offsets and
call `XResizeWindow()` with X11 `WM_NORMAL_HINTS` temporarily widened from the
old size to the new size and then locked to the new size. That is not enough by
itself for GTK windows. GTK tracks its own default size and, for non-resizable
windows such as the player and equalizer, keeps the old `WM_NORMAL_HINTS`
minimum and maximum unless the default size is updated one level up. A window
manager then clamps or clips the enlarged window back to the old dimensions.

Every scale change therefore updates both layers:

- `dock_resize()` and the raw X11 window geometry and normal hints.
- `util_set_default_window_size()` so GTK records the new logical default
  size and keeps the min/max hints at the new dimensions.

GTK sizes are logical pixels. `util_set_default_window_size()` divides the
device-pixel skin size by the monitor's GDK scale factor (`util_to_logical()`),
while the X11 window itself is sized in device pixels. This keeps the device
size described by the skin scale even when `GDK_SCALE` is active. The playlist
also updates `gtk_widget_set_size_request()` through `playlistwin_set_hints()`
when decorations or window-manager move/resize are available.

Run `just test` cases `skinnedwin-layout/enlarge-updates-shape-masks` and
`dock-resnap/*` when touching this path. The layout test checks both the X11
shape bounds and `WM_NORMAL_HINTS` min/max before and after toggling, including
the return to the baseline size.

### Position restoration and docking

Each skinned window's position lives in `cfg` (`player_x/y`, `playlist_x/y`,
`equalizer_x/y`). Saved desktop coordinates stay absolute across skin scale,
DPI and restart changes; `window_scale` records the scale at which a layout was
saved so edge-docked groups can be reconstructed. At startup,
`window_startup_prepare()` validates coordinate pairs and dimensions together,
keeps valid layouts unchanged, scales exact edge-docked groups around their
top-left anchor when the effective scale changes, and places only missing or
malformed windows safely without moving valid windows. Legacy `-1` sentinel
pairs migrate as unset, and an explicitly saved zero is a valid coordinate.
When `save_window_positions` is disabled, the default layout is displayed on
the primary monitor without overwriting saved geometry, including
CoverViewerXP.

`dock.c` tracks windows that are docked by edge adjacency and snap distance.
Scale changes compute all window rectangles together in `skinnedwin_layout.c`
so the enlarged Default window layout starts edge-docked and exit restores the
saved baseline arrangement. Docking is UI chrome only and never affects playback.

Windowshade uses the same geometry machinery with a height of
`14 * effective_scale`. `skinnedwin_set_shade()` resizes through
`dock_shade()` or the GTK default-size path depending on window role and
decorations, then reapplies the shaded mask and repaints.

## 4. Rendering, drawing surfaces, and input

Every skinned window keeps a 1x ARGB32 cairo surface sized in skin pixels.
Widgets draw their skin bitmaps, sliders, text, and visualizers into that
surface at skin coordinates. The `GtkDrawingArea` draw callback calls
`widget_surface_paint()`, which scales the surface by
`util_to_logical_scale(effective_scale)` with
`CAIRO_FILTER_NEAREST`. The logical paint scale is the skin scale divided by
the monitor device scale. This means a skin authored at 1x is replicated
directly at 2x or 3x rather than being resampled from a larger bitmap.

Pointer and key handlers use the inverse transform. Event coordinates are
divided by `util_to_logical_scale(cfg.doublesize + 1)`, returning GTK logical
coordinates to the same 1x skin coordinates the widget list was built with.
Hit testing, popup placement, drag regions, and slider math therefore stay
identical at every scale. Internal widgets such as `PButton`, `TButton`,
`HSlider`, `TextBox`, `Vis`, and `MenuRow` keep fixed 1x coordinates.

The main and equalizer surfaces are fixed at 275x116 skin pixels. The playlist
uses `cfg.playlist_width` x `cfg.playlist_height` and calls
`skinnedwin_resize_surface()` when the user resizes the playlist; that rebuilds
the surface and rebinds the widget list to it. Playlist resize steps are
quantized to 25 px in width and 29 px in height in skin units, so every device
size remains an integer multiple of the skin scale.

Widget dirty marks schedule a frame-clock tick on the owning skinned window.
The attach hook set by `skinnedwin_paint_init()` assigns each widget's owner
and dirty callback when it is added to the window list. The tick draws dirty
widgets and stops when the list is clean; it does not schedule a redraw while
the list has no dirty widgets. Hidden or unmapped windows for all roles do not
draw or keep tick callbacks active. They retain dirty state and repaint
completely on map.

### Shape masks

`skin.c` caches window masks for scales 1, 2, and 3. A custom skin's
`region.txt` polygons are multiplied by the scale when the mask is built;
missing or invalid regions fall back to a full-rectangle mask. The cached mask
arrays cover the normal and windowshade regions for both the player and
equalizer.

`skinnedwin_set_shape_mask()` selects the mask using the window's role and its
current effective scale and shade state, then calls `dock_apply_shape_mask()`
to install the X11 shape. The role enum (`SkinnedMask`) and the mask cache
enum (`MaskIndex`) have different numeric values, so the translation must be
explicit:

```c
mask = spec->mask == SKINNED_MASK_MAIN ? SKIN_MASK_MAIN : SKIN_MASK_EQ;
```

Passing `SkinnedMask` directly into `skin_get_mask()` makes the equalizer
request an out-of-range mask and leaves the old 1x shape installed after a
window grows, clipping the enlarged window. Shape masks are updated on scale
changes, shade changes, show, skin load, and configure where the role requires
it. They are skipped when `show_wm_decorations` is enabled because decorated
windows are rectangular.

## 5. Playlist font sizing

The playlist list text is rendered by the in-process bitmap font loader. Its
configuration key, `playlist_font_scale`, is a percentage applied on top of
the effective skin scale:

```text
font percent = playlist_font_scale * effective_scale
```

The resulting percent scales the XLFD font name, then the window paint scales
the resulting glyphs with the skin surface. Without a configured
`playlist_font_scale`, `util_playlist_font_scale_for_skin_scale(scale)` derives
the base percentage that keeps the default 6x12 font on its native rung:
100 at 1x, 50 at 2x, and 34 at 3x. That keeps the font percent near 100 to 102
so the skin paint does the enlargement and the glyphs remain crisp. With the
default font the row height stays 13 surface pixels, giving row pitch 13 at
1x, 26 at 2x, and 39 at 3x.

The derived percentage is recomputed when the skin scale changes at runtime.
It is not persisted: `save_config()` only writes `playlist_font_scale` when a
value came from the config. Older configs that saved a derived value are
recognized when `window_scale` is recorded and the saved value matches the
derived value for that scale, and are treated as derived. An explicit value
present in the config is used as written and is not changed by a runtime scale
change. For
example, `playlist_font_scale=100` at a 2x scale sends a 200 percent font
ladder, snaps the default font to the 10x20 HiDPI font, and produces a 21 px
row height with 42 px pitch. `test-playlist-font-scale` pins the unit row
pitches; `test-playlist-wheel` covers runtime toggling and explicit overrides.

`test-golden-parity` captures the skinned windows with an empty playlist, so
playlist font rows are not part of the pixel-parity baselines. The main
window's own bitmap text uses the skin `text.bmp` cells and scales with the
surface like the rest of the chrome.

## 6. Maintainer invariants and tests

When changing skinned window sizing:

1. Keep the baseline and enlargement concepts separate. Persist user intent
   in `skin_enlarge`; derive `cfg.doublesize` from the effective scale. Do not
   read `cfg.doublesize != 0` as "enlarged" and do not let the toggle fall
   below the baseline.
2. Keep effective scales within `1..3`. Baseline 3x disables the control and
   caps enlargement; any click or accelerator path must be a no-op.
3. Apply a scale change to all consumers together: X11/dock geometry, GTK
   default size and `WM_NORMAL_HINTS`, shape mask, cairo surface repaint,
   derived playlist font scale, equalizer linkage, and dock resnap.
4. Convert `SkinnedMask` to `MaskIndex` explicitly when looking up masks.
5. Preserve saved positions across scale changes with `window_scale` and the
   startup coordinate ratio conversion.
6. Keep playlist drag/resize math in skin units, then multiply by the
   effective scale when sizing the window and surface.

Relevant checks:

| Test | Covers |
| --- | --- |
| `test-hidpi-scale` | Baseline scale rounding and resolution/DPI combination rules |
| `test-hidpi-startup` | Startup baseline, fresh install defaults, enlargement cap, legacy `doublesize` migration, GDK scale sizing |
| `test-dock-resnap` | Docked layout stays flush through enlargement and returns from it |
| `test-skinnedwin-layout` | Runtime shape-mask bounds and `WM_NORMAL_HINTS` updates in both directions |
| `test-playlist-wheel` | Playlist row pitch at startup and runtime scale changes, including explicit font scale |
| `test-playlist-font-scale` | Bitmap font row-pitch ladders |
| `test-golden-parity` | Pixel parity of all three skinned windows at 1x, 2x, and 3x, normal and shaded |
| `test-menu-declaration` | Size toggle label and enabled state by baseline |

## Related reading

- [Skins](skins.md): skin format, sprite coordinates, masks, and artwork
- [UI interaction](ui-interaction.md): window/widget architecture and callbacks
- [ADR-0008: baseline-relative skin scale](../adr/0008-baseline-relative-skin-scale.md)
- [User manual: Preferences](../manual.md): end-user sizing, fonts, and config keys
- [GLOSSARY.md](../../GLOSSARY.md): skin scale, baseline scale, enlarged windows
