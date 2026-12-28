# Release process

XMMS Classic uses deliberate, manually tested releases. Pull requests run the
release gates in a pinned Ubuntu 24.04 image, and CI runs the FFmpeg and Meson
builds; docs/site-only changes skip the heavy workers and agent-tooling changes
run a lightweight tooling contract-test worker instead.
Official releases start as draft GitHub Releases, created
by a manually dispatched workflow run on an annotated `v*` tag. Publishing the
draft is a manual maintainer decision after its notes, artifacts, checksums,
SPDX SBOM, and provenance attestations have been reviewed. Publishing the snap
to the Snap Store is a second manual dispatch after the release is public.

## The pinned CI image

`ci/Dockerfile` builds `ghcr.io/xmms-classic/xmms-classic/ci-noble` from an
Ubuntu 24.04 base pinned by digest, with every gate and deb-build dependency
preinstalled. The "Release gates" workflow runs the gate suite in that image on
every player or release pull request (docs/site-only changes skip the heavy
workers and agent-tooling changes run the tooling contract-test worker), and
the deb build job of "Linux packages and release" builds in the same image.
Gates and release therefore share one environment; apt drift cannot split them.

Both workflows pin the image by digest. Rebuilding is deliberate and changes
the digest even with no Dockerfile edits, because the apt archive moves. To
rebuild: edit `ci/Dockerfile`, merge, let the "CI image" workflow push, then
copy the new digest from its run summary into `release-gates.yml` and
`release-linux-packages.yml` in a pull request whose own gates prove the new
image. Any ref can be rehearsed pre-tag with
`gh workflow run release-gates.yml --ref main`.

## Nightly development builds

The "Nightly development build" workflow
([`.github/workflows/nightly.yml`](../.github/workflows/nightly.yml)) runs
daily at 03:23 UTC and on manual dispatch. It is development automation,
not release automation. The Meson build runs the shared
`tools/ci-steps.sh` commands with GCC on the runner. The job configures,
builds, and runs the full test suite; only then does it stage the installed
tree and upload it. A failed build or test suite uploads nothing.

Each upload is one short-lived GitHub Actions artifact named
`xmms-classic-nightly-<version>-<YYYYMMDD>-g<shortsha>-meson`,
for example `xmms-classic-nightly-0.1.10-20261223-g5d88255-meson`, and
contains a `BUILD-INFO.txt` recording the version, commit, UTC date, and
run URL. Artifacts expire after 7 days and are the workflow's only
output. The workflow token is read-only (`contents: read`, plus
`packages: read` for the ci-noble image pull, the same grants
release-gates.yml uses), no step creates a release or pushes a package,
and the workflow has no pull-request trigger, so nightly builds stay
outside official channels and cannot become release or promotion
artifacts (see [BUILD-MIGRATION.md](BUILD-MIGRATION.md)).

Cron triggers are evaluated only on the default branch, so the schedule
takes effect once this file lands there. Once it has, dispatch the
workflow against any ref to rehearse it:

```sh
gh workflow run nightly.yml --ref <branch>
```

Inspect a run's artifacts, names, and expiry with:

```sh
gh api /repos/xmms-classic/xmms-classic/actions/runs/<run-id>/artifacts \
  --jq '.artifacts[] | {name, created_at, expires_at}'
```

## Versioning and tag policy

