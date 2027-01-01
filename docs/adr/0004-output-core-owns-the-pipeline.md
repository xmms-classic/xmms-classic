# Output/core owns the pipeline

`Output/core` is the shared playback pipeline for the built-in output plugins.
Before this decision it owned the ring, timing and prebuffer state, but only
half the work: ALSA ran its own pthread with a copy of the loop, and Disk
Writer kept private effect, conversion and written-byte code. The two adapters
were not using the same contract, and the core's `process`/`play`/ring-span
operations described adapter policy rather than a device.

We moved the loop and the effect stage into the core. `OutputCoreOps` is now
device-only: `write_chunk`, `device_buffer_used`, `wait_writable`, `reopen`,
`after_drain`, `pause_begin`, `unpause`, `flush_begin` and `close_device`. The
core owns the ring positions, prebuffer, pause and flush state machines,
written/output accounting and the worker thread. `write_chunk(ctx, buf, len)`
returns the bytes the device accepted; the core advances the read index and
adds to `output_bytes`, so adapters no longer touch ring spans or counters.
The sentinel `OUTPUT_CORE_WRITE_BUSY` means the device took nothing but
is alive and merely full: the core leaves the bytes queued and retries
through `wait_writable` instead of publishing anything. Zero or any other
negative return means the device took nothing and did not report
backpressure: the core publishes failure, so a failed write stops the
pipeline instead of retrying forever. The busy value sits outside the
errno domain so no error return can land on it. The adapter owns the
device write and any device-side lock.

The effect and convert stage moved producer-side behind
`OutputCoreEffectOps`: `get_format` and `process`. The adapter implements them
on top of the xmms effect API, so `Output/core` no longer includes `plugin.h`
and `OutputCoreFormat` carries only an adapter-private `platform_tag`, rate,
channels, bytes per second, sample kind and endianness. The core compares the
format returned by `get_format` with the current effect format; on a change it
calls the device `reopen` before `process`, and a failed reopen stops the core
instead of writing mismatched samples. Tests inject a no-op effect adapter.

`output_core_pump_once()` is the single step shared by the worker loop and
unit tests. In order it clears prebuffer, applies a pending pause or unpause,
applies a pending flush, and writes one chunk when the ring is ready and the
device accepts `wait_writable`. The loop waits without a periodic timeout when
a step made no progress, so tests can drive the same code without a thread.
The core owns a non-blocking wake descriptor: producer writes that fill an
empty ring or release prebuffer, pause and unpause, flush, format change and
reopen, stop, drain and failure publish an explicit wake. The adapter may
include `output_core_wake_fd()` in its readiness wait; steady-state ALSA waits
for device readiness or that descriptor with `timeout_us < 0` rather than a
10 ms poll timeout. Busy writes keep the existing bounded retry interval and
500-attempt failure limit, and synchronous drain remains a bounded fallback.

Ring indices, written/output counters, time offsets, prebuffer state, the
pending flush request and the transfer-in-flight flag are protected by the
core state lock. The worker marks a transfer in flight before `write_chunk`
and clears it while updating `rd_index` and `output_bytes` under that lock
after the device accepts bytes; the producer publishes `wr_index` under the
same lock after copying into the ring. No device callback runs under the
state lock. Pause state uses a separate lock, and the adapter's device mutex
is always acquired before the core state lock when both are needed.

A drain that empties the ring while the device sits PREPARED with queued
audio below its start threshold starts that device. The start decision
samples the delay and retries a transient failure instead of stranding the
track unstarted, and a query that still cannot decide defers to the bounded
start path — two attempts, then the device is dropped and failure is
published — so a failed measurement cannot freeze a short track in
PREPARED. Only a successful zero delay keeps a genuinely empty device
unstarted; a negative measurement is unusable and follows the bounded
start path, so a drain that already finished stays genuine.

`output_core_playing()` is the completion signal: on an active, healthy
core it returns false only on a genuine full drain — a going core with no
pending pause or unpause, an empty ring, and a device that positively
reports zero buffered bytes. A paused core, a pending unpause, and a
device that reports no usable estimate (ALSA while paused, after a drop,
or when the delay call fails) all keep the pipeline playing, so queued or
lost audio can never read as completion. A stopped or failed core reports
false as well.

