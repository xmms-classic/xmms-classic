# Equalizer gain migration

XMMS Classic now measures equalizer gain in decibels. [ADR
0019](../adr/0019-equalizer-gain-in-decibels.md) records the decision and its
compatibility rules. The inventory first section is preserved as the
pre-change record at `65e91beeebcdf62841efc9935d64e40d4d81a842`; the sections
after it describe the integrated implementation, contracts, verification
evidence and limitations.

## Pre-change inventory

This table describes XMMS Classic before the migration, at
`65e91beeebcdf62841efc9935d64e40d4d81a842`.

| Path | Pre-change behavior |
| --- | --- |
| `xmms/main.h`, `mainwin_config.c`, `config_save.c`, `config_persist.c` | `Config` holds the preamp and ten floats. The `[xmms]` keys are `equalizer_preamp` and `equalizer_band0` through `equalizer_band9`. The player saves snapshots through an ordered writer. |
| `libxmms/configfile.c`, `xmms_paths.h` | Read and write numeric text and resolve the user profile. The preset writer can truncate an existing file before the replacement is complete. |
| `xmms/eq_state.c`, `eq_state.h`, `equalizer.c`, `equalizer_window.c` | Normalize, capture and apply curves, notify the active input and redraw. Even a programmatic gain passes through slider rounding and center snapping. |
| `xmms/eq_slider.c`, `eq_slider.h`, `equalizer_internal.h`, `equalizer_keys.c` | Store widget positions, handle pointer and keyboard input, and format gain feedback. The wheel and keys move two pixels per step. |
| `xmms/eq_graph.c`, `skin.c`, `defskin/eqmain.xpm` | Draw a spline and a separate preamp line. The default atlas paints the gain scale and frequency labels. External skins can supply their own markings. |
| `xmms/eq_presets.c`, `eq_presets.h` | Read and write the manual and automatic stores, standalone curves and Winamp exports. The store indexes named sections with `[Presets] PresetN`. Each curve has `Preamp` and `Band0` through `Band9`. |
| `xmms/eq_presets_group.c`, `eq_presets_winamp.c` | Recognize historical seed curves, maintain groups, create Winamp defaults and decode Winamp records. Single and bulk imports disagree on the preamp divisor. |
| `xmms/eq_presets_ui.c`, `eq_presets_files.c`, `eq_presets_manage.c`, `eq_presets_dialog.c`, `eq_presets_group_list.c` | Select curves, load or export files, assign groups and edit the store. The menu matches presets by rounded position. |
| `prefs/prefs_equalizer.c`, `xmms/playlist_notify.c` | Preferences controls the file naming rules. Playback tries the track file, directory file, auto preset and named Default preset in that order. |
| `libxmms/xmmsctrl.h`, `xmmsctrl_eq.c`, `ctrlproto.h` | Public `xmms_remote_get_eq` and `xmms_remote_set_eq` carry eleven native floats in legacy units, preamp first. The `_preamp` and `_band` variants address individual controls. |
| `xmms/controlsocket.c`, `controlsocket_actions.c` | Serve reads and apply writes. The older `CMD_GET_EQ_DATA` and `CMD_SET_EQ_DATA` commands are stubs. Window visibility and EQ activation are separate. |
| `xmms/plugin.h`, `pluginenum.c`, `input.c`, `input.h` | Resolve the input descriptor and call `set_eq(on, preamp, bands)` for a playing input that supports it. Both the preamp and ten indexed floats use legacy units. |
| `Input/mpg123/mpg123.c`, `equalizer.c`, `layer3.c` | Build and apply Layer III spectral multipliers. Other MPEG layers do not use this path. |
| `Input/ffaudio/plugin.c`, `equalizer.c`, `equalizer.h` | Convert legacy units before calculating preamp amplitude and peaking filter coefficients. Each band shares its history across stereo channels. |
| `Input/input_plugin.map`, `tests/test-abi-compat.sh`, `tests/input-harness.c`, `tools/audio-library.c`, `tools/bench-input.c` | Restrict exports, load modules and exercise callbacks outside the player. The benchmark's `--eq` calls the legacy callback. The player CLI has no gain option. |
| `po/xmms.pot`, `po/*.po`, `docs/manual.md`, `docs/architecture/processing-pipeline.md`, `docs/ffaudio-benchmarks.md` | Translate slider names and describe operation, decoder ownership and earlier measurements. Preserve the units of historical trials. |

