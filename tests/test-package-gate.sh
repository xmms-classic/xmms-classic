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

# xmms-classic-gh6p covers the source-archive.sh epoch contract: an
# explicit SOURCE_DATE_EPOCH wins, then the Git commit time, then the
# newest mtime of the files that go into the archive, and a tree whose
# newest timestamp is still the epoch fails with a clear error instead of
# writing the 1970 files lintian rejected. The runner-side wiring pinned
# above keeps the pinned ci-noble image (no Git) on the commit timestamp;
# the mtime fallback keeps gitless exports of a released tree working.
require_text tools/source-archive.sh \
	'SOURCE_DATE_EPOCH must be a non-negative integer' \
	'source archive validates an explicit SOURCE_DATE_EPOCH'
require_text tools/source-archive.sh 'using newest source mtime' \
	'source archive announces the gitless mtime fallback'
require_text tools/source-archive.sh \
	'cannot determine SOURCE_DATE_EPOCH without Git history' \
	'source archive explains the gitless epoch failure'
require_text tools/source-archive.sh \
	'set SOURCE_DATE_EPOCH to a non-zero Unix timestamp' \
	'source archive names the env the runner-side wiring supplies'
require_absent_text tools/source-archive.sh 'epoch=0' \
	'source archive has no silent epoch-0 fallback left'
require_text .github/workflows/release-linux-packages.yml \
	'source-date-epoch: ${{ steps.validate.outputs.source_date_epoch }}' \
	'release validate-release publishes the runner-side epoch'
require_text .github/workflows/package-rehearsal.yml \
	'source-date-epoch: ${{ steps.validate.outputs.source_date_epoch }}' \
	'rehearsal source-date job publishes the runner-side epoch'

# Behavioral cover for the contract above: run create against tiny fixture
# trees with Git removed from PATH, the way the pinned ci-noble image runs
# it, and feed the result to build-deb.sh's exact source-date derivation.
epoch_missing=
epoch_tools='basename cat cp date dirname find grep gzip ln mkdir mktemp rm sed sh sort stat tail tar touch tr xargs'
for epoch_tool in $epoch_tools; do
	if ! command -v "$epoch_tool" >/dev/null 2>&1; then
		epoch_missing="$epoch_missing $epoch_tool"
	fi
done
if test -n "$epoch_missing"; then
	ok "gitless create without SOURCE_DATE_EPOCH (skipped: missing host tools:$epoch_missing)"
	ok "gitless create with SOURCE_DATE_EPOCH (skipped: missing host tools:$epoch_missing)"
	ok "gitless create feeds the DEB source-date derivation (skipped: missing host tools:$epoch_missing)"
