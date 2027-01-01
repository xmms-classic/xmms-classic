---
status: accepted
---

# Asynchronous playback coordination

XMMS Classic will give the player core a playback coordinator that decides
when a track ends and when to advance. The playlist chooses the successor.
The coordinator will keep the output open across compatible tracks so
the first frame of one track can follow the last frame of the previous
track without a gap.

## Why the player needs a separate completion decision

XMMS 1.2.11 used the input plugin's `get_time()` callback to report both
position and completion. XMMS Classic still polls that callback from the
GTK main loop. The shared [output core](0004-output-core-owns-the-pipeline.md)
tracks buffered audio, but an empty software buffer can leave audio in
the device. Conversely, the buffer can still be full when a track ends
if it already holds the next track.

Implementation will begin only after the [decoder migration](0012-unified-ffaudio-input.md)
is complete and merged. First reconcile this design with the final
decoder, output and radio behavior described in the
[migration guide](../ffaudio-migration.md). The migration's release checks
and performance budgets remain separate.

## User experience and scope

Keep the existing skins, shortcuts, transport controls, playlist,
visualization and equalizer behavior. Use the existing status areas,
preferences and diagnostics to show playback information. Preserve the
listener's ReplayGain, EQ, volume, balance, output and network settings
on upgrade.

Gapless playback will be automatic on compatible paths, with a preference
to disable it. Users can choose the output rate and enable dither.
Automatic limiting, network prefetch and diagnostic tracing will be
off by default. The player will manage worker counts, queue capacities,
recovery limits and synchronization thresholds internally.

Apply changes during playback when safe. Defer settings that require
a different device or incompatible format until the next suitable
transition. Controls continue to act on the active output while a new
selection is pending.

This work excludes crossfading, automatic track mixing, surround
playback, multiple playback zones, unlimited live radio time-shifting
and plugin sandboxing. It also excludes additional audio backends,
streaming protocols, a replacement UI, cloud services and telemetry.

## What the migration tests protect

Before implementation, record the final integrated decoder revision,
test inventory, supported formats, known limits and approved performance
budgets. Run the same fixtures against that baseline and the new
path. Document the reason for each intentional difference.

- **Selection and metadata.** Keep the first enabled input that claims
  a source. If it fails to open, do not silently try another decoder.
  Preserve format restrictions and keep selection, metadata lookup and
  File Info free of network access. A playlist of rejected entries must
  terminate without retrying forever or displaying stale metadata.
- **Audio fidelity.** Keep the exact PCM, high-depth rounding, priming
  and padding tests. Apply codec gain and ReplayGain once each. Preserve
  the default of ReplayGain off, track and album modes, peak protection
  and existing preferences. Volume and balance stay with the output.
  Legacy visualization receives timestamped blocks of at most 512
  complete frames while a visualizer or frame client consumes them;
  capture and ring insertion are skipped when no consumer exists.
