# External control: libxmms, wmxmms, and General plugins

XMMS Classic is not only the three skinned windows. A second process model sits
beside the UI: **clients talk to a running `xmms-classic` over a Unix-domain control
socket**, using APIs in **`libxmms`**. Dock apps, scripts, IR remotes, and
in-process General plugins all share that path.

For the socket’s place in the UI heartbeat, see
[ui-interaction.md §7](ui-interaction.md#7-remote-control-and-headless-ui-actions).
For how General plugins are loaded, see [plugin-system.md](plugin-system.md).

Primary sources:

| Area | Files |
| --- | --- |
| Client API | [`libxmms/xmmsctrl.c`](../../libxmms/xmmsctrl.c), [`libxmms/xmmsctrl_commands.c`](../../libxmms/xmmsctrl_commands.c), [`libxmms/xmmsctrl_eq.c`](../../libxmms/xmmsctrl_eq.c), [`libxmms/xmmsctrl_internal.c`](../../libxmms/xmmsctrl_internal.c), [`libxmms/xmmsctrl.h`](../../libxmms/xmmsctrl.h) |
| Wire codec | [`libxmms/ctrlproto.c`](../../libxmms/ctrlproto.c), [`libxmms/ctrlproto.h`](../../libxmms/ctrlproto.h) |
| Server | [`xmms/controlsocket.c`](../../xmms/controlsocket.c), [`xmms/controlsocket_actions.c`](../../xmms/controlsocket_actions.c), [`xmms/control_reactor.c`](../../xmms/control_reactor.c) (poll loop, per-client input), [`xmms/control_outbox.c`](../../xmms/control_outbox.c) (queued replies), [`xmms/control_server.c`](../../xmms/control_server.c) (display-free handler), [`xmms/control_dispatch.c`](../../xmms/control_dispatch.c) (GTK-thread commands), [`xmms/control_backend.c`](../../xmms/control_backend.c) (core adapter), [`xmms/controlsocket.h`](../../xmms/controlsocket.h) |
| Dock app | [`wmxmms/wmxmms.c`](../../wmxmms/wmxmms.c) |
| General glue | [`xmms/general.c`](../../xmms/general.c), [`xmms/general.h`](../../xmms/general.h) |
| Local notifications and actions | [`xmms/playlist_notify.c`](../../xmms/playlist_notify.c), [`xmms/playback_notify.c`](../../xmms/playback_notify.c), [`xmms/playlist_transition.c`](../../xmms/playlist_transition.c), [`xmms/local_actions.c`](../../xmms/local_actions.c) |
| Shipped General plugins | [`General/ir`](../../General/ir), [`General/joystick`](../../General/joystick), [`General/song_change`](../../General/song_change), [`General/coverviewerxp`](../../General/coverviewerxp) |
| Shared helpers | [`libxmms/`](../../libxmms) (`configfile`, `titlestring`, `formatter`, …) |

---

## 1. Why a separate control path exists

The classic WinAmp-style UI is one client of the player. Others need the same
transport without embedding GTK chrome or linking the whole `xmms-classic` binary:

| Consumer | Process | How it reaches core APIs |
| --- | --- | --- |
| Main skinned UI | `xmms-classic` | Direct C calls (`playlist_play`, `input_*`, …) |
| **wmxmms** | separate | `xmms_remote_*` → control socket |
| Scripts / tools | separate | same client API (or raw protocol) |
| **General plugins** | inside `xmms-classic` | main-thread plugins use local notifications and actions; background device loops use `xmms_remote_*` with `xmms_session` |
| Vis plugins (optional) | inside `xmms-classic` | same session id if they need remote ops |

Design rule: **prefer core APIs + thin socket handlers** so UI and remote
clients stay consistent (see ui-interaction takeaways).

```mermaid
flowchart TB
    subgraph InProc["Inside xmms-classic process"]
        UI[Skinned UI]
        CORE[playlist / input / output / cfg]
        SOCK[controlsocket server]
        GEN[General plugins]
        UI --> CORE
        SOCK --> CORE
        GEN -->|"xmms_remote_* from background threads"| SOCK
        CORE -.->|"notifications"| GEN
    end

    subgraph OutOfProc["Other processes"]
        WM[wmxmms dock]
        SCR[scripts / other clients]
        WM --> LIB
        SCR --> LIB
        LIB["libxmms xmms_remote_*"]
    end

    LIB -->|Unix socket| SOCK
```

---

## 2. libxmms: shared library surface

`libxmms` is a small shared library installed with development headers under
`$(includedir)/xmms`. It is **not** the media engine; it is helpers + remote
control.

| Module | Role |
| --- | --- |
| **`xmmsctrl`** | Client side of the control protocol (`xmms_remote_play`, …), split into session transport (`xmmsctrl_internal`), commands (`xmmsctrl_commands`), and EQ (`xmmsctrl_eq`) |
| **`ctrlproto`** | Private wire codec shared by client and server: header layouts, command ids, frame read/write |
| **`configfile`** | Read/write `~/.xmms/config`-style key/value files |
| **`titlestring` / `formatter`** | Title format expansion for playlist/display |
| **`dirbrowser` / `xentry` / `xconvert` / `charset` / `util`** | UI/string helpers reused by the player and plugins |

Link against `libxmms` when writing an external controller or a plugin that
should not `#include` private `xmms/*.c` internals.

Typical client usage pattern:

```c
gint session = 0;  /* or -s / configure choice */
if (!xmms_remote_is_running(session))
    /* start xmms-classic or error out */;
xmms_remote_playlist_add_url_string(session, path);
xmms_remote_play(session);
```

Session ids distinguish multiple simultaneous XMMS instances when
`allow_multiple_instances` is enabled; the server binds a socket name that
includes the session number (`controlsocket.c`).

---

## 3. Control socket protocol (medium level)

```mermaid
sequenceDiagram
    participant C as Client (libxmms)
    participant T as ctrlsocket reader thread
    participant Q as pending command queue
    participant I as main-context owner dispatch
    participant Core as playlist / input / windows

    C->>T: connect + ClientPktHeader + payload
    T->>T: parse CMD_*
    alt read-only getter
        T->>Core: get_playlist_length / input_get_time / …
        T-->>C: ServerPktHeader + reply
    else model or window work
        T->>Q: enqueue work
        T->>I: wake main context
        I->>Q: dequeue detached batch on GTK thread
        I->>Core: playlist_play / set_volume / show window …
        I->>T: hand reply to outbox
        T-->>C: ServerPktHeader + deferred reply
    end
```

| Piece | Detail |
| --- | --- |
| Transport | `AF_UNIX` stream socket |
| Framing | `ClientPktHeader` / `ServerPktHeader` in [`libxmms/ctrlproto.h`](../../libxmms/ctrlproto.h) |
| Commands | `CMD_PLAY`, `CMD_PAUSE`, playlist ops, volume, EQ, window toggles, `CMD_SHOW_ALL_WINDOWS`, `CMD_SHOW_SKINNED_WINDOWS`, quit, playqueue, … |
| Threading | The **reader thread** accepts, parses, answers read-only getters and vis frames, and queues model or UI work; the **main-context owner dispatch** runs detached batches on the main/GTK thread without holding the queue lock and yields to input and painting after a measured budget |

Equalizer commands keep their legacy XMMS-unit payloads and ordering even
though the player stores native decibels. Finite legacy gains convert to dB
and clamp at ±12 dB; any NaN or infinite gain rejects the whole equalizer
update without changing the curve. `xmms_remote_get_eq` and the individual
getters convert back to legacy units, so a legacy +20 reads back about
+19.9316.

Read-only getters and vis frames are answered on the reader thread.
Playlist edits, transport and window mutations, extended plugin or config
commands, and quit are queued for the main thread and wake its main context.
The reader thread does not wait for that queue to drain, so a General plugin's
in-process `xmms_remote_*` call cannot deadlock against a pending preference
or plugin update. Dispatch work is not polled from the UI timer; the active
EOF check in `idle_func` stays independent of control traffic.

The reader thread runs a `poll()` loop over all open connections
(`control_reactor.c`). Each connection has its own input buffer, so one
client's incomplete request does not block a complete request from another
client. Replies queue in an outbox (`control_outbox.c`) and go out as the
connection accepts them, which also keeps a client that stops reading from
stalling the server.

`CMD_CONFIG_SET` for a known shared Preference uses the preferences apply
batch; for an unregistered section and key the core submits one sparse change
through the protected config merge and atomic writer, preserving unrelated
edits and returning the accepted pending value to `CMD_CONFIG_GET` before the
disk write completes. The control-client commands (`CMD_PLUGIN_LIST`,
`CMD_PLUGIN_SET_ENABLED`, `CMD_PLUGIN_CONFIGURE`, `CMD_PLUGIN_ABOUT`,
`CMD_OUTPUT_SELECT`, `CMD_CONFIG_GET`, `CMD_CONFIG_SET`, `CMD_VIS_FRAME`) are
handled by
[`control_server.c`](../../xmms/control_server.c) and
[`control_server_plugins.c`](../../xmms/control_server_plugins.c), display-free
command handlers, through the core adapter in
[`control_backend.c`](../../xmms/control_backend.c) and
[`control_plugins.c`](../../xmms/control_plugins.c). Plugin commands run on
the main thread; `CMD_VIS_FRAME` returns one stateless frame using the same
math as in-process vis plugins ([`vis_frame.c`](../../xmms/vis_frame.c)).
The v2 `CMD_VIS_STREAM` path is scheduled by the reactor independently of
command traffic and writes its latest-frame slots directly without the
command outbox.

`CMD_CLIENT_REGISTER` takes an identity string and optionally a
NUL-terminated comma-separated capability string (`inband` advertises
client-targeted events), and keeps that connection open and idle for the
client's lifetime; a second registration of the same identity is refused.
The core reaps the identity when the connection closes, so a crashed client
never locks the name out. Clients send every other command on fresh
connections, per the connection-per-command model.

### Control protocol v2

XMMS Classic supports a persistent v2 connection on the same `AF_UNIX`
stream socket, selected by an optional handshake. The v1 framing and
connection-per-command behavior are unchanged: a v1 client keeps sending one
request per connection and receives one `ServerPktHeader` reply.

The v2 wire format is explicit and independent of C struct layout. Every v2
integer is little-endian with a fixed width, and reserved fields are sent as
zero and ignored on receive. Limits:

| Limit | Value |
| --- | --- |
| Maximum payload in a v2 frame | `XMMS_CTRL_V2_MAX_PAYLOAD` = 1,048,576 bytes |
| Incomplete v1 request or v2 frame deadline | `XMMS_CTRL_REQUEST_TIMEOUT_MS` = 2000 ms |
| Idle negotiated v2 connection | Kept open; the deadline starts only when a partial frame arrives |

A v2 frame starts with a 20-byte header:

| Offset | Width | Field |
| ---: | ---: | --- |
| 0 | 4 | Magic bytes `XM2F` |
| 4 | 1 | Frame version, `2` |
| 5 | 1 | Type: `1` request, `2` reply, `3` reserved event |
| 6 | 2 | Flags, zero |
| 8 | 4 | Request ID chosen by the client |
| 12 | 4 | Command number from `CMD_*` |
| 16 | 4 | Payload length, at most `XMMS_CTRL_V2_MAX_PAYLOAD` |
| 20 | payload | Command payload |

The server closes a connection after a bad magic, unsupported frame version,
wrong frame type, payload over the limit, truncated frame deadline, or
protocol error.

#### Probing older cores

A client starts v2 negotiation by sending a v1 request frame with
`ClientPktHeader { version = 1, command = CMD_PING (31), data_length = 16 }`
and a 16-byte payload:

| Offset | Width | Field |
| ---: | ---: | --- |
| 0 | 4 | Probe magic bytes `XM2H` |
| 4 | 12 | Handshake request |

A core without v2 support handles this as an ordinary `CMD_PING`: it replies
with the v1 acknowledgement header (`version = 1`, `data_length = 0`) and
closes the connection. The client recognizes that reply as legacy and
reconnects for the v1 connection-per-command API. A v2 core recognizes the
`XM2H` payload, answers with a v2 handshake reply frame and keeps the
connection open in v2 mode. Payloads shorter, longer or without the magic are
not v2 probes and keep their v1 handling.

The 12-byte handshake request payload is:

| Offset | Width | Field |
| ---: | ---: | --- |
| 0 | 2 | Minimum version the client accepts |
| 2 | 2 | Maximum version the client accepts |
| 4 | 4 | Capability bits the client requests |
| 8 | 4 | Reserved, zero |

The v2 server runs protocol versions 2 through 2
(`XMMS_CTRL_V2_PROTOCOL_MIN` to `XMMS_CTRL_V2_PROTOCOL_MAX`). A range that
includes version 2 and has `min_version <= max_version` negotiates version 2;
any other range receives an unsupported-version reply and the connection
closes. The reply is a v2 reply frame with request ID zero, command
`CMD_V2_HELLO` (73), and a 32-byte payload:

| Offset | Width | Field |
| ---: | ---: | --- |
| 0 | 2 | Negotiated version (`2`, or `0` when unsupported) |
| 2 | 2 | Status: `0` ok, `1` unsupported version |
| 4 | 4 | Negotiated capabilities (`server & client`) |
| 8 | 4 | Server maximum payload |
| 12 | 4 | Reserved, zero |
| 16 | 16 | Per-start instance identity |

Capability bits are advertised by the server and intersected with the bits
the client requests; unknown bits are dropped. `XMMS_CTRL_V2_CAP_PING` (bit 0)
means v2 ping is available. `XMMS_CTRL_V2_CAP_PLUGIN_IDENTITIES` (bit 1) means
the identity-bearing plugin commands are available.
`XMMS_CTRL_V2_CAP_SUBSCRIPTIONS` (bit 2) means interest-based event delivery
and revisioned snapshots are available. `XMMS_CTRL_V2_CAP_VIS_STREAM` (bit 3)
means the dedicated visualization frame stream is available. Clients must not
use capabilities that were not negotiated.

Plugin entry flags include the pending `SELECTED` output choice and, for
output plugins, the `ACTIVE` playback plugin and `FAILED` device
initialization status. Plugin entries carry transient numeric indices for
legacy clients. The identity-bearing commands `CMD_PLUGIN_LIST_IDENTITIES` (74),
`CMD_PLUGIN_SET_ENABLED_IDENTITY` (75), `CMD_PLUGIN_CONFIGURE_IDENTITY` (76),
`CMD_PLUGIN_ABOUT_IDENTITY` (77) and `CMD_OUTPUT_SELECT_IDENTITY` (78) address a
plugin by its stable module basename instead. Its list reply returns the
legacy entry fields plus an explicit NUL-terminated identity string; the
action payloads start with the legacy fixed fields followed by a
NUL-terminated identity, or just the identity for output selection. Unknown,
empty and duplicate identities are rejected rather than resolved to another
plugin. Legacy index commands resolve the index to the identity in the
current enumeration at the v1 seam and fail when that index or its identity is
absent or ambiguous; they never redirect to a different plugin. The
identity commands are additive v1 commands too; on a v2 connection they
require the negotiated `XMMS_CTRL_V2_CAP_PLUGIN_IDENTITIES` capability, and a
v2 peer without it receives a rejection.

The 16-byte instance identity is generated when the core's control reactor
starts, from random UUID bytes. Every v2 connection to one running core sees
the same identity; a new core on the same session socket, including after a
restart, gets a different identity. The identity is not persisted. Clients
comparing it can tell that a session now belongs to a different core.

#### v2 ping and persistent connections

`CMD_PING` inside a v2 frame has no payload. The client sends a request frame
with a client-chosen request ID; the server replies with a reply frame
carrying the same request ID and command number and no payload. The server
answers v2 ping on the socket reader thread without queueing GTK work. After a successful
handshake the connection stays open for repeated requests and replies; only a
failed frame, oversized frame, partial-frame timeout or peer close ends it.
A handshake or ping does not carry over to another connection.

The server dispatches other v2 requests by command class. Independent read-only
getters are answered on the reader thread, so an independent query returns
while dependent work waits for the owner. Playlist edits, transport, window and
extended commands share the owner FIFO queue, so dependent operations run in
arrival order. Every reply frame carries the request ID and command number of
its request, and the connection stays open. The reply header flags bit 0 is
`XMMS_CTRL_V2_FLAG_REJECTED`; it marks an action the server refused (including
a status reply with `ok == 0`), while zero means the request completed. An
unknown command receives a rejected reply and leaves the connection usable.

The v2 client connection in
[`libxmms/ctrlproto_v2_session.c`](../../libxmms/ctrlproto_v2_session.c)
matches overlapping replies by request ID, stashing replies that arrive out of
order. It classifies each request as completed (`OK`), explicitly refused
(`REJECTED`), not sent because the connection failed (`DISCONNECTED`), or sent
without a matching reply (`UNKNOWN`). For `UNKNOWN` side-effecting operations
such as Next or Add, the client first sends `CMD_SYNC` (79), which queues
behind dependent owner work and replies when it has run, then queries playlist
position or length before deciding whether the action applied and before any
retry. The barrier keeps an inline getter from overtaking a still-queued
action while independent queries remain fast.

#### v2 subscriptions and recovery

After negotiating `XMMS_CTRL_V2_CAP_SUBSCRIPTIONS`, a v2 client can subscribe
by interest without a snapshot-to-notification gap. `CMD_SUBSCRIBE` (80) takes
an 8-byte little-endian request (interest bits and zero reserved). The defined
interests are `XMMS_CTRL_SUBSCRIBE_PLAYBACK` (bit 0) and
`XMMS_CTRL_SUBSCRIBE_POSITION` (bit 1); at least one valid bit is required.
The reply is the current 312-byte playback snapshot. `CMD_UNSUBSCRIBE` (81)
removes the connection's interest, and `CMD_PLAYBACK_SNAPSHOT` (82) returns a
fresh snapshot for explicit resynchronization.

The snapshot payload is fixed-width little-endian and carries the playback
revision, position revision, playback-session identity, playlist position and
length, playback state (stopped, playing or paused), time, repeat/shuffle/
advance flags, volume pair, zero reserved word and a NUL-terminated title
within 256 bytes. The server serializes registering the interest and reading
the snapshot with later publishes on the core owner, so an update cannot slip
between the snapshot and the first event.

Subsequent server frames are v2 `EVENT` frames with request ID zero:

| Command | Meaning |
| --- | --- |
| `CMD_PLAYBACK_STATE` (83) | Full snapshot with the next playback revision |
| `CMD_PLAYBACK_POSITION` (84) | 24-byte position update with its own revision, playback-session identity and time |
| `CMD_SHUTDOWN_EVENT` (85) | 8-byte shutdown reason, currently `XMMS_CTRL_SHUTDOWN_INTENTIONAL` (1) |

Only connections whose interest includes the stream receive it. Playback state
is replaceable and coalesced on the owner; position updates use the existing
playback notification rate limit. A client tracks each stream's revision: a
gap triggers `CMD_PLAYBACK_SNAPSHOT` and emits a resynchronized snapshot instead
of applying stale state, and position updates for a retired playback identity
are discarded.

The plugin-state interest bit `XMMS_CTRL_SUBSCRIBE_PLUGINS` uses the same
subscription connection after `XMMS_CTRL_V2_CAP_PLUGIN_STATE` (bit 4) is
negotiated. `CMD_PLUGIN_STATE_SNAPSHOT` returns a revisioned payload with the
enabled and selected flags of every plugin category, including vis client
lifecycle changes published by the core. Later changes arrive as
`CMD_PLUGIN_STATE` event frames; a revision gap requests a fresh snapshot and
emits a resynchronized plugin snapshot. Preferences disables normal plugin-page
polling while subscribed and preserves selection and pending edits across
updates; legacy or v2 cores without the capability report fallback and keep
polling.

The subscription client in
[`libxmms/ctrlproto_v2_subscribe.c`](../../libxmms/ctrlproto_v2_subscribe.c)
tracks the per-start instance identity from the handshake. On temporary
connection loss it reconnects and resynchronizes against the same instance.
If a different core now owns the session socket, it reports a replaced
snapshot with a new generation so pending stale work is discarded. Intentional
shutdown is reported in band and stops reconnection; legacy v1 cores and v2
cores without the subscription capability report a fallback result so callers
can keep using the one-shot v1 polling API. A position frame whose
playback-session identity differs from the last snapshot, or whose revision
skips ahead, requests an explicit snapshot instead of discarding later frames,
so position-only subscribers and subscribers that missed playback state
recover. The client side stash for events received while waiting for a reply
is bounded: replaceable playback-state events coalesce to the newest snapshot
and the queue keeps at most `XMMS_CTRL_V2_MAX_STASHED_EVENTS` events, dropping
the oldest non-shutdown event first.

wmxmms consumes this subscription for playback state, volume and seek
position, including replacement snapshots and intentional exit, and falls
back to an asynchronous v1 polling path for legacy cores, unsupported cores,
or while the subscription is not connected. The dock runs the subscription,
state polling, track-length lookup and every playback or window command on
background workers so GTK never waits for a socket reply. Pending consecutive
volume changes coalesce to the final value, while transport, playlist and
window commands keep their order; the final volume change is always sent.
The playback snapshot does not carry track duration, so duration lookup stays
an asynchronous one-shot request.

The wire codec lives in
[`libxmms/ctrlproto_v2.c`](../../libxmms/ctrlproto_v2.c) and
[`libxmms/ctrlproto_v2_subscription.c`](../../libxmms/ctrlproto_v2_subscription.c),
the client handshake and request session in
[`libxmms/ctrlproto_v2_client.c`](../../libxmms/ctrlproto_v2_client.c) and
[`libxmms/ctrlproto_v2_session.c`](../../libxmms/ctrlproto_v2_session.c), and
the server keeps v2 connections and their instance identity in
[`xmms/control_reactor.c`](../../xmms/control_reactor.c) with subscription
state in
[`xmms/control_subscriptions.c`](../../xmms/control_subscriptions.c).
`test-ctrlproto`, `test-ctrlsocket-address`, `test-ctrlserver`,
`test-ctrlserver-registry` and `test-visclient` cover wire layout, limits,
unsupported versions, truncation, fresh identity, persistent ping, overlapping
request IDs, dependent ordering, rejection and reconciliation, interest
filters, revisioned snapshots, dropped-revision resynchronization, temporary
reconnect, replacement cores, intentional exit, legacy fallback, concurrent
peers and v1 peers in both directions.

#### v2 visualization stream

After negotiating `XMMS_CTRL_V2_CAP_VIS_STREAM`, a client opens a dedicated
v2 connection and sends `CMD_VIS_STREAM` (91) with a 12-byte little-endian
request: `wants` (u16), `pcm_channels` (u16), `freq_channels` (u16),
`title_revision` (u16), `refresh_ms` (u16, clamped to 10–1000, default 50)
and a zero reserved word. The reply carries the first frame in the
`CMD_VIS_STREAM` payload. The core then sends `CMD_VIS_STREAM_FRAME` (92)
v2 event frames at the requested cadence. Event payloads are a 32-byte
little-endian header (`playback_id` u64, `serial` u64, `time_ms` u32,
`wants`, `pcm_channels`, `freq_channels`, `flags`, `title_revision`,
`stream_flags` all u16), 3,072 bytes of little-endian PCM and frequency
samples, and an optional NUL-terminated title when the stream title flag is
set. Title bytes are included only when the title revision changes.

The stream is scheduled from the reactor's frame deadlines, not from command
requests. Each connection holds at most one in-flight frame and one newest
replacement; a stalled renderer therefore stays bounded and cannot fill the
command outbox or delay other clients. Samples older than the last queued
serial, or with a regressed timestamp for the same serial and playback
identity, are dropped by the server; the client applies the same check.
Reconnection to the same core keeps the generation and resynchronizes the
title revision, while a different core instance advances the generation,
resets freshness state and requests the title again. Idle frames have the
valid flag clear. The v1 `CMD_VIS_FRAME` poll remains the fallback for older
cores and old clients, and a v2 core without the capability bit rejects the
stream command.

`CMD_CONFIG_GET` and `CMD_CONFIG_SET` serve the preferences client. For
keys in [`prefs_config.c`](../../xmms/prefs_config.c), the core reads the
live `Config` value, applies the change to the running player, and writes
it through `save_config()`. Preferences never writes `~/.xmms/config`
directly: the core validates edits, merges accepted shared-setting writes
against its baseline, journals the accepted merged config snapshot to
`config.sync` so other instances can apply `xmms` updates live and check
merge acceptance across sections, and keeps newer saved changes on same-setting
merge conflicts with only opt-in debug diagnostics. Save and journal failures
remain visible errors with Retry. Bundled plugin-private sections submit
sparse updates through the same writer, preserving unknown entries and newer
values; see [shared-settings.md](shared-settings.md).

`CMD_CONFIG_SNAPSHOT` (86) returns one reply containing the values for
every requested `xmms` key. Every field is explicit fixed-width little-endian:
the 8-byte request header is `magic` (u32, `XMMS_CTRL_CONFIG_SNAPSHOT_MAGIC`)
and `count` (u32), followed by NUL-terminated section and key pairs. The reply
header is the same 8 bytes, followed by 16-byte entries: `key_length` (u32),
`value_length` (u32), `found` (u32, 0 or 1), `reserved` (u32, zero), then the
NUL-terminated key and, when found, value strings. Requests are bounded by the
normal payload limit and answer on the owner thread, so the values form one
coherent snapshot regardless of how many fields Preferences holds.

`CMD_CONFIG_APPLY` (88) submits up to `XMMS_CTRL_CONFIG_APPLY_MAX` ordinary
setting edits with the baseline each edit was based on. The 8-byte request
header is `magic` (u32, `XMMS_CTRL_CONFIG_APPLY_MAGIC`) and `count` (u32),
followed by 16-byte edit headers (`section_length`, `key_length`,
`baseline_length`, `value_length`, all little-endian u32 and including the
NUL) and the four NUL-terminated strings. The core validates every edit before
touching live state: an invalid, duplicate or unknown edit rejects the whole
batch with a zero status and no partial changes. A valid batch compares each
baseline with the current live value, merges edits whose setting is unchanged
or already equals the requested value, and reports a per-setting conflict
without overwriting the newer value; accepted edits are persisted through
the shared-setting merge and journal described in
[shared-settings.md](shared-settings.md). The success reply starts with the same
magic and count, then 16-byte entries (`status` u32, `reserved` u32,
`key_length` u32, `value_length` u32) followed by the key and its current value.
Accepted changes are acknowledged in memory before the single scheduled save
and only the affected player UI effects run. `CMD_CONFIG_SET` remains for
single and plugin-private writes. There is deliberately no `CMD_CONFIG_SET`
replay fallback when an older core rejects `CMD_CONFIG_APPLY`: replaying the
batch one key at a time could apply only part of a validated batch or lose
conflict atomicity. An older core rejects the batch and Preferences surfaces
the apply failure; `CMD_CONFIG_SNAPSHOT` and the plugin-list batch command
still fall back to their one-shot per-key and per-category commands. If the
batch was sent and its reply is lost, times out or is cancelled before the
outcome is known, including a reply header whose body is truncated or lost,
Preferences reads the edited keys back through `CMD_CONFIG_SNAPSHOT`. That
reconciliation only covers a batch whose edits are all in one section and use
unique keys; other batches report an uncertain outcome without changing the
baseline. For a reconcilable batch, settings observed at the new value advance
their baseline, settings still at their old baseline keep the old baseline so
a retry sends only the remaining edits, and settings that cannot be read are
reported as uncertain. A setting observed at a different current value is
treated as a resolved conflict: the readback advances its baseline and
refreshes the Preferences field before the uncertain outcome is reported, so
retrying does not turn the reconciled value into a new edit. Mixed outcomes
report an uncertain outcome without rolling back or replaying settings already
observed, and pending output changes are not committed; retrying then skips
settings already in place, including an observed conflict, while retaining
unapplied fields for the retry. Same-key edits accepted by the core keep
their acceptance order; a stale unchanged field or a reconciled reply carries
no new edit priority, and real persistence failures stay visible with Retry.

`CMD_PLUGIN_LIST_BATCH_IDENTITIES` (87) takes a non-empty array of up to
`XMMS_CTRL_PLUGIN_BATCH_MAX` `XmmsCtrlCategoryRequest` records, each four
little-endian bytes: `category` (u16) and `reserved` (u16, zero). The reply
uses the `XMMS_CTRL_PLUGIN_IDENTITIES_MAGIC` header (magic u32 and count u32,
little-endian) followed by 12-byte little-endian identity entries: `index`
(u16), `category` (u16), `flags` (u16), `identity_length` (u16),
`description_length` (u16), `reserved` (u16, zero), then the NUL-terminated
identity and description strings. The identity action requests are also
explicit little-endian: a 4-byte `{category, enabled}` or `{category,
reserved}` header followed by the NUL-terminated identity. It is additive at
the v1 seam and requires `XMMS_CTRL_V2_CAP_PLUGIN_IDENTITIES` on v2
connections. Preferences requests all six categories together and falls back
to the one-shot per-key and per-category commands when an older core does not
understand the batch commands.

`CMD_SHOW_SKINNED_WINDOWS` shows and presents the player, playlist, and
equalizer windows. `CMD_SHOW_ALL_WINDOWS` also presents other visible core
toplevels, sends `SIGUSR1` to running vis hosts, and presents registered
Preferences clients in band: a v2 `CMD_CLIENT_PRESENT` event on the held
registration socket carries the requested page (`default`, `vis`, `about`, or
an empty string to keep the current page). Registration without the `inband`
capability keeps the legacy `SIGUSR1` fallback. The core sends an in-band
`CMD_SHUTDOWN_EVENT` with the intentional reason to registered in-band clients
during orderly exit and closes the registration socket as the OS fallback.
Registered client PIDs come from `SO_PEERCRED` on the held registration
socket, and vis host PIDs come from the lifecycle manager. A client can ask
the core to present a registered client with `CMD_CLIENT_SHOW` (identity and
page strings); a second helper launch uses it before exiting, so reopening
Preferences, About, or the visualization page never creates a duplicate
window.

### `xmms-prefs`, the preferences control client

[`prefs/`](../../prefs) builds `xmms-prefs`, which runs the preferences
window in its own process and prefers a native Wayland backend:

- it registers the `preferences` identity with the `inband` capability and
  stays connected while its window exists; a second launch is refused, asks
  the core to present the existing helper on its requested page, and exits
  without creating a duplicate window. The core coalesces concurrent show
  requests while a launch is pending and spawns one helper; an older core
  rejects the capability string and the helper retries plain registration
- `--about` and `--vis` select the About or Visualization page when the
  helper starts, and in-band presentation switches the page of the existing
  helper instead of spawning another window
- it loads one `CMD_CONFIG_SNAPSHOT` and one
  `CMD_PLUGIN_LIST_BATCH_IDENTITIES` reply when available, falling back to
  the per-key and per-category commands on older cores; it fetches plugin
  lists with `CMD_PLUGIN_LIST_IDENTITIES`, toggles them with
  `CMD_PLUGIN_SET_ENABLED_IDENTITY`, and selects output with
  `CMD_OUTPUT_SELECT_IDENTITY`; when an older core rejects the identity list
  command it falls back to `CMD_PLUGIN_LIST` and the legacy index commands
- after the initial load it follows enabled and selected plugin flags on a
  v2 plugin-state subscription; notifications refresh the pages in place
  while preserving selection and pending edits, revision gaps and reconnects
  resynchronize from a fresh snapshot, and legacy or unsupported cores keep
  the plugin-page polling fallback
- it reads preference keys with `CMD_CONFIG_GET` and submits edited values in
  one `CMD_CONFIG_APPLY` batch with their baseline; the core validates,
  merges, reports conflicts and persists accepted changes. Applying does not
  fall back to `CMD_CONFIG_SET` on an older core: the batch is rejected and
  Preferences reports the failure rather than replaying it partially
- Configure and About send `CMD_PLUGIN_CONFIGURE_IDENTITY` /
  `CMD_PLUGIN_ABOUT_IDENTITY` (falling back to `CMD_PLUGIN_CONFIGURE` /
  `CMD_PLUGIN_ABOUT` when identities are unavailable); the dialogs open from
  the core process because the plugins are loaded there
- the player menu and `CMD_SHOW_PREFS_BOX` / `CMD_SHOW_ABOUT_BOX` spawn it
  through [`prefs_launch.c`](../../xmms/prefs_launch.c); direct launch takes
  the usual session id (`-s` / `--session`) and `--about` for the About
  window

When the core exits, the registration connection closes and the client
exits with it, so no orphan preferences window lingers.

### `xmms-vis`, the visualization client host

[`vis/`](../../vis) builds `xmms-vis`, a Wayland-first host for visualizers
built against the thin client ABI in
[`libxmms/visclient.h`](../../libxmms/visclient.h). See
[vis-client-abi.md](vis-client-abi.md) for the ABI itself.

- it loads one module, calls `init()` with the host handle, and gives it the
  declared window size
- it subscribes to `CMD_VIS_STREAM` at the plugin's refresh interval and
  calls `render()` with the ready PCM and frequency buffers; stateless v1
  `CMD_VIS_FRAME` polling remains the fallback for older cores and cores
  without the stream capability
- an empty frame is passed to `render()` as an idle state; stale serials and
  timestamps are discarded, and a reconnected or replaced core resynchronizes
  the stream
- when the core disappears, the stream or poll fails, the host quits, and the
  window closes; no orphan visualizer lingers

---

## 4. wmxmms: Window Maker dock client

[`wmxmms`](../../wmxmms) is a **separate executable** built from the top-level
Meson project (the `wmxmms` subdirectory). It is a small dockapp that:

- connects with `xmms_session` (CLI `-s` / `--session`, default `0`)
- follows playback state, title, time and volume through a v2 subscription with
  replacement and intentional-exit handling, falling back to asynchronous v1
  polling and commands when the core is older or lacks the subscription
  capability
- sends play/pause/stop/next/prev, seek, volume, window show/hide and playlist
  updates through background workers; intermediate volume drags coalesce to
  the final value while button commands stay ordered

```mermaid
flowchart LR
    DOCK[wmxmms X11 dock window]
    POLL[timer / event loop]
    API["xmms_remote_*"]
    XMMS[xmms controlsocket]

    DOCK --> POLL --> API --> XMMS
```

It does **not** decode audio or load skins for the main player. If `xmms-classic` is
not running, remote calls fail/`is_running` is false—the dock is a remote
control, not a second engine.

Related: other historical front-ends (e.g. old GNOME applets) used the same
`xmms_remote_*` API; this fork ships **wmxmms** in-tree as the canonical
out-of-process example.

---

## 5. General plugins

General plugins are **in-process** modules (`get_gplugin_info`) that are **not**
on the PCM path. Lifecycle:

1. Loaded at startup with other plugins ([plugin-system.md](plugin-system.md))
2. Core sets `xmms_session` on the vtable
3. User enables them in Preferences → General
4. `enable_general_plugin` → `init()`; disable → `cleanup()`
5. Enabled basenames persisted in `cfg.enabled_gplugins`

```text
GeneralPlugin {
    handle, filename, xmms_session, description,
    init, about, configure, cleanup
}
```

No `mod_samples`, no `write_audio`. Main-thread plugins consume local
notifications and local actions. Background-thread plugins use `xmms_remote_*`
so their calls marshal to the GTK thread.

### Shipped General plugins

| Plugin | Directory | Role |
| --- | --- | --- |
| **IR** | `General/ir` | Read an infrared remote (Irman-style); a background thread maps buttons to play/stop/seek/volume/playlist via `xmms_remote_*` |
| **Joystick** | `General/joystick` | A background thread maps game-device events to transport and volume actions via `xmms_remote_*` |
| **Song Change** | `General/song_change` | On playback transition / after song / playlist end, run user shell commands using local metadata, position and transition listeners and `formatter` |
| **CoverViewerXP** | `General/coverviewerxp` | Show cover art and lyrics using local metadata, position, playlist-list and playback-state notifications and local transport actions |

```mermaid
flowchart TB
    subgraph GP["Enabled General plugin"]
        INIT["init: open device / subscribe"]
        EVT["hardware event, playback transition or notification"]
        LOCAL["local notification / action API"]
        REM["xmms_remote_* (background-thread plugins)"]
        CFG["own keys in ~/.xmms/config"]
        INIT --> EVT
        EVT --> LOCAL
        EVT --> REM
        INIT --> CFG
    end

    LOCAL --> CORE["core APIs (GTK thread)"]
    REM --> SOCK["control socket → core"]
```

**Song Change** subscribes to ordered playback transitions plus metadata and
position notifications, then `fork`/`exec`s a configured command line. It never
polls the control socket and never touches Input/Output vtables.

**CoverViewerXP** receives track, position, playlist-list and playback-state
notifications on the GTK thread and performs its transport buttons through the
same local actions as the main window.

**IR / Joystick** show the background-thread pattern: block or poll on a device
fd, then issue the same remote commands a dock button would.

### First-party self-socket audit

Startup command-line edits, CoverViewerXP queries and actions, and Song Change
transitions no longer wait on the player's own control socket. The remaining
in-process self-calls are the background-thread device and visualization
key handlers (`General/ir/ir.c`, `General/joystick/joy.c`,
`Visualization/opengl_spectrum/window.c`) plus the startup probe of other
sessions in `xmms/controlsocket.c`. Those paths rely on socket dispatch to
reach the GTK thread and are not polling loops; converting them belongs with a
future dispatch change.

---

## 6. How this fits the rest of the architecture

```mermaid
flowchart TB
    subgraph Docs["Architecture docs"]
        UI[ui-interaction]
        PL[processing-pipeline]
        PS[plugin-system]
        EX[this document]
    end

    UI --- EX
    PS --- EX
    EX -.->|does not alter PCM path| PL
```

| Question | Answer |
| --- | --- |
| Does a General plugin hear PCM? | No |
| Can wmxmms work without the main window visible? | Yes, if `xmms-classic` is running |
| Should a new tray/media-key integration be Input or General? | **General** (or an external `libxmms` client) |
| Should it call `playlist_play` directly? | Main-thread in-process plugins can use local actions and notifications; external clients and background-thread plugins keep **`xmms_remote_*`** so calls marshal to the GTK thread |

---

## 7. Adding a new external controller (checklist)

1. **Out-of-process:** link `libxmms`, use `xmms_remote_*`, handle
   `is_running` / session id.  
2. **In-process General plugin:** export `get_gplugin_info`, implement
   `init`/`cleanup`; on the GTK thread use local notifications and actions, or
   use `plugin->xmms_session` with `xmms_remote_*` from a background thread.
3. Do not start your own decode path; do not load Output plugins yourself.
4. Keep GTK work on the GTK thread; subscribe to notifications or use
   timeouts/idle for UI refresh.
5. Persist settings with `xmms_cfg_*` (`libxmms/configfile`) under a private
   section name.

---

## Related reading

- [UI interaction](ui-interaction.md) — idle loop + socket apply path  
- [Plugin system](plugin-system.md) — discovery and enable lists  
- [Processing pipeline](processing-pipeline.md) — audio path (orthogonal)  
- User manual plugin section in [docs/manual.md](../manual.md#36-plugins)  
