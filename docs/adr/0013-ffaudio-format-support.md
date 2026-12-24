# Verify each ffaudio container and codec combination

This extends [ADR 0012](0012-unified-ffaudio-input.md). A decoder can work
in one container and misinterpret samples in another. We approve each
container and codec combination explicitly, including any structural limits,
so an FFmpeg upgrade alone cannot expand the supported matrix.

Use one declarative C definition for production eligibility. Keep expected
results independent of that definition. Enabled CI must flag any combination
missing clean playback, a playable variation or a rejection case. Check
sample values, seeking and metadata where applicable. For decode-only
formats, document a reproducible offline fixture source and its provenance.

Preserve working playback and user workflows when retiring legacy plugins.
Investigate uncommon cases before promising parity. We can remove unreachable
rules when we document the evidence and its scope. The
[WAV investigation](../ffaudio-migration.md#wav-compatibility-evidence) illustrates why
an encoder failure alone cannot settle a playback question.

`xmms-classic-tqz.37` tracks centralizing the policy and enforcing coverage
before the next format expansion.