## Implementation map

| Area | Modules | Integrated behavior |
| --- | --- | --- |
| Gain contract | `xmms/eq_gain.c`, `eq_gain.h` | Native gain range −12 to +12 dB; zero is unity; legacy conversion and clamping; NaN and infinity rejected. |
| Store format | `xmms/eq_store_format.c`, `eq_store_format.h`, `libxmms/configfile.c` | `db-v1` markers, strict finite numeric reads, `%.9g` float writes, one-time `.pre-db-v1.bak` backups and atomic fsync/rename writes. |
| Configuration migration | `xmms/config_eq.c`, `config_eq.h`, `config_save.c`, `config_persist.c`, `config_persist_file.c`, `mainwin_config.c` | Marker detection, legacy conversion, directory `flock` plus in-process lock, merge and conflict handling, ordered async writer with retry and shutdown flush. |
| Preset stores | `xmms/eq_presets_store.c`, `eq_presets_store_io.c`, `eq_presets_store_internal.h`, `eq_presets.c`, `eq_presets_files.c` | Async manual and automatic stores, queued snapshots, migration backups, unknown-format protection, damaged-record recovery, memory-only external presets. |
| Winamp codec and seed | `xmms/eq_presets_winamp.c`, `eq_presets_group.c` | Shared validated EQF codec, exhaustive byte round trip, 17 fresh-store seed curves from verified Winamp bytes, historical Dave King group matching kept separate. |
| State and presentation | `xmms/eq_state.c`, `eq_slider.c`, `equalizer_keys.c`, `eq_graph.c`, `eq_display.c`, `eq_display.h`, `defskin/eqmain.xpm`, `po/*.po` | Full-precision native state, 50-pixel/0.48 dB slider, 0.96 dB steps, signed one-decimal feedback, decoder or nominal frequency labels, unavailable indication, updated graph and default skin markings. |
| Input dispatch | `xmms/plugin.h`, `input.c`, `input.h`, `input_eq_db.c`, `input_eq_db.h`, `Input/input_plugin.map`, `Input/ffaudio/eq_db.c` | Public `get_iplugin_eq_db_v1` contract in the installed `xmms/plugin.h`; optional lookup with synchronized frequency-snapshot validation, clamp before dispatch, setter failure propagation, permanent legacy `InputPlugin.set_eq` fallback and unchanged `InputPlugin` layout. The legacy mpg123 adapter retired with its plugin. |
| Decoders | `Input/ffaudio/equalizer.c`, `equalizer.h`, `eq_db.c`, `plugin.c` | Native dB processing in FFmpeg with nominal frequencies and per-channel filter history. The retired mpg123 decoder reported sample-rate-dependent bin frequencies; see [the retirement comparison](../measurements/2026-12-31-mpg123-eq-parity.md). |
| Remote control | `xmms/controlsocket.c`, `controlsocket_actions.c`, `libxmms/xmmsctrl_eq.c`, `ctrlproto.h` | Unchanged wire commands and client signatures in legacy units; finite values clamp; any non-finite gain rejects the whole update. |
| Tests and harnesses | `tests/test-eq-*`, `test-input-eq-db`, `test-controlsocket-eq`, `test-equalizer-*`, `test-ffaudio-eq*`, `test-installed-headers.sh`, `test-keyboard-shortcuts`, `test-abi-compat.sh`, `tests/fixture-eq-plugin.c`, `tests/eq-store-migration-support.c`, `tools/bench-input.py` | Cover conversion, migration, concurrency, Winamp bytes, plugin dispatch, decoder responses, UI interaction, golden pixels and benchmarks. |

## Contracts

### Units and conversion

The native contract stores decibels in `gfloat` from −12 to +12 dB; zero dB is
unity gain. A legacy XMMS value converts with
`db = legacy × 20 × log10(2) / 10` (`0.6020599913279624` per legacy unit) and
clamps to the native range. Converting back divides by the same factor, so a
saturated legacy control loses up to 0.0412 dB; +20 legacy writes and reads
back about +19.9316. Non-finite values are rejected. An invalid individual
gain in `config` logs a warning and becomes zero dB.

