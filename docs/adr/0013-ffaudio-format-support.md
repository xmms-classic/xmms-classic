# Verify each ffaudio container and codec combination

This extends [ADR 0012](0012-unified-ffaudio-input.md). A decoder can work
in one container and misinterpret samples in another. We approve each
container and codec combination explicitly, including any structural limits,
so an FFmpeg upgrade alone cannot expand the supported matrix.

## Production policy and independent expectations

`Input/ffaudio/policy.c` holds the production data. `ffaudio_containers`
defines the accepted header bytes and masks, probe bounds and demuxer names.
`ffaudio_formats` defines each approved container/codec pair and its channel
limit. `FfPolicy.formats` uses that array for stream selection and first-frame
validation; there is no second ffaudio codec switch to update.

`tests/test-ffaudio-policy-coverage.c` and `tests/test-ffaudio-policy.h`
independently record the expected headers, limits, pairs and case coverage.
`tests/test-ffaudio-policy.c` generates fixtures that check clean PCM against
the FFmpeg CLI, a 500 ms seek, metadata, a playable trailing-data variation and
multichannel rejection for every current pair. The shared variation executable
retains the deeper metadata and damaged-structure comparisons and runs in fast,
standard, and full.

Policy and shared-variation TAP paths include both demuxer and codec. The
`exact_cases` inventory flag on `test-ffaudio` and `test-ffaudio-variations`
rejects unlisted executed cases, and the enabled parser rejects duplicate TAP
identities. Entries without the flag, including `test-audio-output`, keep their
intentional extra-case behavior. The coverage case compares both
directions. Its subprocess negative control injects an unmatched format into an
in-memory table and requires `/ffaudio/policy/coverage` to fail without editing
production source. Separate controls cover cross-container fixture identity,
per-pair channel expectations and the bounded late-error rule. All are listed
in `tests/expected-inventory.json`; enabled `audio-fast` CI also rejects test
or case skips.

Adopting a new FFmpeg capability requires all of the following in the same
review: a production definition, independent expectations and passing cases,
an inventory update, fixture provenance, and published limits. Seek or metadata
may be inapplicable only when the independent entry records that limit. Adding
a demuxer or decoder to FFmpeg is not adoption. These checks do not retire a
specialized plugin or change the public input-plugin ABI.

## Fixtures and verified limits

Current fixtures are deterministic local PCM encoded by the FFmpeg CLI; no
network or personal media is used. For a decode-only format, use a deterministic
byte-level fixture generator or a redistributable source fixture with its
upstream revision, license, SHA-256 and offline regeneration instructions.
Record the reference decoder and expected PCM provenance as well. An
unsupported encoder must fail an enabled required case, not silently skip it;
without reproducible provenance, the pair remains outside the production
allowlist. See [TESTING](../TESTING.md#generated-audio-fixtures) for the
deterministic Layer I and Musepack writer provenance.

The [current limits](../ffaudio-migration.md#current-ffaudio-format-limits)
record the approved container and codec matrix and its tested bounds,
including per-pair delays, trailing-data behavior and seek tolerances.
Preserve
working playback and user workflows when retiring legacy plugins. Investigate
uncommon cases before promising parity. We can remove unreachable rules when
we document the evidence and its scope. The
[WAV investigation](../ffaudio-migration.md#wav-compatibility-evidence)
illustrates why an encoder failure alone cannot settle a playback question.

`xmms-classic-tqz.37` tracks centralizing the policy and enforcing coverage
before the next format expansion.
