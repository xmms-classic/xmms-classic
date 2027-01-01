# Auxiliary windows become control clients

The preferences window and the visualizers move out of the player core
into separate processes that talk to the core over the control socket,
so those windows can run under native Wayland while the three skinned
windows stay where they are.

Wayland denies a client both knowledge of its windows' positions and
the ability to move them. The dock needs both, so the skinned windows
must keep running against X11 (via XWayland on Wayland desktops) with
the core's X11 backend pin. Preferences and visualizer windows never
used the dock, so moving them out of the core costs nothing there and
gains a display backend chosen per process. A window only runs native
Wayland if its own process opens a Wayland display; no process can
serve both the dock's Xlib calls and native Wayland windows at once.

The control socket is already a proven cross-process seam: wmxmms is a
separate binary driving the whole player through it, and the wire
protocol is display-server independent. This decision extends that
seam rather than introducing a second one.

## Contracts

- The player core is the sole writer of the config file. Control
  clients read config and mutate config only through protocol
  commands, and the core persists.
- Plugin configure and about dialogs keep running in the core process,
  because the plugin objects are dlopened there. Clients send a
  "configure plugin X" command; the core makes the plugin show its
  dialog.
- The protocol gains plugin management commands (enumerate, read and
  set config, enable and disable, select output) and a stateless
  visualization frame fetch. The frame command carries the same
  channel wants the in-process VisPlugin ABI uses (mono or stereo PCM,
  mono or stereo freq), and the core computes frames with the same
  code that feeds plugins today.
- The in-process VisPlugin ABI stays supported. The wire protocol is
  additive; existing vis plugins keep working unchanged under the
  core's display backend.
- New clients prefer the Wayland backend and fall back to X11, so
  they run native on Wayland desktops and unchanged on X11 sessions.
- The player core keeps its X11 backend pin. This decision does not
  touch the dock, the skinned windows, or the snap behavior.

## Considered options

- **Keep preferences in the core and give the whole process a Wayland
  backend** — rejected. The dock code needs Xlib, so the core cannot
  open a Wayland display without losing the snap behavior.
- **D-Bus instead of the control socket** — rejected. Two transports
  for one job, and the socket protocol is already the established,
  tested seam.
- **Persistent server-push vis subscriptions** — rejected. The socket
  is connection-per-command; push would add server connection state
  and lifecycle handling for no perceptible benefit at the roughly
  10 Hz frame rate. Stateless polling keeps the server dumb and the
  client in charge of its own tick.
- **Raw PCM to vis clients** — rejected. Every client would
  re-implement FFT and the mono/stereo variants. Mirroring the
  VisPlugin wants keeps one implementation in the core.
- **One binary per visualizer** — rejected in favor of one generic vis
  client host that loads visualizers built against a new thin ABI.
  One host keeps packaging, session wiring and tests single-tracked.

## Consequences

- The preferences window is no longer transient to the player window:
  no guaranteed stacking or centering, compositor chooses placement.
  Accepted; this is the price every Wayland dialog pays.
- GL visualizers crash in their own process instead of taking playback
  down with the core.
- The XF86VidMode fullscreen machinery is dead code with no callers
  and is untouched by this decision; its removal is a separate task.
- The protocol extension is a prerequisite for any later native
  Wayland work on the skinned windows, so it is not throwaway work.

## Amendment

In-process main-thread consumers no longer poll the control socket:
CoverViewerXP and Song Change use local playback notifications, and
startup playlist edits call local actions. Vis frame fetching stays
stateless polling in the v1 protocol, so the core keeps no per-client
frame subscriptions. A later subscription protocol can replace that
polling while preserving the process, display and configuration
ownership above.

## Amendment: v2 interest subscriptions

The rejection of persistent server-push subscriptions above is
superseded for the v2 protocol. A persistent v2 connection may subscribe
by interest after capability negotiation (`XMMS_CTRL_V2_CAP_SUBSCRIPTIONS`
bit 2). The first subscription reply and the snapshot command carry a
revisioned playback snapshot with playback-session identity, state,
track position, volume, repeat/shuffle/advance and title. The snapshot
registration and later notifications are serialized on the core owner,
so a subscriber cannot miss an update between snapshot and first event.

Playback state and position are separate interest streams with
independent revisions. Replaceable state notifications coalesce on the
owner path, position updates stay bounded by the existing rate limit,
and an interest filter prevents unrelated streams from consuming a
client's connection. A subscriber detects a dropped revision and asks
for a fresh snapshot rather than applying a stale gap. The client also
tracks the per-start core instance identity: after a temporary loss it
reconnects and resynchronizes against the same core, while a different
core claiming the same session number invalidates stale snapshot,
position and pending work with a new generation. An in-band shutdown
event distinguishes intentional core exit from a temporary connection
loss, so the client does not reconnect to an exited instance.

The v1 stateless frame and title polling remains supported unchanged as
the fallback for older cores and existing clients. New event consumers,
including playback followers, use v2 subscriptions; a v2 event stream
still preserves the process, display, configuration and plugin
ownership above.

A plugin-state interest (`XMMS_CTRL_SUBSCRIBE_PLUGINS`, bit 2) follows
enabled and selected plugin flags across all categories, including vis
client lifecycle changes from the core (ADR 0007). Snapshots and events
share one revision; a gap requests a fresh snapshot. Preferences disables
normal plugin-page polling while subscribed and keeps it for legacy or
unsupported cores.

## Amendment: v2 visualization frame stream

The rejection of server-push frame delivery is superseded for the v2
protocol. After negotiation, a client that requests
`XMMS_CTRL_V2_CAP_VIS_STREAM` opens a dedicated connection and sends
`CMD_VIS_STREAM` with its channel wants and refresh interval. The core
serves the first frame in the reply and pushes later frames as
`CMD_VIS_STREAM_FRAME` events, scheduled from the control reactor's own
frame deadlines rather than from command requests. Stream writes bypass
the command outbox, so a stalled renderer holds at most one in-flight
frame and one newest replacement per stream and cannot fill the command
queues or delay other control clients. The vis client keeps the same
latest-frame mailbox: a slow window replaces its pending frame instead
of building a backlog.

Each stream frame carries the playback identity, audible timestamp and
frame serial so the server and client discard stale samples. Title
changes ride the frame only when their revision changes. A lost stream
connection reconnects and resynchronizes; a different core instance
advances the client generation, resets freshness state and re-requests
the title. The v1 `CMD_VIS_FRAME` stateless poll and v2 cores without the
capability bit remain supported as the fallback for older cores and
existing clients. Both the v1 poll and the v2 stream count as active
frame consumers for visualization capture: the decode path enters the
frame ring only while the built-in visualizer or an enabled `VisPlugin`
is consumed or a frame request/stream is active, so control-socket frame
consumers still work with the built-in visualizer off and idle
visualization skips PCM conversion and copying. Selection remains by
audible playback time over the bounded timestamped ring. This exception
changes only frame transport and capture gating: the process, display
and configuration ownership above, and the player-owned vis client
lifecycle in ADR 0007, stay unchanged.