Saved gains use `%.9g` text so full `gfloat` precision survives save and reload.
Curve comparison for preset selection uses a 0.001 dB tolerance per control.
Programmatic state and remote finite inputs keep stored precision; only the
slider knob position is rounded for display.

### Format markers, migration and recovery

The markers are `[xmms] equalizer_gain_format=db-v1` in `config` and
`GainFormat=db-v1` in `[Presets]` of `eq.preset` and `eq.auto_preset`, or in
`[Equalizer preset]` for a standalone preset. An absent marker means legacy
XMMS units. An unknown marker warns, leaves the affected gains and marker
unchanged, and allows unrelated settings to be saved. A preset store with an
unknown marker is not rewritten automatically.

Application-owned files (`config`, `eq.preset`, `eq.auto_preset`) are copied
once to `<file>.pre-db-v1.bak` before their first migration. An existing
regular backup is preserved; a non-regular path at the backup name fails the
migration safely. Writes use a temporary file, fsync, rename and parent fsync.
Writers locking the profile directory coordinate through `flock`, and the
in-process config file lock serializes local readers and writers. A config
migration re-reads the current file under the lock: independent edits merge,
a newer curve is preserved, and conflicts keep the saved curve with a debug
diagnostic. The format marker and all eleven gains share one edit order from
acceptance through retries, reversed saves and first-use migration; a stale
migration snapshot keeps the already converted curve and the original backup
without double conversion. The accepted curve is reconciled into live equalizer
state on the main loop without creating a new edit, separately from conflict
reporting, so a later save cannot replay the losing curve.
A preset migration re-reads the current file and keeps it when it already
carries `db-v1` or a newer curve, while leaving the original backup intact.

If backup creation or replacement fails, the error is reported, the original
file remains in place, and converted values stay in memory; a later retry or
shutdown flush can complete the migration. Config and preset writers run off
the GTK and audio threads, replace queued snapshots with newer edits, retry with
bounded backoff and report pending failures on flush and shutdown. Successful
merges and curve conflicts produce only opt-in debug diagnostics; save and
journal failures remain visible errors with manual Retry during play and while
quitting.

Missing gains default to zero in `config` and preset stores. A partial
standalone preset changes only the controls present and leaves the rest
unchanged; a preset with any invalid gain is rejected. Empty or invalid
auto-load files are skipped so loading continues to the next candidate. A
damaged preset store recovers its valid records in memory, marks missing index
slots damaged, logs each ignored record, does not migrate automatically, and
does not create a backup on load. External preset files are converted in memory;
only an explicit save replaces one, and those exports write off the GTK thread
and report failure asynchronously.

### Winamp codec and seed

Winamp library files use the 31-byte `Winamp EQ library file v1.1` header,
257-byte names and eleven gain bytes per record (ten bands followed by
preamp). The header and every record are validated before the current curve
or store changes. Bytes above 63, empty names, truncated names and missing
trailing records reject the whole file. Loading applies the first record;
importing adds every record atomically; exporting writes one record when the
filename ends in `.eqf` in any letter case.

Byte 31 decodes to 0 dB; other bytes decode as
`(31.5 − byte) × 12 / 31.5`. Encoding maps zero to 31 and otherwise rounds
`31.5 − dB × 31.5 / 12` to the nearest integer with ties away from zero. Byte
32 is about −0.1905 dB. All 64 byte values survive decode and encode.

Fresh stores with no saved library receive 17 seed curves decoded from the
verified Winamp 5.111 Build 143 bytes, using the historical names and the
Winamp group. Once seeded, they are ordinary user presets; edits and deletions
persist and deletions are not recreated. Existing legacy stores are converted
as user data and never replaced by the seed. Historical Dave King curves are
matched only to assign the Winamp group to old ungrouped stores; curve
comparison for preset selection remains the separate 0.001 dB check.

### Input extension and compatibility

The host looks up an optional `get_iplugin_eq_db_v1` symbol on the loaded input
module. The extension descriptor and symbol are declared in the installed
`xmms/plugin.h` header. A returned `XmmsInputEqDbV1` is accepted only when its
magic, version, structure size and plugin descriptor match, its setter is
present, and its `get_band_hz` callback returns ten finite positive band
frequencies through a synchronized snapshot. Otherwise the host falls back to
`InputPlugin.set_eq` in legacy units. ffaudio exports the extension and keeps
`set_eq` for older hosts; the legacy mpg123 plugin exported both until
retirement; `InputPlugin` layout, its
`set_eq` offset and existing exported symbols are unchanged. The installed
`xmms/plugin.h` keeps the existing declarations and adds the optional extension
types and lookup signature. Other inputs still export only `get_iplugin_info`.
A staged-install test compiles a sample extension and consumer against the
installed headers.