else
	epoch_tmp=$(mktemp -d "${TMPDIR:-/tmp}/xmms-package-gate-epoch.XXXXXX")
	trap 'rm -rf "$epoch_tmp"' EXIT HUP INT TERM
	epoch_bin=$epoch_tmp/bin
	mkdir -p "$epoch_bin"
	for epoch_tool in $epoch_tools; do
		ln -s "$(command -v "$epoch_tool")" "$epoch_bin/$epoch_tool"
	done

	# make_epoch_fixture ROOT STAMP: a minimal source tree carrying the
	# real helper, every file stamped STAMP seconds after the epoch.
	make_epoch_fixture()
	{
		mef_root=$1
		mef_stamp=$2
		mkdir -p "$mef_root/src/tools"
		cp "$srcdir/tools/source-archive.sh" \
			"$mef_root/src/tools/source-archive.sh"
		printf '9.9.9\n' > "$mef_root/src/VERSION"
		printf 'fixture\n' > "$mef_root/src/meson.build"
		touch -d "@$mef_stamp" "$mef_root/src/VERSION" \
			"$mef_root/src/meson.build" \
			"$mef_root/src/tools/source-archive.sh"
	}

	# run_epoch_create ROOT EPOCH OUT LOG: run create with Git removed
	# from PATH (the shared epoch_bin tool set); an empty EPOCH leaves
	# SOURCE_DATE_EPOCH unset. Sets rec_rc to the helper's exit status.
	run_epoch_create()
	{
		rec_root=$1
		rec_epoch=$2
		rec_out=$3
		rec_log=$4
		rec_rc=0
		(
			cd "$rec_root/src" || exit 1
			if test -n "$rec_epoch"; then
				PATH=$epoch_bin SOURCE_DATE_EPOCH=$rec_epoch \
					sh tools/source-archive.sh create "$rec_out"
			else
				unset SOURCE_DATE_EPOCH
				PATH=$epoch_bin \
					sh tools/source-archive.sh create "$rec_out"
			fi
		) > "$rec_log" 2>&1 || rec_rc=$?
	}

	# extract_stamp ARCHIVE MEMBER: the mtime of MEMBER inside ARCHIVE.
	extract_stamp()
	{
		es_archive=$1
		es_member=$2
		es_out=
		es_xdir=$(mktemp -d "$epoch_tmp/extract.XXXXXX")
		if tar -xzf "$es_archive" -C "$es_xdir" 2>/dev/null; then
			es_out=$(stat -c %Y "$es_xdir/$es_member" 2>/dev/null) || es_out=
		fi
		rm -rf "$es_xdir"
		printf '%s\n' "$es_out"
	}

	make_epoch_fixture "$epoch_tmp/explicit" 1700000000
	run_epoch_create "$epoch_tmp/explicit" 1234567890 \
		"$epoch_tmp/explicit.tar.gz" "$epoch_tmp/explicit.log"
	if test "$rec_rc" -eq 0; then
		ok "gitless create honors an explicit SOURCE_DATE_EPOCH"
	else
		not_ok "gitless create honors an explicit SOURCE_DATE_EPOCH (rc $rec_rc)"
		sed 's/^/  /' "$epoch_tmp/explicit.log" >&2
	fi
	explicit_stamp=$(extract_stamp "$epoch_tmp/explicit.tar.gz" \
		xmms-9.9.9/VERSION)
	if test "$explicit_stamp" = 1234567890; then
		ok "explicit SOURCE_DATE_EPOCH stamps the archive members"
	else
		not_ok "explicit SOURCE_DATE_EPOCH stamps the archive members (got '${explicit_stamp:-none}')"
	fi

	make_epoch_fixture "$epoch_tmp/fallback" 1700000000
	run_epoch_create "$epoch_tmp/fallback" "" \
		"$epoch_tmp/fallback.tar.gz" "$epoch_tmp/fallback.log"
	if test "$rec_rc" -eq 0; then
		ok "gitless create without SOURCE_DATE_EPOCH falls back to the source mtimes"
	else
		not_ok "gitless create without SOURCE_DATE_EPOCH falls back to the source mtimes (rc $rec_rc)"
		sed 's/^/  /' "$epoch_tmp/fallback.log" >&2
	fi
	if grep -q 'using newest source mtime' "$epoch_tmp/fallback.log"; then
		ok "mtime fallback is announced, never silent"
	else
		not_ok "mtime fallback is announced, never silent"
	fi
	fallback_stamp=$(extract_stamp "$epoch_tmp/fallback.tar.gz" \
		xmms-9.9.9/VERSION)
	if test "$fallback_stamp" = 1700000000; then
		ok "mtime fallback stamps the archive with the source timestamps"
	else
		not_ok "mtime fallback stamps the archive with the source timestamps (got '${fallback_stamp:-none}')"
	fi
	if test -f "$epoch_tmp/fallback.tar.gz" &&
		! tar --full-time -tvf "$epoch_tmp/fallback.tar.gz" |
			grep -q '1970-01-01'; then
		ok "gitless archive carries no 1970-01-01 timestamps"
	else
		not_ok "gitless archive carries no 1970-01-01 timestamps"
	fi

	make_epoch_fixture "$epoch_tmp/zero" 0
	run_epoch_create "$epoch_tmp/zero" "" \
		"$epoch_tmp/zero.tar.gz" "$epoch_tmp/zero.log"
	if test "$rec_rc" -ne 0 &&
		grep -q 'SOURCE_DATE_EPOCH' "$epoch_tmp/zero.log"; then
		ok "gitless create refuses an epoch-0 archive with a clear error"
	else
		not_ok "gitless create refuses an epoch-0 archive with a clear error (rc $rec_rc)"
		sed 's/^/  /' "$epoch_tmp/zero.log" >&2
	fi
	if test ! -e "$epoch_tmp/zero.tar.gz"; then
		ok "refused create writes no archive"
	else
		not_ok "refused create writes no archive"
	fi

	# build-deb.sh derives the changelog date from SOURCE_DATE_EPOCH or
	# the archive mtime (pinned above). Derive it from the gitless
	# fallback archive exactly the way the package build does.
	deb_date=
	if test -f "$epoch_tmp/fallback.tar.gz" &&
		deb_date=$(
			unset SOURCE_DATE_EPOCH
			source_archive=$epoch_tmp/fallback.tar.gz
			source_date_epoch=${SOURCE_DATE_EPOCH:-$(stat -c %Y "$source_archive")}
			test "$source_date_epoch" -ne 0
			date --date="@$source_date_epoch" --rfc-email
		) && test -n "$deb_date" && ! printf '%s\n' "$deb_date" | grep -q 1970; then
		ok "DEB changelog date derived from the gitless archive is not 1970"
	else
		not_ok "DEB changelog date derived from the gitless archive is not 1970 (got '${deb_date:-none}')"
	fi
fi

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
