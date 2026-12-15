# Release process

XMMS Classic uses deliberate, manually tested releases. Merging a pull request to
`main` runs no CI; the automated gates are local. Official releases start as
draft GitHub Releases, created by a manually dispatched workflow run on an
annotated `v*` tag. Publishing the draft is a manual maintainer decision after
its notes and artifacts have been reviewed. Publishing the snap to the Snap
Store is a second manual dispatch after the release is public.

## Release lifecycle

```text
pull requests -> main
             -> release/VERSION preparation PR (version bump, changelog)
             -> release gates on a pristine export of the commit
             -> merge, then annotated vVERSION tag on main
             -> manual dispatch of "Linux packages and release" on the tag
             -> Linux Mint 22.3 + Ubuntu 26.04 package builds (lintian, tests)
             -> strict core24 snap pack and gate on Ubuntu 24.04
             -> draft GitHub Release
             -> manual review, install tests, publication
             -> manual dispatch of "Snap Store publish" (default latest/edge)
```

## 1. Prepare the release branch

Pick a SemVer `MAJOR.MINOR.PATCH` version, branch from an up-to-date `main`
(`release/VERSION`), and commit exactly three changes:

1. the version in `configure.in` (`AM_INIT_AUTOMAKE`);
2. the same version in the shipped generated `configure` (its single
   `VERSION=` line);
3. `CHANGELOG.md`'s `[Unreleased]` content folded into a dated `[VERSION]`
   entry, with a fresh empty `[Unreleased]` above it.

The legacy Autotools stack cannot be regenerated unchanged with modern
`autoreconf`; update the narrowly scoped generated version fields rather than
committing a broad regeneration. The edited `configure` line is verifiable
against a real regeneration: `autoconf -o /tmp/configure.check`, then compare.

Validate the metadata and open the pull request:

```sh
tools/check-release-version.sh "$VERSION" .
tools/extract-release-notes.sh "$VERSION" release-notes.md
```

The first rejects non-SemVer versions, disagreement between source and
generated metadata, missing changelog entries, and duplicate headings. The
second writes what the release workflow will use as the release notes.

## 2. Run the release gates on a pristine export

The developer tree usually carries unrelated changes and build churn, so
validate exactly what will be tagged:

```sh
git archive HEAD | tar -x -C /tmp/release-check/src
cd /tmp/release-check/src
tools/check-release-version.sh "$VERSION" .
./configure && make -j"$(nproc)"
HOME="$PWD" ./xmms/xmms --version        # prints: xmms $VERSION
xvfb-run --auto-servernum make check     # e2e suites self-host their Xvfb
make lint
xvfb-run --auto-servernum make distcheck # produces xmms-$VERSION.tar.gz
```

Every command must exit 0. `make check` runs the e2e suites, which need `xvfb`
and `xauth`; `make distcheck` is the distribution gate that catches files
missing from the tarball.

Optional, but recommended before tagging: rehearse the package builds.
`tools/build-deb.sh` requires `lintian` (`sudo apt install lintian`), which the
release workflow otherwise runs only after the tag exists, and the snap recipe
needs `snapcraft`:

```sh
make \
  DEB_SOURCE_ARCHIVE="$PWD/xmms-$VERSION.tar.gz" \
  DEB_OUTPUT_DIR="$PWD/deb-artifacts" \
  deb
make snap
make check-snap
```

`make snap` runs `snapcraft pack --destructive-mode` on an Ubuntu 24.04 host;
on a different Ubuntu release it builds inside an `ubuntu:24.04` container
with podman or docker. `make check-snap` verifies the packed squashfs,
metadata, snap-relative paths, plugins, fonts, and desktop entry.

## 3. Merge, tag, and dispatch

Merge the preparation pull request, then tag `main`:

```sh
git switch main && git pull --ff-only
git tag -a "v$VERSION" -m "XMMS Classic $VERSION"
git push origin "v$VERSION"
```

A release tag must be annotated, use the exact `vMAJOR.MINOR.PATCH` form,
point at a `main` commit, match `configure.in` and `configure`, and have
exactly one non-empty `CHANGELOG.md` entry. Treat a pushed tag as final: if a
release step fails afterwards, prepare a new patch version rather than moving
the tag.

Then dispatch **Linux packages and release** on that tag:

```sh
gh workflow run release-linux-packages.yml --ref "v$VERSION" -f "version=$VERSION"
```

Its first job repeats the tag checks above and fails closed on any mismatch.

## 4. Packages and the draft Release

