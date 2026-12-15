# The GTK2 reference harness is removed; baselines come from the current build

ADR-0001 (removed with this decision) froze the last GTK2 state at
tag `gtk2-reference` and kept a sibling worktree as the oracle the GTK4 port
was judged against; the golden-image gate ran every comparison twice, once
against that frozen build (the self-check) and once against the current build.
The port is now complete: the app runs on GTK4 and the harness itself — the
`XMMS_REFERENCE` probing in `tests/Makefile`, the `SOURCE_REFERENCE` capture
path and `reference_binary_path()` in `tests/test-golden-parity.c`, and its
`libgtk-x11-2.0.so` probe — no longer earns its complexity. We delete it and
re-capture all 18 baselines from the current build, which supersedes
ADR-0001; that ADR is removed together with the harness it describes.

This decision meets all three ADR criteria: it is hard to reverse (the test
suite, docs and glossary are re-pointed at a self-contained setup; going back
means restoring the harness from history and re-deriving the baselines), it is
surprising without context (why did the pixel-parity gate stop comparing
against GTK2?), and it trades off a real property: a frozen oracle detects
drift away from GTK2 rendering for free, while self-contained tests depend
only on this checkout.

## Considered options

- **Keep the frozen reference harness** — the self-check proves the
  comparison is not vacuously passing, and drift away from the original GTK2
  rendering stays visible. Rejected: every `make check` needs a sibling
  checkout built from a tag, fresh clones and CI can only SKIP the self-check,
  and the oracle's job — validating the port — is done.
- **Keep the reference for manual runs only** — drop the harness from
  `make check` but document building the tag for ad-hoc comparisons.
  Rejected: half a harness left behind. The behavioural comparison already
  lives in docs/smoke-checklist.md, and ADR-0001 recorded that removal is the
  maintainer's decision alone.

## Consequences

- `make check` needs only this checkout: the golden gate compares the current
  build against `tests/baselines/` and skips only when the build binary is
  missing.
- Baselines now measure the app we ship. Regenerate them on every
  intentional rendering change
  (`tests/test-golden-parity --capture xmms/xmms-classic tests/baselines`, see
  docs/architecture/build-and-test.md). Drift away from GTK2 rendering is no
  longer detected automatically; the behavioural smoke checklist and the
  pixel-parity bar ADR-0002 defends carry that forward.
- The re-capture performed with this decision produced byte-identical PNGs:
  the committed baselines already matched the current build, so no pixel
  content changed with the harness.
- ADR-0001 is superseded and removed by this decision; the `gtk2-reference`
  tag remains in git history for archaeology.
