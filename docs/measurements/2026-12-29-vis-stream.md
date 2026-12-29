# Visualization frame stream verification

Ticket: xmms-classic-krf.11.4 (Stream frames independently).

## Change

The v2 control protocol now advertises `XMMS_CTRL_V2_CAP_VIS_STREAM` and
accepts `CMD_VIS_STREAM` on a dedicated connection. The core replies with
the first frame and pushes later `CMD_VIS_STREAM_FRAME` events from the
control reactor's frame deadlines. Each stream keeps at most one in-flight
frame plus one newest replacement, writes outside the command outbox, and
drops stale serials or regressed timestamps. Title bytes are sent only when
their revision changes. The client reconnects to the same core generation or
advances its generation and resets freshness and title state when another
core takes the session. Legacy `CMD_VIS_FRAME` polling and v2 cores without
the capability bit remain the fallback. ADR 0006 records the exception while
keeping the process, display, configuration and ADR 0007 lifecycle contracts.

## Local checks

Tested revision: `62bdc8df5948051b14c4f4b73f19b067a1eecc53` on branch
`feat/krf-vis-stream`, based on integration tip
`258fcb6359ec1eb9decf806dda5fc38bef7c2dd6`. Host: Ubuntu 24.04, GCC,
Meson 1.10.1, GTK 4, isolated test-runner profiles, displays and sockets.

| Check | Command | Result |
| --- | --- | --- |
| Required visualization, control and renderer tests | `just test test-visclient test-ctrlserver-vis test-vis-christmas-tree` | Passed; `Ok: 3, Fail: 0, Skipped: 0` |
| Focused visualization, control, inventory and architecture tests | `just test test-visclient test-ctrlserver-vis test-vis-christmas-tree test-vis-launch test-vis-opengl test-vis-christmas-tree-fallback test-vis-christmas-tree-isolation test-vis-frame test-vis-redraw test-ctrlserver test-ctrlsocket test-controlsocket-eq test-ctrlsocket-address test-architecture-guard test-inventory` | Passed; `Ok: 15, Fail: 0, Skipped: 0` |
| C lint and changed-code quality | `just lint` | Passed; Cppcheck 2.21.0 baseline passed; Meson and Justfile formatting checks passed |
| Architecture guard | `python3 tools/check-architecture.py --quiet` | Passed |
| Working-tree file length and comment ratio for changed C/H files | `python3 tools/check-file-length.py $(git status --porcelain | awk '{print $2}' | grep -E '\.(c|h)$')`; `python3 tools/check-comment-ratio.py $(git status --porcelain | awk '{print $2}' | grep -E '\.(c|h)$')` | Passed; all within limits and under 5% comments |
| Change scope | `just checks-for-diff 258fcb6` | Reported player scope and the focused control/visualization tests plus lint and guards |
| Encoding guard | `sh tools/ci-steps.sh encoding-guard` | Passed |
| Focused rerun after merging integration tip `d9860bc` (merge `0d9adf8`) | Same 15-test focused command; `python3 tools/check-architecture.py --quiet`; `sh tools/ci-steps.sh encoding-guard` | Passed; `Ok: 15, Fail: 0, Skipped: 0` |

Skipped local tools reported by `just lint`: `clang-format`, `clang-tidy`,
`shellcheck`, `shfmt` and `actionlint` are not installed on the host. Pinned
CI has not run for this branch.

## Coverage added

- `test-visclient`: stream delivery with declared wants and title revision,
  revisioned title changes, legacy client polling against a stream-enabled
  core, legacy v1 fallback, v2 core without the capability bit, stale serial
  and timestamp rejection, same-core reconnect, and replacement-core
  generation reset.
- `test-ctrlserver-vis`: explicit little-endian request and frame wire
  layout, capability negotiation, title-only-on-revision frames, server stale
  sample rejection, stalled renderer bounded pending bytes and skipped
  sampling while the replacement slot is full, independent control outbox
  progress, repeated frame replacement and unsubscribe.
- `test-ctrlsocket`: the production control reactor and socket dispatch accept
  a stream connection, keep serving a normal control connection while the
  stream peer is backpressured, and drop a stream connection that sends a
  non-stream v2 command.
- `test-vis-christmas-tree`: Santa DJ host now uses the stream path with
  hold, idle frames, suspend/remap and reconnect checks; the fallback test
  keeps exercising legacy polling.
- `test-vis-launch`, `test-vis-opengl`, `test-vis-frame`, `test-vis-redraw`,
  `test-ctrlserver`, `test-ctrlsocket` and `test-controlsocket-eq` rerun to
  cover legacy fallback, frame math and control-socket compatibility.

## Risks

- The stream and command transports share the reactor thread, so a very slow
  provider can still delay polling; frame writes are non-blocking and bounded.
- Stream connections are stream-only. A non-stream v2 request on a subscribed
  connection drops that connection rather than risking interleaved bytes.
- A stalled stream connection retains one in-flight frame plus one newest
  replacement and skips sampling while the replacement slot is full. It does
  not grow, but the client must reconnect to resume.
