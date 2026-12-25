# Shared metadata fields for album artist, disc and composer

This extends [ADR 0012](0012-unified-ffaudio-input.md). The shared read-only
tag structures carry artist, title, album, track, year, date, genre and
comment today. Audacious exposes album artist, disc and composer from FFmpeg
metadata, while File Info and CoverViewerXP have no common place to keep them.

## Decision

Add three fields at the end of `InputTags` in `Input/input-tags.h` and
`AudioTags` in `Input/audio-tags.h`. Keeping them last preserves the offsets
and types of the existing fields.

| Field | Type | Missing value | Meaning |
| --- | --- | --- | --- |
| `album_artist` | `gchar *` | `NULL` | Album-level performer. |
| `disc` | `gint` | `0` | Leading positive disc number, without the total. |
| `composer` | `gchar *` | `NULL` | Composer or writer credit. |

`InputTags` borrows its strings and still uses `NULL` and zero for missing
values. `AudioTags` owns its strings and `audio_tags_clear()` frees all of
them. Both headers stay plain C without FFmpeg headers or linkage.
`xmms/plugin.h` and the input plugin vtable do not change.

`libxmms/titlestring.h` keeps its current `TitleInput` size, version and
format escapes. Existing title format consumers and prebuilt plugins keep the
same ABI, and the new fields add no title format placeholders. File Info adds
read-only Album Artist, Disc and Composer rows. CoverViewerXP stores the three
fields in `CvrTrackInfo`, fills them from its native parsers and the provider
fallback, and leaves cover discovery, title formatting and lyrics lookup
unchanged.

## Missing values and compatibility

Missing and empty tag values have one representation: strings are `NULL`,
numbers are zero. A zero-length or empty candidate is skipped while checking
keys; if no candidate remains the field is missing. String values are
validated as UTF-8. Valid text is copied unchanged; invalid byte sequences
become U+FFFD through `g_utf8_make_valid()`. Whitespace is not trimmed.

The artist fallback is preserved. `artist` uses the artist tag when it is
present and non-empty, otherwise it copies `album_artist`. `album_artist`
itself never falls back to `artist`. Existing date, year, track, genre and
comment handling keeps its current meaning.

`disc` uses the same numeric rule as track and year. Parse the leading decimal
integer with `g_ascii_strtoll()` and keep it when it is greater than zero and
at most `G_MAXINT`; otherwise store zero. Thus `2/3` becomes `2`, `+4` becomes
`4`, `12tracks` becomes `12`, and zero, negative, non-numeric and overflowing
values become `0`. The total disc count is discarded, not stored.

Keys come only from FFmpeg's metadata dictionary. For each field, try a fixed
list of keys, checking the format dictionary before the selected audio stream
dictionary for each key. `av_dict_get()` with no flags returns the first
matching entry in the dictionary's stored order, case-insensitively. An empty
candidate continues to the next key. The reader never splits or merges
container comment lists. FFmpeg demuxers may already have joined duplicate
Vorbis or FLAC comments with `;` or replaced duplicate MP4 atoms; the value
and order FFmpeg supplies are kept as they are. This makes duplicate handling
deterministic per FFmpeg dictionary content without a second merge policy.

## Native keys

FFmpeg converts most container keys to canonical names before the dictionary
is visible. The reader prefers the canonical name and keeps native aliases as
fallbacks:

| Field | Queried keys, first match wins | Vorbis/FLAC | MP4/M4A | ASF/WMA |
| --- | --- | --- | --- | --- |
| `album_artist` | `album_artist`, `albumartist`, `aart`, `wm/albumartist` | `ALBUMARTIST`, `ALBUM_ARTIST` | `aART` | `WM/AlbumArtist` |
| `disc` | `disc`, `discnumber`, `disk`, `wm/partofset` | `DISCNUMBER` | `disk` | `WM/PartOfSet` |
| `composer` | `composer`, `wm/composer`, `©wrt` | `COMPOSER` | `©wrt` | `WM/Composer` |

`av_dict_get()` matches keys case-insensitively, so `composer` also matches an
unconverted `COMPOSER` comment.

The metadata-only `libxmms-audio-tags.so` provider accepts ASF/WMA and
MOV/MP4 as before, and now also reads Ogg Vorbis and FLAC in addition to Ogg
Opus, ADTS AAC and Monkey's Audio. This adds metadata reads only. WMA playback
stays with `xmms-classic-tqz.7`, and the General plugin keeps no FFmpeg
headers or linkage.

## Consumers

| Consumer | Effect |
| --- | --- |
| `InputTags` and `Input/ffmpeg` | FFmpeg reads fill all three fields for AAC/ALAC, FLAC, Vorbis, MP3 and other shared inputs. `input_tags_title()` still maps only the old fields into `TitleInput`. |
| `AudioTags` and `Input/audio-tags.c` | The provider boundary exposes and clears the three fields; no FFmpeg type crosses it. |
| File Info | Adds Album Artist, Disc and Composer rows. Missing strings are blank and disc zero is blank. Disc displays only the leading number. |
| CoverViewerXP | `CvrTrackInfo` stores the fields. Native ID3 reads TPE2/TPOS/TCOM (and v2.2 TP2/TPA/TCM), FLAC and Ogg comments read the native keys, and provider fallback copies them. Lyrics lookup still uses artist and title, cover matching still uses artist, album and title, and title format tokens do not change. |
| Title formatting | `TitleInput` and its escapes are unchanged. Existing playlists and title formats keep their output. |
| Lyrics | `.lrc` lookup and parsing still use artist and title. The existing `artist` fallback continues to supply `album_artist` when no artist tag exists; the separate `album_artist` field does not replace a present artist. |

## Fixtures and verification

Tests generate all media offline with the FFmpeg CLI or deterministic FLAC
comment edits and byte-level MP4 and ASF duplicate edits from those files.
They cover Opus, Vorbis, FLAC, AAC, ALAC, ADTS, ASF/WMA and APE, Unicode
values, missing fields, artist fallback, malformed and overflowing disc
text, duplicate and empty comments (including duplicated MP4 ilst atoms and
ASF extended content descriptors, pinned to the replaced value FFmpeg
supplies), invalid UTF-8, malformed containers, File Info rows,
CoverViewerXP native and provider paths, and unchanged title formatting.
No binary fixtures or network access are used. The manual documents the new
read-only File Info rows and notes that title format placeholders are
unchanged.
