# Published ffaudio format matrix

This page publishes the supported containers, codecs, equalizer availability,
dependencies, license terms and tested limits for the ffaudio input plugin.
[ADR 0013](adr/0013-ffaudio-format-support.md) defines the independent
coverage rules and [ffaudio-migration.md](ffaudio-migration.md) records the
detailed investigation and fixture provenance. The active build is Meson only;
the historical Autotools inventory remains context in
[inventory/autotools-phase0.md](inventory/autotools-phase0.md).

## Default build and dependencies

The ffaudio plugin is enabled by default (also explicit with
`-Dffaudio=enabled`). Standard builds require FFmpeg 6.1 or newer because it
handles WAV, AAC/ALAC, MPEG audio, Vorbis and the other approved formats;
disable the plugin explicitly with `-Dffaudio=disabled` only for minimal
builds or rollback experiments. Packaging passes `-Dffaudio=enabled`
explicitly, and a profile configured without it can use
`meson configure build/<profile> -Dffaudio=enabled`. The legacy AAC, WAV,
mpg123 and Vorbis input plugins are retired; the Vorbis comment editor remains
behind the optional `-Dvorbis` feature. Selection claims local regular files
by content, not by suffix, and local metadata stays network-free. `http://`
and `https://` playback uses the shared bounded network transport. Minimal
builds disable ffaudio and the other optional inputs and verify that no FFmpeg
plugin, provider, helper artifact or retired legacy input is installed.

The build requires FFmpeg 6.1 API floors: libavformat >= 60.16.100,
libavcodec >= 60.31.102, libavutil >= 58.29.100 and libswresample >= 4.12.100.
CI tests FFmpeg 6.1 on Ubuntu 24.04 and FFmpeg 8.x on Ubuntu 26.04. Offline
tests also need the `ffmpeg` CLI, `ffprobe` and `glib-networking` for the
loopback HTTPS transport cases. The plugin links FFmpeg through the input
module only; the player and installed `libxmms` SDK keep no direct FFmpeg
linkage. No standalone FLAC, Monkey's Audio, WMA, Opus or other decoder
library is added; Opus decoding uses FFmpeg without a direct libopus
dependency. The retained Vorbis comment editor links libogg and libvorbis
inside the ffaudio plugin when available; libvorbisfile was removed with the
legacy decoder.

## License terms

XMMS Classic is GPL-2.0-or-later. The bundled Audacious ffaudio core and header
in `Input/ffaudio/third_party/audacious/` are GPL-2.0-or-later with the
preserved William Pitcock, Matti Hämäläinen and John Lindgren credits; see
[CONTRIBUTING.md](../CONTRIBUTING.md). The FFmpeg development and runtime
libraries are GPL version 2 or later on the supported systems. Packages that
enable ffaudio must inspect transitive licenses, notices, source obligations
and security rebuilds for the actual staged FFmpeg libraries. The project does
not bundle a FFmpeg fork or add a direct filter, device or scaling dependency.

## Supported container and codec pairs

Each row is an independently approved container and codec pair with its own
production policy entry, independent expectations and fixture checks. Clean
playback, seek, metadata, a playable trailing-data variation and malformed or
multichannel rejection are required for every pair. The `ffaudio` equalizer
uses the native decibel extension for every approved pair; the legacy column
records the behavior of the older specialized plugin when it still claims the
same file.

