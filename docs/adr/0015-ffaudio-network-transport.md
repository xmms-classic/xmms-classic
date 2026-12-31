# Use custom cancellable AVIO for ffaudio HTTP and HTTPS playback

This extends [ADR 0012](0012-unified-ffaudio-input.md). The ffaudio input
plugin owns a private HTTP/HTTPS client and feeds FFmpeg through custom AVIO
only for playback. `Input/ffmpeg/probe.c` and `Input/ffmpeg/local.c` keep the
regular-file reader isolated and local-only. Selection, `get_song_info`,
File Info and `libxmms-audio-tags.so` never open a network connection.

## Why native FFmpeg transport failed the trial

The installed FFmpeg 8.1.2 `http`, `tcp` and `tls` protocols do not satisfy
the cancellation and verification requirements by themselves:

- `AVIOInterruptCB` is not consulted while FFmpeg's TCP protocol resolves a
  hostname through blocking `getaddrinfo`. A stalled resolver holds the worker
  until the system resolver returns or the process exits, so bounded stop is
  not possible for stalled DNS.
- Native TLS verification defaults to disabled (`ffmpeg -h protocol=tls`
  reports `tls_verify (default false)`). Passing options can enable it, but
  is not a default-safe transport and still leaves DNS uncancellable.
- FFmpeg's protocol options expose no total DNS/connect/header/prebuffer
  budget matching XMMS's buffering controls. `ffmpeg -h protocol=tcp` exposes
  socket I/O and listen timeouts, not a resolver or prebuffer deadline.
- The native HTTP protocol follows redirects and supports an HTTP proxy, but
  cannot be interrupted during DNS, and its buffers cannot be bounded by the
  existing `http_buffer_size` / `http_prebuffer` preferences.

The trial therefore failed the stalled-DNS and bounded-startup requirements.
A custom AVIO source backed by a cancellable HTTP client gives XMMS explicit
control over deadlines, buffering, redirects, proxy and cleanup.

## Implementation and cleanup contract

- `Input/ffmpeg/net.c`, `dns.c` and `tls.c` implement nonblocking socket
  connect, UDP DNS over `/etc/resolv.conf` or `/etc/hosts`, and GIO/GnuTLS
  client TLS with `G_TLS_CERTIFICATE_VALIDATE_ALL` plus hostname identity
  verification. Each name is queried for A records first, then AAAA. A
  definitive NOERROR reply with no records of the queried type counts as
  answered and falls through to the other address family, so AAAA-only
  names resolve instead of stalling to the deadline. TLS reads and
  handshakes use a local `GMainContext`; stop or deadline expiry cancels
  the operation and shuts down the socket so the worker joins promptly.
- `Input/ffmpeg/http.c`, `http_body.c`, `http_icy.c` and `http_request.c`
  implement HTTP/HTTPS GET requests, relative and absolute redirects
  (limit 5), HTTP proxy absolute-form requests and CONNECT tunnels with
  optional Basic authentication, bounded whole-body buffering, configurable
  prebuffer, Content-Length and chunked framing, and a single retry for
  failures before response headers. Schemes are restricted to `http` and
  `https`, and legacy `ICY 200 OK` status lines are accepted alongside HTTP.
  GET requests ask for `Icy-MetaData: 1` unless the migrated
  `cast_title_streaming` preference is disabled. `icy-metaint` is bounded to
  1 MiB, metadata blocks to 4080 bytes, and station names and titles to 1024
  valid UTF-8 bytes after repair. Quoted `StreamTitle` values stop at the
  ICY closing quote/semicolon delimiter and unescape backslash-quoted
  apostrophes and backslashes. Metadata bytes are stripped before AVIO reads,
  and `icy-name` and `StreamTitle` update playback titles through the plugin
  metadata callback. Nonzero forward seeks are disabled for unknown-length
  streams, including cached buffered targets; internal restart and backward
  rewinds remain for probes, and the plugin ignores seeks while duration is
  unknown. Unknown-length ICY streams report size `-1`. When a server ignores
  a range request, the discarded prefix stays reflected in the buffer origin
  so later buffered seeks read the requested audio bytes.
- `Input/ffmpeg/stream.c` maps custom AVIO reads to `AVERROR_EOF` at clean end
  of stream; it never returns zero from a read callback. Negative network and
  framing errors propagate to FFmpeg. ICY streams reconnect at most twice
  per stream after a disconnect or framing error; non-ICY streams do not
  reconnect on read failures.
- `ff_input_close` frees the custom AVIO context and buffer, closes the
  network stream and frees partial state on every exit, including failed
  probes, redirects, framing errors and cancellation.
- `FfAudioConfig` buffering, proxy and title-streaming settings drive the
  transport. The plugin opens network sources in the worker, returns during
  opening, finishes output opening on the caller thread, cancels on
  stop/pause/unload, and joins its worker before unloading. Decoded MPEG
  frames may change sample rate or channel count; the decoder reports the new
  frame format and the plugin drains and reopens the output instead of
  treating the change as end of stream.

## Tested limits and evidence (2026-12-31)

`test-ffaudio-network` uses only loopback servers and fake loopback DNS, with
no audio hardware or external network. All registered cases pass on FFmpeg 8.1.2,
GLib 2.90 and glib-networking 2.90. Tested limits:

- TLS verification accepts the test CA and rejects an untrusted certificate
  and a certificate/hostname mismatch. System trust is used by default;
  `SSL_CERT_FILE` selects an alternate CA bundle.
- DNS resolution queries A then AAAA per name. An empty NOERROR A answer is
  definitive and falls back to AAAA instead of looping to the deadline; the
  fake loopback DNS server covers both the fallback and the stalled and
  timed-out resolver paths.
- HTTP and HTTPS redirect following, redirect-loop rejection, scheme
  restriction, HTTP proxy absolute-form requests, proxy auth failure (407),
  and HTTPS CONNECT tunnels pass through both the transport and the plugin's
  migrated `[ffaudio]` proxy settings.
- Stalled DNS, connect, response headers, partial headers, prebuffer and
  post-open reads all return `AVERROR_EXIT` within 1 second of cancellation
  (observed local latency is bounded by the 20 ms poll interval), and with a
  150 ms test deadline return a bounded timeout instead of hanging.
- Truncated Content-Length bodies, truncated chunked streams, header
  disconnects, chunked bodies and close-delimited bodies reach EOF/errors
  promptly; EOF decoding does not hang. A failed pre-header connection retries
  once and succeeds on the second attempt.
- Offline Icecast/Shoutcast-style stations over loopback HTTP and HTTPS
  exercise `Icy-MetaData` requests and the `cast_title_streaming` opt-out,
  legacy `ICY 200 OK` status lines, station names, apostrophe and escaped
  `StreamTitle` values, bounded and invalid metadata, close-delimited and
  chunked bodies, unknown duration (`-1`), disabled forward seeks including
  buffered targets, reconnect success and the two-attempt reconnect limit,
  stalled reads, pause/resume, error reporting, file switches between
  stations, MPEG format changes and stopped/unloaded cleanup with no leaked
  worker and idle server connections. Loopback range tests cover ignored
  range requests followed by buffered backward and forward seeks.
- Plugin selection and `get_song_info` perform zero loopback connections;
  `ff_input_open` still rejects URLs. Plugin playback returns from `play_file`
  before delayed headers, stops from stalled startup and paused stalled reads
  within 1 second, and leaves no `ffaudio` worker thread after cleanup and
  `dlclose`.

The runtime needs the GIO TLS backend (`glib-networking`) and CA
certificates. Metadata-only lookups and File Info stay local-only; live
station titles arrive only during playback.