- **Output progress.** Keep the [output core's](0004-output-core-owns-the-pipeline.md)
  short-track, backpressure and failure tests. The current worker waits for
  device readiness or an explicit core wake instead of a steady-state 10 ms
  timeout; the asynchronous path retains that event-driven wake contract.
  Unknown device delay cannot prove drain. A retained tail, even shorter than a millisecond,
  must keep the track active during pause and allow seeking. A published
  failure must remain visible through stop. Keep the legacy recovery
  test for a stuck playing flag when reliable positive clocks establish
  completion.
- **Transitions.** `tests/test-ffaudio-playlist.c` counts output opens
  as well as comparing concatenated samples. Keep the separate opens
  for legacy playback. For compatible modern tracks, require a single
  open and verify the samples, boundary timing and notification order.
- **Cancellation.** Adopt the migration's provisional stop targets as
  regression requirements for modern and bundled playback paths: 250 ms locally
  and one second for network playback. Measure through worker cleanup,
  including during opening, pause, drain and stalled connections. A
  third-party legacy callback can outlive the deadline. In that case
  record the overrun and contain the callback as described under
  [blocked plugins](#blocked-plugins-and-shutdown). Keep the
  [radio transport](0015-ffaudio-network-transport.md) tests on loopback
  servers, including stalled DNS, TLS verification and truncated replies.

## Component boundaries

XMMS Classic will keep C, GLib and Meson. The coordinator will live
under `xmms/playback/` behind the existing player input interface.
It must work without GTK widgets, FFmpeg or ALSA so tests can drive
playback without a display, decoder library or sound device.

The player will build shared audio processing as a private static
library independent of those dependencies. Each pipeline owns its
processing state. This lets the player prepare a successor without
changing the current track's gain or filter history.

`Output/core` will retain the ring buffer, worker synchronization,
timing, device communication and recovery. Moving effects to shared
processing on the modern path changes the ownership established by
[ADR 0004](0004-output-core-owns-the-pipeline.md). Revise that decision
when the move lands. During migration each path must run effects once,
including when a modern decoder feeds a legacy output.

## Who controls playback

The coordinator will process commands and events in order. It will handle
cancellation, errors and the timing of playlist advancement. The UI will
submit play, pause, seek, stop and device change requests asynchronously.
Workers will carry out blocking operations. Audio will flow directly from the
decoder through processing to the output, outside the command queue.

The coordinator will maintain one playback state:

| State | Meaning |
| --- | --- |
| `STOPPED` | No playback is active. |
| `OPENING` | The player is opening the source or output. |
| `BUFFERING` | Playback needs more audio to start or resume. |
| `PLAYING` | The output is presenting the track. |
| `DRAINING` | The decoder has finished and valid audio remains to be presented. |
| `STOPPING` | Workers are releasing playback resources. |
| `FAILED` | An error prevents playback from continuing. |

Pause is independent of this state. For example, a listener can pause
during `DRAINING` and resume the remaining audio.

Each start gets a new playback identity, even on repeat. Seeking keeps
the identity and changes the playback revision. The coordinator will
check both values on every asynchronous playback result. A late end
event from before a seek must never advance the playlist.

| Event | Coordinator response |
| --- | --- |
| Natural completion | Apply the playlist's advancement policy once. |
| User stop | Stop and retain the selection. |
| User skip | Start the requested track. |
| Superseded playback or revision | Discard obsolete results. |
| Unsupported or corrupt source | Report the source error and advance. |
| Network interruption | Apply the network recovery policy. |
| Output failure | Stop and offer a retry. |

## Failures and recovery

Each playback will have one outcome. A confirmed output failure takes
precedence over natural completion, even if the decoder has reached EOF.
Cancellation suppresses obsolete results. A cleanup error can accompany
the original failure but must preserve its cause.

Decoders, processing stages, transports and outputs will report the
category, reason, component, operation, playback identity and revision.
The error will describe whether recovery is possible, which actions to
offer and how to explain the problem in the listener's language. Keep
technical details and underlying error codes available without exposing
library types in the public interface.

If required media data is corrupt, play any remaining frames known to
be valid before applying the source error policy. Discard unsafe audio
immediately. Harmless trailing bytes must still play through to normal
completion.

During automatic recovery, remember failed playlist entry identities
across repeat and shuffle. Once an entry exhausts its recovery attempts,
skip it for the rest of that sequence. Stop and summarize the failures
when no candidates remain. Reset the sequence on meaningful confirmed
presentation progress, natural completion or explicit user intervention.
Opening a source or decoding a few frames cannot establish progress.
Use fixtures for short valid tracks and repeated early corruption to
choose the progress threshold.

### What the listener can do

Show errors without blocking playback controls. Combine repeated
failures into one summary. Offer actions appropriate to the cause:

| Problem | Actions |
| --- | --- |
| Unsupported or corrupt source | Skip, Details |
| Network interruption | Retry, Skip |
| Missing file | Skip, Remove from playlist |
| Output unavailable | Retry, Output Preferences |
| Unresponsive plugin | Disable Plugin, Details |

The existing output Retry action starts the current playlist entry.
The new action will retain the failed entry and start it with a
new playback identity, revision and resources. Offer to resume from
the last confirmed presentation position when possible. Live radio
rejoins the current broadcast. Automatic recovery keeps the original
playback identity.

## Ordering commands and reporting state

The coordinator will assign a sequence number to each accepted playback
command. Commands from GTK, remote clients and automatic transitions
will share one order. Acceptance means the coordinator has taken
responsibility for a request. The operation can complete, fail or be
superseded later.

When a listener drags the seekbar, only the latest pending seek for
that playback needs to run. The same rule applies to pending volume,
balance and equalizer settings. An intervening track change can give a
seek a different meaning, so the coordinator must keep those requests
separate. It must preserve each Next and Previous action.

Stop and replacement playback requests will immediately cancel obsolete
work and invalidate its results. The coordinator will continue accepting
commands during cleanup and can start replacement playback as soon as
the resources it needs are available.

### Seeking

The UI can display a seek target immediately while retaining the last
confirmed position. The coordinator will invalidate the old revision,
have the decoder reposition and discard buffered audio from the old
revision. It will acknowledge success when the new position is
established, or report failure. A delayed acknowledgement for an earlier
seek must never move the display back.

If the decoder can continue from its previous state after a failed
seek, restore the confirmed position on screen and continue playing.
Otherwise make a bounded attempt to reopen and restore that position.
Report failure if restoration fails. Never silently restart at zero.

### Snapshots and notifications

The coordinator will publish immutable playback snapshots for the UI,
remote clients and other readers. Each snapshot will include identity,
revision, lifecycle state, pause state, position, duration, metadata,
capabilities and relevant errors. Reading it must never call a plugin
or start playback work.

The player will deliver internal start, track boundary, completion, stop and
failure notifications in order, once per occurrence. It must preserve
the existing Song Change behavior without running an external command
twice for one transition. Readers can take the latest applicable
position and buffering percentage. Visualization can discard obsolete
frames.

Keep the [control protocol](../architecture/external-control.md) v1 and
v2 wire formats, command order, state representations, acknowledgements
and synchronization barriers intact. New information for remote clients
would require a negotiated extension.

The v2 playback and position revisions order published updates.
The coordinator's playback revision identifies work invalidated by a
seek. The existing v2 snapshot has a fixed layout and clients can receive
coalesced state updates. Version 1 acknowledges transport commands at
enqueue and playlist edits at completion. Version 2 replies after the
owner executes dependent commands. `CMD_SYNC` lets a client reconcile a
previous action before it risks repeating it. Before the barrier replies,
earlier commands must have applied their authoritative state changes
and made them visible to subsequent queries. Network buffering and
physical device drain can continue after the reply.

Command and event queues will have capacity limits. The player will
reserve space for cancellation and lifecycle events, combine replaceable
updates and slow producers when necessary. It must never silently drop
an accepted critical command.

## How the player locates a track boundary

Modern decoders will supply audio, its format and an explicit end of
stream (EOF) event. The coordinator will manage the output lifetime
through the output core. Modern position queries will report position
only. The coordinator will use decoder EOF and output progress together
to decide when the output has finished a track.

An audio frame contains one sample per channel. The pipeline will count
decoded, processed, submitted and presented frames separately, using
64-bit counters and the sample rate at each stage. Effects can change
the frame count and resampling changes the rate. The player will convert
positions to milliseconds for display and legacy interfaces. At 48 kHz,
the last 24 frames still need half a millisecond of playback even when
both displayed times agree.

For example, the output may hold the end of A and the beginning of B.
The player will keep showing A until the best available presentation
position reaches the boundary. It will then switch the displayed
metadata and position to B and publish the corresponding Song Change
notifications. The device may only be able to estimate presentation
even when the player knows the exact frame where B starts.

## Choosing and preparing the next track

The playlist will expose operations to preview and validate the choice,
reserve a queued successor and apply advancement at the presentation
boundary. It owns stable entry identities, queue order, repeat,
shuffle, No Playlist Advance and deferred imports. The coordinator
decides when to request advancement. Preview must leave the queue,
current entry and shuffle order untouched. At the end of a shuffle cycle,
prepare the next order privately. Adopt it only when the transition is
validated and committed. Discard it if a playlist change invalidates it.

Initially, the coordinator will prepare at most one possible successor
and only if it is an eligible local source. Opening a URL speculatively
could contact a server for a track the listener never plays. An
independent decoder will open the local source and decode a bounded
amount of audio privately. Preparation must leave the active output,
processing settings, playlist and notifications unchanged.

The coordinator will check the choice again when a relevant playlist
entry, queue, playback setting or plugin selection changes, and once
more just before commitment. If the listener queues C ahead of B while
B is still in preparation, the coordinator will cancel that work and
prepare C.

The **commitment point** is the first moment when withdrawing B's
audio would also disrupt A. After that point, an ordinary queue edit
affects what follows B. Explicit Stop, Next and Seek commands can still
interrupt playback. The pipeline should keep the time between commitment
and presentation short.

If B came from the queue, reserve its queue entry at commitment. Consume
it exactly once when B starts presentation. Stop or Seek before that
boundary releases the reservation and leaves B queued unless the listener
removed it. Cancelling a reservation must never undo a queue edit.

Deleting B from the playlist is an explicit interruption, distinct from
removing its queue entry. Invalidate B, flush affected output and recover
the remaining audio of A where possible. Recompute advancement from
the edited playlist. A brief gap is preferable to continuing a deleted
track.

If A is still audible when the listener presses Next, start the committed
B immediately. Counting B as already current would skip it. A second
Next advances again, even if the display has yet to catch up.

A preparation failure must leave A playing. If the failure was temporary,
try opening the successor normally at the transition. Report a corrupt
or unsupported source and advance only if that entry is still the chosen
successor. Discard errors from abandoned preparations.

## When to keep the output open

Gapless playback will be automatic when the selected device, negotiated
output format, processing settings and plugin capabilities allow it. For
example, FLAC and MP3 tracks can share a continuous 44.1 kHz stereo
output. The decoder will remove known encoder delay and padding and
report limits on trimming accuracy. It must preserve recorded silence.

The pipeline will retain compatible effect, equalizer and resampler
history across the boundary. An optional effect interface will describe
latency, changes in frame count, audio remaining after input ends,
reset and flush behavior, and support for continuous processing.
The player will prepare B's ReplayGain and automatic equalizer settings
privately and apply them from B's first frame. It will preserve album
gain where applicable and update the displayed settings when B reaches
the listener.

If the user selects another output before commitment, the current track
will finish on the active output and the next track will use the new
selection. When the pipeline cannot guarantee continuity, it will drain
the current track and reopen as needed. This includes legacy plugins with
unknown timing or processing behavior. Diagnostics will explain why a
transition required reopening. Disk Writer will finalize each file
separately. Analog CD audio will retain drive-specific playback.

Pause Between Songs takes precedence over continuous playback. The
coordinator will run the configured delay after track completion and
allow commands to interrupt it. No Playlist Advance will still stop on
the current entry, or replay it when repeat is enabled.

## Audio processing and precision

Modern decoders will supply trimmed samples and metadata. The player
will share one processing pipeline across those decoders. It will use
32-bit floating-point PCM for normal processing, with higher precision
for intermediate calculations where needed. This preserves the sample
values of integer audio up to 24 bits and allows temporary peaks above
full scale. For example, an effect can bring a peak boosted by the
equalizer back into range if the equalizer leaves it intact.

The player will apply ReplayGain first and take visualization samples
before the equalizer. Equalization and effects will precede channel
conversion and resampling. The output will prefer the hardware mixer
when configured and available. Software volume and balance must retain
independent channel control and affect queued audio promptly. Apply
software gain late in delivery, before final quantization where possible.
The final conversion will protect against clipping when the destination
has a limited range.

When reducing precision for integer output, the player will support
optional triangular probability density function (TPDF) dither. This
adds a small amount of noise to reduce quantization distortion. Dither
defaults to off. The player will omit it when it can preserve the
original precision.

### Output negotiation and resampling

Modern outputs will advertise supported formats and report the format
they actually negotiate. A format describes the sample representation,
bit depth, rate, channel count and layout, interleaved or planar storage,
and byte order where applicable. Buffers and frame accounting will
support validated channel layouts beyond mono and stereo. Surround
playback can follow separately. Legacy plugins will keep `AFormat`.

The first modern ALSA implementation will negotiate native 24-bit and
32-bit integer PCM and floating-point PCM where the device accepts them.
Retain 8-bit and 16-bit fallbacks and verify the format the device
actually opens.

The player will prefer the source's native rate when the selected output
supports it. Users can select a fixed output rate. For example, a fixed
48 kHz output can play a resampled 44.1 kHz track followed by a native
48 kHz track without reopening the device if the pipeline can preserve
continuity. Otherwise the player will drain and reconfigure the output.

Rounding the number of output frames independently for every input
block can accumulate timing errors. The resampler will carry fractional
positions and filter history across compatible blocks and tracks, report
its delay and support explicit drain and reset. Splitting the same audio
into different block sizes must preserve the result.

Evaluate libsoxr, libsamplerate and an isolated implementation using
FFmpeg's libswresample on the same inputs. Compare audio quality,
latency, CPU use, streaming behavior, licensing, packaging and support
for minimal builds. Record a significant new dependency in a separate
architecture decision before adopting it.

### Bit-perfect playback

With unity gain, processing disabled and a compatible output, the
player will automatically preserve the decoded PCM exactly. This path
will bypass resampling, dithering and unnecessary conversions. A
32-bit integer sample can lose low bits in a 32-bit float, so the
pipeline must be able to pass that sample through unchanged.

The player will report whether it preserved the samples up to its
output boundary. A system mixer or device may still process them.

## Network playback

The player will keep `ffaudio`'s cancellable HTTP and HTTPS transport,
including certificate and hostname checks, proxy support and a limit
of five redirects. The transport will report its results through the
decoder interface. The coordinator will distinguish local files, finite
network media, live streams and sources whose behavior is still unknown.
An HTTP URL or a missing duration alone cannot identify a live broadcast.
The player will offer seeking only when the source supports it.

### Buffering and live radio

The transport will keep the user's encoded data buffer and startup
prebuffer settings. The defaults are 128 KiB and 25% respectively.
The pipeline will track decoded audio separately in frames and playback
time. If the network falls behind, the player will present the remaining
audio and enter `BUFFERING` when it needs to suspend presentation.
A higher threshold for resuming will prevent rapid stops and starts.
Both thresholds must fit the buffer and be measurable.

Pausing a live stream will retain buffered audio within the memory
limit and suspend consumption where possible. If the connection expires,
the player will attempt to reconnect on resume and disclose any gap.
This gives the listener a bounded pause without promising live recording
for an arbitrary duration.

ICY station and song titles belong to the current playback. The player
will honor the title streaming preference and align updates with the
corresponding audio when timing permits. A title change keeps the
decoder, playback identity and playlist position intact.

### Interruption and recovery

Keep the 15-second default startup deadline. The transport can retry
a transient failure once before receiving response headers, within
that deadline. Keep the limit of two reconnects per ICY stream. The
coordinator must see each attempt so a second layer of retries cannot
multiply these limits. Retry delays must be cancellable. Never retry
explicit cancellation, certificate verification failure or authentication
failure automatically.

The migration transport supports range requests for seeking but does
not reconnect after a failed read of a finite non-ICY recording. The
new extension will allow bounded recovery only when the player
can verify that the recording is unchanged and identify the exact
point to resume. Otherwise it must report the interruption. Replaying
or skipping audio silently would violate the playback contract.

When recovery fails, the coordinator will report a network failure.
For a standalone stream, retain the selection and offer Retry or Skip.
For a mixed playlist, follow the configured advancement policy and
bound repeated failures. Only a clean end can trigger natural completion.

## Thread ownership and synchronization

The coordinator decides when to advance. GTK's main thread applies
playlist changes and owns the UI and plugin management. Workers divide
the remaining responsibilities as follows:

| Worker | Responsibility |
| --- | --- |
| Decoder | Open sources, decode and seek. |
| Audio processing | Run effects, convert samples and resample. |
| Output | Communicate with the device and report progress. |
| Background | Probe sources, read metadata and prepare the next track. |

Compatible tasks can share a worker. Only the GTK main thread may
update widgets. The player will pass messages between owners and
document the ownership and acquisition order of any shared locks.
It must release shared playback locks before blocking on device or
network operations, and release coordinator and playlist locks before
calling plugins. A thread must never wait for a worker to exit while
holding a lock that worker may need.

### How workers handle delays

The pipeline will use bounded buffers with explicit ownership, allocated
in advance and reused where practical. A producer that fills a buffer
will wait for space. Workers will use condition variables and interruptible
device waits where possible. New audio, space, pause, resume, seek and
stop will wake the relevant workers.

Modern output operations will report status separately from the number
of frames accepted. After a partial write the producer retains the
unaccepted frames. `ACCEPTED` reports progress, `WOULD_BLOCK` means
space is temporarily unavailable and `RECOVERING` means the device is
undergoing recovery. `INTERRUPTED` identifies cancellation or replacement.
`DEVICE_LOST` identifies an unavailable device and `FAILED` reports an
unrecoverable error.

Operations that depend on external progress will have bounded recovery
attempts and a failure outcome. A device that stops consuming frames
while reporting itself ready must eventually trigger an error. Workers
will account for deliberate pauses and buffering when detecting stalls.
For ALSA, retain the migration's bound of about five seconds for
continuous false readiness: the device reports it can accept audio
but neither writes nor queue depth show progress. A new low in queue
depth during a write recheck counts as progress even if the next
measurement is inconclusive. A Stop request has its own shorter deadline.

Modern outputs that support lossless pause must resume at the first
unplayed frame. Outputs that cannot preserve those frames must expose
and document that limitation. For example, the existing ALSA fallback
can discard frames in the device while retaining the software queue.

## Plugin compatibility

XMMS Classic will keep the installed `InputPlugin`, `OutputPlugin` and
`EffectPlugin` layouts unchanged. Each plugin family can offer an
independently versioned extension alongside its existing descriptor.
The public interfaces will use plain C and XMMS types. FFmpeg and ALSA
types will stay private to their respective implementations. Minimal
builds must work without FFmpeg, and neither the player executable nor
`libxmms` will link directly to it.

Install standalone extension headers with the existing plugin SDK.
Expose only audio formats, decoder, output and effect operations,
capabilities, cancellation and errors. Keep coordinator state, queues,
locks and scheduling private. Test compilation against the installed
headers and verify the new exports in the linker maps, binary
compatibility tests and packaged plugins.

### Discovery and capabilities

The [equalizer extension](0019-equalizer-gain-in-decibels.md) checks
the descriptor's exact size. Each new interface will define which sizes
and versions are compatible so it can grow without breaking older hosts.
The host will verify the descriptor's identity, version, size, required
callbacks and advertised capabilities before use. A missing or invalid
extension permits fallback to the legacy interface where available.
Binary compatibility tests will check every new optional export.

Plugins will declare capabilities such as concurrent decoding, seek
precision, gapless trimming, lossless pause and continuous processing.
An open source or device can narrow those capabilities. For example,
the same decoder might seek accurately in a local file but have no way
to seek in a live stream. The player will advertise only what the
complete active pipeline supports.

Modern and legacy inputs and outputs must work in all four pairings.
Before playback, assign each enabled stage to exactly one component.
This covers ReplayGain, equalization, effects, resampling, volume and
format conversion. For example, a modern decoder feeding a legacy output
that runs effects must bypass the shared effect stage.

Adapters will translate legacy operations and infer completion from
legacy clocks where necessary. A legacy `write_audio()` callback returns
no frame count, so its return alone cannot establish how many frames
the device accepted.

### Decoder instances and results

The player will schedule open, read, seek and close operations on
workers. A worker will request frames from a decoder as space becomes
available. Each open source will have an opaque decoder handle with
its own resources, cancellation state and callbacks. A late title
update from a discarded successor must never reach the active track.
Plugins that require exclusive access will declare that restriction.

Decoder operations will return a status separately from the frame
count and error details:

| Status | Meaning |
| --- | --- |
| `DATA` | Decoded frames are available. |
| `WOULD_BLOCK` | The decoder needs more source data. |
| `FORMAT_CHANGED` | The decoded audio format has changed. |
| `EOF` | The source ended naturally. |
| `CANCELLED` | The operation was cancelled. |
| `UNSUPPORTED` | The decoder cannot handle this source. |
| `CORRUPT` | The media is invalid or damaged. |
| `NETWORK_ERROR` | The transport was interrupted. |
| `FAILED` | Another unrecoverable error occurred. |

Modern playback interfaces must accept cancellation from another
thread, including during open, read, seek, wait and drain. Cancellation
must wake blocked operations wherever the platform permits. Plugins
that run their own threads must honor the same cancellation and
ownership rules.

### Module lifetime and migration

Disabling a plugin will prevent new instances. Before unloading its
module, the player must let existing instances finish or cancel them
safely. Workers, remote control queries, metadata probes and pending
callbacks must all release their references before the code can unload.

The migration will start with the interfaces, compatibility adapters,
test decoders and simulated outputs. The planned order for bundled
plugins is `ffaudio`, ALSA, effects and Disk Writer, then MikMod, Tone
Generator and CD Audio where appropriate. Legacy plugin regression
tests will remain in the suite after migration.

## Blocked plugins and shutdown

A legacy callback can keep running after the player requests a stop.
If it fails to return within the allowed time, the player will mark
the plugin unavailable, reject its late results and retain its module
and any resources the callback can still access. Playback can continue
on independent resources if safe. Forcibly killing the thread could
leave locks held or shared data partially updated. Running plugins in
separate processes remains a possible future safeguard.

Shutdown will proceed asynchronously. The player will reject new
playback requests, cancel playback and preparation, and interrupt
pending I/O. It will stop workers, release their resources, retire
callbacks and instances, then unload eligible modules. Each wait will
have a limit and identify outstanding work in diagnostics. If a plugin
prevents clean shutdown, the player will protect persistent user data
before taking a controlled process exit.

## Diagnostics

Extend the opt-in tracer in `libxmms/trace.c` with monotonic timestamps
and opaque identifiers. Correlate command acceptance and execution,
decoder open, output negotiation, first decoded and presented frames,
buffering, recovery, seek requests and acknowledgements, cancellation
and cleanup. For a gapless transition, record preparation, commitment
and presentation separately.

Keep inexpensive counts of underruns, overruns, device recovery attempts,
reconnections, decoder and output stalls, gapless transitions and fallback
reasons. Count cancelled and superseded operations and discarded stale
results. Record peak buffer occupancy. Measure performance separately.

Trace fields are escaped but can still reveal private data. Use categories
and numeric codes. Omit personal paths, media metadata, full URLs, tokens,
credentials, authentication headers and raw library messages from normal
diagnostics. Keep reports local and require explicit action to export them.

## Verification and rollout

### Playback simulation

The first working path will use a synthetic decoder, a bounded audio
pipeline and a simulated output driven by a virtual presentation clock.
The coordinator will exchange commands and events with these components.
Frames will travel directly through the pipeline. Demonstrate play,
pause, seek, stop, EOF, cancellation, failure and gapless transitions
before integrating real media or ALSA.

Extend the existing simulation harness with a virtual clock. Let tests
advance decoder work, network delivery and device consumption independently
and control latency, buffer occupancy, partial writes and backpressure.
This lets a test stop time with one frame of A left, verify that A is
still current, then present the frame and observe the transition to B.

Exercise failure and recovery deterministically with generated media,
simulated outputs and loopback servers. Inject failures during opening,
partial writes, seeking, draining, gapless commitment, cancellation and
shutdown. Check cleanup, notification order, bounded completion and the
absence of stale audio. Exercise the actual Retry action after a playlist
change so a different entry cannot silently replace the failed one.

Use explicit synchronization points to stop during open, seek during
drain, pause during device recovery, and issue Next during commitment.
Also test playlist edits during preparation, output failure at decoder
EOF, disabling an active plugin and shutdown during blocked network I/O.
Supplement these cases with seeded command sequences that can be replayed.

### Audio comparisons

Split a known recording into consecutive tracks and compare captured
output with continuous playback of the reference. Check for inserted
silence, lost or duplicate frames, incorrect trimming and resampler
delay. Verify exact samples on lossless paths that preserve PCM. Specify
numerical tolerances for lossy decoding and processing, while still
checking frame counts and boundary placement. Keep the migration's
per-format seek tolerances separate from the gapless checks. An allowed
seek offset cannot excuse a missing frame between consecutive tracks.

Test individual stages and combinations for frequency and impulse
response, channel isolation, gain, clipping, dither, block-size
independence and bit-perfect bypass.

### Test and measurement schedule

| Run | Evidence |
| --- | --- |
| Pull request | Fast, deterministic offline regressions. |
| Local standard | Broader playback and control behavior. |
| Full audio suite | Supported formats, processing and transitions. |
| Nightly | Seeded stress, malformed input, failure injection and sanitizers. |
| Benchmarks | Timing, throughput, resource use and variance on comparable runs. |
| Release | Supported packages, physical hardware and explicitly authorized live radio. |

Run AddressSanitizer, UndefinedBehaviorSanitizer and leak checks, plus
ThreadSanitizer where supported and reliable. Inject allocation failures
and check for surviving workers, open descriptors, retained buffers,
decoder instances, callbacks and plugin references.

Keep timing benchmarks separate from routine correctness CI. Compare
the same fixtures in the same environment. Measure startup, median and
tail seek latency, cancellation, paced CPU use, idle wakeups, steady
memory use and the extra memory required to prepare a successor. Check
that the UI never waits for playback operations. Review the results
and approve remaining numerical thresholds before changing the default.

### Switching the default

The host will read `XMMS_PLAYBACK_V2=1` once at startup to opt into
the new path during development. An unset, invalid or unsupported
setting keeps the existing default. The switch will leave profiles,
preferences and the control protocol unchanged. Tests will clear
inherited values and opt in explicitly for the new path.

Both paths use `ffaudio` in standard builds. Switching back restores
the integrated playback behavior with the same decoder selection. The retired AAC,
WAV, mpg123 and Vorbis decoders stay retired. Each milestone must be
independently reviewable and include a documented reversal that preserves
plugin binaries, settings, playlists and metadata. Test that rollback
leaves the user's profile usable.

Changing the default requires explicit approval after reviewing
regression results, intentional differences, gapless comparisons,
plugin binary compatibility, cancellation, recovery, performance and
package validation. Use fresh DEB, AppImage and Snap results for the
release revision, including decoded audio from staged HTTP and HTTPS
loopback playback. Earlier package reports cover different plugin sets.
Document hardware limitations and demonstrate rollback first. The
long-term design has one player core with adapters for legacy plugins.