| Container (`demuxer`) | Codec | Channels | ffaudio equalizer | Legacy decoder equalizer | Tested limits and notes |
| --- | --- | ---: | --- | --- | --- |
| RIFF/WAV (`wav`) | `pcm_u8` | 1-2 | Native dB | None | 8-bit unsigned PCM; 256 KiB probe budget; 2 LSB clean tolerance |
| RIFF/WAV (`wav`) | `pcm_s16le` | 1-2 | Native dB | None | 16-bit little-endian PCM; 256 KiB probe budget |
| RIFF/WAV (`wav`) | `pcm_s24le` | 1-2 | Native dB | None | 24-bit little-endian PCM; 256 KiB probe budget |
| RIFF/WAV (`wav`) | `pcm_s32le` | 1-2 | Native dB | None | 32-bit little-endian PCM; 256 KiB probe budget |
| RIFF/WAV (`wav`) | `pcm_f32le` | 1-2 | Native dB | None | 32-bit float little-endian PCM; 256 KiB probe budget |
| RIFF/WAV (`wav`) | `pcm_f64le` | 1-2 | Native dB | None | 64-bit float little-endian PCM; 256 KiB probe budget |
| RIFF/WAV (`wav`) | `pcm_alaw` | 1-2 | Native dB | None | A-law PCM; 256 KiB probe budget |
| RIFF/WAV (`wav`) | `pcm_mulaw` | 1-2 | Native dB | None | mu-law PCM; 256 KiB probe budget |
| RIFF/WAV (`wav`) | `mp2` | 1-2 | Native dB | None | Frame granularity, duration from WAV header |
| RIFF/WAV (`wav`) | `mp3` | 1-2 | Native dB | None | Frame granularity in WAV; ffaudio is the sole MP3 equalizer after legacy retirement |
| Native FLAC (`flac`) | `flac` | 1-2 | Native dB | None | `fLaC` plus STREAMINFO; 4 MiB probe budget; exact lossless PCM |
| MPEG audio (`mp3`) | `mp3` | 1-2 | Native dB | None | 4 MiB probe budget; gapless trimming; MPEG-1/2/2.5 Layer III; local File Info opens the editable ID3 tag dialog |
| MPEG audio (`mp3`) | `mp2` | 1-2 | Native dB | None | 4 MiB probe budget; frame-rounded duration |
| MPEG audio (`mp3`) | `mp1` | 1-2 | Native dB | None | 4 MiB probe budget; deterministic Layer I fixture |
| AIFF/AIFC (`aiff`) | `pcm_s8` | 1-2 | Native dB | None | Big-endian signed 8-bit PCM; 256 KiB probe budget |
| AIFF/AIFC (`aiff`) | `pcm_s16be` | 1-2 | Native dB | None | Big-endian signed 16-bit PCM; 256 KiB probe budget |
| AIFF/AIFC (`aiff`) | `pcm_s24be` | 1-2 | Native dB | None | Big-endian signed 24-bit PCM; 256 KiB probe budget |
| AIFF/AIFC (`aiff`) | `pcm_s32be` | 1-2 | Native dB | None | Big-endian signed 32-bit PCM; 256 KiB probe budget |
| AIFF/AIFC (`aiff`) | `pcm_f32be` | 1-2 | Native dB | None | Big-endian 32-bit float PCM; 256 KiB probe budget |
| AIFF/AIFC (`aiff`) | `pcm_f64be` | 1-2 | Native dB | None | Big-endian 64-bit float PCM; 256 KiB probe budget |
| AIFF/AIFC (`aiff`) | `pcm_alaw` | 1-2 | Native dB | None | A-law AIFC; 256 KiB probe budget |
| AIFF/AIFC (`aiff`) | `pcm_mulaw` | 1-2 | Native dB | None | mu-law AIFC; 256 KiB probe budget |
| WavPack (`wv`) | `wavpack` | 1-2 | Native dB | None | `wvpk` magic; 256 KiB probe budget; APEv2 tags; late error bounded to the clean sample count |
| Musepack SV7 (`mpc`) | `musepack7` | 2 (always stereo) | Native dB | None | `MP+` version 0x07/0x17; 256 KiB probe budget; one 24 ms frame seek tolerance |
| Musepack SV8 (`mpc8`) | `musepack8` | 1-2 | Native dB | None | `MPCK` stream header; 256 KiB probe budget; one 24 ms frame seek tolerance |
| AC-3 (`ac3`) | `ac3` | 1-2 | Native dB | None | 256 KiB probe budget; syncword bitstream ID 1-10; 16 S16 LSB after decoder-reset seek; 313-byte trailing error bounded to final frames |
| E-AC-3 (`eac3`) | `eac3` | 1-2 | Native dB | None | 256 KiB probe budget; syncword bitstream ID 16+; same seek and trailing-data limits as AC-3 |
| Monkey's Audio (`ape`) | `ape` | 1-2 | Native dB | None | `MAC ` header versions 3.80-3.99; 8/16/24-bit; 256 KiB probe budget; silent fixtures prove counts, duration, seek and controls |
| ASF/WMA (`asf`) | `wma1` | 1-2 | Native dB | None | 4 MiB probe budget; validated ASF header tree; 1024-frame shortfall, 50 ms duration slack, 8192-frame seek alignment |
| ASF/WMA (`asf`) | `wma2` | 1-2 | Native dB | None | Same ASF limits as WMA v1; encryption, video and unsupported WMA variants rejected |
| Ogg (`ogg`) | `vorbis` | 1-2 | Native dB | Retired (had no EQ) | 256 KiB probe budget; up to 1024 decoded frames shortfall from final-block dropping; trailing garbage rejected or bounded; local File Info keeps the comment editor; HTTP startup reuses buffered response data |
| Ogg (`ogg`) | `opus` | 1-2 | Native dB | None | 256 KiB probe budget; `.opus`/`.ogg`/`.oga` selected by content; pre-skip and end trim yield exact 48 kHz samples; reported duration subtracts pre-skip; chained streams concatenate; unknown duration reports unknown; OpusHead output gain and ReplayGain apply once with EQ preamp and bypass; OpusTags metadata; Ogg FLAC rejected |
| MP4 family (`mov`) | `aac` | 1-2 | Native dB | Legacy AAC retired; had no EQ | Validated box tree and brands; 2 LSB clean, up to 128 S16 LSB on seek flush; DRM/video rejected |
| MP4 family (`mov`) | `alac` | 1-2 | Native dB | Legacy AAC retired; had no ALAC EQ | Lossless exact PCM; same MP4 structural and video limits as AAC |
| ADTS (`aac`) | `aac` | 1-2 | Native dB | Legacy AAC retired; had no EQ | 256 KiB probe budget; optional ID3v2 at most 32 KiB; duration/bitrate unknown; up to 2047 frames priming/padding |

