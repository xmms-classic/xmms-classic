---
status: accepted
---

# Keep one skinned window layout across scales

The player, equalizer, CoverViewerXP and playlist editor share one window
layout. A move or resize at either scale updates that layout. Switching
scale must preserve the user's arrangement, even after a restart.

## Why exact contacts matter

The unshaded player and equalizer together stand 232 skin units tall.
[ADR 0010](0010-coverviewerxp-as-in-process-general-plugin.md) sets that
initial height for CoverViewerXP, but its grip steps from 230 to 259.
Users need to be able to recreate the initial alignment by hand, with
either window on top and CoverViewerXP on either side.

Proximity helps during a drag. Using that same tolerance to rebuild groups
on a scale change would join deliberately detached windows. A five-pixel
gap within a ten-pixel snap distance still separates two groups.

## Resize snapping

CoverViewerXP and the playlist editor use the existing snap preference and
distance in desktop pixels. Each dragged edge can match a neighboring edge,
the outer edge of a stack or a desktop work area boundary. Exact alignment
takes priority over the usual resize step within range. Minimum sizes still
apply. Moving a window preserves its size.

Treat each axis independently. For example, a width-only drag preserves a
matched height of 232 skin units. With snapping off or beyond the snap
distance, use the usual steps on the axis being resized.

Move attached neighbors with a changing boundary to prevent overlap. A
playlist spanning two columns follows the taller column. If CoverViewerXP
shrinks to 230 beside a 232-unit stack, the playlist stays under the stack.
At 232 it touches both columns again. At 259 it follows CoverViewerXP down
by 27 units. Leave unrelated windows in place.

## Scale changes and restarts

Use the exact edge contacts before the change to scale each group around
its top-left corner. Detached windows keep their own top-left positions.
Preserve window order, dimensions in skin units and shared edges with
zero gap and zero overlap, even with snapping off. If the equalizer scales
independently, honor that setting and keep every contact the displayed
dimensions allow.

Keep hidden and shaded windows in their current states. When restored,
they should rejoin the layout at the current scale. This includes
CoverViewerXP when the current track has no cover.

Shift a group only as far as needed to fit the desktop work area. If it
cannot fit, keep its upper-left corner accessible and allow overflow.
Remember the original position separately from this temporary adjustment.
Restore it on return unless the user moved the group.

Without intervening edits, a round trip must restore every window rectangle
exactly. This holds after repeated toggles and after quitting while enlarged,
restarting and returning to baseline. Separate layouts for each scale would
discard the user's latest arrangement when switching back.

[ADR 0017](0017-window-position-restoration.md) defines the saved intended
position separately from a temporary recovery position when the desktop
cannot show the arrangement.

## Amendment 2026-12-29: Default window layout on entry to enlarged windows

Tracked in `xmms-classic-vswz`. This amendment supersedes the cross-scale
arrangement rule in "Scale changes and restarts" for transitions into
enlarged windows. Users want Ctrl+D to gather scattered windows into a
known, edge-docked arrangement every time instead of restoring an earlier
custom enlarged layout. Resize snapping is unchanged.

### Entry into enlarged windows

Every in-session transition from baseline into enlarged windows (Ctrl+D,
the Options menu item, or the menu-row button) applies the Default window
layout at the enlarged skin scale: main player above the equalizer on the
left, CoverViewerXP (`275x232` skin units) to their right, playlist editor
(`550x232` skin units) below both columns. The block is centered in the
primary monitor's desktop work area and adjacent slot edges touch.

- Visibility, CoverViewerXP plugin enablement, and windowshade state do not
  change. Only visible windows take part in work-area group fitting, and a
  hidden window's slot stays open. A shaded window keeps its `14`-unit
  shaded height, and an unlinked equalizer stays at 1x at its fixed slot,
  leaving a gap rather than shifting other slots. A window shown during an
  enlarged session is placed in its default slot relative to the main
  player's current position.
- Work-area fitting moves touching groups of visible windows as a unit and
  keeps an oversized group's upper-left corner accessible without resizing
  windows.
- This is a temporary view. It does not replace the saved baseline
  positions, playlist or CoverViewerXP sizes, Intended positions, hints, or
  recovery fields. Moving or resizing windows during the temporary view
  updates display coordinates only.
- Leaving enlarged windows after an in-session entry restores the exact
  pre-entry positions and playlist and CoverViewerXP sizes. Window recovery
  still keeps windows reachable if a monitor change made a position
  inaccessible. `Shared window layout` now names this persistent baseline
  arrangement.

### Restarts while enlarged

Quitting during the temporary view saves the baseline positions and sizes,
writes `window_scale` at the baseline scale, and omits the temporary enlarged
scale's cached `layout_*` positions. Starting the player with `skin_enlarge`
already enabled uses the normal startup placement and recovery rules; it
does not apply the Default window layout reset at launch. A later exit to
baseline in that process, which has no pre-entry snapshot, scales current
positions down by the scale ratio and fits them into work areas.

Baseline positions and sizes, the display-selected baseline scale, the
effective skin scale and the temporary enlarged layout stay separate. The
deliberate `skin_enlarge` choice is ordered across shared players, while
automatic `doublesize` and `window_scale` bookkeeping never claims edit
priority or raises a conflict. Saving Enlarge in one player leaves another
running player's window geometry untouched.
