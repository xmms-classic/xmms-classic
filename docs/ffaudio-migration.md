# Migrating XMMS Classic audio playback to ffaudio

Phase 0 design for `xmms-classic-tqz`, audited at `7dbbe5c`.
See [ADR 0012](adr/0012-unified-ffaudio-input.md). The tables describe
current behavior and what a replacement must demonstrate. The legacy AAC, WAV,
mpg123 and Vorbis input plugins have been retired after parity checks; see the
AAC, WAV and mpg123 evidence below and
[the Vorbis retirement report](measurements/2026-12-31-vorbis-retirement.md).
Explicit approval of the mpg123 equalizer response differences and benchmark
budget sign-off remain open in
[the performance report](measurements/2026-12-31-ffaudio-performance.md).

## Source record

The [Audacious Plugins 3.2.4 release](https://distfiles.audacious-media-player.org/audacious-plugins-3.2.4.tar.bz2)
matches the [Debian original](https://archive.debian.org/debian/pool/main/a/audacious-plugins/audacious-plugins_3.2.4.orig.tar.bz2)
byte for byte. All five files in `src/ffaudio/` match
[revision 89f8f50](https://github.com/audacious-media-player/audacious-plugins/tree/89f8f505de72c0797879720e9c810459a923c0c4/src/ffaudio).
The [Debian descriptor](https://archive.debian.org/debian/pool/main/a/audacious-plugins/audacious-plugins_3.2.4-1.dsc)
checksums match. Its historical SHA-1 signature verified against an
archived keyring whose own signature was not independently verified.

SHA-256, relative to the release's `src/ffaudio/` for individual files:

```text
0f03556de593d85d4aba0895c4586643026d15f5c1243e7353a4636e84b31882  audacious-plugins-3.2.4.tar.bz2
f8deac2181d7636ba9f83a3a11b4b820ed2dc232331712fdbbff2614cafb4dd8  ffaudio-core.c
b345a578285978ab2fc3a85c0218b33e68d362d2db605d79a07e9437e91efa7a  ffaudio-stdinc.h
0461e6779d57b64059a72e2019eeaca6344d74189a9a2ccab2acf254dda9b4bc  ffaudio-io.c
dda9bc2fa8b6a29b411c6759dc5996e1dd1854018dab4f4e62e30e78f8e53860  Makefile
775dd3d4e69fa629d7c955a7946ea278bb27d636bf8b646a8ffbd445149d4e94  TODO
```

Import only the core and header, unchanged and outside the build in the
first commit. Preserve the core credits for William Pitcock and Matti
Hämäläinen (2009) and John Lindgren (2011), and the header credit for
William Pitcock (2009). Both files are GPL-2.0-or-later, matching XMMS.
Add those credits and the source link to the third-party plugin section
in `CONTRIBUTING.md` when importing. Keep the original commit at merge.

John Lindgren's 2011 I/O adapter offers GPL-2.0-only OR GPL-3.0-only
and includes a modular linking statement. Its Audacious VFS dependency
does not apply here. Omit it and the Makefile and TODO, which carry no
individual notices. The [Debian packaging](https://archive.debian.org/debian/pool/main/a/audacious-plugins/audacious-plugins_3.2.4-1.debian.tar.gz)
adds Cyril Lavier's `ffaudio.diff` for older Libav, including a move from
`avcodec_decode_audio4` back to `avcodec_decode_audio3`, and an unrelated
LIRC patch. Apply neither.

## What changes in the port

Use the [modern Audacious code](https://github.com/audacious-media-player/audacious-plugins/tree/b732da7cdb474c85e9e32d7dcf6446709e22c168/src/ffaudio)
as a reference for stream tags, attached pictures, ReplayGain and planar
samples. Its C++ classes, Audacious services and BSD-style notices belong
to that revision. Neither upstream version uses libswresample.

| Historical C | Modern reference and XMMS adaptation |
| --- | --- |
| `av_register_all`, `av_lockmgr_register`, `av_iformat_next` | Drop global registration. Modern upstream uses `av_demuxer_iterate`. Restrict XMMS to tested demuxers and decoders. |
| `AVStream.codec`, `avcodec_close` | Select a playable stream with `av_find_best_stream`, check decoder availability, allocate a context, copy `codecpar` with `avcodec_parameters_to_context`, open and free it. |
| Stack packet, `av_free_packet`, `avcodec_alloc_frame` | Allocate packets and frames with `av_packet_alloc` and `av_frame_alloc`. Unref each item and free both on every exit. |
| `avcodec_decode_audio4` and manual packet advancement | Use send/receive. On send `EAGAIN`, receive and retry the same packet. Drain with a null packet at EOF, then drain conversion and output. Distinguish errors from EOF. |
| Packed samples and channel counts | Use `AVChannelLayout` and libswresample for planar data, sample conversion and documented downmixing. Preserve source rate. |
| `av_seek_frame` without decoder reset | Rescale targets into the stream time base. After success flush decoder, reset conversion and processing history, discard preroll and flush output at the new time. |

## Inventory and parity checks

`Input/Makefile.am`, `Input/ffmpeg-rules.mk`, `Input/meson.build` and
`configure.in` define seven possible inputs. Actual installations vary.

| Input | Decoder dependencies beyond the base stack | Behaviors to verify or retain |
| --- | --- | --- |
| mpg123 (retired) | In-tree decoder, libm, optional zlib | Historical MPEG I/II/III, MPEG in WAV, configurable detection, VBR/Xing seek, Layer III EQ, HTTP/ICY and proxy settings. ID3v2.3/2.4 writes, ID3v1 fallback and ID3v1 removal remain in `Input/id3-edit.c` and `Input/id3v2-write.c` and feed the editable ffaudio MP3 File Info dialog; rollback revision `669e4b29`. |
| wav (retired in `.25`) | None | RIFF and extensible WAV, 8/12/16/24/32-bit PCM, float32/64, A-law, μ-law, duration, filename title and seeking. Replaced by ffaudio after the parity evidence below. |
| vorbis (retired) | libogg, libvorbis for the retained comment editor | Local and HTTP Ogg Vorbis through ffaudio, seeking, comment editing/removal, track/album gain, anticlip and optional booster. |
| aac (retired) | libavformat, libavcodec, libavutil, libswresample | Retired in favor of ffaudio. Local ADTS AAC and MP4-family AAC/ALAC, mono/stereo, seek, cancellation and read-only File Info remain supported by ffaudio; video, DRM and multichannel remain rejected. |
| mikmod | libmikmod ≥3.1.5 | Retain tracker recognition, mixing settings and titles. Unknown duration and no effective seek. |
| cdaudio | Linux CD-ROM interface and drive | Retain physical tracks, virtual `.cda` entries, analog and digital playback, CDDB and cache. |
| tonegen | None | Retain `tone://` synthesis, simultaneous tones and indefinite playback. |

FLAC artwork reading does not provide FLAC playback. Native FLAC, Ogg
Opus, WMA/ASF and Monkey's Audio are additions. Evaluate AIFF, WavPack,
Musepack, AC-3 and E-AC-3 against the actual shipped demuxers and decoders.
Only advertise combinations with fixtures and passing controls, metadata,
seeking where supported and safe rejection tests.

## Current ffaudio format limits

The ffaudio plugin is enabled by default in standard builds and requires
FFmpeg; explicit `-Dffaudio=disabled` remains for FFmpeg-minimal builds. It
claims local regular files by content, not by suffix. The production
allowlist in `Input/ffaudio/policy.c` currently contains these
pairs. The published per-pair matrix, equalizer availability by decoder,
dependencies, license terms and tested limits are in
[ffaudio-formats.md](ffaudio-formats.md). Every approved pair uses ffaudio's
native decibel equalizer; the legacy decoder exceptions are listed there.

| Container | Approved codecs | Identification and structural limits |
| --- | --- | --- |
| RIFF/WAVE (`wav`) | unsigned 8-bit PCM; signed little-endian 16/24/32-bit PCM; little-endian 32/64-bit float PCM; A-law; mu-law; MPEG Layer II; MPEG Layer III | `RIFF` and `WAVE` signature bytes; 256 KiB probe budget; at most two channels |
| Native FLAC (`flac`) | FLAC | `fLaC` followed by a 34-byte STREAMINFO block; 4 MiB probe budget per demuxer open; at most two channels |
| MPEG audio (`mp3`) | MPEG-1/2/2.5 Layer III; Layer II; Layer I | ID3v2 prefix or MPEG frame sync with a nonzero layer field; 4 MiB probe budget; at most two channels |
| Ogg (`ogg`) | Vorbis; Opus | `OggS` capture pattern and page version 0; 256 KiB probe budget; at most two channels. Ogg FLAC shares the signature and stays rejected |
| MP4 family (`mov`) | AAC; ALAC | `ftyp` with major brand `M4A `, `M4B `, `M4V `, `mp41`, `mp42`, `isom`, `dash` or `iso[0-9]`; top-level `moov` and `mdat` plus a validated box tree; at most two channels |
| ADTS (`aac`) | AAC | ADTS sync word with a valid layer, sample-rate index and frame length, at offset zero or after an ID3v2 tag of at most 32 KiB; 256 KiB probe budget; at most two channels |
| AIFF (`aiff`) | big-endian signed 8/16/24/32-bit PCM; big-endian 32/64-bit float PCM; A-law; mu-law | `FORM` with `AIFF` or `AIFC` signature; 256 KiB probe budget; at most two channels |
| WavPack (`wv`) | WavPack | `wvpk` block header magic; 256 KiB probe budget; at most two channels |
| Musepack SV7 (`mpc`) | Musepack SV7 | `MP+` followed by version `0x07` or `0x17`; 256 KiB probe budget; at most two channels; SV7 decoding is always stereo |
| Musepack SV8 (`mpc8`) | Musepack SV8 | `MPCK` stream header magic; 256 KiB probe budget; at most two channels |
| AC-3 (`ac3`) | AC-3 | `0x0b77` syncword with bitstream ID 1 through 10; 256 KiB probe budget; at most two channels |
| E-AC-3 (`eac3`) | E-AC-3 | `0x0b77` syncword with bitstream ID 16 or higher; 256 KiB probe budget; at most two channels |
| Monkey's Audio (`ape`) | APE | `MAC ` magic, header version 3.80 through 3.99, supported compression level, positive seek table and frame counts, 8/16/24-bit samples; 256 KiB probe budget; at most two channels |
| ASF/WMA (`asf`) | WMA v1; WMA v2 | 16-byte ASF Header Object GUID with a validated header object tree (at most 1024 objects); 4 MiB probe budget; content encryption objects rejected; at most two channels |

The plugin rejects signed 8-bit and big-endian/RIFX WAV variants, MPEG Layer I
in WAV, Ogg FLAC, MOV/QuickTime brands, little-endian or compressed AIFF
codecs other than the approved AIFC entries, Monkey's Audio versions outside
3.80 through 3.99, unsupported APE bit depths, other codecs, more than two
channels, malformed or unrelated data, and URI or network paths in the local
reader.

The ASF policy admits only the WMA v1 and v2 pairs with verified offline
fixtures. WMA Pro, WMA Lossless and WMA Voice stay out of playback because
the supported FFmpeg versions provide no encoder or deterministic fixture for
them; the metadata-only tag provider still reads their tags as described in
[audio-tags.md](audio-tags.md). ASF content encryption and extended content
encryption objects are rejected during header validation, and audio/video or
video-only ASF files are rejected like other ordinary video streams.

Selection claims valid `http://` and `https://` URLs without opening the
network; metadata lookups stay local-only. Mono and stereo keep
the source sample rate and produce native signed 16-bit PCM. The decoder and
visualization contract remains mono/stereo S16; a future channel-limit
increase needs a separate explicit decoder adoption.

Ogg Vorbis decodes on the shared S16 path. FFmpeg's Vorbis decoder drops
the final block before the last granule, so a one-second fixture decodes
about 128 samples short of the source; the policy matrix allows up to 1024
samples of shortfall and the plugin's reported duration stays the exact
container granule (1000 ms for a one-second clip). Trailing garbage after
the last page is not tolerated: FFmpeg's Ogg demuxer does not
resynchronize, so such files are refused outright or decode nothing, and
the plugin stays bounded either way. A truncated Vorbis page stream is
refused, and malformed or unreadable streams report the filename fallback
or unknown (`N/A`) title and File Info fields instead of hanging or
overflowing. MP3 keeps its float path; Vorbis does not join it. The legacy
Vorbis input plugin was retired at rollback revision
`669e4b298ad1d0599a8e0f7c76f03fe2ff3a94d9`; ffaudio is the only local and
network Vorbis decoder. Its native dB equalizer replaces the legacy plugin's
missing equalizer callback, while ReplayGain, anticlip and booster behavior
stay before the equalizer and keep the recorded legacy ratios. Local Vorbis
File Info still opens the editable comment dialog through the retained
editor library.

Ogg Opus plays through the shared S16 path for `.opus`, `.ogg` and `.oga`
files selected by content. The fixtures encode 48 kHz mono and stereo PCM with
libopus through the FFmpeg CLI, then decode with the FFmpeg decoder. The
OpusHead pre-skip of 312 samples and the final-granule trimming produce exact
source sample counts and match the CLI within two S16 LSB; chained streams
concatenate their logical streams (a two-chain fixture decodes 96000 frames).
FFmpeg reports only the first chain's duration for a chained file, so reported
duration remains that chain after pre-skip correction. Probe duration subtracts
`initial_padding` for Opus in the stream or fallback format time base and
returns unknown when duration is absent, zero or shorter than pre-skip, without
overflow. A fixture whose audio page granules are zero reports unknown duration
(`N/A` in File Info) and plays bounded audio. Trailing bytes after the last Ogg page keep the tags and
decode the same PCM. Truncated Opus streams, six-channel Opus, unrelated
containers and Ogg FLAC are rejected. OpusTags metadata feeds the shared title
formatting and read-only File Info paths. The Opus fixture helper patches
OpusHead output gain and Ogg page granules and recomputes the page CRC; the
tests verify header gain and ReplayGain fields each apply once, including a
nonzero equalizer preamp, and that equalizer bypass preserves both gains. The
plugin links FFmpeg without a standalone libopus decoder. Local evidence uses
FFmpeg 8.1.2; the enabled CI matrix defines FFmpeg 6.1 and 8.x jobs.

Untagged MP3 files are recognized from MPEG-1/2/2.5 frame sync with a
nonzero layer field, not only from an ID3v2 prefix. A malformed leading
frame header leaves FFmpeg's bounded estimate for title duration and File
Info, while an unreadable stream reports unknown values (`N/A`). FFmpeg
6.1 reports MP3 container duration up to one frame over (32-40 ms on the
fixtures); FFmpeg 8.x is exact. Decoded PCM length stays exact on both
because gapless trimming uses the skip-samples side data. Every
other approved pair has the same File Info unknown fallback. Decoder
receive-side `EAGAIN` is retried by feeding the next packet in the read
loop; a deterministic delayed-packet case does not reproduce send-side
`EAGAIN`, and the clean PCM plus EOF drain checks cover the retry path.
The equalizer tests compare all ten bands, preamp and the full Winamp
preset set, and check bypass, single quantization and visualization before
effects. The pre-retirement comparison against the legacy `mpg123_set_eq`
bin response at matching physical frequencies and several sample rates is
recorded in
[the mpg123 equalizer parity report](measurements/2026-12-31-mpg123-eq-parity.md).

MP4-family AAC and ALAC decode on the shared S16 path. AAC in MP4 relies on
the edit list to skip encoder priming, and the decoder trims the final frame
to the stream duration when the container reports a reliable duration, so a
mono or stereo 48 kHz fixture returns the exact source sample count. ALAC is
lossless and returns exact samples. ADTS has no container duration or
bitrate: both are reported as unknown, and the decoded length includes the
encoder's priming and padding (up to 2047 samples beyond the source). ADTS
tags come from an optional ID3v2 tag. The MP4 structural pass rejects
truncated or invalid boxes and encryption markers (`enca`, `drms`, `pssh`,
`senc`, `sinf`), while harmless trailing bytes after a validated `moov` and
`mdat` play; both `moov`-before-`mdat` and `moov`-after-`mdat` layouts are
covered. Ordinary video streams are rejected, including video-only `.m4v`;
attached-picture streams are ignored and audio-only `.m4v` files play.
Automatic stream selection picks the first approved audio stream, skipping an
unsupported audio track such as AC-3. The legacy AAC plugin was retired after
parity verification; ffaudio is now the sole AAC/ALAC/ADTS decoder in standard
builds. DRM, video-only containers, unsupported codecs and containers, MOV
brands and multichannel files remain rejected.

MPEG audio covers Layer I, Layer II and Layer III after mpg123 retirement,
so ffaudio is the sole MPEG decoder and equalizer. The pre-retirement
comparison at matching physical frequencies and several sample rates is
recorded in
[the mpg123 equalizer parity report](measurements/2026-12-31-mpg123-eq-parity.md);
its large preset response changes still need explicit human approval. Raw MPEG
uses the `mp3` demuxer for all three layers and accepts deterministic ID3v2.4
metadata; MP2 and MP3 also play inside RIFF/WAVE with their WAVE format tags.
MP3 keeps gapless trimming and its float output path.
MP2, Layer I and MPEG-in-WAV have frame granularity rather than gapless
trimming, so a one-second 48 kHz source yields 1.008 s for raw MP2, 1.024 s
for MP3 in WAV and exact 1.000 s for the deterministic Layer I fixture; the
WAV container reports its duration from the header while raw MP2 reports the
frame-rounded duration. Layer I has no FFmpeg encoder, so its fixture is a
deterministic byte-level writer; see [TESTING](TESTING.md#generated-audio-fixtures).

AIFF and AIFC fixtures cover big-endian signed 8/16/24/32-bit PCM, big-endian
32/64-bit float PCM, A-law and mu-law at 48 kHz in mono and stereo. They use
`FORM` `AIFF`/`AIFC` headers, COMM duration and bitrate, and an ID3 chunk for
title/artist/album/track/date metadata. WavPack fixtures are lossless, report
header duration and format bitrate, and carry APEv2 tags. Musepack SV7 and
SV8 use the `mpc` and `mpc8` demuxers, respectively. Their deterministic
fixtures are silent (SV7 stereo, SV8 mono or stereo) with 42 frames = 1008 ms,
APEv2 tags and, for SV8, an SO/ST seek table. SV7's 500 ms seek request lands
at 768 ms because FFmpeg's `mpc` demuxer applies its 32-frame `DELAY_FRAMES`
fallback near the start, so the policy matrix tests a 900 ms seek there;
SV8's 500 ms seek lands within one 24 ms frame. Malformed version/extradata
and truncated Musepack files are rejected or end with a bounded error.
Trailing bytes after the APE tag lose the tags; SV8 returns a bounded late
error after all samples. Raw AC-3 and E-AC-3 have no container tags, header
duration or bitrate, so those fields stay unknown (`N/A` in File Info), and a
one-second fixture decodes 1.024 s including frame padding. Their syncword is
disambiguated by bitstream ID. A seek after a decoder reset allows up to 16
S16 LSB, and 313 trailing bytes produce a bounded decoder error that drops at
most the final frames rather than an equivalent stream.

Monkey's Audio uses the `ape` demuxer and FFmpeg's internal APE decoder; no
standalone Monkey's Audio library is linked. Deterministic byte-level
fixtures cover header versions 3.80, 3.81, 3.82, 3.86, 3.90, 3.93, 3.95,
3.98 and 3.99 at 48 kHz in mono and stereo. Version 3.99 fixtures use the
single-frame silent encoding for policy and playback cases; older versions
exercise the OOK and range-decoder paths. Tests decode 8-, 16- and 24-bit
headers to native S16 PCM and reject 32-bit or other depths. The policy
checks the supported version, compression level, header lengths, frame
counts, seek table and channel limit before opening the demuxer. APEv2 tags
come from the trailing footer; trailing bytes after the tag lose the tags.
Malformed magic, version, descriptor, compression, frame count, channel
count and truncated files are rejected. Mono and stereo silent fixtures
prove sample counts, duration, seeking, controls, drain, output failure,
visualization timing and read-only File Info; they do not prove non-zero
sample ordering.

WMA v1 and v2 play in ASF through the shared S16 path. The fixtures encode
48 kHz mono and stereo PCM with the local FFmpeg `wmav1` and `wmav2`
encoders at their default 128 kbps stream rate. A one-second source reports
1.001 s from the ASF header and decodes 47104 frames, an 896-sample
frame-granularity shortfall, matching the FFmpeg CLI within two S16 LSB.
The policy matrix allows 1024 frames of shortfall and 50 ms of header
duration slack. A 500 ms seek is aligned to the WMA packet grid: the policy
fixtures land 4128 frames (about 86 ms) early, so the pair allows up to 8192
frames of alignment while comparing PCM within two S16 LSB from the aligned
offset. Appended trailing bytes leave the decoded PCM and tags unchanged.
The ASF header validator rejects malformed object trees, content encryption
objects and extended content encryption objects before decoding. It accepts
at most 1024 header objects and requires the declared header size to fit the
file and the 4 MiB probe budget. WMA v1/v2 fixtures with WMA Pro, Lossless or
Voice format tags, six channels, renamed suffixes, truncated data or video
streams are rejected; an audio-only or untagged file still falls back to the
filename and plays.

ASF Content Description, Extended Content Description and Metadata Library
descriptors feed the shared tags. The native key fixtures store `title`,
`artist`, `author`, `album`, `WM/AlbumTitle`, `track`, `WM/PartOfSet`,
`genre`, `WM/Year`, `comment` and `composer` as ASF stream 0 and stream 1
descriptors. FFmpeg maps them to the container metadata dictionary, and the
reader accepts both the canonical names and the native ASF aliases, including
`author`, `wm/albumtitle`, `wm/year`, `wm/tracknumber`, `wm/track` and
`wm/genre`. Album artist, disc and composer follow ADR 0014. Missing or
malformed ASF duration and bitrate fields stay bounded: missing or oversized
duration leaves the title length and File Info duration unknown (`N/A`), and
malformed bitrate metadata is rejected or displayed as unknown without
overflow. File Info remains read-only, reports the technical fields and
format tags, and the tests verify a missing title fallback and unchanged file
bytes. WMA playback links only FFmpeg through the ffaudio plugin and adds no
standalone WMA decoder dependency.

Seek after an AAC flush may differ from a continuous decode by up to 128 S16
LSB in the last frame when the decoder's noise-substitution state resets;
clean playback stays within two S16 LSB of the CLI. The policy matrix records
the AAC trailing-frame allowance and seek tolerance per pair. File Info
reports malformed duration or bitrate values beyond the representable range
as unknown (`N/A`) without integer overflow, matching the probe's validation.
Probe and playback rescale timestamps against the stream time base through
`pkt_timebase`; a patched MDHD/STTS/ELST fixture checks duration and seek
position with a halved audio timescale.

ReplayGain processing is shared by every approved pair in the ffaudio
output stage. Track and album gain and peak are read from FFmpeg metadata
with the legacy Vorbis aliases `rg_audiophile`, `rg_radio` and `rg_peak`.
Gain values must be finite numbers with an optional `dB` suffix and peak
values positive finite numbers; malformed, missing and unknown fields are
ignored explicitly, and the next valid alias is used. Preferences live in
the `ffaudio` configuration section. On load, missing keys are migrated once
from the legacy `vorbis` and `MPG123` sections, preferring `vorbis` per key,
and existing `ffaudio` keys are never overwritten. Migration preserves every
legacy key and section for rollback, including the legacy ReplayGain keys
`use_replaygain`, `replaygain_mode`, `use_anticlip` and `use_booster` and
the `MPG123` `cast_title_streaming` preference; all
preferences default to off or their legacy defaults, so ReplayGain defaults
to off and untouched audio passes through. When enabled, gain and codec
output are applied exactly once per chunk before the equalizer, the booster
doubles and soft-clips with the legacy tanh curve, anticlipping caps the scale
at the reciprocal of the peak, and the visualization sees the gained samples.
Offline fixtures compare gain, anticlip, booster and combined behavior with
recorded legacy Vorbis ratios from revision `c63fa80` and verify ReplayGain
stays distinct from the equalizer preamp.

The ffaudio GTK4 configuration dialog exposes Streaming preferences (buffer
size, pre-buffer, SHOUT/Icecast title streaming, proxy
host/port/authentication and stream saving), Title override/format, and
ReplayGain controls. When stream saving is enabled, the
network reader writes each contiguous audio-body byte once to the configured
path, after chunk decoding and ICY metadata removal. The filename is derived
from the URL's last path segment or host, gets `-1`, `-2` and later suffixes
on collision, and gets `.stream` when it has no extension. A saved-stream cursor advances independently of stream seeks: buffered
forward seeks resume after the skipped range, backward reads do not duplicate
bytes already saved, non-buffered range seeks resume after the new target,
and an ICY reconnect resets the cursor so the new response body is saved in
full. Network tests cover plain HTTP saving, ICY body filtering, collision
suffixes, buffered/backward/range seeks, reconnect saving and plugin config
wiring (`/ffaudio/network/save-stream`,
`/ffaudio/network/save-stream-buffered-seek`,
`/ffaudio/network/save-stream-backward-seek`,
`/ffaudio/network/save-stream-range-seek`,
`/ffaudio/network/save-stream-reconnect`,
`/ffaudio/network/radio/icy-stream-save` and
`/ffaudio/network/plugin/save-stream`). The classic equalizer and volume
controls remain in their existing windows. The `test-ffaudio-configure` and
`test-ffaudio-config` cases cover defaults, legacy upgrade, repeated migration,
rollback and cancel behavior; `test-ffaudio-ownership` loads ffaudio through
the real plugin loader and checks playback, title and File Info ownership when
enabled and disabled by `disabled_iplugins`, including that disabling ffaudio
leaves no legacy WAV, MPEG or Vorbis fallback claimant.

The Vorbis comment writer lives in `Input/vorbis/vcedit.c`, built as the
`vorbis-comments-edit` static library with the editor files and linked into
the ffaudio plugin when `-Dvorbis` is available. It depends on libogg and
libvorbis for comment headers and editing, not on libvorbisfile or a decoder
plugin; libvorbisfile was removed with the legacy decoder. ffaudio routes
local Ogg Vorbis File Info dialogs to the editable Vorbis dialog; local MP3
files use the editable ID3 dialog, and other formats keep the shared read-only
view. The writer preserves vendor, unknown
comments and audio packets, replaces or removes fields case-insensitively,
and round-trips UTF-8 values. The dialog validates ReplayGain gain and peak
fields before writing. Offline `test-vorbis-comments` covers Unicode
round-trips, field and full-comment removal, audio preservation and
ReplayGain field validation without loading a decoder plugin; offline
ReplayGain tests compare ffaudio against the recorded legacy ratios. Album
artist, disc and composer fields remain out of scope until the schema
decision in `xmms-classic-tqz.39`.

For every approved pair, the fast independent policy matrix generates a
48 kHz clip in the pair's expected channel layout (mono, or stereo for SV7,
which is always stereo) and checks clean playback, a seek at 500 ms (900 ms
for SV7 as recorded above), expected metadata, a 313-byte trailing-data
variation and rejection of six-channel fixtures or a truncated fallback when
the encoder cannot produce six channels. Pairs marked `stereo_checked` also
generate a left-tone/right-silence stereo fixture and check the channel
mapping against the CLI. Clean PCM is compared with the local FFmpeg CLI
within two S16 LSB per sample. The seek comparison allows 2048 frames of codec
packet alignment (4096 frames for Musepack, 8192 frames for ASF/WMA), the
recorded AAC last-frame allowance, and 16 S16 LSB after an AC-3 or E-AC-3
decoder reset; Musepack seek position allows one 24 ms frame. Metadata expectations cover full
title/artist/album/track/date tags, except raw AC-3 and E-AC-3, which assert
that tags are absent and duration and bitrate are unknown. Variation PCM must
match the clean decode exactly except for raw AC-3 and E-AC-3, where the
bounded-error allowance is recorded per pair; WavPack and SV8 accept a late
error only when the decoded byte count equals the clean reference. WAV and
AIFF decoder errors are fatal. Vorbis fixtures are encoded with libvorbis
because FFmpeg's native Vorbis encoder only produces stereo, and their clean
comparison allows the decoder's final-block shortfall. Ogg container
mutations live in the Vorbis format tests: trailing garbage stays bounded, a
truncated page is rejected and a misleading suffix does not change
recognition. AAC/ALAC/ADTS checks run the ffaudio harness, compare decoded PCM,
trim and tags against the FFmpeg CLI and policy references, verify cancellation
and output failures, and cover trailing data with both box
orders, broken optional tags, truncated and invalid nested boxes, encryption
markers, late-corrupt tails, DRM and video-only rejection, automatic audio
stream selection, `.m4v` and attached artwork. Existing transport tests cover
stereo, controls, drain, output failure, visualization timestamps, duration
and technical fields. The full variation suite separately covers unknown
optional chunks, misleading suffixes, damaged optional metadata and truncated
required structures; MP3, Ogg Vorbis, AAC/MP4 and the new containers use
their container-specific policy and format cases because ID3v2, Ogg pages,
MP4 boxes, AIFF chunks, WavPack/APE trailers and Musepack headers need aware
mutations. The policy matrix requires every new pair to have offline
redistribution-safe fixtures; no source or personal media files are stored.

Generated offline fixtures cover exact 16-bit mono and stereo FLAC and 24-bit
mono FLAC at 48 kHz. The 24-bit case checks rounding at signed extremes without
overflow. Other FLAC bit depths are not in the tested matrix. WAV variations
are encoded from deterministic S16 source PCM; this is not a claim about every
possible source depth or sample rate. MP2, MPEG-in-WAV, AIFF, WavPack, AC-3,
E-AC-3, ASF/WMA and Opus fixtures are encoded by the local FFmpeg CLI from
deterministic source PCM. ASF metadata and property mutations are
deterministic byte-level edits of those files described in
[TESTING](TESTING.md#generated-audio-fixtures). Layer I and Musepack SV7/SV8
are generated by deterministic byte-level writers in
`tests/test-ffaudio-fixture-writers.c`; Monkey's Audio APE uses
`tests/test-ffaudio-ape-fixture.c`. Their frame layout, reference decoder,
expected all-zero PCM hashes and regeneration commands are recorded in
[TESTING](TESTING.md#generated-audio-fixtures).
Local policy-matrix evidence uses FFmpeg 8.1.2. The enabled CI matrix defines
FFmpeg 6.1 and 8.x jobs; a new pair still needs passing evidence on the
supported versions before it is advertised.

Vorbis comments and OpusTags feed title formatting and File Info paths; local
Ogg Vorbis opens the editable comment dialog while Opus uses the shared
read-only dialog. Missing tags fall back to the filename. FLAC and Opus use the
same FFmpeg helper as WAV and add no libFLAC or libopus dependency. Headers and read-ahead count
toward each probe budget. Native FLAC receives a fresh 4 MiB budget on reopen;
seeking past padding consumes no read budget.

Adding any pair, header form, channel limit or probe-bound change requires the
production data, independent expectations, required CI cases, fixture
provenance and documentation described in
[ADR 0013](adr/0013-ffaudio-format-support.md). An FFmpeg upgrade alone does
not adopt a capability. Decode-only fixture
alternatives and their required provenance are in
[TESTING](TESTING.md#generated-audio-fixtures).

### WAV compatibility evidence

FFmpeg 8.1.2 mapped none of the 65,536 RIFF tags to signed 8-bit PCM or
big-endian 16/24/32-bit integer or 32/64-bit float PCM. The extensible GUID
mappings provided no alternative route. Ordinary and extensible PCM fixtures
confirmed unsigned 8-bit and little-endian selection. We removed those six
unreachable codec IDs from the RIFF policy. A complete RIFX file exercises
the separate signature rejection.

Legacy WAV accepted a 12-bit header. FFmpeg labels that input `pcm_s16le`;
the codec ID alone says nothing about sample alignment. The retirement check
compared both decoders against independently known left-aligned 12-bit words
in a 16-bit container: signed extremes `-2048` and `+2047` map to
`-32768` and `32752`, and mono and stereo outputs matched the expected
little-endian words exactly, including low-nibble alignment. The new
`test-ffaudio-wav` cases keep those known values and also compare extensible
PCM, float32/64 and A-law/mu-law WAV with independent references. Extensible
PCM matched legacy exactly. Float conversion matches FFmpeg's saturation and
rounding (`-1.0` becomes `-32768`, `0.5` becomes `16384`); legacy truncated
toward zero and differed by one LSB. Legacy companded decoding inverted the
sign bit relative to the G.711 standard and the FFmpeg CLI; ffaudio decodes
the standard values, so this retirement intentionally corrects that defect.

Malformed WAV headers were compared as well. Legacy accepted a huge declared
data length with an unbounded duration and failed or hung on absurd or zero
sample rates; ffaudio rejects those files, reports unknown title length and
File Info values, and bounds any readable bitrate from malformed average-byte
fields. The complete RIFX rejection test remains in `/ffaudio/reject`.
The legacy WAV plugin had no configuration section; ReplayGain migration and
the `ffaudio`/legacy keys remain untouched for rollback. The last revision
with the legacy WAV plugin is `669e4b298ad1d0599a8e0f7c76f03fe2ff3a94d9`;
reverting the retirement commit restores `Input/wav` and its build target.
The full workflow and evidence are recorded in
[the WAV retirement report](measurements/2026-12-31-ffaudio-wav-retirement.md).
See [ADR 0013](adr/0013-ffaudio-format-support.md).

## Playback contract

`xmms/pluginenum.c` loads `get_iplugin_info` and sorts by description.
`xmms/input.c` takes the first enabled claimant. A failed open does not
retry the next plugin. Selection repeats for playlist and File Info.
Use explicit ownership and isolated profiles when testing enabled and
disabled plugins.
Do not rely on translated names. Test misleading suffixes, playlists,
specialized inputs, DRM, video-only files and multiple audio streams.
Reject ordinary video streams in approved containers; distinguish attached
art and audio-only `.m4v` files.

Adapt the C plugin in `Input/ffaudio/` around `Input/ffmpeg/`. Keep
`xmms/plugin.h` unchanged. Follow the worker and condition variable design
previously established by the retired AAC plugin, but return during opening.
Coordinate output open
on the required thread and prevent stale completions after track changes.
Report a nonnegative clock while opening, playing, paused or draining.
Use output time in milliseconds, `-1` on completion and `-2` for output
failure. Queue integer-second seeks, taking the newest pending request.
Allow seeks during drain. Stop cancels waiting, including while paused,
joins workers before unload and closes the output exactly once.

The existing helper returns S16 early. Extend it so gain, ten-band EQ and
downmix can use floating point before a single final quantization. Preserve
an unprocessed path for compatible PCM. Compare EQ with the legacy Layer III
spectral implementation at rollback revision `669e4b29`. Preserve ReplayGain off by
default, track and album modes, peak protection and Vorbis preferences.
Account for codec gain exactly once. Verify channel order and document
downmix coefficients before enabling surround sources.

Wait for output capacity. Submit at most 512 complete frames per tap
with `written_time()` to `add_vis_pcm`, then send the same native S16
PCM to `write_audio`. `Output/core/output_core.c` handles effects.
ALSA then converts format, channels and rate and applies configured
software volume during delivery. Leave volume and balance with output.
Test priming, padding and delayed frames per track. Investigate seamless
transitions separately if the output must stay open between tracks.

## Metadata and radio

Merge stream and container tags into existing title and File Info paths.
Test title, artist, album artist, album, track, disc, genre, date, comment,
composer, duration, bitrate, rate and channels, including missing and
invalid text. [ADR 0014](adr/0014-shared-metadata-fields.md) defines the
shared `album_artist`, `disc` and `composer` fields, missing versus empty
values, native key aliases, duplicate handling and the File Info and
CoverViewerXP consumer rules. Preserve filename fallback. Keep writers
separate and verify tag round trips before retiring MP3 or Vorbis. MP3 tag
editing lives in
`Input/id3-edit.c` and `Input/id3v2-write.c` without decoder dependencies;
`tests/test-id3-edit.c` checks ID3v2.3/2.4 round trips with unknown frames,
ID3v1 fallback and removal, audio-byte preservation and failed writes. ffaudio
links those writers into its editable MP3 File Info dialog for local `mp3`
demuxer files; `/ffaudio-file-info/mp3-editor` saves changes, replaces a
FFmpeg-style `TXXX` comment frame with `COMM`, and verifies the reopened
fields. The migrated `disable_id3v2` / `[MPG123] disable_id3v2` preference is
exposed as **Disable ID3v2 tags**; File Info and MP3 metadata reads use the
ID3v1 view, and the editor writes only ID3v1, matching legacy behavior;
`/ffaudio-file-info/mp3-editor-disable-id3v2` verifies the saved bytes and
reopened fields. Local Ogg Vorbis keeps its editable comment dialog;
other formats and
network URLs use the shared read-only File Info view. The legacy mpg123 File
Info dialog retired with the plugin, while its editable MP3 behavior is
restored through ffaudio. The CoverViewerXP plugin
owns artwork display, caching and local discovery. Share bounded read-only
data without requiring playback or linking it against FFmpeg; see
[audio-tags.md](audio-tags.md) for the provider boundary.
`xmms-classic-9bg.7` covers tags and offline lyrics matching only.

The legacy mpg123 and Vorbis HTTP readers retired with their plugins. Keep
local custom AVIO restricted to regular files with no secondary opens, and
never contact
a server during selection or metadata lookup. `Input/ffmpeg/local.c` and
`ff_input_open` enforce the local-only boundary; `ff_input_open_url` is the
separate network entry point used only by ffaudio playback.

The native FFmpeg HTTP/HTTPS trial failed the stalled-DNS and bounded
startup requirements because `AVIOInterruptCB` does not interrupt blocking
`getaddrinfo`, native TLS verification defaults to off, and protocol
options do not map to the XMMS buffering controls. `Input/ffmpeg/` therefore
feeds custom AVIO from a private cancellable HTTP client. It performs
certificate and hostname verification through GIO/GnuTLS, restricts
protocols to HTTP/HTTPS, follows a bounded number of redirects, supports
HTTP proxies and HTTPS CONNECT tunnels, enforces open/read deadlines,
buffers to `http_buffer_size` and prebuffers to `http_prebuffer`, and maps
clean end of stream to `AVERROR_EOF` rather than returning zero from the
read callback. Cancellation shuts down the active socket, and every exit
frees the custom AVIO buffer and context. See
[ADR 0015](adr/0015-ffaudio-network-transport.md) for the decision, tested
limits and runtime requirements. Selection and metadata remain network-free.
Loopback HTTP and HTTPS radio fixtures cover ICY station and `StreamTitle`
updates, legacy `ICY 200 OK` status lines, apostrophe parsing, title-streaming
opt-out, bounded malformed metadata, unknown duration, disabled forward seeks
including buffered targets, reconnects capped at two attempts per stream,
pauses, file switches, errors, ignored range seeks and shutdown cleanup. MPEG
streams whose sample rate or channel count changes reopen the output at the
new format and continue playback. File Info remains local-only and reports
unknown duration for network URLs. The custom HTTP reader retains consumed response
data so FFmpeg's Ogg header seeks reuse the initial response instead of
issuing repeated delayed requests; the loopback Ogg startup case verifies one
request. `tools/verify-staged-radio.py STAGE` starts loopback HTTP and HTTPS
ICY stations and checks a staged launcher under Xvfb with isolated settings
and a null ALSA output, asserting that both schemes receive requests while the
player stays alive. The native-stage result and remaining package-artifact
gaps are recorded in [the workflow parity report](measurements/2026-12-31-workflow-parity.md).
Live station checks remain opt-in through `just test-radio-live`, and normal
offline test suites still use only local loopback fixtures.

## Build and validation

Support FFmpeg 6.1 first and test 8.x too. The Meson pkg-config checks
enforce the exact FFmpeg 6.1 API floors: libavformat >= 60.16.100,
libavcodec >= 60.31.102, libavutil >= 58.29.100 and libswresample >=
4.12.100. `tests/test-ffmpeg-decoder.c` asserts the same runtime versions,
and `tools/ffmpeg-build-check.sh` verifies the 6.1 or 8.x series and floors
before each enabled CI build. The development host has 8.1.2 and reports
GPL version 2 or later for all four shared libraries. Standard builds now
require FFmpeg because ffaudio is the primary decoder for AAC/ALAC, Vorbis and
the other approved formats; `-Dffaudio=disabled` is reserved for the minimal
build without FFmpeg development packages. The Vorbis comment editor still
uses libogg and libvorbis; libvorbisfile was removed with the legacy decoder.

The Meson CI package sets and `ci/Dockerfile` include the FFmpeg CLI,
`ffprobe` and the four `-dev` packages for fixture generation. Standard builds
require FFmpeg because ffaudio provides primary WAV, AAC/ALAC, MPEG, Vorbis
and other approved playback; CI runs the fast offline FFmpeg-enabled checks
with 6.1 on Ubuntu 24.04 and 8.x on Ubuntu 26.04, plus an explicit
FFmpeg-minimal build without FFmpeg development packages that disables
ffaudio, omits retired legacy modules and the MPEG decoder, fails unexpected
skips, and keeps the public ABI free of FFmpeg. The active build is Meson
only; keep staged installs, ABI checks and offline archives covered there.
Packaging enables `-Dffaudio=enabled` in the Debian, AppImage and strict
core24 Snap recipes; the Snap stages `libogg0` and `libvorbis0a` for the
Vorbis comment editor instead of `libvorbisfile3`. Debian `Build-Depends`
include
`libavcodec-dev`, `libavformat-dev`, `libavutil-dev` and `libswresample-dev`
and the runtime package takes FFmpeg through distribution `Depends`; the
AppImage builder installs the same Ubuntu 24.04 development packages and
bundles the ldd-resolved shared libraries; the Snap stages Ubuntu 24.04's
`libavformat60`, `libavcodec60`, `libavutil58` and `libswresample4`.
`tools/package-audit.py` inspects the actual staged binaries, versions,
licenses, source obligations, footprint and codec availability, and
`tools/package-smoke.sh` checks the staged EQ exports, enabled/bypassed
equalizer playback and legacy plugin load in each artifact. See
[PACKAGING.md](PACKAGING.md#ffaudio-package-audit). No bundled fork or direct
filter, device or scaling dependency is used.

1. Record legacy measurements before import. Preserve source provenance.
2. Exercise WAV, FLAC, MP3 with EQ and Vorbis with ReplayGain in that
   order. Use `tests/input-harness.c`, `test-ffaudio`, `test-ffmpeg-probe`,
   `test-ffmpeg-decoder` and the output clock, pacing and drain tests.
3. Extend metadata, writing, artwork, channel and format coverage. Generate
   deterministic fixtures or record redistribution rights and checksums.
   Compare sample counts, channel impulses, rate, seek targets and PCM
   against CLI and independent legacy references. Include VBR, Unicode,
   damaged inputs and missing tags.
4. Run local HTTP/HTTPS, Icecast and Shoutcast fixtures, including ICY
   updates, disconnects, unknown duration, stalled opens and rapid switches.
5. Retire one plugin per review. Verify settings migration and rollback,
   remove only unused packages and rerun ABI and specialized input tests.
6. Gate release on radio, native and packaged playback, documentation,
   reproducible performance comparisons and sanitizer runs. Use ASan,
   UBSan and leak checks for partial opens, malformed metadata, allocation
   bounds, cancellation, repeated seek, unload and shutdown.

### Measurement protocol

Pin revision, build flags, CPU, output sink, fixture hashes, cache state
and package versions. Compare the same workload with effects disabled,
then repeat with processing enabled. Separate decode-to-sink throughput
from paced playback CPU. Record process CPU and peak RSS with GNU time.
Measure monotonic open-to-first-PCM, seek-to-first-correct-frame and
loopback radio startup under fixed delay. Preserve raw trials and report
median and tail latency. Compare installed dependency closures, installed
bytes and compressed Snap bytes on matching bases. Establish budgets from
legacy variation and require explicit review for regressions.

### First local measurements

At `7dbbe5c` on Ubuntu 26.10, Ryzen 5 3600, default Autotools `-O2`
build, FFmpeg 8.1.2, one warm-up and seven fresh processes per module
gave these medians. Each process used an empty home. Vorbis used a
separately linked module built from the same sources with extracted
libogg 1.3.6 and libvorbis 1.3.7 development headers.

| Input | First PCM ms | Total ms | CPU ms | Peak KiB | Stereo frames |
| --- | ---: | ---: | ---: | ---: | ---: |
| WAV | 0.145 | 17.626 | 7.667 | 33656 | 1323000 |
| mpg123 | 0.383 | 49.939 | 40.116 | 34516 | 1323648 |
| AAC in M4A | 3.126 | 21.895 | 21.796 | 54344 | 1323008 |
| Vorbis | 1.176 | 63.459 | 43.629 | 34636 | 1323000 |

Generate each file with the default encoder for its extension:

```sh
for ext in wav mp3 m4a ogg; do
  ffmpeg -f lavfi -i sine=frequency=997:sample_rate=44100:duration=30 -ac 2 "bench.$ext"
done
```

```text
71383cb18fdc318cfb8f285e280462416fe829a55bebc4a17fcb8abd0c4aba1a  bench.wav
952267983328c59f26ba413fae0034045e834df374f8b5b68465b4abc29aa983  bench.mp3
638f849722dcf286674119fb7984175674195ff7479cad3655bed98b15c3c9ea  bench.m4a
d82e6b15c7f6d72ba760e67cc2d9b5d52b22aeb932d5454df3a459e3abc9b5c8  bench.ogg
```

A temporary driver loaded each module through `tests/input-harness.c`.
After initialization it timed `is_our_file`, `play_file`, the harness EOF
wait and `stop` with a monotonic clock. First PCM ends at the first
`write_audio` call. CPU uses the process clock. Peak RSS includes
module loading and retained PCM and visualization buffers. Every trial
reported EOF and a stable frame count. Check the 648 extra MP3 frames
and eight extra AAC frames against encoder delay and padding before
choosing expected counts. Require exact lossless comparisons when
representable and document tolerances for lossy or processed audio.

These are unpaced observations. They cannot set release budgets.
`xmms-classic-tqz.15` adds a permanent driver outside correctness CI,
raw trials, paced playback, seeks, network timing and package sizes; see
[ffaudio-benchmarks.md](ffaudio-benchmarks.md) for its usage and initial
legacy results.
Measure stop against provisional targets of 250 ms locally and one second
for network sources including stalled connections. Never wait for network
I/O on the GTK thread.

## Coordination and review

Follow [the build migration](BUILD-MIGRATION.md). While
`xmms-classic-9bj.10.1` compares staged files, ABI, test counts, audio
and timings, keep its checkout and reference revision fixed. Use separate
worktrees for fixtures, metadata contracts and decoder experiments.
Schedule CPU measurements outside build benchmark runs. Keep the same
image and package inputs for the `xmms-classic-9bj.10.2` release rehearsal.
Even a documentation merge changes the revision used for an archive.
Coordinate landing changes to shared CI, plugin lists and packaging with
the build owner. Maintain both definitions until cutover, then use Meson.

The following groups refer to children of `xmms-classic-tqz` in Beads:

| Issues | Review scope |
| --- | --- |
| `.2`, `.15`, `.3` | Design review, measurements and separate pristine import |
| `.4`, `.16`, `.5`, `.10`, `.11` | WAV, enabled CI, FLAC, MP3 and Vorbis |
| `.1`, `.12`, `xmms-classic-9bg.7` | Shared tags, artwork and CoverViewerXP lyrics inputs |
| `.6` to `.8`, `.18`, `.21` | Opus, WMA, APE, AAC/ALAC and remaining formats |
| `.17`, `.19`, `.20` | GTK4 preferences, MP3 writing and Vorbis editing |
| `.13`, `.14`, `.22` | Transport trial, radio and sanitizer coverage |
| `.9`, `.23` | CI format matrix, documentation and staged packages |
| `.24` to `.27`, `.28` | Independent retirement reviews and release verification |

Retirement reviews cover AAC, WAV, mpg123 and Vorbis, subject to evidence.
AAC, WAV, mpg123 and Vorbis are retired, subject to the evidence below. Each
needs a last known good revision, reversible change, settings rollback and
measured performance. Keep relevant tag writers. The GTK4 plugin dialog covers
gain, buffering, proxy and playback preferences. Leave equalizer and volume
controls in their existing windows.

### AAC retirement evidence

The retirement base revision for rollback is
`669e4b298ad1d0599a8e0f7c76f03fe2ff3a94d9`. Reverting the retirement commit,
or restoring `Input/aac`, the AAC tests and the removed `aac` build option from
that revision, restores the legacy plugin and its `libaac.so` module. Legacy
AAC had no configuration keys of its own: ffaudio's existing `[ffaudio]`
section and its one-time migration from preserved legacy sections remain
unchanged, as does user plugin state such as `disabled_iplugins`.

The 2026-12-31 [performance report](measurements/2026-12-31-ffaudio-performance.md)
compares identical 30-second M4A AAC input through the legacy plugin and
ffaudio at `c63fa80`. Decoded PCM was byte-identical (`1ad28411...`, 1,323,000
frames, zero sample difference from the CLI reference after the 32-byte
container-duration trim), and both reported exact 10 s seek output. AAC/ffaudio
measured 4.891 ms first PCM against 4.956 ms legacy, 24.536 ms EOF against
25.300 ms, and the same 185-entry/167-package FFmpeg dependency closure. The
ADTS, ALAC, trailing-data, damaged-structure, rejection, stream-selection,
`.m4v`/artwork and read-only File Info cases remain covered by the ffaudio
tests and independent policy matrix; intentional exclusions for DRM,
video-only files, MOV brands, unsupported codecs and multichannel input stay
in force. The same report's proposed retirement budgets are not yet signed off
by a human reviewer, and `xmms-classic-tqz.15` remains in progress; that
sign-off is an open release gate rather than evidence claimed by retirement.
The 2026-12-31 [package validation](measurements/2026-12-31-ffaudio-packages.md)
records passing ffaudio playback, equalizer and legacy-plugin smoke checks in
the native stage, DEB, AppImage and strict Snap; the retirement removes the
obsolete `libaac.so` ABI assertion while keeping those ffaudio staged checks.
Because the legacy AAC plugin had no equalizer callback, retiring it changes
EQ availability for AAC, ALAC and ADTS from `EQ UNAVAILABLE:` to ffaudio's
native decibel equalizer. The AAC equalizer test compares bypass with
unprocessed playback and checks an enabled migrated decibel curve at unchanged
length.

### WAV retirement evidence

The WAV retirement base revision for rollback is
`669e4b298ad1d0599a8e0f7c76f03fe2ff3a94d9`. Reverting the retirement commit,
or restoring `Input/wav`, the legacy WAV tests and the `libwav.so` build target
from that revision, restores the legacy plugin. Legacy WAV had no
configuration keys: the existing `[ffaudio]` section and ReplayGain migration
from preserved legacy keys remain unchanged, together with `disabled_iplugins`.
The sample, extensible/float/companded, malformed-header, EQ and staged-package
evidence is recorded in
[the WAV retirement report](measurements/2026-12-31-ffaudio-wav-retirement.md).
The same unsigned retirement-budget sign-off applies: the proposed budgets in
the performance report are not human-approved and remain a release gate.

### mpg123 retirement evidence

The retirement base revision for rollback is
`669e4b298ad1d0599a8e0f7c76f03fe2ff3a94d9`. Reverting the retirement commit, or
restoring `Input/mpg123`, its tests and build targets from that revision,
restores the legacy plugin and its `libmpg123.so` module. Legacy `MPG123`
configuration keys and the `[MPG123]` section remain preserved and are
migrated into `[ffaudio]` when its keys are missing; user settings and plugin
state stay available for rollback. MP3 tag editing remains decoder-free in
`Input/id3-edit.c` and `Input/id3v2-write.c` with `test-id3-edit`; those
writers are linked into ffaudio and drive the editable MP3 File Info dialog.
The legacy mpg123 File Info dialog retires with the plugin; other ffaudio File
Info views stay read-only.

The 2026-12-31
[MPEG equalizer comparison](measurements/2026-12-31-mpg123-eq-parity.md)
compares both decoders at matching physical frequencies and 32000, 44100 and
48000 Hz: bypass and flat settings preserve PCM, ±6 dB preamp stays within
0.0034 dB, stereo isolation leaves the silent channel at zero, and legacy
callback and native dB settings produce identical PCM hashes. At matching
physical frequencies the decoders differ by up to 13.91 dB because mpg123's
sample-rate-dependent fixed-bin spline places nominal band indices at
different frequencies; all 17 migrated Winamp presets therefore change
response. Those differences require explicit human approval and are not
approved by this retirement.

The 2026-12-31 [performance report](measurements/2026-12-31-ffaudio-performance.md)
covers the integrated legacy/ffaudio runs and proposed retirement budgets;
human budget sign-off remains open as a release gate, and pinned FFmpeg 6.1
measurements remain outstanding. The 2026-12-31
[package validation](measurements/2026-12-31-ffaudio-packages.md) records
passing ffaudio playback, equalizer and legacy-plugin checks in the native
stage, DEB, AppImage and strict Snap before retirement; this change removes
the obsolete `libmpg123.so` ABI assertion and adds staged absence checks.
Earlier format coverage includes MPEG Layers I/II/III, MPEG-in-WAV, VBR
duration and seeking, ID3/ICY metadata, malformed-input rejection, the
editable MP3 ID3 File Info dialog and read-only File Info fallbacks for other
formats. No MPEG-specific legacy test or decoder
dependency remains after retirement; zlib stays required by the player and
packaging dependencies are otherwise unchanged.

### Vorbis retirement evidence

Vorbis retired with rollback revision
`669e4b298ad1d0599a8e0f7c76f03fe2ff3a94d9`. Its comment writer and editable
File Info dialog remain linked into ffaudio, alongside the decoder-free MP3
ID3 writer and editor, and `[vorbis]` preferences stay preserved for rollback. The [Vorbis retirement report](measurements/2026-12-31-vorbis-retirement.md)
records the removed decoder files and `libvorbisfile` dependency, recorded
legacy ReplayGain/booster parity, comment write coverage, the equalizer
coverage change from no legacy EQ to ffaudio's native dB equalizer, the Ogg
HTTP startup fix (one delayed request, about 303 ms), and the remaining
budget and staged-package sign-off gates. Policy budgets and live-package
sign-off remain open review items rather than claimed evidence.
