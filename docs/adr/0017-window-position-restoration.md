---
status: accepted
---

# Restore intended window positions without moving usable layouts

An existing configuration must reopen where its windows were left. A skin
scale change must not move them across the desktop, and automatic placement
must not run after the user begins interacting. XMMS may reposition windows
only to create a missing layout, preserve docking, recover inaccessible
windows or restore a temporarily displaced window.

## Absolute positions and legacy configurations

Desktop coordinates stay absolute across skin scale and DPI changes. Keep a
detached window's position and an edge-docked group's anchor. Preserve
positions saved without historical scale information instead of guessing a
conversion. Retire the startup multiplication of saved coordinates and the
upgrade-time replacement of usable CoverViewerXP geometry; the latter applies
only when saved coordinates are missing or invalid.

Accept negative coordinates when a monitor contains the window. Missing
coordinates differ from an explicitly saved zero. Validate coordinate pairs
and dimensions together. Malformed data uses safe adjacent placement without
moving valid windows. Historical unset conventions migrate without resetting
valid layouts. Dimensions remain independent of position restoration.

When disabled, the save-window-positions preference uses the default
arrangement on the primary monitor without overwriting saved positions.
CoverViewerXP follows the same preference as the other skinned windows.

## Placement before interaction

Complete automatic placement before showing a window whenever possible.
A geometry-changing gesture cancels the entire pending placement operation:
title-bar drag, resize, shading, fullscreen or scale change. Playback controls
do not cancel it.

A title-bar press records the original grab point without moving the window.
Immediate first motion must preserve that point even when press processing
and motion coincide. Stationary presses do not move a window. Movement away
from a nearby edge does not snap it back. A dropped drag discards its pointer
offsets without changing the window's last displayed position.

## Intended and recovery positions

An **intended position** is the last position deliberately chosen by the
user. A **recovery position** temporarily replaces it when the intended
position is inaccessible. Both survive restarts, including a quit during
recovery.

A window is accessible when at least 32 skin units of draggable title-bar
width and half its title-bar height lie in an available monitor work area.
Controls do not count as draggable title-bar space. Recover on startup, monitor
changes and an explicit command, not immediately after the user deliberately
drags a window off-screen.

Translate an edge-docked group just far enough to recover its inaccessible
members. Preserve relative geometry and avoid new docking contacts. Prefer
nearby work area space that does not overlap another XMMS window, allowing
overlap only when needed. If an oversized group cannot fit, preserve it,
maximize accessible title bars and prioritize the player's accessibility.

Remember monitor identity and position relative to its work area where
reliable. Otherwise use absolute coordinates. A disconnect during a drag
cancels that drag before recovery. Restoring a monitor recovers intended
positions unless the user has made a new placement. Resizing a recovered
window updates its size without discarding its intended position. Moving it
deliberately records a new intended position.

## Manual recovery

Offer **Bring windows into view** in the window menu. Recover inaccessible
windows and groups while preserving accessible windows, custom dimensions
and docking. Leave intended positions available for later restoration.
