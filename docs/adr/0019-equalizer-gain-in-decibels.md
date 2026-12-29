# Express equalizer gain in decibels

Status: implemented in the unreleased development tree. The [migration
record](../architecture/equalizer-migration.md) keeps the pre-change inventory
and records the implementation map, contracts, verification evidence and
limitations.

XMMS Classic displays a legacy setting of +10 as +10 dB, although both
equalizers double the amplitude for that setting, a gain of about 6.02 dB.
The migration uses decibels for the preamp and each of the ten bands, with a
range of −12 to +12 dB per control. Zero dB means unity gain.

## Compatibility

The player converts each legacy value to dB by multiplying it by
`20 × log10(2) / 10`, then clamps the result to the supported range. The
existing input plugin callback and control socket commands keep their legacy
units. Conversion back divides by the same factor, so a client that writes
+20 will read back about +19.9316. The endpoint loses 0.0412 dB.

The host looks up `get_iplugin_eq_db_v1` on the input module and passes its
existing plugin descriptor. A matching extension provides a native setter and
frequency information. A missing or mismatched extension falls back to
`InputPlugin.set_eq`. Bundled decoders keep that callback for older hosts.
This keeps the installed structure layout unchanged.

The remote functions and wire commands keep their existing signatures,
ordering and acknowledgements. Reject an entire update if any gain is NaN or
infinite. Clamp finite values at the boundary. For a non-finite setting in the
configuration, report the error and use zero for that control.

Audacious [changed its slider range in 2008][transition] without rescaling
saved curves. In XMMS Classic, reinterpreting a saved +10 as +10 dB would add
almost 4 dB. The migration distinguishes formats explicitly because the ranges
overlap.

## Saved curves

The configuration marker is `[xmms] equalizer_gain_format=db-v1`. Each preset
store carries `GainFormat=db-v1` in `[Presets]`, independent of `Grouped`.
Standalone files use the same key in `[Equalizer preset]`. An absent marker
means legacy XMMS units. Unmarked files from other applications that already
contain dB values are indistinguishable from legacy files. An unknown marker
blocks automatic changes to the affected data and produces a warning. Unrelated
settings remain available.

- Back up each application-owned file once before its first migration.
  Replace it atomically on normal save. If either operation fails, report
  the failure, keep the original and use the converted values in memory.
  Older players may misread subsequent edits.
- Coordinate writers that share a profile. Recheck the current file before
  committing a migration. Treat the format marker and all eleven gains as
  one change, merge independent edits and report conflicts. A second
  instance must preserve the original backup and any newer curve.
- Use the player's ordered configuration writer and its failure recovery.
  Run backups and preset writes off the GTK and audio threads. Keep newer
  edits pending if an earlier write completes, and surface pending failures
  on shutdown.
- Convert external preset files in memory. Only an explicit save may replace
  one. Validate every record before applying any part of an explicit import.
- Default missing gains to zero in the configuration and preset store.
  In a partial standalone preset, leave missing controls unchanged. Reject
  presets with invalid gains and continue auto-load after an empty or
  invalid file. Recover valid entries from a damaged store in memory and
  block automatic replacement of that store.
- Convert every saved curve as user data, even when its name and group
  match a Winamp preset. Only new stores use the [verified Winamp
  values][winamp]. Decode the original bytes with the same codec used for
  import. Keep the existing names, groups and attribution to [Dave
  King][king], whose XMMS conversion includes slider rounding; use its
  rounded curves only to match historical groups.

## Winamp files

Validate the header and every record before changing the current curve or
the preset store. Loading applies the first record. Importing adds the
whole collection. Export one record for a `.eqf` suffix in any letter case.
The ten band bytes precede the preamp. Reject bytes above 63.

Decode byte 31 as zero and other bytes as `(31.5 − byte) × 12 / 31.5`.
Encode zero as 31 and otherwise round `31.5 − dB × 31.5 / 12` to the
nearest integer, with ties away from zero. Byte 32 means −0.1905 dB.
All 64 byte values survive decoding and re-encoding.

## Controls and playback

Store the converted gains at full precision. Compare curves within
0.001 dB per control when selecting a preset. Keep the historical Winamp
group matching rule separate so that existing stores retain their groups.

The classic slider travels 50 pixels at 0.48 dB per pixel. Round only
the knob position for display. Keep the pointer's grab offset and snap
drag positions 24 through 26 to zero. Keys and the wheel adjust the
stored value by 0.96 dB. All three interactions report signed gain
to one decimal place. The graph shows the requested settings, with a
separate preamp line. The markings in XMMS Classic's default skin are
redrawn and third-party artwork is untouched.

The nominal frequencies follow FFmpeg's octave spacing from 31.25 Hz
to 16 kHz. The MP3 decoder interpolates between fixed spectral bins whose
frequencies vary with sample rate. Report the active decoder's frequency
reference where meaningful. Use nominal labels when stopped or using a
legacy equalizer. Indicate unavailable EQ during unsupported playback.
Preserve both responses and keep the
equalizer in the input plugins, as described in [ADR 0012][input].
Decoders without equalization continue to bypass it. FFmpeg's filter
history is kept per channel so channel isolation is tested separately from
the change in units.

## Audacious references

The numerical conventions come from [Audacious core][core] at
`17f55ed4d574705b0b7dda5e48b09cf539ce81c9`, including its [Winamp
encoder and decoder][eqf]. The [skinned slider][slider] in Audacious
Plugins at `b732da7cdb474c85e9e32d7dcf6446709e22c168` keeps fractional
gain separate from the knob position.

The [migration record](../architecture/equalizer-migration.md) preserves the
pre-change inventory and records the affected interfaces, implementation
status, contracts, verification evidence and limitations.

[transition]: https://github.com/audacious-media-player/audacious/commit/4892bab31d7b48c22e330e0b95f2d1baf812498e
[core]: https://github.com/audacious-media-player/audacious/tree/17f55ed4d574705b0b7dda5e48b09cf539ce81c9/src/libaudcore
[eqf]: https://github.com/audacious-media-player/audacious/blob/17f55ed4d574705b0b7dda5e48b09cf539ce81c9/src/libaudcore/equalizer-preset.cc#L102-L124
[slider]: https://github.com/audacious-media-player/audacious-plugins/blob/b732da7cdb474c85e9e32d7dcf6446709e22c168/src/skins/eq-slider.cc
[winamp]: https://github.com/captbaritone/webamp/blob/4290b3102ee815deb5c58726098a486c339ba076/presets/winamp.q1
[king]: https://wiki.daveking.com/index.php?title=XMMS_Equalizer_Presets_from_WinAmp&oldid=2359
[input]: 0012-unified-ffaudio-input.md
