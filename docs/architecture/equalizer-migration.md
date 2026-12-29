# Equalizer gain migration

XMMS Classic currently measures gain in legacy XMMS units. A value of 10
doubles the amplitude. [ADR 0019](../adr/0019-equalizer-gain-in-decibels.md)
specifies the planned change to decibels. The inventory below describes
XMMS Classic at `65e91beeebcdf62841efc9935d64e40d4d81a842`, before that
change.

## Where the gain travels

| Path | Current behavior |
| --- | --- |
| `xmms/main.h`, `mainwin_config.c`, `config_save.c`, `config_persist.c` | `Config` holds the preamp and ten floats. The `[xmms]` keys are `equalizer_preamp` and `equalizer_band0` through `equalizer_band9`. The player saves snapshots through an ordered writer. |
| `libxmms/configfile.c`, `xmms_paths.h` | Read and write numeric text and resolve the user profile. The preset writer can truncate an existing file before the replacement is complete. |
| `xmms/eq_state.c`, `eq_state.h`, `equalizer.c`, `equalizer_window.c` | Normalize, capture and apply curves, notify the active input and redraw. Even a programmatic gain currently passes through slider rounding and center snapping. |
| `xmms/eq_slider.c`, `eq_slider.h`, `equalizer_internal.h`, `equalizer_keys.c` | Store widget positions, handle pointer and keyboard input, and format gain feedback. The wheel and keys move two pixels per step. |
| `xmms/eq_graph.c`, `skin.c`, `defskin/eqmain.xpm` | Draw a spline and a separate preamp line. The default atlas paints the gain scale and frequency labels. External skins can supply their own markings. |
| `xmms/eq_presets.c`, `eq_presets.h` | Read and write the manual and automatic stores, standalone curves and Winamp exports. The store indexes named sections with `[Presets] PresetN`. Each curve has `Preamp` and `Band0` through `Band9`. |
| `xmms/eq_presets_group.c`, `eq_presets_winamp.c` | Recognize historical seed curves, maintain groups, create Winamp defaults and decode Winamp records. Single and bulk imports disagree on the preamp divisor. |
| `xmms/eq_presets_ui.c`, `eq_presets_files.c`, `eq_presets_manage.c`, `eq_presets_dialog.c`, `eq_presets_group_list.c` | Select curves, load or export files, assign groups and edit the store. The menu currently matches presets by rounded position. |
| `prefs/prefs_equalizer.c`, `xmms/playlist_notify.c` | Preferences controls the file naming rules. Playback tries the track file, directory file, auto preset and named Default preset in that order. |
| `libxmms/xmmsctrl.h`, `xmmsctrl_eq.c`, `ctrlproto.h` | Public `xmms_remote_get_eq` and `xmms_remote_set_eq` carry eleven native floats in legacy units, preamp first. The `_preamp` and `_band` variants address individual controls. |
| `xmms/controlsocket.c`, `controlsocket_actions.c` | Serve reads and apply writes. The older `CMD_GET_EQ_DATA` and `CMD_SET_EQ_DATA` commands are stubs. Window visibility and EQ activation are separate. |
| `xmms/plugin.h`, `pluginenum.c`, `input.c`, `input.h` | Resolve the input descriptor and call `set_eq(on, preamp, bands)` for a playing input that supports it. Both the preamp and ten indexed floats use legacy units. |
| `Input/mpg123/mpg123.c`, `equalizer.c`, `layer3.c` | Build and apply Layer III spectral multipliers. Other MPEG layers do not use this path. |
| `Input/ffaudio/plugin.c`, `equalizer.c`, `equalizer.h` | Convert legacy units before calculating preamp amplitude and peaking filter coefficients. Each band currently shares its history across stereo channels. |
| `Input/input_plugin.map`, `tests/test-abi-compat.sh`, `tests/input-harness.c`, `tools/audio-library.c`, `tools/bench-input.c` | Restrict exports, load modules and exercise callbacks outside the player. The benchmark's `--eq` calls the legacy callback. The player CLI has no gain option. |
| `po/xmms.pot`, `po/*.po`, `docs/manual.md`, `docs/architecture/processing-pipeline.md`, `docs/ffaudio-benchmarks.md` | Translate slider names and describe operation, decoder ownership and earlier measurements. Preserve the units of historical trials. |

## Processing order and frequency response

```text
mpg123 Layer III
  spectral coefficients → interpolated EQ → synthesis → visualization and output

FFmpeg input
  decoded samples → ReplayGain → visualization tap → EQ → output quantization

Audacious core
  visualization and effects → EQ → software volume → optional soft clipping
```

XMMS Classic's MP3 decoder adds the preamp to each band before cubic
interpolation. Its reference bins are 0, 4, 8, 16, 26, 78, 157, 313, 366
and 418. Bins 418 through 575 reuse bin 417. Changing the sample rate
changes the frequency corresponding to a bin.

FFmpeg cascades ten peaking filters with a quality factor of 1. The centers
in Hz are 31.25, 62.5, 125, 250, 500, 1000, 2000, 4000, 8000 and 16000.
Filters at or above half the sample rate are bypassed. Neighbors overlap.
Its preamp uses an amplitude multiplier. The peaking coefficients use
`10^(dB/40)` internally. Changing that exponent to `dB/20` would double
the requested boost or cut in decibels at the filter center.

The legacy WAV, AAC, Vorbis, CD, MikMod and tone inputs have no equalizer
callback. Which plugin claims a track therefore affects both the response
and the availability of EQ.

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
inspected files. Use the geometry as a reference and edit XMMS Classic's
own atlas. The GTK and Qt skin source files specify GPL-3.0-only. No
upstream skin code or artwork is required for this migration.

The [Winamp library preserved by Webamp](https://github.com/captbaritone/webamp/blob/4290b3102ee815deb5c58726098a486c339ba076/presets/winamp.q1)
matches the 17 names and 187 numerical values in Winamp 5.111 Build 143.
All preamps are byte 31. [Dave King's conversion](https://wiki.daveking.com/index.php?title=XMMS_Equalizer_Presets_from_WinAmp&oldid=2359)
passed through XMMS 1.2.10's sliders, which collapsed 11 nonzero bands to
zero. For example, the original Pop band at index 5 is byte 34, about
−0.9524 dB. An existing zero stays zero during migration. The available
library's exact file lineage is unverified.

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