`output_core_output_time()` pairs the submitted byte count with the device
delay. Sinks without a device-delay callback take one snapshot of
`output_bytes` and the time offset under the state lock: the worker
publishes the counters together, so the snapshot is coherent even when a
transfer is in flight, and the query returns immediately instead of
spinning behind a blocked device write. Device-backed outputs read
`output_bytes` under the state lock, sample the device delay outside the
lock, then re-read `output_bytes` and the transfer-in-flight flag under
the state lock. A worker transfer between the byte snapshot and the delay
sample would pair stale submitted bytes with a delay that already includes
the transfer and move the reported time backward, so the core retries a
bounded number of times with a short sleep between attempts. A device
callback may report that it has no usable delay — ALSA returns a negative
estimate while paused, after a drop, or when the delay call fails — and
the core then keeps the last accepted position instead of pairing submitted
bytes with a delay that no longer describes the device, so a paused or
dropped device cannot report submitted-but-unplayed audio as played. A
successful but negative delay measurement is unusable the same way: the
adapter keeps it an unknown estimate before byte conversion, so it can
never land in the gone sentinel's byte domain and read as failure on a
healthy device. A callback may also report the device gone for good — a
disconnected, dropped or permanently failed sink answers the
`OUTPUT_CORE_DEVICE_GONE` sentinel; with nothing outstanding the core
publishes failure instead of waiting for a drain that cannot happen, and
with audio still queued or in flight the report stays an unknown estimate
until the failure is published. That publication does not wait for the
device to become writable on its own: the adapter reports ready for the
explicit dead states, and it remembers a terminal delay error (`-ENODEV`
or `-EBADFD`) so the wait reports ready and the worker retries the write.
A usable delay measurement clears the remembered error. After a zero-byte
`-EAGAIN`, ALSA reports failure if the current recheck detects a terminal
error or the PCM has left Running. Otherwise it reports busy. A transient
query error or negative delay leaves the queue depth unknown and preserves
the remembered error for the next wait.

The pump keeps the ring bytes queued. After 500 busy writes without
progress it publishes failure (`-2`). At the 10 ms busy-retry interval this
allows about five seconds of continuous false readiness. Synchronous
drain uses the same retry interval when its pump makes no progress; a
threaded drain waits on the core condition variable that is signalled when
the ring empties, the flush completes or the core stops or fails.
A successful write clears the count and the previous low. For each busy
write the pump considers the ALSA write recheck first, then its own device
query. The first usable queue depth sets the baseline. Each lower depth
resets the count before the pump counts the current attempt. An unknown
measurement leaves the low unchanged, even when it follows a new low in
the same attempt. Flush and pause transitions reset the count. The paused
pump skips polling and writing even if hardware still reports Running.

The same last accepted position answers a query whose retries are exhausted, so a
write blocked inside the device never spins the query. Every return path revalidates the core status: the entry check,
the snapshot, each attempt and the exhausted-retry fallback all answer
`-2` once failure is published, so a failure landing before or during the
query is never reported as a position. The core records the last accepted
position and resets it when a flush applies, so seeks still move the
position backward. While the ring or the device still holds audio, an
accepted position at or past the written time is pulled back to the
written time minus one. Acceptance is the only emptiness proof: a coherent
sample whose device delay is positively zero while the ring is empty
publishes the position unclamped, but a rejected sample — a worker
transfer that landed between the snapshot and the recheck, or an unknown
estimate — cannot establish device emptiness, so the exhausted-retry
fallback always holds the stored position below the written clock. Absent
a seek, flush or failure an accepted position never decreases except by
the written-clock clamp: while the ring or the device holds audio, every
answer at or past the written time, an accepted sample as well as the
stored fallback, is pulled back to the written time minus one, so
adding a short tail to a coherent position can lower the reported time
by that one millisecond. That decrease is inherent to the short-tail EOF
invariant: a retained tail must not read as EOF. The fallback reapplies
the clamp on every answer, so a position accepted exactly at the written
boundary stays one millisecond below the written clock during an
unknown-delay window until the next accepted sample restores it.

Pause behavior differs by device. With hardware pause support the device
retains its buffered audio and the reported position freezes for the
pause; on resume it continues from the frozen pre-pause value and a
paused core still reports playing, so a pause during the final drain
never advances the playlist. A pause that lands before the first sample
is accepted after a seek keeps the stored flush position below the
written clock, so a retained short tail cannot read as EOF while paused
either. The fallback pause for devices without hardware pause support
drops the device buffer and re-prepares it: the pre-pause device audio is
discarded without being played, the ring keeps its queued audio for
delivery after the resume, and the reported position jumps to the
submitted byte count before falling back when the device reports its
real delay again. That discard discontinuity is accepted and documented
here rather than hidden; audio already inside a drop-capable device is
lost across a fallback pause.

A deferred flush posts its request under the state lock and waits until the
worker applies it. `output_core_fail()` publishes failure with one atomic
status transition from going to failed, so an observer reads either a going
core or a failed, stopped one; a query can never see stopped without the
failure or report healthy playback once the failure has landed, and the
time query revalidates the status on entry, before each accepted sample and
in the exhausted-retry fallback, so a failure that lands before or during
the query is reported instead of a position or a stopped-core zero computed
from a device that just went away. `output_core_stop()` moves a going core
to stopped with a single atomic compare-and-exchange, so a failure published
while stop decides survives: stop preserves an intervening failed status
instead of overwriting it with stopped. The pending flush is then
cleared under the state lock, so a worker that fails during `after_drain`
completes both the core wait and the ALSA wrapper's flush wait instead of
leaving a pending flush that no worker will apply. Failure state remains set
through stop, and output-time callers continue to see `-2`.

