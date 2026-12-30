# The player core owns the vis client lifecycle

The vis client ABI is pull-only and the vis client host requires an
explicit module path, so nothing in the player could list the
installed visualizers or launch them: the only way to run one was
hand-starting `xmms-vis` from a terminal with the right session number
and module path. Preferences needed both — a list of what is
installed, and a way to turn one on and off.

## Decision

The player core enumerates vis client modules as a new plugin category
on the existing plugin enumeration command, scanning the vis client
plugin directories with the descriptor rules shared with the vis
client host. The core also owns the spawn and teardown of vis client
host processes: enabling a vis host plugin spawns one generic
`xmms-vis` process with the session id and the module path, disabling
terminates it, and core exit reaps every child it spawned. The
preferences client observes state through the protocol and refreshes
by polling; it never spawns anything.

This completes the auxiliary windows program of ADR 0006, and upholds
its contracts: the core remains the sole writer of the configuration
file, the protocol change is additive, and visualizers keep running in
one generic vis client host binary that prefers Wayland and falls back
to X11.

## Considered options

- **Load the vis client modules in-process** — rejected. It defeats
  ADR 0006's crash isolation (a GL visualizer would take playback down
  with the core) and the per-process Wayland display the vis client
  host provides.
- **Let the preferences client own spawning** — rejected. The spawned
  children would die with the preferences window, and the core would
  not own their state or their teardown.
- **A push channel for lifecycle state** — rejected already by ADR
  0006: the control socket is connection-per-command, and preferences
  polling is deliberate.

## Consequences

- The core holds child process handles for the visualizers it
  launched, and tracks them across the player's lifetime.
- The enabled set of vis host plugins is persisted only through core
  configuration writes; control clients reach it exclusively through
  protocol commands.
- A module accepted by the core's scan is accepted by the vis client
  host and vice versa, because descriptor validation lives once, in
  the shared vis client library.

## Amendment

Preferences still polls lifecycle state in the v1 protocol. The player
core keeps ownership of vis client spawning, teardown and configuration
writes. Main-thread in-process consumers use local notifications instead
of control-socket polling; any later lifecycle subscription must keep
the core as the state owner.

## Amendment: refresh plugin changes from notifications

For v2 cores, Preferences replaces normal plugin-page polling with a
revisioned plugin-state subscription (`XMMS_CTRL_SUBSCRIBE_PLUGINS`).
The core publishes a snapshot and later `CMD_PLUGIN_STATE` notifications
with the enabled and selected flags of every plugin category, including
vis host lifecycle changes when a host starts, stops or exits on its
own. The core remains the sole owner of vis client processes,
configuration writes and the enabled set; the subscription only reports
changes after the core applies them.

The subscription snapshot and first notification are ordered on the
core owner so a subscriber cannot miss a change between them. A client
that detects a revision gap, reconnects or reaches a replacement core
requests a fresh snapshot and resynchronizes instead of applying stale
flags. A notification refreshes entry flags in place and repaints the
pages while preserving the list selection, scroll position and pending
output-plugin selection. Legacy v1 cores and v2 cores without the
subscription capability report fallback, so Preferences keeps its v1
polling path for those cores.
