#!/bin/sh
# Contract tests for the pre-tag package gate (xmms-classic-fgh9).
#
# The tag-triggered release workflow used to be the first place the DEB,
# AppImage and snap recipes ran, so recipe breakage reached release tags.
# These contracts pin the fixes from the 0.2.0 release (required build
# dependencies, the snap override-build working directory, DEB source-date
# handling), the non-publishing rehearsal workflow that exercises the three
# build paths before tagging, and the documented release-process gate.
#
# Sibling seams, keep the new assertions in the matching section:
#   - xmms-classic-gh6p extends "Source-date handling" with the
#     source-archive.sh epoch-0 fallback contract.
#   - xmms-classic-usto extends "Package prerequisite reporting" with GHCR
#     auth reporting in package prerequisite checks (also see
#     tests/test-package-commands.sh for the tool-check contracts).
set -eu

srcdir=${1:-.}
failures=0

ok()
{
	echo "ok - $1"
}

not_ok()
{
	echo "not ok - $1" >&2
	failures=$((failures + 1))
}

require_file()
{
	if test -f "$srcdir/$1"; then
		ok "includes $1"
	else
		not_ok "includes $1"
	fi
}

require_text()
{
	file=$1
	text=$2
	description=$3
	if test -f "$srcdir/$file" && grep -F -- "$text" "$srcdir/$file" >/dev/null; then
		ok "$description"
	else
		not_ok "$description"
	fi
}

require_absent_text()
{
	file=$1
	text=$2
	description=$3
	if test -f "$srcdir/$file" && ! grep -F -- "$text" "$srcdir/$file" >/dev/null; then
		ok "$description"
	else
		not_ok "$description"
	fi
}

for file in \
	.github/workflows/package-rehearsal.yml \
	.github/workflows/release-linux-packages.yml \
	docs/PACKAGING.md \
	docs/releases.md \
	packaging/debian/control \
	snap/snapcraft.yaml \
	tools/build-appimage.sh \
	tools/build-deb.sh \
	tools/build-snap.sh \
	tools/check-appimage.sh \
	tools/check-snap.sh \
	tools/package.sh \
	tools/source-archive.sh
do
	require_file "$file"
done

#
# Rehearsal build paths: the workflow must exercise the same DEB, AppImage
# and snap build commands as the tag-triggered release workflow.
#
require_text .github/workflows/package-rehearsal.yml \
	'sh tools/source-archive.sh create' \
	'rehearsal creates the release source archive'
require_text .github/workflows/package-rehearsal.yml \
	'sh tools/build-deb.sh' \
	'rehearsal builds both DEBs'
require_text .github/workflows/package-rehearsal.yml \
	'tools/build-appimage.sh' \
	'rehearsal builds the AppImage'
require_text .github/workflows/package-rehearsal.yml \
	'tools/check-appimage.sh' \
	'rehearsal gates the AppImage payload'
require_text .github/workflows/package-rehearsal.yml \
	'tools/build-snap.sh' \
	'rehearsal packs the snap'
require_text .github/workflows/package-rehearsal.yml \
	'tools/check-snap.sh' \
	'rehearsal gates the snap payload'

#
# Rehearsal triggers: packaging changes and release branches rehearse, and a
# workflow_dispatch dry run works on any ref without a tag.
#
require_text .github/workflows/package-rehearsal.yml 'pull_request:' \
	'rehearsal runs for pull requests'
require_text .github/workflows/package-rehearsal.yml "      - 'packaging/**'" \
	'rehearsal covers packaging recipe changes'
require_text .github/workflows/package-rehearsal.yml "      - 'snap/**'" \
	'rehearsal covers snap recipe changes'
require_text .github/workflows/package-rehearsal.yml \
	"      - '.github/workflows/release-linux-packages.yml'" \
	'rehearsal covers release workflow changes'
require_text .github/workflows/package-rehearsal.yml 'push:' \
	'rehearsal runs on branch pushes'
require_text .github/workflows/package-rehearsal.yml "      - 'release/**'" \
	'rehearsal covers release branches'
require_text .github/workflows/package-rehearsal.yml 'workflow_dispatch:' \
	'rehearsal supports a documented dry run dispatch'
require_absent_text .github/workflows/release-linux-packages.yml 'pull_request:' \
	'release packaging stays off pull requests'
require_absent_text .github/workflows/release-linux-packages.yml 'push:' \
	'release packaging stays off branch pushes'

#
# Non-publishing guarantee: the rehearsal never creates a tag or release and
# never uploads an artifact.
#
require_text .github/workflows/package-rehearsal.yml 'contents: read' \
	'rehearsal keeps the contents token read-only'
require_text .github/workflows/package-rehearsal.yml 'packages: read' \
	'rehearsal reads only the pinned image package'
require_absent_text .github/workflows/package-rehearsal.yml 'contents: write' \
	'rehearsal cannot write repository contents'
require_absent_text .github/workflows/package-rehearsal.yml 'gh release' \
	'rehearsal never creates a GitHub Release'
require_absent_text .github/workflows/package-rehearsal.yml 'git tag' \
	'rehearsal never creates a tag'
require_absent_text .github/workflows/package-rehearsal.yml 'git push' \
	'rehearsal never pushes'
