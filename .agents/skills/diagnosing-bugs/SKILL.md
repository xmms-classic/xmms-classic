---
name: diagnosing-bugs
description: Diagnosis loop for hard XMMS Classic bugs and performance regressions. Use when the user says diagnose or debug this, or reports something broken, throwing, failing, or slow.
---

# Diagnosing bugs

A discipline for hard bugs. Skip phases only when explicitly justified.

Use `GLOSSARY.md`, ADRs, and `graft` to understand the relevant modules. Follow
`AGENTS.md` and `docs/STANDARDS.md`. The project is Meson-only; do not restore
or maintain Autotools compatibility.

## Redact

Show commands, outputs, and captured artifacts only after removing secrets and
personal data. Replace credentials, tokens, personal paths, music-library
paths, live radio URLs, and station credentials with `<REDACTED>`. Keep secrets
in environment variables rather than command arguments. Quote only the signal
lines from captured logs. If redacted output cannot diagnose the bug, say so
and ask the user for a safe artifact.

## Phase 0: Isolate

Before building a loop or editing code, create and enter a task worktree
under `.worktrees/` as described in `AGENTS.md` ("Preparing for a task").
Every command and edit in the phases below runs inside that worktree.

Phase 0 is complete only when `git rev-parse --show-toplevel` resolves under
`.worktrees/` and the primary checkout has no task changes. If this task
already has edits in the primary checkout, move them to a worktree and restore
the primary checkout before continuing.

## Phase 1: Build a feedback loop

Find a tight pass/fail signal that goes red on this exact bug before forming a
theory. Prefer the cheapest XMMS Classic seam that exercises the real bug:

1. Focused C/GLib test through an existing harness (`tests/input-harness.*`,
   plugin or model seam), run with `just test <name>`.
2. A bounded reproduction using `just test-audio-output` or a fake
   `OutputPlugin` clock/backpressure/error path instead of a live sound server.
3. Generated audio fixture test using `tests/audio-fixture.h` or the existing
   FFmpeg CLI fixture helper, with a deterministic edit or malformed input.
4. For UI bugs, use the `gtk-mcp` skill or a headless Xvfb test under
   `tests/meson/run-test.sh` to inspect widget state, events, or screenshots.
5. CLI/Meson reproduction against a fixture input with a known-good snapshot.
6. Replay captured logs, TAP output, or a minimized build/test case.
7. `git bisect run` with a focused test if two known states bracket the bug.
8. Differential decode/behavior loop comparing old and new plugin or config.
9. Property/fuzz loop for intermittent parsing or decoding failures, kept
   offline and deterministic.

Do not depend on a live sound server, public network streams, or personal
media. Use private temp/home directories from the test runner and clean up
success or failure. Keep the loop local and bounded; the project's build
scheduler serializes heavy builds.

Tighten the loop: make it faster, assert the user's exact symptom rather than
merely "did not crash", and remove nondeterminism (pin time/seed/filesystem).
For nondeterministic bugs, raise the reproduction rate with repetition or
stress until it is debuggable. If no loop is possible, stop and say what was
tried; ask for a safe captured artifact or environment access instead of
guessing from code.

Phase 1 is complete only when one unattended command is red-capable,
deterministic, fast, and has already been run at least once, showing the red
output (redacted).

## Phase 2: Reproduce and minimise

Run the loop and confirm it produces the user's described failure, not a nearby
one. Capture the exact symptom and timing. Shrink the scenario one input,
caller, config, or step at a time, rerunning after every cut until each
remaining element is load-bearing. Do not continue with a theory before the
failure is reproduced and minimized.

## Phase 3: Hypothesize

Generate 3 to 5 ranked, falsifiable hypotheses. For each, state a prediction:
"If X is the cause, then changing Y makes the bug disappear or changing Z makes
it worse." Share the ranked list with the user before testing where practical;
their domain knowledge may re-rank it immediately. Proceed with the ranking if
they are away.

## Phase 4: Instrument

Each probe tests one prediction and changes one variable at a time. Prefer a
debugger (`gdb`/`lldb` via the project's debug recipes) over scattered logs.
When logging, tag every temporary line with a unique prefix such as
`[DEBUG-a4f2]` so cleanup is one grep. Never log everything.

For performance bugs, start from the opt-in tracer: `XMMS_TRACE=1` and
`libxmms/trace.h` emit stage traces with cross-process correlation, and the
`tools/measure-*` harnesses drive the common interactions in isolated Xvfb
sessions (see `docs/measurements/README.md`). Compare against the recorded
baselines before bisecting, profiling, or adding temporary logging.

## Phase 5: Fix and regression test

Write the regression test before the fix only if a correct public seam exists
that exercises the real bug pattern. If the only available seam is too shallow,
record that as an architecture finding rather than adding a misleading test.

When a correct seam exists:

1. Turn the minimized repro into a failing test at that seam. Register new
   tests in `tests/meson.build` and `tests/expected-inventory.json` when
   needed.
2. Watch it fail. If code or fixture mutation forced the red, prove the
   mutation landed against a pristine copy.
3. Apply the smallest fix.
4. Watch the test pass and rerun focused checks (`just test <name>`,
   `just lint`; `just asan`/`ubsan`/`tsan`/`valgrind` if relevant).
5. Rerun the original feedback loop against the unminimized scenario.

Preserve plugin ABI, exported symbols, socket framing, configuration paths,
skin compatibility, and thread/lock rules from `docs/STANDARDS.md`.

## Phase 6: Cleanup

Before declaring done:

- [ ] Task changes are committed on the worktree branch; the primary checkout
      has no task changes.
- [ ] Original repro no longer reproduces.
- [ ] Regression test passes or missing seam is documented.
- [ ] All `[DEBUG-...]` instrumentation is removed; grep confirms none remain.
- [ ] Throwaway harnesses or protos are deleted or clearly marked.
- [ ] Focused checks pass and any relevant Beads bug comment/closure is left
      for the parent session in parallel worktree workflows.
- [ ] Commit/PR prose states the confirmed cause and fix, with conventional
      commit message and `unslop` review. Use the `pr` skill when opening a PR.
