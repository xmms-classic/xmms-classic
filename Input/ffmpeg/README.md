# Private FFmpeg input contract

The probe and decoder declare open, read, seek and close for follow-up work.
The build installs neither the helper nor its headers. `ffmpeg/audio-tags.c`
uses the probe with a metadata-only policy to build the private
`libxmms-audio-tags.so` provider for tags and bounded embedded artwork;
consumers use `Input/audio-tags.h` and do not link FFmpeg.

`ff_input_open` accepts only a local regular file and a plugin's demuxer and
codec policy; it rejects any URI scheme before I/O. `ff_input_open_url` is the
separate network entry point for ffaudio HTTP/HTTPS playback. It opens a
custom AVIO stream with bounded buffering and prebuffering, validates TLS
certificates and hostnames, follows bounded redirects, supports HTTP proxies
and HTTPS CONNECT, and returns `AVERROR_EXIT` on cancellation. Its read
callback returns `AVERROR_EOF` at clean end of stream (never zero) and
propagates transport errors. Both open paths free their current AVIO buffer,
AVIO context and stream state on every failure, cancellation and close. A null-terminated `FfPolicy.formats` array is an explicit container,
codec and channel-limit allowlist; the legacy `accepts` callback remains for
policies that have not adopted it. Without a separate `demuxers` string, only
the identified demuxer is whitelisted. It must prevent secondary opens. The
caller owns the returned `FfInput`, including its format context and tag
strings. Copy any tags you need after `ff_input_close`. Unknown duration and
bitrate use `-1`. The default bounded probe reads at most 256 KiB; a container
policy can declare a different explicit bound. `FfPolicy.duration_from_header` is an optional per-format callback that lets
bounded probes report duration and bitrate from container headers instead of
leaving them unknown.

The network transport lives in `net.c`, `dns.c`, `tls.c`, `http.c`,
`http_body.c`, `http_icy.c` and `http_request.c`, and is built only for
ffaudio and its tests. It requires the GIO TLS runtime module
(`glib-networking`) for HTTPS, requests ICY metadata unless
`cast_title_streaming` disables it, accepts legacy `ICY 200 OK` responses,
strips bounded metadata blocks before AVIO reads, reports unknown-length
streams as size `-1`, reconnects ICY streams at most twice, and disables
nonzero forward seeks when the length is unknown. `Input/ffmpeg/local.c` remains the isolated regular-file
reader.

`ff_decoder_open` borrows exclusive use of an open `AVFormatContext` and
the selected audio stream. Tests can supply their own demuxer. Its owner
sets the interrupt callback before opening the file. Close the decoder
before closing the input.

One worker runs all operations on a given input and decoder. Another thread
may call `ff_cancel_request` on a zero-initialized `FfCancel`. Keep the token
alive through close. Pass `NULL` to disable cancellation. Keep GTK work off
the worker.

`ff_decoder_read` returns interleaved native-endian signed 16-bit samples
at the source rate with one or two channels. The decoder owns the samples
until the next read, seek or close. Positions and seek targets are in
milliseconds from the start of playback.

Open, read and seek return zero on success or a negative FFmpeg error.
`AVERROR_EXIT` signals cancellation. Read returns `AVERROR_EOF` after
draining. Failed opens release partial state and set `*out` to `NULL`.
Both close functions accept `NULL`.

`ffmpeg/tags.c` owns the shared `InputTags` copy from the format and selected
stream metadata dictionaries. It normalizes empty strings to missing, makes
invalid UTF-8 valid and maps the album artist, disc and composer fields and
their native keys. See [ADR 0014](../../docs/adr/0014-shared-metadata-fields.md).

FFmpeg logging never writes to stderr from this helper. On first open it
installs a process-global thread-safe `av_log` callback once with `g_once`
and leaves it installed. Messages are formatted as `ffmpeg <level>: ...` and
sent to GLib debug logging, so metadata and File Info probes stay quiet by
default. Set `G_MESSAGES_DEBUG=all` or install a GLib log handler to see
warnings and errors.
