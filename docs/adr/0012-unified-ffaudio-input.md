# Use one FFmpeg input plugin for general audio playback

XMMS already decodes AAC and ALAC through a private FFmpeg helper. We will
adapt the Audacious 3.2.4 C `ffaudio` core around that helper so new formats
share one playback lifecycle, conversion path and set of input checks.
MikMod, CD audio and tone generation retain their own input plugins.

## Consequences

- Preserve the upstream core and header in a separate unbuilt commit.
  The Audacious VFS adapter has different license terms and depends on
  services XMMS does not provide. Record its provenance and omit it.
- Keep the public input ABI. Process gain and ten-band EQ before converting
  to native signed 16-bit PCM for visualization and output. The MP3 plugin
  applies EQ inside its decoder, so compare frequency response before
  switching MP3 playback. Output plugins continue to handle effects.
- Keep tag writing separate. Share read-only metadata with File Info and
  the CoverViewerXP plugin without exposing FFmpeg types to either consumer.
- Start with explicit opt-in. The first enabled claimant wins, so test
  ownership for playback, playlist titles and File Info together. Preserve
  user settings and rollback until each replacement passes parity checks.
- Use distribution shared libraries. Require FFmpeg in standard builds
  when primary decoder replacement makes it necessary. Retire plugins
  individually after checking their user workflows and performance.
  HTTP and HTTPS radio must pass before release.