Native dB updates clamp finite gains to ±12 dB and reject any NaN or infinity
before calling the input, and propagate a false return from the native setter. The legacy `set_eq` path converts clamped dB values
to legacy units. The older control socket commands keep their wire signatures,
packet ordering and acknowledgements. `CMD_SET_EQ`,
`CMD_SET_EQ_PREAMP` and `CMD_SET_EQ_BAND` convert legacy floats, clamp finite
values and reject the whole update with `pkt->rejected` if any value is
non-finite, leaving the curve unchanged. `CMD_GET_EQ` returns the converted
legacy floats with preamp first. `CMD_GET_EQ_DATA` and `CMD_SET_EQ_DATA` remain
stubs and acknowledge as before.

### Playback and presentation

Before retirement, the mpg123 decoder added preamp dB to each band,
interpolated between the ten band positions with a cubic spline and converted
each fixed spectral bin to a
gain of `10^(dB/20)`. Its reference bins are 0, 4, 8, 16, 26, 78, 157, 313,
366 and 418; bins above 418 reuse bin 417. While playing, the reported band
frequency is `bin × sample_rate / 1152` (half that spacing for band 0), or the
nominal octave frequency when no rate is known; the host reads it through a
synchronized snapshot callback. Only Layer III uses this path.

The FFmpeg input applies preamp as `10^(dB/20)` and cascades the Q=1 peaking
filters at 31.25, 62.5, 125, 250, 500, 1000, 2000, 4000, 8000 and 16000 Hz
whose band is nonzero and below half the sample rate. Zero-dB and
above-Nyquist bands are recorded as identity coefficients but omitted from the
per-sample active-band loop, so flat or partly flat curves produce the same PCM
without running identity filters. Each channel has independent filter history.
A curve with no active bands and unity preamp returns from the processor
unchanged, and the FFmpeg write path skips its equalizer copy and quantization
for that flat unity case. A nonzero preamp with no active bands still scales
samples through the processor. The legacy callback converts legacy controls to
dB and uses the same path, preserving older hosts. The measured flat-active
result is in [the zero-dB band skip report](../measurements/2027-01-01-eq-zero-band-skip.md).

The equalizer slider travels 50 pixels at 0.48 dB per pixel, snaps drag
positions 24–26 to 0 dB, preserves the pointer's grab offset and rounds only
the knob position. The wheel and equalizer keys move 0.96 dB per step.
Feedback shows signed gain to one decimal place, for example
`EQ: 1KHZ: +3.0 DB`; during playback with a native decoder it reports the
decoder's frequency reference, otherwise the nominal octave label. When the
playing input cannot equalize, feedback begins `EQ UNAVAILABLE:`. The graph
maps the requested settings to its range and draws a separate preamp line. The
default skin markings use the decibel scale and octave frequencies; external
skins are untouched. Translations include the updated labels and messages.

## Processing order and frequency response

```text
Retired mpg123 Layer III
  spectral coefficients → interpolated EQ → synthesis → visualization and output

Current FFmpeg input
  decoded samples → ReplayGain → visualization tap → EQ → output quantization

Audacious core
  visualization and effects → EQ → software volume → optional soft clipping
```

The retired mpg123 decoder added the preamp to each band before cubic
interpolation. Its reference bins were 0, 4, 8, 16, 26, 78, 157, 313, 366
and 418. Bins 418 through 575 reused bin 417. Changing the sample rate changed
the frequency corresponding to a bin.

FFmpeg cascades ten peaking filters with a quality factor of 1. The centers in
Hz are 31.25, 62.5, 125, 250, 500, 1000, 2000, 4000, 8000 and 16000. Filters at
or above half the sample rate are bypassed. Neighbors overlap. Its preamp uses
an amplitude multiplier. The peaking coefficients use `10^(dB/20)` for the
linear gain and its square root `A` internally, matching the requested gain in
decibels at the filter center.

