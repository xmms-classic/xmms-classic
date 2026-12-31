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
Zero or a negative return means the device took nothing: the core publishes
failure, so a failed write stops the pipeline instead of retrying forever.
The adapter owns the device write and any device-side lock.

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
device accepts `wait_writable`. The loop sleeps only when a step made no
progress, so tests can drive the same code without a thread.

Ring indices, written/output counters, time offsets, prebuffer state, the
pending flush request and the transfer-in-flight flag are protected by the
core state lock. The worker marks a transfer in flight before `write_chunk`
and clears it while updating `rd_index` and `output_bytes` under that lock
after the device accepts bytes; the producer publishes `wr_index` under the
same lock after copying into the ring. No device callback runs under the
state lock. Pause state uses a separate lock, and the adapter's device mutex
is always acquired before the core state lock when both are needed.

`output_core_playing()` reads ring occupancy under the state lock, releases
it, then asks the device for its buffered byte estimate. A non-empty ring
already reports playing; when the ring snapshot is empty, the worker has
finished its device write before publishing the read index, so the later
device sample still sees the transferred audio.

`output_core_output_time()` reads `output_bytes`, `output_time_offset` and
the output bytes-per-second under the state lock, samples the device delay
outside the lock, then re-reads `output_bytes` and the transfer-in-flight
flag under the state lock. A worker transfer between the byte snapshot and
the delay sample would pair stale submitted bytes with a delay that already
includes the transfer and move the reported time backward, so the core
retries until no transfer straddled the delay sample. A reported time
therefore always pairs the delay with the byte count the device had already
been handed, and absent a seek, flush or failure the reported position never
decreases. The byte difference clamps at zero only when the sampled delay
exceeds the submitted bytes.

A deferred flush posts its request under the state lock and waits until the
worker applies it. `output_core_fail()` publishes failure with one atomic
status transition from going to failed, so an observer reads either a going
core or a failed, stopped one; a query can never see stopped without the
failure or report healthy playback once the failure has landed. Adapters
that report failure as a distinct result read the status going-first and
failed-second, so an observation of a stopped core is always followed by a
failure check that sees the published failure. The pending flush is then
cleared under the state lock, so a worker that fails during `after_drain`
completes both the core wait and the ALSA wrapper's flush wait instead of
leaving a pending flush that no worker will apply. Failure state remains set
through stop, and output-time callers continue to see `-2`.

## Contracts

- `output_core_start()` returns success. For non-realtime adapters it starts
  the worker thread; realtime adapters write inline and never get a thread.
  Tests pass `start_thread = FALSE` and call `output_core_pump_once()`.
- `output_core_stop()` marks a going core stopped, joins the worker, then
  calls `close_device`. It does not play the ring out.
- Sinks that must not lose buffered data call `output_core_drain()` before
  stop. It returns `TRUE` when the ring empties and `FALSE` when a failed
  write leaves audio undrained; Disk Writer drains so the final chunks reach
  the file and warns when the drain fails.
- A deferred `output_core_flush()` waits for the worker to apply it. Applying
  a flush drops the device buffer and resets the ring; it does not play the
  old audio out. Non-deferred flush applies immediately.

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
  producer-side effect stage may reopen the device under that mutex.
- Disk Writer uses the shared ring, worker, written/output time and conversion
  helper. It converts to the WAV target format through `output_core_convert`
  and drains before finalising the header.
- The ring indices remain single-producer/single-consumer positions, now
  published and sampled under the core state lock along with the accounting
  counters. The lock is held only for short state snapshots and updates, never
  across device callbacks or the realtime write itself.