The plugin rejects signed 8-bit and big-endian/RIFX WAV variants, MPEG Layer I
in WAV, Ogg FLAC, MOV/QuickTime brands, compressed or little-endian AIFF
codecs outside the approved AIFC entries, Monkey's Audio versions outside
3.80 through 3.99 and unsupported bit depths, WMA Pro, WMA Lossless and WMA
Voice playback, other codecs, more than two channels, malformed or unrelated
data, and URI or network paths in the local reader.
Decode-only pairs remain outside the matrix without reproducible offline
fixture provenance. Intentional exclusions and the reference decoder evidence
are recorded in [ffaudio-migration.md](ffaudio-migration.md) and
[TESTING.md](TESTING.md#generated-audio-fixtures).

## Equalizer availability by decoder

The equalizer contract is the installed `get_iplugin_eq_db_v1` input extension
with native decibel gains from -12 to +12 dB and a permanent legacy
`InputPlugin.set_eq` fallback for older hosts. Command and control protocol
signatures remain in legacy units.

| Decoder or plugin | Claims | Native dB extension | Legacy fallback | Equalizer behavior and limits |
| --- | --- | --- | --- | --- |
| ffaudio (FFmpeg input, `libffaudio.so`) | Every approved pair above plus HTTP/HTTPS streams | Yes | Yes, converts legacy units and preserves parity | Preamp amplitude plus ten Q=1 peaking filters at 31.25, 62.5, 125, 250, 500, 1k, 2k, 4k, 8k and 16k Hz; bands at or above half the source rate bypass; independent filter history per stereo channel; ReplayGain applies before visualization and EQ; nominal frequencies only |
| vorbis (legacy Vorbis input) | Retired; ffaudio claims Ogg Vorbis | No | Not present | Legacy plugin had ReplayGain but no equalizer callback; ffaudio adds native dB EQ while keeping ReplayGain and booster distinct from the EQ preamp |
| cdaudio, mikmod, tonegen | CD, tracker and synthetic inputs | No | Not present | No equalizer callback; reports `EQ UNAVAILABLE:` |

The legacy AAC input plugin has been retired. AAC in MP4, ALAC and ADTS AAC
are decoded only by ffaudio, so all three now report native decibel equalizer
availability instead of the former `EQ UNAVAILABLE:` from the legacy plugin.
AAC equalizer tests compare bypass with unprocessed playback and verify an
enabled migrated decibel curve changes the decoded audio at the same length.

WAV equalizer availability changed with retirement: the legacy WAV input had
no equalizer callback and reported `EQ UNAVAILABLE:`, while ffaudio now
handles WAV with the native decibel equalizer and legacy callback fallback.
The `test-ffaudio-wav` bypass case matches unprocessed WAV playback exactly,
and the migrated curve case applies a legacy-unit band through the callback
and checks the expected 6 dB response.

The legacy mpg123 input retired with the MPEG parity evidence in
[the mpg123 equalizer parity report](measurements/2026-12-31-mpg123-eq-parity.md).
Its sample-rate-dependent spectral-bin equalizer differs from ffaudio's
nominal Q=1 filters by up to 13.91 dB at matching physical frequencies; the
migrated preset response changes still require explicit human approval.

The shared FFmpeg output path runs decoded samples through ReplayGain, then
the visualization tap, then the ten-band equalizer, and quantizes to S16 once
before `write_audio`. ReplayGain defaults to off. Offline tests cover native dB
gains, clipping, per-channel stereo isolation, bypass, mono, visualization
before effects, legacy callback parity, all Winamp presets, recorded legacy
Vorbis ReplayGain/booster ratios, Vorbis equalizer with ReplayGain, Vorbis
equalizer bypass and nonzero preamp distinct from ReplayGain and booster, and
Opus header gain with ReplayGain and nonzero EQ preamp, including bypass
preservation. The coverage change for Vorbis is that the retired legacy
plugin had no equalizer callback; ffaudio adds the shared native dB equalizer
and preamp without changing ReplayGain or booster math. The pre-retirement
MPEG comparison at matching physical frequencies and several sample rates is
recorded in [the mpg123 equalizer parity report](measurements/2026-12-31-mpg123-eq-parity.md);
the changed preset responses still need explicit human approval.

## Tested limits and tolerances

The fast policy matrix runs 48 kHz one-second fixtures in the expected mono or
stereo layout, with target clean PCM within 2 S16 LSB of the local FFmpeg CLI.
Checks cover exact PCM, a 500 ms seek (900 ms for SV7), expected metadata,
playable trailing-data variation, and rejection of six-channel or truncated
inputs. Seek tolerance allows 2048 frames of codec packet alignment, 4096
frames for Musepack and 8192 frames for ASF/WMA, plus the recorded AAC 128 LSB
and AC-3/E-AC-3 16 LSB decoder-reset allowances. ADTS, AC-3 and E-AC-3 have no
container duration or bitrate and report unknown values; frame padding or
encoder priming can add up to the documented frame bounds. WMA v1/v2 report
1.001 s from the ASF header and decode with an 896-sample frame-granularity
shortfall. FLAC coverage includes 16-bit mono/stereo and 24-bit mono rounding;
other source sample depths and sample rates remain outside the tested claim.
WAV coverage includes known 12-bit left-aligned samples, extensible PCM and
float, float32/64 rounding, standard A-law/mu-law decode values, malformed
header rejection or bounded metadata and EQ bypass/migrated-curve playback.
Vorbis decoding stays bounded within the final-block shortfall, rejects
trailing garbage or truncated pages, keeps the exact container duration, and
opens loopback HTTP with one delayed response request. Local Vorbis File Info
uses the retained comment editor; replaying the same tag round trips and
ReplayGain validation is covered offline. Local MP3 File Info uses the
decoder-free ID3v2.3/2.4 and ID3v1 writers, including ID3v1 removal, and
reopening edited fields; other formats remain read-only. HTTP and HTTPS radio
streams support optional stream-to-disk saving of the decoded audio body with
ICY metadata excluded and collision-safe names; the staged loopback check is
`tools/verify-staged-radio.py STAGE`, with results in
[the workflow parity report](measurements/2026-12-31-workflow-parity.md).
Opus decodes exact one-second mono and stereo samples after pre-skip and end
trim, reports 1000 ms after subtracting pre-skip, concatenates chained streams
(a two-chain fixture decodes 96000 frames while reported duration stays the
first chain), and reports unknown duration without overflow when audio page
granules are zero. Trailing Opus bytes keep tags and PCM; truncated streams,
six-channel Opus and Ogg FLAC are rejected. Every local fixture is generated
offline or written deterministically; no personal media or binary fixture
files are committed.

## CI and staging contract

Meson-enabled jobs configure with `-Dffaudio=enabled`, run the fast audio
selection and the independent `test-ffaudio-format-policy` contract, reject
missing required cases, duplicate TAP identities, unlisted exact cases and
every unexpected test or TAP skip, then install to a temporary stage with
`meson install`. Staging verifies the installed player and SDK,
`libffaudio.so` equalizer exports, the legacy `get_iplugin_info` exports, the
absence of the retired `libwav.so`, `libmpg123.so` and `libvorbis.so`
plugins, the audio tag provider, the installed `get_iplugin_eq_db_v1` header
declaration, and no FFmpeg linkage in the player or `libxmms` SDK. The staged
ffaudio plugin keeps Vorbis comment editing private to the input module when
the editor is built. Minimal jobs disable the optional plugins, accept only
their documented unavailable-feature skips, and verify the staged install
omits the FFmpeg plugins, provider, helper artifacts and retired legacy
inputs. The pinned `ci-noble` image build runs the same enabled and minimal
checks. Offline source archive verification enables the plugin, checks the
source archive includes the ffaudio policy and format documentation, stages
the plugin, verifies its exports and linkage, and checks the player and SDK
remain free of FFmpeg.
