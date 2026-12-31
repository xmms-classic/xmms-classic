# Release rehearsal: 0.1.10 without publishing

This records the complete pre-cutover release rehearsal for
`xmms-classic-9bj.10.2`. Nothing was tagged, dispatched, uploaded or
published; the rehearsal used the checked-out tree, local containers and a
scratch staging directory outside the repository.

The rehearsal base is `85efd6ceb2537e8e7460c739a3fa5d2e61a77ed4`
(integration branch `integration/xmms-classic-9bj.10`, after PR #235).
The current version is `0.1.10`.

## Environment

- Host: Ubuntu 26.10 x86-64, GCC 15.3.0, Meson 1.10.1, Ninja 1.13.2,
  Just 1.45.0, Podman 5.8.6, snapcraft 9.3.0, lintian, syft 1.58.0.
- Package containers: the pinned
  `ghcr.io/xmms-classic/xmms-classic/ci-noble@sha256:7dc77834c54234b00e33c7ae78ce3d486748527ca25d9c6e8023c8526a96ad15`
  image for Debian and `localhost/xmms-classic-snapcraft:24.04` for the
  strict core24 Snap; the AppImage ran in its Ubuntu 24.04 builder image.
- `TMPDIR` was placed under `$HOME/.cache/xmms-release-rehearsal/` on the
  root disk because `/tmp` is a 16 GiB tmpfs shared with other sessions.
  This is a host resource limit, not a recipe requirement.

## Commands and results

| Command | Result |
| --- | --- |
| `just release-check` | `release-check: OK (0.1.10)` |
| `just package-check all` | required tools present for `deb`, `appimage` and `snap` |
| `just package all` | exit 0; built and checked the two DEBs, the AppImage and the Snap under ignored `dist/` |
| `just ci` | exit 0; steps 1-12 passed, steps 13-15 skipped because Clang is absent |
| `make gate-local` | exit 0; all configure, build, test, lint and offline-archive container steps passed |
| `just dist` | exit 0; archive created and verified offline without Git metadata |
| `actionlint .github/workflows/*.yml` | exit 0 with actionlint 1.7.7 |

The Debian build ran lintian, the isolated install and package-smoke checks
(playback, discovery, helpers, SDK fixture and removal). The AppImage checker
verified the exact artifact, bundled plugins/fonts/runtime, relocation, skin
loading, helpers and bounded playback. The Snap checker verified strict
core24 confinement, portable paths, bundled assets, playback and staged
removal. Package checksums in `dist/checksums/` matched the exact built files.

The source archive was verified offline (configure without Git metadata,
compile, required tests, staged install and uninstall, `distclean` source
integrity) and its core binary hashes were reported by the helper. Two
independent `tools/source-archive.sh create` runs at the same commit now
produce byte-identical archives.

### Offline draft metadata

The `create-release` workflow steps were reproduced locally without GitHub
API calls or uploads. The ignored package outputs and verified source archive
were staged in the order the workflow uses:

1. `tools/extract-release-notes.sh 0.1.10` extracted the changelog section.
2. The DEBs were renamed from `~ubuntu24.04` to `.ubuntu24.04`, and
   `PACKAGE-METADATA.txt` was generated from their actual
   `dpkg-deb --field` values.
3. `PACKAGES-SHA256SUMS`, the per-target `SHA256SUMS`,
   `APPIMAGE-SHA256SUMS` and `SNAP-SHA256SUMS` were generated and checked.
4. Assets were assembled with `RELEASE-METADATA.txt`, an SPDX 2.3 SBOM
   generated offline by syft 1.58.0, and the release-level `SHA256SUMS`
   covering all ten assets.
5. `sha256sum --check SHA256SUMS` passed for every asset. The package
   metadata matched the actual DEB fields, the Snap metadata declared
   `name: xmms-classic`, `version: 0.1.10`, `base: core24` and
   `confinement: strict`, and the release notes matched the changelog
   entry.

The only intentional draft-metadata difference from the workflow template
is the `Workflow run:` line, which records the local offline rehearsal
instead of a nonexistent Actions run URL.

## Skips and differences

- `just ci` skipped steps 13-15 (Meson Clang setup/build/test) because
  Clang is not installed locally; nothing was installed. The same dual
  build runs on the GitHub pull request in the required CI workflow.
- `just lint` skipped clang-format, clang-tidy and shfmt because those
  optional tools are not installed; ShellCheck, actionlint, Meson format
  and Just format checks ran with the available tools. Cppcheck's mandatory
  baseline passed.
- In this historical rehearsal, the optional FFmpeg input was absent in the
  pinned ci-noble package build (the image then had no FFmpeg development
  package), so its tests skipped there; standard builds now require FFmpeg.
  The headless package container also skips `test-output-pacing`
  because no output device can be opened. The host Autotools suite skips
  the existing `M_PERTURB` and decimal-comma locale cases. All skips are
  existing environment-conditional skips, not failures.
- GitHub attestations, the workflow SBOM action, release creation and all
  store publication steps were not run: they require an Actions OIDC token
  or a deliberate publish dispatch. The artifact assembly and checksum
  verification were exercised locally instead.

### Resolved unexpected difference

An independent archive rebuild initially differed from the first archive
only in `POT-Creation-Date` headers inside `po/*.po` and `po/xmms.pot`,
because gettext `update-po` used the wall clock during `make dist-gzip`
even with `SOURCE_DATE_EPOCH` set. `po/Makefile.in.in` now rewrites the
template date to the UTC timestamp derived from `SOURCE_DATE_EPOCH` before
merging catalogs, and `tests/test-source-archive.sh` checks that wiring.
Repeated archive builds are byte-identical after the fix.

## Last green dual-build revision

At rehearsal time the last green dual-build revision on the integration
branch was `85efd6ceb2537e8e7460c739a3fa5d2e61a77ed4`: PR #235 ran the
required gates and Meson GCC/Clang dual build, and local `just ci` steps
1-12 plus `make gate-local` passed there. This rehearsal change only fixes
Autotools gettext archive determinism and adds evidence; its pull request
must also have green GCC/Clang dual-build checks before merge. Do not start
cutover unless the selected cutover base is a new green dual-build commit.

## Rollback procedure

Before cutover, no published release or tag exists. Local rehearsal
artifacts live only in ignored `dist/` and the scratch cache directory, so
discarding them changes no release history.

If a rehearsal or unpublished release candidate fails, fix forward on a
branch or delete/force-update the unpublished tag and draft before
publication; reuse or bump the version per the release policy. Nothing from
this rehearsal was published.

For the build migration cutover, if removing Autotools fails or a required
gate regresses, revert the cutover commit and its dependent removal
changes, restore the last green dual-build revision
(`85efd6ceb2537e8e7460c739a3fa5d2e61a77ed4` unless a newer green dual-build
commit is recorded), and rerun both `just ci` and `make gate-local` plus the
release rehearsal before trying cutover again. Keep no permanent legacy
branch.

After a release is published, a defective artifact is never replaced:
mark it in the release notes, branch from the maintained commit, prepare
and publish a new patch version through the same process, and for a bad
Snap revision close that revision on the affected channel before publishing
the replacement. See [releases.md](releases.md) for the full release policy.

## 0.2.0 release follow-ups

The 0.2.0 release candidate run produced eight follow-up tasks under epic
`xmms-classic-92ru`. All eight are resolved on the
`integration/xmms-classic-92ru` branch:

| Task | Outcome |
| --- | --- |
| `xmms-classic-11m` | Xvfb now starts with `-noreset`, keeps its stdio off test pipes, and dies with the test through `PR_SET_PDEATHSIG`, a runner watchdog, and closed lock fds. `test-xvfb-lifecycle` and `test-runner-xvfb` pin the lifecycle. Repeated GUI-test, full-suite, `just dist`, and pinned-image container runs passed with no timeouts and no orphan Xvfb. This retires the uncommitted `-noreset` PATH wrapper and resolves the Xvfb display flake in `xmms-classic-5s6`; the popover geometry flake that ticket also carried is split to `xmms-classic-2m7z`. |
| `xmms-classic-jbvr` | `tests/meson/run-test.sh` clears inherited `XMMS_USER_DIR`, `XMMS_CONFIG`, `XDG_CONFIG_HOME`, `XDG_DATA_HOME`, and `XDG_CACHE_HOME`. `test-runner-env` guards the rule and the full suite passes with hostile values exported. The isolation rule lives in [TESTING.md](TESTING.md). |
| `xmms-classic-fgh9` | The "Package rehearsal" workflow builds and checks the DEB, AppImage, and snap paths without publishing, on packaging pull requests, `release/**` pushes, and manual dispatch. `tests/test-package-gate.sh` pins the recipe contracts (build dependencies, snap `override-build` wiring, source-date handling, non-publishing wiring), and [releases.md](releases.md) makes a green rehearsal a precondition for tagging. |
| `xmms-classic-gh6p` | `tools/source-archive.sh` falls back to the newest source mtime, announced on stderr, instead of epoch 0; a tree with no usable timestamp fails with a clear error. Regression assertions cover the release workflow timestamp path. |
| `xmms-classic-cl75` | [releases.md](releases.md) documents an attestations-API fallback for hosts whose `gh` lacks `attestation` (2.46); the sequence is verified against the published 0.2.0 attestations. |
| `xmms-classic-usto` | `just package-check deb` reports GHCR authentication state for the pinned CI image and prints the exact login command when it is missing. `tools/check-ghcr-auth.sh` and `tests/test-package-prereqs.sh` cover it, and [PACKAGING.md](PACKAGING.md) documents the requirement. |
| `xmms-classic-633c` | `tools/ci-wait.sh` waits for PR, tag, or dispatch runs in compact status lines and exits non-zero on failure under gh 2.46. Documented in [agents/verification-reports.md](agents/verification-reports.md). |
| `xmms-classic-wao7` | Merge guidance in [AGENTS.md](../AGENTS.md) and [parallel-development.md](parallel-development.md) merges without `--delete-branch` and cleans up with `tools/cleanup-merged-worktree.py`, verified from a linked worktree with `main` checked out in the primary checkout. |

Two observations carry forward:

- `test-dock-resnap` failed once during the batch with an uninitialized
  layout measurement box. This is a timing flake in the test's own
  measurement logic, separate from the Xvfb flake, and is filed as
  `xmms-classic-xpcb`.
- `just test-suite full` cannot run with hostile `XDG_DATA_HOME` in the
  caller environment because `tools/worktree-profile.sh` derives its state
  directory from it by design. Use `meson test` directly for
  hostile-environment passes; the runner clears the overrides for the
  whole suite.