The workflow builds in digest-pinned Linux Mint 22.3 Zena and Ubuntu 26.04
Resolute amd64 containers. Each target builds the source archive, builds both
DEBs, runs lintian and the Xvfb-backed package tests through `make deb`,
installs both packages, and checks `xmms --version` plus the development
headers. The Mint artifact also carries the canonical source archive.

The `build-snap` job builds the strict core24 snap from the tagged source using
the same `tools/build-snap.sh` and `tools/check-snap.sh` the repository uses
locally. It runs on `ubuntu-24.04`, verifies
`xmms-classic_<version>_amd64.snap`, and uploads it as an artifact.

Once release validation and all build jobs succeed, the final job re-verifies
the checksums and creates a draft GitHub Release named `XMMS Classic $VERSION`,
containing four DEBs, the source archive, the `.snap`, release notes,
per-target metadata and checksums, and a release-level `SHA256SUMS`.

Rerunning the workflow on the same tag repairs an existing draft and replaces
its assets. It refuses to touch a published Release.

## 5. Review and publish

Before publishing the draft:

1. confirm the tag and displayed version;
2. read the extracted release notes;
3. download the source archive and verify `SHA256SUMS`;
4. install and smoke-test each package pair on its named distribution;
5. sideload the snap (`sudo snap install --dangerous
   xmms-classic_<version>_amd64.snap`) and smoke-test it; and
6. confirm release validation, both package jobs, and the snap job succeeded
   for the tagged commit on `main`.

Then publish the draft. Publication is permanent: the tag, notes, and all
assets become release history and are never replaced. Delete the short-lived
release branch afterwards.

## 6. Publish the snap to the Snap Store

The store entry is `xmms-classic`, a strict-confinement core24 snap (ADR 0008).
The release workflow never touches the store. After the GitHub Release is
public, dispatch **Snap Store publish**:

```sh
gh workflow run snap-publish.yml --ref main \
  -f "tag=v$VERSION" -f "channel=edge"
```

The channel defaults to `edge`. The workflow checks the channel and credential,
downloads the release's `xmms-classic_<version>_amd64.snap` and `SHA256SUMS`,
verifies the checksum, uploads it with `canonical/action-publish`, and waits
for the public store info API to serve the release version on
`latest/<channel>`. A publish to `beta`, `candidate`, or `stable` is accepted
deliberately and announced; promotion remains manual.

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

A GitHub Release is immutable release history, not a deployment that can be
rolled back. If a published artifact is defective: mark it in the release
notes, branch from the maintained commit, prepare and test a new patch
version, and publish it through this same process. For a bad snap revision,
close the faulty revision on the affected channel and publish the new patch
version; do not rewrite release assets.

## Environment caveats

- Building re-merges the translation catalogs: after almost any source change,
  and always on `make dist`, `po/*.po` and `po/*.gmo` show as modified. Those
  files are tracked; never include the churn in a commit.
  `git checkout HEAD -- po/` restores them, and running
  `touch po/*.po po/*.gmo` afterwards keeps the next build from re-merging
  them again.
- The bundled Autotools files are the build system (`CONTRIBUTING.md` records
  the details); never commit a broad `autoreconf` diff.
- On `gh` 2.46, `gh pr edit` can fail with a retired GraphQL field; update a
  pull request body through the REST API instead
  (`gh api -X PATCH repos/xmms-classic/xmms-classic/pulls/<n> -F body=@file.md`).

## Implementation references

The package workflow
([`.github/workflows/release-linux-packages.yml`](../.github/workflows/release-linux-packages.yml))
pins the
[Linux Mint](https://hub.docker.com/r/linuxmintd/mint22.3-amd64) and
[Ubuntu](https://hub.docker.com/_/ubuntu) container images by manifest digest,
dispatches only on tags, and keeps build jobs read-only; the final job alone
receives `contents: write`. Draft assembly uses the pinned GitHub artifact
actions and `gh release create --verify-tag --draft`. The snap publish workflow
is [`.github/workflows/snap-publish.yml`](../.github/workflows/snap-publish.yml);
the recipe is [`snap/snapcraft.yaml`](../snap/snapcraft.yaml), with
[`tools/build-snap.sh`](../tools) and [`tools/check-snap.sh`](../tools) for
local packing and gating (ADR 0008). Release tooling lives in
[`tools/`](../tools) (`check-release-version.sh`, `extract-release-notes.sh`,
`build-deb.sh`) and is covered by
[`tests/test-release-tools.sh`](../tests/test-release-tools.sh). Package
recipes follow the official
[Debian maintainer reference](https://www.debian.org/doc/manuals/debmake-doc/).
