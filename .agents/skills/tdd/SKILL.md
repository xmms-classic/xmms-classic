---
name: tdd
description: Test-first XMMS features and bug fixes with Meson and just.
---

# Test-driven development

TDD is the red -> green loop. Build behavior one vertical slice at a time:
write a failing test at a public seam, make it pass with the smallest change,
then repeat. Refactoring belongs to review, not the red -> green cycle.

## XMMS Classic test workflow

- Read `GLOSSARY.md` and relevant ADRs first; use `graft` to find existing
  seams and prior art. Tests verify public behavior, not internal helpers.
- Confirm the seam with the user when it is not already agreed. Prefer
  existing plugin, harness, command, or model seams over new test-only APIs.
- Choose the test layer from `docs/test-classification.md`. Black-box CLI,
  process, filesystem, control-socket, X-display, UI and generated-media
  scenarios are pytest cases under `tests/pytest/`; keep native C/GLib tests
  for ownership, ABI, callbacks, GTK threading, pacing, low-level structures,
  byte-exact pixel/audio, sanitizer internals and tooling contracts. Split a
  native driver by keeping the byte-exact parity check native.
- Register every test in `tests/meson.build` and update
  `tests/expected-inventory.json` (matching suites, policy, `required_cases`,
  `exact_cases` and skip rules) plus `docs/test-classification.md`/`.json` when
  the classification changes. Test-only build targets are
  `build_by_default: false` and every built executable, plugin stage or fixture
  a test consumes belongs in its `depends:` list. Follow
  `docs/TESTING.md#adding-a-python-scenario-and-case-path` for pytest file
  layout, stable case paths, fixtures/helpers and inventory checks.
- Run focused checks with:
  ```sh
  just test <test-name> [<test-name> ...]
  just test          # canonical smoke suite when no focused test fits
  just lint          # Cppcheck when C changed plus changed-code checks
  ```
  `just test` freshens on-demand artifacts before the bounded `--no-rebuild`
  run and provisions the locked uv pytest environment on first use. Python
  scenarios run only through `tools/provision-pytest-env.sh` / `.venv` and
  `tests/pytest/run-cases.sh`; never call a global `pytest` or edit `uv.lock`
  by hand. The project is Meson-only; do not restore Autotools compatibility.
- Use `just checks-for-diff` to choose checks by changed-path scope. Docs
  changes skip player gates and proofread instead; agent-tooling changes run
  their standalone tests. Never skip a reproducible failure.
- Use generated audio fixtures from `tests/audio-fixture.h` or existing
  helpers instead of committing binary fixtures. Keep tests deterministic and
  offline: no network, live sound server, personal media, or stored music
  collection. Use private temp directories and clean up on success and
  failure.
- For harness/decoder work, use existing fakes and simulated output clocks
  from `tests/input-harness.*` and related helpers. Exercise cancellation,
  backpressure, EOF/drain, seek, pause, stop, and output errors where the
  ticket calls for them.
- Run sanitizer checks (`just asan`, `just ubsan`) when the change touches
  memory, decoding, threads, or untrusted input and the ticket asks for it.
- Commit test and implementation together with a conventional commit, and run
  written text through `unslop`.