require_absent_text .github/workflows/package-rehearsal.yml 'upload-artifact' \
	'rehearsal never uploads an artifact'
require_absent_text .github/workflows/package-rehearsal.yml 'attest' \
	'rehearsal mints no provenance attestation'
require_absent_text .github/workflows/package-rehearsal.yml 'action-publish' \
	'rehearsal never publishes to the Snap Store'

#
# Required build dependencies (the 0.2.0 release broke on all three recipe
# surfaces losing libxtst-dev, and the snap losing build-essential).
#
require_text packaging/debian/control 'libxtst-dev' \
	'Debian Build-Depends keep libxtst-dev'
require_text tools/build-appimage.sh 'libxtst-dev' \
	'AppImage builder image installs libxtst-dev'
require_text .github/workflows/release-linux-packages.yml 'libxtst-dev' \
	'release AppImage job installs libxtst-dev'
require_text .github/workflows/package-rehearsal.yml 'libxtst-dev' \
	'rehearsal AppImage job installs libxtst-dev'
require_text snap/snapcraft.yaml '      - libxtst-dev' \
	'snap build-packages keep libxtst-dev'
require_text snap/snapcraft.yaml '      - build-essential' \
	'snap build-packages keep build-essential'
require_text tools/build-appimage.sh 'build-essential' \
	'AppImage builder image installs build-essential'
require_text .github/workflows/release-linux-packages.yml 'build-essential' \
	'release AppImage job installs build-essential'
require_text .github/workflows/package-rehearsal.yml 'build-essential' \
	'rehearsal AppImage job installs build-essential'

#
# Snap build wiring: override-build must run from CRAFT_PART_SRC or the
# Meson plugin cannot find meson.build (0.2.0 release breakage).
#
require_text snap/snapcraft.yaml 'cd "$CRAFT_PART_SRC"' \
	'snap override-build runs from CRAFT_PART_SRC'
require_absent_text snap/snapcraft.yaml 'CRAFT_PART_BUILD' \
	'snap override-build never references CRAFT_PART_BUILD'

#
# Source-date handling: the pinned ci-noble image has no git, so the DEB
# path must take the epoch from SOURCE_DATE_EPOCH (read from the commit on
# the runner) with an archive-mtime fallback, and the release and rehearsal
# workflows must pass it across the container boundary (0.2.0 release
# breakage: epoch-0 files that lintian rejected).
#
require_text tools/build-deb.sh \
	'source_date_epoch=${SOURCE_DATE_EPOCH:-$(stat -c %Y "$source_archive")}' \
	'DEB build derives the epoch from SOURCE_DATE_EPOCH or the archive mtime'
require_absent_text tools/build-deb.sh 'git ' \
	'DEB build never needs git in the pinned image'
require_text .github/workflows/release-linux-packages.yml \
	'source_date_epoch=$(git show -s --format=%ct "${GITHUB_SHA}")' \
	'release validate-release reads the commit timestamp on the runner'
require_text .github/workflows/release-linux-packages.yml \
	'SOURCE_DATE_EPOCH: ${{ needs.validate-release.outputs.source-date-epoch }}' \
	'release package job consumes the runner-side epoch'
require_text .github/workflows/package-rehearsal.yml \
	'source_date_epoch=$(git show -s --format=%ct "${GITHUB_SHA}")' \
	'rehearsal reads the commit timestamp on the runner'
require_text .github/workflows/package-rehearsal.yml \
	'SOURCE_DATE_EPOCH: ${{ needs.source-date.outputs.source-date-epoch }}' \
	'rehearsal DEB job consumes the runner-side epoch'
require_text .github/workflows/package-rehearsal.yml 'changelog.Debian.gz' \
	'rehearsal asserts the packaged changelog carries the commit date'
require_text .github/workflows/package-rehearsal.yml '1970-01-01' \
	'rehearsal rejects epoch-0 archive timestamps'

# xmms-classic-gh6p: extend this block with the source-archive.sh epoch-0
# fallback contract. Today the helper only validates an explicit
# SOURCE_DATE_EPOCH and falls back to 0 without git; that fallback is what
# produced the 1970 files inside the pinned image.
require_text tools/source-archive.sh \
	'SOURCE_DATE_EPOCH must be a non-negative integer' \
	'source archive validates an explicit SOURCE_DATE_EPOCH'
require_text tools/source-archive.sh 'epoch=0' \
	'source archive keeps its documented epoch-0 fallback for now'

#
# Package prerequisite reporting. xmms-classic-usto extends this block with
# GHCR auth reporting; the per-tool contracts live in
# tests/test-package-commands.sh.
#
require_text tools/package.sh 'nothing was installed' \
	'prerequisite checks report without installing'

#
# Release-process gate documentation: the release candidate cannot reach
# tagging with an untested recipe.
#
require_text docs/releases.md 'package-rehearsal.yml' \
	'release process names the package rehearsal workflow'
require_text docs/releases.md 'gh workflow run package-rehearsal.yml' \
	'release process documents the dry run dispatch'
require_text docs/PACKAGING.md 'test-package-gate' \
	'packaging docs name the gate contract tests'

if test "$failures" -ne 0; then
	echo "$failures package gate checks failed" >&2
	exit 1
fi
