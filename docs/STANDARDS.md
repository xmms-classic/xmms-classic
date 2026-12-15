## Standards

- Use Conventional Commits: `type(scope): imperative description`.
- Follow nearby C style and subsystem-prefixed `snake_case` names.
- Preserve historical compatibility before opportunistic modernization.
- Record plans, decisions, and investigations as beads issues (`bd create`); see `docs/agents/issue-tracker.md`.
- Run the relevant checks after every change.
- Never commit directly to `main`.
- Version releases with SemVer on XMMS Classic's own version line; before 1.0.0, PATCH carries fixes and MINOR carries features or breaking changes, with 1.0.0 reserved for a deliberate stability declaration.
- Never force-push, rewrite shared history, alter or delete published releases, or delete a published release tag. Before a GitHub Release is published, an unpublished release tag may be deleted or force-updated and its version or draft assets replaced; see docs/releases.md.
- Never break plugin vtable ABI, exported symbols, socket framing, configuration paths, or skin compatibility.
- Never replace the UI toolkit, Autotools, or historical modules without approved scope.
- Never perform GTK work from background threads.
- Never hold playlist locks across slow I/O.
- Never ignore reproducible build, lint, test, CI, or distribution-gate failures.
- Never commit credentials, binaries, package artifacts, or generated local build output.
- Never publish GitHub Releases automatically.
