## Standards

- Use Conventional Commits: `type(scope): imperative description`.
- Follow nearby C style and subsystem-prefixed `snake_case` names.
- Follow `docs/TESTING.md` and `docs/test-classification.md`: register every
  test in `tests/meson.build` and `tests/expected-inventory.json`, keep
  test-only targets non-default with explicit `depends:`, and run Python
  scenarios only through the locked uv environment, never a global pytest or a
  runtime uv/pytest dependency.
- Preserve historical compatibility before opportunistic modernization.
- Record plans, decisions, and investigations as beads issues (`bd create`); see `docs/agents/issue-tracker.md`.
- Never commit directly to `main`.
- Version releases with SemVer on XMMS Classic's own version line; before 1.0.0, PATCH carries fixes and MINOR carries features or breaking changes, with 1.0.0 reserved for a deliberate stability declaration.
- Never force-push, rewrite shared history, alter or delete published releases, or delete a published release tag. Before a GitHub Release is published, an unpublished release tag may be deleted or force-updated and its version or draft assets replaced; see docs/releases.md.
- Never break plugin vtable ABI, exported symbols, socket framing, configuration paths, or skin compatibility.
- Never replace the UI toolkit, the approved build system (Meson), or historical modules without approved scope.
- Never perform GTK work from background threads.
- Never hold playlist locks across slow I/O.
- Never ignore reproducible build, lint, test, CI, or distribution-gate failures.
- Never commit credentials, binaries, package artifacts, or generated local build output.
