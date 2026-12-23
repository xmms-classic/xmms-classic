# Shared local audio tags

`Input/audio-tags.h` is the read-only metadata boundary for playback, File
Info and the CoverViewerXP plugin. Consumers include only the plain C header;
FFmpeg headers and linkage remain private to the input-side provider module.

## API and ownership

`audio_tags_read_local(path, &tags)` reads metadata from one local regular
file. It returns `TRUE` when the file was recognized and opened, even when it
has no tags. On failure, or when the provider is unavailable, it returns
`FALSE` and leaves the output zeroed. Non-local URLs, directories, FIFOs,
missing files, malformed containers and unsupported formats fail this way.

The caller owns every string in `AudioTags` and frees it with
`audio_tags_clear()`, which also zeroes the structure. Fields have these
meanings and missing-value rules:

| Field | Source | Missing value |
| --- | --- | --- |
| `title`, `artist`, `album`, `genre`, `comment` | Container or stream tags | `NULL` |
| `artist` fallback | Album artist when no artist tag exists | `NULL` |
| `date` | Date or year tag text | `NULL` |
| `year` | Leading positive integer of `date` | `0` |
| `track` | Leading positive integer of the track tag | `0` |

Strings are UTF-8 copies. Empty tag values are treated as missing. The
provider never writes files, extracts artwork, starts playback or opens a
network resource; it restricts FFmpeg reads to the caller's local file
descriptor and denies secondary opens.

CoverViewerXP maps `title`, `artist`, `album`, `track` and `year` into the
display and lyrics lookup fields. Its existing native ID3, FLAC and Ogg
Vorbis parsers keep precedence, so artwork handling and their behavior stay
unchanged. The provider fills metadata when those parsers do not recognize
the file, covering Ogg Opus, MP4-family AAC and ALAC, ADTS AAC and WMA in
ASF. When the provider is absent, CoverViewerXP keeps the native parsers and
the filename fallback.

## Provider availability

`libxmms-audio-tags.so` is the optional provider module implementing tags
with FFmpeg. It recognizes those containers and codecs:

| Container | Accepted codecs |
| --- | --- |
| Ogg | Opus |
| MOV/MP4/M4A | AAC, ALAC |
| ADTS AAC (including leading ID3) | AAC |
| ASF | WMA v1/v2/Pro/Lossless/Voice |
| Monkey's Audio | APE |

`Input/audio-tags.c` loads the provider lazily with `GModule` and keeps the
handle private to the process. It looks for the installed module at
`$plugin_dir/libxmms-audio-tags.so`, then for the non-portable build-tree
module at `$build_dir/Input/libxmms-audio-tags.so`. Setting
`XMMS_AUDIO_TAGS_MODULE` overrides discovery; an empty value or a missing
module disables the provider. `audio_tags_provider_available()` reports the
resolved state. Calls are serialized and may run before or without playback.

Monkey's Audio fixture bytes are assembled by the test because FFmpeg decodes
APE but has no encoder; the fixture carries a valid APE v3.99 header and
APEv2 tag. The other fixtures are generated offline with the FFmpeg CLI.