The legacy AAC, WAV, mpg123 and Vorbis input plugins are removed from the
current tree (the removals are integrated on the branch with release approval
gates still open), so AAC in MP4, ALAC, ADTS AAC, WAV, MPEG audio and
local/network Ogg Vorbis use ffaudio's native decibel equalizer and no longer
report `EQ UNAVAILABLE:`. The legacy CD,
MikMod and tone inputs have no equalizer callback, so which plugin claims a
track still affects the response and availability of EQ for the remaining
legacy formats. For Vorbis, ReplayGain, anticlip and the booster stay on the
pre-equalizer gain path and remain separate from the EQ preamp; Vorbis tests
cover bypass, a nonzero preamp and the recorded legacy ReplayGain/booster
ratios. The MPEG equalizer response differences are recorded in the mpg123
equalizer parity report and remain subject to explicit human approval.

## Upstream comparison

The [Audacious core](https://github.com/audacious-media-player/audacious/tree/17f55ed4d574705b0b7dda5e48b09cf539ce81c9/src)
files `libaudcore/equalizer.h`, `equalizer.cc`, `equalizer-preset.cc`,
`output.cc`, `libaudgui/equalizer.cc` and `libaudqt/equalizer-qt.cc`
match release 4.6.2 at `929e89da11e0b71062d8ed7af41f58605008ce52`.
The [plugin sources](https://github.com/audacious-media-player/audacious-plugins/tree/b732da7cdb474c85e9e32d7dcf6446709e22c168/src)
`eq-slider.cc`, `eq-graph.cc` and `equalizer.cc` under `skins` and
`skins-qt`, plus `skins-data/Skins/Winamp2.9`, match the plugin release
at `419f26c28cdf430f4af2d9f659befcc3474aeae5`.

In 2008 Audacious [removed a temporary 12/20 conversion](https://github.com/audacious-media-player/audacious/commit/4892bab31d7b48c22e330e0b95f2d1baf812498e)
when it changed slider travel to ±12 dB. The old configuration keys stayed
in place. Its [2010 change to octave spacing](https://github.com/audacious-media-player/audacious/commit/dc4ea2c4c584515164828828faabbed940b322b4)
addressed uneven filter overlap. Historical Winamp bitmaps still show
the old frequencies. Audacious uses a different filter design and adds
preamp to each band. Moving EQ to the XMMS Classic output path would also
change visualization timing and could apply EQ twice with external inputs.

The Winamp 2.9 artwork has no verified redistribution grant in the
inspected files. The default atlas was edited in place; no upstream skin code
or artwork is required for this migration. The GTK and Qt skin source files
specify GPL-3.0-only.

The [Winamp library preserved by Webamp](https://github.com/captbaritone/webamp/blob/4290b3102ee815deb5c58726098a486c339ba076/presets/winamp.q1)
matches the 17 names and 187 numerical values in Winamp 5.111 Build 143.
All preamps are byte 31. Fresh stores seed from these verified bytes. [Dave
King's conversion](https://wiki.daveking.com/index.php?title=XMMS_Equalizer_Presets_from_WinAmp&oldid=2359)
passed through XMMS 1.2.10's sliders, which collapsed 11 nonzero bands to zero.
For example, the original Pop band at index 5 is byte 34, about −0.9524 dB. An
existing zero stays zero during migration. The available library's exact file
lineage is unverified.

## Implementation and verification order

1. Pin the source comparison, inventory and compatibility rules above.
2. Test the shared conversion contract and the state interface in
   `test-eq-state`. A migrated finite gain must agree within 0.0001 dB
   before clamping. Preserve float precision across save and reload.
3. Exercise versioned readers, asynchronous backup and replacement,
   failure recovery and two writers sharing a temporary profile. Cover
   `test-config-persist`, `test-equalizer-presets`, `test-eq-preset-incomplete`,
   `test-eq-preset-helpers` and `test-eq-preset-groups`.
4. Verify native and legacy plugin dispatch, export allowlists and
   control socket ordering with old and new peers. Keep both directions
   of each compatibility boundary covered.
5. Switch the state and both decoders together once their adapters are
   available. Use low-amplitude signals to measure unity, 3.981072× and
   0.251189× at 0, +12 and −12 dB. Test combined gains and clipping
   separately. Each saturated legacy control loses up to 0.0412 dB.
6. Isolate FFmpeg filter history per channel in a separate change. In
   `test-ffaudio-eq`, inject a 0.5 impulse on each side of a 48 kHz stereo
   stream with a 1 kHz boost of 6.0206 dB. The other side must stay silent
   across buffer boundaries. Check mono, bypass and ReplayGain interaction
   in `test-ffaudio-vorbis`. Compare responses at the same physical
   frequencies and multiple sample rates before any decoder retirement.
7. Exercise all 64 Winamp bytes, malformed later records, single and bulk
   handling and all 17 seed curves in `test-equalizer-presets` and
   `test-eq-winamp-defaults`. Check attribution and licensing before
   incorporating data.
8. Verify keyboard, wheel, pointer, snapping, precise programmatic changes,
   decoder feedback and translations in `test-equalizer-window` and
   `test-keyboard-shortcuts`.
9. Review `test-golden-parity` at 1×, 2× and 3× for normal and shaded
   windows. Include non-flat curves and third-party skins. Confirm only
   intended markings change in the flat baseline.
10. Run the Meson integration checks and compare equivalent benchmark
    workloads. Publish migration, restore and downgrade guidance with the
    updated manual, public contracts and changelog.

## CI coverage

The enabled Meson jobs run `test-ffaudio` with the native dB and stereo
isolation suites, expected `get_iplugin_eq_db_v1` plugin exports, the permanent
legacy callback fallback, all Winamp presets and ReplayGain combined with EQ.
They also run the independent `test-ffaudio-format-policy` contract and reject
missing required cases, unlisted exact cases and unexpected test or TAP skips.
Staged installs verify the `libffaudio.so` exports, the absence of the
retired `libaac.so`, `libwav.so`, `libmpg123.so` and `libvorbis.so`, and the
installed `xmms/plugin.h` declaration. Minimal jobs confirm ffaudio and the
retired AAC/WAV/MPEG/Vorbis decoders are omitted. The
published equalizer availability by decoder is in
[ffaudio-formats.md](../ffaudio-formats.md#equalizer-availability-by-decoder).

## Verification evidence

These local checks were run on the integration tip with GCC 15.3.0, Meson
1.10.1, FFmpeg 8.1.2, Xvfb and the default host environment. The migrated tests
are registered in `tests/meson.build` and `tests/expected-inventory.json`.

| Check | Command | Result |
| --- | --- | --- |
| Focused equalizer, store, ABI and socket tests | `just test test-abi-compat test-config-persist test-controlsocket-eq test-eq-display test-eq-preset-groups test-eq-preset-helpers test-eq-preset-incomplete test-eq-presets-isolation test-eq-state test-eq-store-migration test-eq-winamp-codec test-eq-winamp-defaults test-equalizer-presets test-equalizer-window test-input-eq-db test-keyboard-shortcuts test-eq-presets-popup test-golden-parity` | Passed 18/18 after correcting the keyboard gain test's stale legacy-unit expectation |
| Integration suite (debug profile) | `meson test -C build/debug --no-rebuild --suite integration --print-errorlogs` | Passed 74, failed 0, skipped 9 (the documented opt-in ffaudio and Vorbis tests disabled in the debug profile) |
| FFmpeg-enabled profile build and fast audio suite | `sh tools/ffmpeg-build-check.sh enabled build/audio-enabled 8` | Build passed; `audio-fast` passed 19, failed 0, skipped 1 (`test-vorbis-comments`: host lacks libvorbis development files). Strict `check-ffmpeg-results.py enabled --require-suite audio-fast` reported only the local Vorbis gap: that skip and the Vorbis-only `/ffaudio/vorbis/replaygain-legacy-parity` case. After updating `tests/expected-inventory.json`, all equalizer cases reported as executed were accepted. |
| FFmpeg-enabled focused equalizer, migration, ABI, socket and pixel tests | `meson test -C build/audio-enabled --no-rebuild --print-errorlogs test-ffaudio test-input-eq-db test-controlsocket-eq test-eq-store-migration test-eq-state test-eq-display test-eq-winamp-codec test-eq-winamp-defaults test-equalizer-presets test-equalizer-window test-golden-parity test-keyboard-shortcuts` | Passed 12/12, including all 1×/2×/3× normal and shaded equalizer golden captures, FFmpeg/mpg123 native and legacy EQ response cases, and isolated-profile migration tests |
| Zero-dB band skip | `just test test-ffaudio`; before/after `tools/measure-playback.py`, `tools/bench-input.py` | Passed; new zero-band and mixed-curve parity cases pass; flat-active ffaudio thread runtime fell from 63.1 to 37.9 ms and unpaced flat-curve decode from 128.6 to 40.9 ms with identical PCM hashes; see [the zero-dB band skip report](../measurements/2027-01-01-eq-zero-band-skip.md). |
| Decoder benchmark | `python3 tools/bench-input.py fixtures --dir build/input-bench/fixtures`; `python3 tools/bench-input.py run --plugin-dir build/audio-enabled/plugins/Input --fixtures build/input-bench/fixtures --modules mpg123 --fixtures-for mp3 --modes unpaced,paced --processing both --reps 7 --paced-reps 3 --out build/input-bench/eq4`; network modes separately | Unpaced, paced, network startup and network stall passed and stayed in the legacy baseline range; the original seek workload failed during warm-up on an unchanged input-harness visualizer assertion, recorded in [`docs/measurements/2026-12-29-equalizer-db.md`](../measurements/2026-12-29-equalizer-db.md). The benchmark now disables that visualizer check for its discarding sink; the integrated seek, legacy/native curve and stereo-fix measurements are in [`docs/measurements/2026-12-31-ffaudio-performance.md`](../measurements/2026-12-31-ffaudio-performance.md). |
| Documentation and guards | `sh tools/ci-steps.sh encoding-guard`, `comment-ratio-guard`, `file-length-guard`; `just checks-for-diff origin/main`; `just lint` | Guards passed; `just checks-for-diff` reported player scope and the focused checks above; `just lint` passed Cppcheck 2.21.0, changed-code Meson formatting and Justfile formatting while skipping uninstalled optional tools |

Skipped local tools and dependencies at report time were `clang`,
`clang-format`, `clang-tidy`, `valgrind`, `shellcheck`, `shfmt`,
`actionlint`, libmikmod development files, and Ogg Vorbis development files.
Those checks are not covered locally; `just lint` reports the available ones
and their install hints. The Vorbis comment editor was not built locally, so
the Vorbis comment and ReplayGain cases that require it are local missing
coverage. No
pinned-image CI run or GitHub Actions run was performed from this child
worktree, so pinned CI evidence and remote FFmpeg 6.1 coverage remain unknown
until the batch PR runs.

## Limitations and rollback

- Older XMMS Classic versions do not understand `db-v1` and read the numeric
  values as legacy units. Downgrading requires restoring the `.pre-db-v1.bak`
  copies while the player is stopped; there is no automatic reverse conversion.
- External standalone `.preset` files are converted in memory and have no
  automatic backup; only an explicit save rewrites them in `db-v1`.
- Unknown future format markers preserve the affected gains and block automatic
  rewrite of that data, so newer-format curves are not available to this
  version until a compatible binary handles them.
- Damaged preset records are dropped from memory; the original file is not
  migrated automatically, and an explicit save can replace it only after the
  backup rule is satisfied.
- Legacy remote and input-plugin APIs remain in legacy units and lose up to
  0.0412 dB at the saturated ±12 dB endpoints. The retired mpg123 decoder
  applied equalization only to Layer III; ffaudio applies the shared
  equalizer to MPEG Layers I-III. Decoders without equalization bypass it with
  `EQ UNAVAILABLE:` feedback during playback.
- The retired mpg123 frequency reference was sample-rate dependent and
  interpolated between fixed bins; the FFmpeg reference is nominal. The
  pre-retirement measurements are in
  [the mpg123 equalizer parity report](../measurements/2026-12-31-mpg123-eq-parity.md).
- Ticket `xmms-classic-tqz.27` integrated the mpg123 retirement on the current
  branch with rollback revision `669e4b298ad1d0599a8e0f7c76f03fe2ff3a94d9`;
  the changed preset responses still require explicit human approval. Legacy
  `MPG123` settings are migrated into `ffaudio` and preserved for rollback;
  ID3 writers remain in `Input/id3-edit.c` and `Input/id3v2-write.c` without
  decoder dependencies.