Adapters read the status before the time query, and the order differs:
ALSA checks going first and failed second, so a stopped observation is
always followed by a failure check, while Disk Writer checks failed first
and lets the time query answer a stopped core with 0. Both orders keep
`-2` visible once failure is published, because the time query itself
revalidates the status on entry and before every accepted or stored
position.

The ffaudio EOF decision treats completion as an output claim, not a
clock coincidence. `buffer_playing()` now reports false only for a
genuine full drain — an empty ring and a device that positively consumed
its audio, never while paused, dropped, suspended, pending-failure or
otherwise unmeasurable — and true completion is that false claim. While
the output still claims playback, the clocks finish the track only when
the reported position reaches or passes the written clock, which the
accept rule makes mean a validated coherent sample found the device
positively empty with an empty ring; the exhausted-retry fallback never
converges, it holds the stored position below the written clock. A
position held or frozen behind the written clock by a pending start, a
dropped device or an unplayed tail cannot converge into EOF, and
get_time() keeps returning that position until the device drains the
tail or the failure is published as `-2`. A position at or beyond the
written clock with a still-playing claim remains the stuck-output
recovery: an output that lies about draining cannot block track
completion.

## Contracts

- `output_core_start()` returns success. For non-realtime adapters it starts
  the worker thread; realtime adapters write inline and never get a thread.
  Tests pass `start_thread = FALSE` and call `output_core_pump_once()`.
- `output_core_stop()` moves a going core to stopped with a
  compare-and-exchange that preserves a failure published by the worker in
  the same window, joins the worker, then calls `close_device`. It does not
  play the ring out.
- Sinks that must not lose buffered data call `output_core_drain()` before
  stop. It returns `TRUE` when the ring empties and `FALSE` when a failed
  write leaves audio undrained; Disk Writer drains so the final chunks reach
  the file and warns when the drain fails.
- `output_core_playing()` is the completion signal: on an active, healthy
  core, false only on an unpaused core with an empty ring and a device
  that positively reports nothing buffered. Stopped and failed cores
  report false as well. Adapters expose the same honesty through
  `buffer_playing()`, the time clocks converge only on a validated
  accepted sample with a positively empty device and an empty ring, while
  a rejected sample or an exhausted query keeps the position below the
  written clock — so a paused, dropped or unmeasurable device never looks
  like completion, a device gone for good publishes failure even with an
  empty ring, and failure keeps `-2` precedence on every query path.
- A deferred `output_core_flush()` waits for the worker to apply it. Applying
  a flush drops the device buffer and resets the ring; it does not play the
  old audio out. Non-deferred flush applies immediately.
- The worker waits for ring work, device readiness or an explicit core wake;
  it has no periodic steady-state timeout. `output_core_wake_fd()` is the
  optional readiness descriptor for adapters. ALSA reuses its poll storage
  across waits and includes that descriptor, releasing the device mutex while
  polled. Close and reopen wake an active poll and wait for it to finish
  before closing the PCM, so device-delay queries never block behind a poll.

## Considered options

- **Keep a loop in each adapter** — rejected. ALSA and Disk Writer would keep
  drifting, and the core would remain a library of counters rather than a
  playback module.
- **Keep the effect stage consumer-side** — rejected. It forces the effect
  plugin, conversion buffers and device lock into the worker, and it keeps the
  `process`/`write` split that let adapters re-implement the same choreography.
- **Make the core include `plugin.h` and call the effect plugin directly** —
  rejected. The core would depend on the plugin ABI and could no longer be
  unit tested without the xmms-classic executable. The injected ops keep the seam.
- **Lock the whole ring across device writes** — rejected as unnecessary. The
  single-producer/single-consumer index scheme stays, protected only around
  index and counter publication; adapters serialise the device with their own
  lock and callbacks run outside the core lock.

## Consequences

- ALSA no longer has a loop, `alsa_do_write`, `output_core_ring_span`, or a
  poll-state helper. Its worker calls are serialised by one device mutex; the
  producer-side effect stage may reopen the device under that mutex. The poll
  descriptor array and revents storage are reused across waits, and wake
  readiness wins over device readiness so pause, flush, stop, reopen and
  failure are processed before another device write.
- Disk Writer uses the shared ring, worker, written/output time and conversion
  helper. It converts to the WAV target format through `output_core_convert`
  and drains before finalising the header.
- The ring indices remain single-producer/single-consumer positions, now
  published and sampled under the core state lock along with the accounting
  counters. The lock is held only for short state snapshots and updates, never
  across device callbacks or the realtime write itself.
