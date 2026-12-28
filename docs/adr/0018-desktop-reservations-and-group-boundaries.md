---
status: accepted
---

# Respect desktop reservations without breaking deliberate placement

XMMS Classic windows share one desktop with taskbars, launchers and docks.
Drag limits must protect desktop reservations on all four sides of every
monitor without overriding deliberate placement or forcing an arrangement
the user cannot change. This extends [ADR 0016](0016-shared-window-layout.md)
and [ADR 0017](0017-window-position-restoration.md).

## Desktop reservations and work areas

A **desktop reservation** is an area set aside by the desktop environment
for its own windows, such as a taskbar or dock. Ordinary application
windows, including maximized windows, do not create reservations. A **desktop
work area** is usable monitor space after subtracting reservations.
Genuine fullscreen mode occupies the entire monitor.

Use precise reservation geometry where it is reliable and complete. Free
portions of a monitor edge, corners and gaps between reservations remain
available. Overlapping reservations describe the union of unavailable space.

A single reported work-area rectangle may be conservative. Retain its
insets unless detailed geometry fully accounts for them. If detailed
information is unavailable or incomplete, preserve the remaining
rectangular exclusions. If no usable reservation information exists, use
monitor geometry. Never assume fixed panel sizes or distinguish Ubuntu from
Kubuntu.

Collect desktop geometry in X11/XWayland coordinates, including display
scale conversions, behind a small interface separate from the geometry
calculations. Apply the same boundaries to X11 windows on XWayland. Auto-hide
overlays that temporarily cover the work area do not move windows.

## Group membership and gestures

**Edge-docked** windows share an edge of positive length with no gap or
overlap; corner-only contact is insufficient. An **edge-docked group** is a
set of visible windows connected through visible windows. Hidden windows do
not bridge active groups or affect their drag bounds. Keep each hidden
window's attachment and relative layout so it can rejoin its partner when
shown. If that placement is blocked, place it nearby without disturbing
unrelated windows.

Dragging the player moves its active group. Dragging the equalizer,
playlist or CoverViewerXP moves that window independently, preserving
manual detachment. Group membership and offsets stay fixed from press to
release; merely touching a stationary window during a drag does not attach
it. Independent windows may overlap deliberately.

Moving and resizing obey work-area boundaries independently of snap-window
preferences. Move both axes independently, preserving the original
**grab point** where pointer movement within the window last occurred. Hold
position when the pointer moves past a blocked boundary. Moving back along
the same direction continues from the boundary without jumping. Check the
path from the last valid position to each motion event so fast drags cannot
leap across reservations.

Compute each candidate placement against every visible moving window and
every reservation, accepting the furthest collision-free step along the
pointer path on each axis independently. Resolve candidate positions against
both the final destination and swept intermediate path so large motion
events stop at the nearest valid boundary rather than tunneling through it.

## Overrides, geometry and recovery

Holding **Shift when press begins** grants a **boundary override** for that
move or resize gesture. Keep Shift until release unnecessary. The override
relaxes only work-area boundaries; preserve magnetic snapping, size steps
unless exact boundary alignment is allowed, minimum sizes, docking and
control hit-testing. Playlist range selection and title-bar double-click
actions remain unchanged. Override allows dragging back from outside a work
area without a jump. Intentional accessible off-screen placements survive
restarts.

Resize snapping may match exact work-area or reservation boundaries even
when the usual skin increment would miss them. Increase or decrease size in
the ordinary way otherwise, stopping at the largest non-colliding size.
Never resize neighbors or push them into reserved space; leave unrelated
windows in place.

Never shrink, restructure or detach a group automatically. An **oversized
group** keeps its dimensions and contacts and may overflow work areas.
During manual dragging, treat oversized bounding extents conservatively
and keep the player's title bar reachable. The user can still detach
windows manually.

Shared monitor seams are traversable where the union of monitor geometries
covers the windows. Nonexistent monitor regions and obstructions block
movement. Do not teleport a group across an obstruction. An individual
window's rectangle must not cross another window's rectangle, even if a
docked group's bounding rectangle overlaps an empty corner or another
monitor.

Automatic adjustment caused by new, moved or resized reservations,
unshading, skin scaling or monitor changes should displace a group by the
minimum amount needed, with recovery positioned after a debounce period to
coalesce bursts. The player's title bar receives priority in oversized
recovery. A placement that becomes reachable again restores the saved
**intended position** unless the user deliberately moved the window meanwhile.

Monitor disconnect, monitor layout change, reservation change or desktop
geometry change while a gesture is active cancels the drag and performs
recovery from its last displayed positions. Restoring the saved position on
startup, reconnect and **Bring windows into view** follows ADR 0017, with
work-area collision checks replacing whole-monitor rectangles where
necessary. Apply common geometry to startup placement, resize, shade and
unshade, scale changes, restoration and recovery. Existing accessible
layouts are not forcibly normalized on upgrade.

Add no preference toggle for these rules. Use deterministic geometry tests
plus Xvfb integration tests for top bars, bottom and side panels, partial
panels, mixed monitors and scaling, group shapes, oversized groups, fast
motion, Shift override, persistence and dynamic changes.

## Considered options

- **Desktop-specific checks:** Rejected. X11 and XWayland already expose
  reservation geometry, and Kubuntu panels can move and resize.
- **Clamp every group to its work-area bounding rectangle:** Rejected. It
  blocks usable corners and gaps, or fails for L-shaped groups.
- **Add a preferences checkbox:** Rejected. Boundaries are a property of the
  desktop, and Shift provides an explicit exception.
- **Change player group dragging so every member moves the group:** Rejected.
  It removes the existing independent drag and detachment gesture.

## Consequences

Shifts in docking membership (visible-only and shared-length contacts)
affect group movement, shading and recovery consistently. Hidden or
corner-only windows stay independent during group drags. X11 code must
translate GTK logical rectangles into device-pixel root coordinates before
comparing them with reservations.