XMMS Classic uses its own [Semantic Versioning](https://semver.org/) line
starting at `0.1.0`. Upstream XMMS 1.2.11 is the preservation baseline and
provenance, not part of that version sequence. Before 1.0.0, PATCH releases carry
fixes and MINOR releases carry features or breaking changes; 1.0.0 is a
deliberate later statement of stability.

Tags and versions are mutable until their GitHub Release is published. Before
publication a maintainer may delete or force-update an unpublished release tag,
reuse the version for a corrected candidate, and replace draft notes or assets.
After publication the tag, version, release notes, and assets are immutable; a
fix gets a new release version instead.

Unpublished release tags are the documented exception to the project rules
against deleting release tags and force-pushing. Branches, shared history, and
published releases remain immutable.

## Release lifecycle

```text
pull requests -> release gates in the pinned ci-noble image
              -> package rehearsal for packaging changes
              -> merge to main
             -> release/VERSION preparation PR (version bump, changelog)
             -> release gates on a pristine export of the commit
             -> package rehearsal on the release branch (DEB, AppImage, snap)
             -> merge, then annotated vVERSION tag on main
             -> manual dispatch of "Linux packages and release" on the tag
             -> Ubuntu 24.04 LTS amd64 DEB build (lintian, tests)
             -> self-contained Ubuntu 24.04 amd64 AppImage build and gate
             -> strict core24 snap pack and gate on Ubuntu 24.04
             -> draft GitHub Release
             -> manual review, install tests, publication
             -> manual dispatch of "Snap Store publish" (default latest/edge)
```

## 1. Prepare the release branch

Pick the next SemVer `MAJOR.MINOR.PATCH` version, branch from an up-to-date
`main` (`release/VERSION`), and prepare the release metadata. `VERSION` holds
the canonical application version and is read directly by Meson, the Snap
recipe, and the AppImage and Snap checkers. The remaining metadata must agree
with it:

1. `VERSION` at the repository root; leave the independent `libxmms` ABI
   version in `libxmms/meson.build` alone;
2. `CHANGELOG.md`'s `[Unreleased]` content folded into a dated `[VERSION]`
   entry, with a fresh empty `[Unreleased]` above it.

Prepare the metadata, write `release-notes.md`, and validate the tree:

```sh
just release-prepare "$VERSION"
just release-check
```

`just release-prepare` updates `VERSION` and `CHANGELOG.md`, writes the notes
that the release workflow will use, and runs the version check. It does not
commit, tag, dispatch, or publish anything; review the working tree diff and
`release-notes.md` before opening the pull request. `just release-check`
rejects non-SemVer versions and disagreement between `VERSION`, Meson's
version reader, Snap metadata, and the changelog, including missing or
duplicate release entries. The underlying tools remain available:

```sh
tools/prepare-release.sh "$VERSION" .
tools/check-release-version.sh "$VERSION" .
tools/extract-release-notes.sh "$VERSION" release-notes.md
```

Release-specific tooling, packaging, and documentation changes may travel in
the same release branch pull request. Meson reads the canonical `VERSION`
file at configure time, so there are no generated build files to edit.

## 2. Run the release gates on a pristine export

Build prerequisites and options are in [BUILDING.md](BUILDING.md), test
suites and skip policy in [TESTING.md](TESTING.md), and package recipes and
smoke checks in [PACKAGING.md](PACKAGING.md). The developer tree usually
carries unrelated changes and build churn, so validate exactly what will be
tagged:

```sh
git archive HEAD | tar -x -C /tmp/release-check/src
cd /tmp/release-check/src
tools/check-release-version.sh "$VERSION" .
meson setup build --prefix=/usr --wrap-mode=nodownload -Dgtk-mcp=disabled
meson compile -C build
HOME="$PWD" ./build/xmms/xmms-classic --version  # prints: xmms-classic $VERSION
meson test -C build --print-errorlogs            # GUI tests start their own Xvfb
sh tools/run-c-lint.sh
just dist                                        # produces and verifies xmms-$VERSION.tar.gz
```

Every command must exit 0. `meson test` runs the e2e suites, which need `xvfb`
and `xauth`. `just dist` builds the source archive, extracts it without Git
metadata, configures offline with Meson, compiles, runs the required tests,
verifies a staged install, and checks build cleanup and source integrity. Set
`SOURCE_DATE_EPOCH` to pin the archive timestamps and compare independent
builds; the archive helper writes deterministic tar and gzip output so repeated
archives are byte-identical.

Recommended before tagging: rehearse the package builds locally and validate
the built packages on real audio hardware. CI rehearses the same build paths
in the package rehearsal gate described below.
`tools/build-deb.sh` requires `lintian` (`sudo apt install lintian`), which the
release workflow otherwise runs only after the tag exists, and the snap recipe
needs `snapcraft`:

```sh
just package deb
just package appimage
just package snap
```

Run the explicit, audible release-validation procedure against real ALSA and
PipeWire-backed ALSA devices with the packaged builds:

```sh
just test-audio-hardware --backend both --format all \
  --alsa-device hw:CARD=...,DEV=... --pipewire-device default
```

It records device and backend versions, unavailable checks and a sanitized
report under `dist/reports/`; `just test-radio-live URL` adds explicit opt-in
live station metadata and cancellation checks. Automated CI never runs either
command, plays sound or opens public streams. See
[audio-hardware-validation.md](audio-hardware-validation.md) for the procedure
and how to record results without personal paths or station credentials.

`just package appimage` builds a self-contained amd64 AppImage from the source
archive on an Ubuntu 24.04 host, or inside an `ubuntu:24.04` container with
podman or docker elsewhere, and wraps the source archive, build, checksum, and
checker output under `dist/appimage/`, `dist/checksums/`, and `dist/reports/`.
`tools/check-appimage.sh` verifies the exact artifact name, type-2 AppImage
header, bundled plugins, fonts, runtime libraries, the PulseAudio ALSA plugin
and its conditional default routing, staged `unzip`, the desktop entry,
relocatable path overrides, `AppRun --version`, relocated startup, bundled
library and plugin mappings, helpers, a zipped `.wsz` skin, and bounded
playback. It carries no self-update metadata.

`just package snap` builds the strict core24 snap in `dist/snap/`, writes
`dist/checksums/snap-SHA256SUMS`, and saves the checker output in
`dist/reports/snap-report.txt`. The helper runs `snapcraft pack
--destructive-mode` on an Ubuntu 24.04 host and builds inside an `ubuntu:24.04`
container with podman or docker elsewhere. `tools/check-snap.sh` verifies the
packed squashfs, metadata, portable paths, plugins, fonts, desktop entry, and
staged smoke checks.

### The pre-tag package rehearsal gate

The three package build paths run in CI before any tag exists. The
"Package rehearsal" workflow
([`.github/workflows/package-rehearsal.yml`](../.github/workflows/package-rehearsal.yml))
builds and checks the two DEBs in the pinned ci-noble image and the AppImage
and the snap on `ubuntu-24.04`, using the same `tools/build-deb.sh`,
`tools/build-appimage.sh`, `tools/build-snap.sh`, `tools/check-appimage.sh`,
and `tools/check-snap.sh` commands as the release workflow below. It runs on
every pull request that changes a packaging surface and on every push to a
`release/*` branch. Any ref can be rehearsed on demand before it is tagged:

```sh
gh workflow run package-rehearsal.yml --ref "$BRANCH"
```

The workflow is strictly non-publishing. Its token is read-only, no step
creates a tag or release, and nothing is uploaded; a green run is the
evidence. Beyond building all three formats, it asserts that the packaged
DEB changelog carries the release commit date and that no archive member
carries a 1970 timestamp. Those checks cover the source-date breakage the
0.2.0 release run hit inside the pinned image, and the manual rehearsal
recorded in [release-rehearsal.md](release-rehearsal.md) covers the same
ground by hand.

A release candidate cannot reach tagging with an untested package recipe.
Tag only a commit with a green Package rehearsal run covering the DEB,
AppImage, and snap jobs. If no run exists for the commit, dispatch one with
the command above and wait for it before creating the tag. The recipe
contracts themselves are pinned by `tests/test-package-gate.sh` in the
`packaging` test suite: required build dependencies on every recipe surface,
the snap `override-build` wiring, source-date handling in the DEB path, and
the rehearsal's non-publishing wiring.

## 3. Merge, tag, and dispatch

Merge the preparation pull request, then tag `main`. The package rehearsal
gate must be green for the commit being tagged. If the merge produced a new
commit after the last rehearsal run, rehearse it first and wait for the run:

```sh
gh workflow run package-rehearsal.yml --ref main
```

Then create and push the annotated tag:

```sh
git switch main && git pull --ff-only
git tag -a "v$VERSION" -m "XMMS Classic $VERSION"
git push origin "v$VERSION"
```

A release tag must be annotated, use the exact `vMAJOR.MINOR.PATCH` form,
point at a `main` commit, match `VERSION` and the package metadata, and have
exactly one non-empty `CHANGELOG.md` entry.
Until the GitHub Release is published, a tag and version may be deleted or
force-updated to repair a candidate; after publication they are immutable, so
prepare a new version rather than moving a published tag.

Then dispatch **Linux packages and release** on that tag:

```sh
gh workflow run release-linux-packages.yml --ref "v$VERSION" -f "version=$VERSION"
```

Its first job repeats the tag checks above and fails closed on any mismatch.

## 4. Packages and the draft Release

The workflow builds in a digest-pinned Ubuntu 24.04 LTS Noble amd64 container.
The package job builds the source archive, builds both DEBs, runs lintian and
the Xvfb-backed package tests through `tools/build-deb.sh`, installs both packages, and
checks `xmms-classic --version` plus the development headers. Its artifact carries the
canonical source archive for the release.

The `build-appimage` job builds the self-contained amd64 AppImage from a clean
source tarball on `ubuntu-24.04` using the same `tools/build-appimage.sh` and
`tools/check-appimage.sh` the repository uses locally. It verifies
`xmms-classic_<version>_amd64.AppImage` and uploads it as an artifact.

The `build-snap` job builds the strict core24 snap from the tagged source using
the same `tools/build-snap.sh` and `tools/check-snap.sh` the repository uses
locally. It runs on `ubuntu-24.04`, verifies
`xmms-classic_<version>_amd64.snap`, and uploads it as an artifact.

Once release validation and all build jobs succeed, the final job re-verifies
the checksums of every downloaded artifact, assembles the release assets,
generates an SPDX SBOM (`SPDX-SBOM.json`) over them, seals the whole set into
a release-level `SHA256SUMS`, records a GitHub build provenance attestation
for each asset, and creates a draft GitHub Release named
`XMMS Classic $VERSION`, containing the two Ubuntu 24.04 DEBs, the source
archive, the `.AppImage`, the `.snap`, release notes, per-target metadata and
checksums, the SBOM, and the release-level `SHA256SUMS`. The attestation
records live on the repository, not in the release: nothing becomes public
until a maintainer publishes the draft.

Rerunning the workflow on the same tag repairs an existing draft and replaces
its assets. It refuses to touch a published Release.

## 5. Review and publish

Before publishing the draft:

1. confirm the tag and displayed version;
2. read the extracted release notes;
3. download the assets and run `sha256sum --check SHA256SUMS`;
4. inspect `SPDX-SBOM.json` for the components the assets ship;
5. verify the provenance of the assets you rely on, for example
   `gh attestation verify xmms-classic_<version>_amd64.AppImage --repo
   xmms-classic/xmms-classic`, or, when the installed `gh` has no
   `attestation` subcommand, the attestations-API fallback in
   [Verifying provenance without gh attestation](#verifying-provenance-without-gh-attestation);
6. install and smoke-test the Ubuntu 24.04 package pair on Ubuntu 24.04;
7. run the AppImage (`./xmms-classic_<version>_amd64.AppImage --version`) and
   smoke-test it, including audio playback on a PulseAudio/PipeWire host and
   loading a zipped `.wsz` skin;
8. sideload the snap (`sudo snap install --dangerous
   xmms-classic_<version>_amd64.snap`) and smoke-test it, including audio
   playback through the `audio-playback` PulseAudio socket; and
9. confirm release validation, the Ubuntu package job, the AppImage job, and the
   snap job succeeded for the tagged commit on `main`.

Then publish the draft. Publication is permanent: the tag, notes, and all
assets become release history and are never replaced. Delete the short-lived
release branch afterwards.

### Verifying provenance without gh attestation

`gh` 2.46 has no `gh attestation` subcommand, so the preferred command in
step 5 is unavailable on such hosts. The GitHub attestations API exposes the
same records read-only; the sequence below needs only `gh api`, `jq`,
`base64`, and `openssl`, and was executed against the published 0.2.0
release. Run it in the directory with the downloaded assets and
`SHA256SUMS`, after step 3 has checked the manifest:

```sh
ASSET=xmms-classic_<version>_amd64.AppImage
DIGEST=$(sha256sum "$ASSET" | cut -d' ' -f1)   # must equal the SHA256SUMS entry
gh api "/repos/xmms-classic/xmms-classic/attestations/sha256:$DIGEST" \
  > attestation.json
jq -r '.attestations[0].bundle.dsseEnvelope.payload' attestation.json |
  base64 -d > payload.json
jq -e --arg d "$DIGEST" '.subject | any(.digest.sha256 == $d)' payload.json
```

The subject digest must carry the `sha256:` prefix; bare hex returns 404.
The last command prints `true` and exits 0 when the attested statement covers
the asset. One attestation covers the whole release set. Prove that it covers
every reviewed file and the manifest itself:

```sh
awk '{print $1}' SHA256SUMS | sort > listed-digests
jq -r '.subject[].digest.sha256' payload.json | sort > attested-digests
comm -23 listed-digests attested-digests   # must print nothing
jq -e --arg d "$(sha256sum SHA256SUMS | cut -d' ' -f1)" \
  '.subject | any(.digest.sha256 == $d)' payload.json
```

Then verify the statement signature against the signing certificate the
bundle carries, and read the builder identity and provenance back:

```sh
jq -r '.attestations[0].bundle.dsseEnvelope.signatures[0].sig' attestation.json |
  base64 -d > dsse.sig
jq -r '.attestations[0].bundle.verificationMaterial.certificate.rawBytes' \
  attestation.json | base64 -d > leaf.der
pt='application/vnd.in-toto+json'
{ printf 'DSSEv1 %d %s %d ' "${#pt}" "$pt" "$(wc -c < payload.json)"
  cat payload.json
} > pae.bin
openssl x509 -inform der -in leaf.der -pubkey -noout > pubkey.pem
openssl dgst -sha256 -verify pubkey.pem -signature dsse.sig pae.bin   # Verified OK
openssl x509 -inform der -in leaf.der -noout -ext subjectAltName
jq '{ref: .predicate.buildDefinition.externalParameters.workflow.ref,
     commit: .predicate.buildDefinition.resolvedDependencies[0].digest.gitCommit,
     run: .predicate.runDetails.metadata.invocationId}' payload.json
```

The subject alternative name must be
`https://github.com/xmms-classic/xmms-classic/.github/workflows/release-linux-packages.yml@refs/tags/v<version>`,
the printed `ref` must be `refs/tags/v<version>`, and `commit` must equal
`git rev-parse "v<version>^{commit}"` for the tag under review. This fallback
binds the reviewed bytes to the attested statement and checks the statement
signature against the certificate the bundle carries, but it does not
validate the Fulcio certificate chain or the Rekor transparency log entry;
`gh attestation verify` and other Sigstore verifiers such as `cosign` do.
Run the step 5 command whenever the installed `gh` has `gh attestation`.

## 6. Publish the snap to the Snap Store

The store entry is `xmms-classic`, a strict-confinement core24 snap (ADR 0008).
The release workflow never touches the store. After the GitHub Release is
public, dispatch **Snap Store publish**:

```sh
gh workflow run snap-publish.yml --ref main \
  -f "tag=v$VERSION" -f "channel=edge"
```

The channel defaults to `edge`. The workflow checks the channel and credential,
refuses a draft release, downloads the release's
`xmms-classic_<version>_amd64.snap` and `SHA256SUMS`, verifies the checksum
against that manifest, uploads it with `canonical/action-publish`, and waits
for the public store info API to serve the release version on
`latest/<channel>`. The store therefore only ever receives the snap bytes that
were verified against the published release. A publish to `beta`, `candidate`,
or `stable` is accepted deliberately and announced; promotion remains manual.

Publishing authenticates with the repository secret
`SNAPCRAFT_STORE_CREDENTIALS`, a `snapcraft export-login` export scoped to the
`xmms-classic` snap and the `package_access`, `package_push`,
`package_update`, and `package_release` ACLs:

```sh
snapcraft export-login --snaps xmms-classic \
  --acls package_access,package_push,package_update,package_release \
  snap-login.txt
```

Store the file contents as the repository secret and delete the local file.
The exoshelf credential is scoped to `exoshelf` only and cannot upload this
snap. The store listing text seeds from the recipe on first upload; later
listing edits (screenshots, category, banner) are maintained on the Snapcraft
dashboard, not in git.

## Rollback and hotfixes

A published GitHub Release is immutable release history, not a deployment that
can be rolled back. If a published artifact is defective: mark it in the release
notes, branch from the maintained commit, prepare and test a new patch version,
and publish it through this same process. For a bad snap revision, close the
faulty revision on the affected channel and publish the new patch version; do
not rewrite release assets. An unpublished release tag may instead be deleted or
force-updated and its version reused before publication, as described above.

## Environment caveats

- Meson builds catalogs out of tree. If a local gettext tool updates `po/*.po`
  or `po/*.gmo`, those files are tracked; never include unintended churn in a
  commit. Restore them with `git checkout HEAD -- po/`.
- The build is defined only by Meson (`meson.build` and `meson_options.txt`);
  there are no shipped generated Autotools files.
- On `gh` 2.46, `gh pr edit` can fail with a retired GraphQL field and
  `gh attestation` is missing entirely. Update a pull request body through
  the REST API instead
  (`gh api -X PATCH repos/xmms-classic/xmms-classic/pulls/<n> -F body=@file.md`),
  and verify provenance with the attestations-API fallback in
  [Verifying provenance without gh attestation](#verifying-provenance-without-gh-attestation).

## Implementation references

The package workflow
([`.github/workflows/release-linux-packages.yml`](../.github/workflows/release-linux-packages.yml))
pins the Ubuntu 24.04 LTS [Ubuntu](https://hub.docker.com/_/ubuntu) container
image by manifest digest, dispatches only on tags, and keeps build jobs
read-only; the final job alone receives `contents: write`, and additionally
`id-token: write` and `attestations: write` for provenance attestations.
Draft assembly uses the pinned GitHub artifact actions, the pinned
`anchore/sbom-action` and `actions/attest-build-provenance` steps for the SPDX
SBOM and provenance, and `gh release create --verify-tag --draft`.
The snap publish workflow is
[`.github/workflows/snap-publish.yml`](../.github/workflows/snap-publish.yml);
the recipe is [`snap/snapcraft.yaml`](../snap/snapcraft.yaml), with
[`tools/build-snap.sh`](../tools) and [`tools/check-snap.sh`](../tools) for
local packing and gating (ADR 0008). The AppImage builders are
[`tools/build-appimage.sh`](../tools) and
[`tools/check-appimage.sh`](../tools). The pre-tag rehearsal is
[`.github/workflows/package-rehearsal.yml`](../.github/workflows/package-rehearsal.yml),
with its recipe contracts in
[`tests/test-package-gate.sh`](../tests/test-package-gate.sh). Release
tooling lives in
[`tools/`](../tools) (`check-release-version.sh`, `extract-release-notes.sh`,
`build-deb.sh`, `build-appimage.sh`) and is covered by
[`tests/test-release-tools.sh`](../tests/test-release-tools.sh) and
[`tests/test-package-recipes.sh`](../tests/test-package-recipes.sh). Package
recipes follow the official
[Debian maintainer reference](https://www.debian.org/doc/manuals/debmake-doc/).
