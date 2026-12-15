#!/bin/sh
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

require_absent_file()
{
	if test -e "$srcdir/$1"; then
		not_ok "does not include $1"
	else
		ok "does not include $1"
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

# The website publish step only runs on main, so its invariants have to be
# checked inside that step: an export that is commented out or moved to another
# step would still satisfy a whole-file match.
require_publish_step_text()
{
	regex=$1
	description=$2
	if sed -n '/- name: Publish to xmms-classic/,$p' \
		"$srcdir/.github/workflows/pages.yml" | grep -Eq "$regex"; then
		ok "$description"
	else
		not_ok "$description"
	fi
}

for file in \
	tests/test-c-lint.sh \
	tools/cppcheck-suppressions.txt \
	tools/run-c-lint.sh \
	packaging/xmms.desktop \
	packaging/debian/control \
	packaging/debian/copyright \
	packaging/debian/libxmms-dev.install \
	packaging/debian/rules \
	packaging/debian/source/format \
	packaging/debian/xmms.install \
	tools/build-deb.sh \
	tools/build-snap.sh \
	tools/check-snap.sh \
	snap/snapcraft.yaml \
	.github/workflows/release-linux-packages.yml \
	.github/workflows/snap-publish.yml
do
	require_file "$file"
done

require_text Makefile.am 'deb:' \
	'exposes a top-level make deb target'
require_text Makefile.am '$(MAKE) dist-gzip' \
	'creates a source archive for local Debian builds'
require_text Makefile.am '.PHONY: deb lint' \
	'exposes lint as a phony top-level target'
require_text Makefile.am 'lint:' \
	'exposes the public C lint target'
require_text Makefile.am 'tools/run-c-lint.sh' \
	'runs C lint through the shared helper'
require_text Makefile.in 'lint:' \
	'ships the generated C lint target'
require_text tests/Makefile 'test-c-lint:' \
	'runs C lint contract tests from make check'
require_text Makefile.am 'tools/cppcheck-suppressions.txt' \
	'distributes the C lint baseline'
require_text Makefile.am 'docs/architecture/build-and-test.md' \
	'distributes the C lint architecture guide'
require_text tests/Makefile 'test-comment-guard:' \
	'runs comment ratio guard contract tests from make check'
if [ -f .beads/hooks/pre-push ]; then
	require_text .beads/hooks/pre-push 'check-comment-ratio.py' \
		'wires the comment ratio guard into pre-push'
fi
require_text docs/architecture/build-and-test.md 'check-comment-ratio.py' \
	'documents the comment ratio guard'
if [ -f .github/workflows/ci.yml ]; then
	require_text .github/workflows/ci.yml 'check-comment-ratio.py' \
		'enforces the comment ratio in CI'
	require_text .github/workflows/ci.yml 'test-comment-guard.sh' \
		'runs the comment guard contract tests in CI'
fi
require_text tests/Makefile 'test-file-length-guard:' \
	'runs file length guard contract tests from make check'
if [ -f .beads/hooks/pre-push ]; then
	require_text .beads/hooks/pre-push 'check-file-length.py' \
		'wires the file length guard into pre-push'
fi
if [ -f .github/workflows/ci.yml ]; then
	require_text .github/workflows/ci.yml 'check-file-length.py' \
		'enforces the file length limit in CI'
	require_text .github/workflows/ci.yml 'test-file-length-guard.sh' \
		'runs the file length guard contract tests in CI'
fi
require_text docs/architecture/build-and-test.md 'check-file-length.py' \
	'documents the file length guard'
require_text Makefile.am 'tools/build-deb.sh' \
	'builds Debian packages through the shared helper'
require_text Makefile.am '.github/workflows/release-linux-packages.yml' \
	'distributes the Linux Mint package workflow'
require_text Makefile.in '.github/workflows/release-linux-packages.yml' \
	'ships the generated Linux Mint workflow distribution rule'
require_text Makefile.am '.github/workflows/pages.yml' \
	'distributes the website workflow'
require_text Makefile.in '.github/workflows/pages.yml' \
	'ships the generated website workflow distribution rule'
require_publish_step_text '^[[:space:]]+export GIT_SSH_COMMAND=' \
	'publish step exports the deploy key for SSH'
require_text Makefile.am 'tools/build-site.sh' \
	'builds the website through the shared helper'
require_text packaging/debian/control ' cppcheck,' \
	'declares the C analyzer as a Debian build dependency'
require_text CONTRIBUTING.md 'make lint' \
	'documents the local C lint command'
require_text CONTRIBUTING.md 'suppression baseline' \
	'documents controlled lint baseline maintenance'
require_text docs/architecture/build-and-test.md 'Cppcheck' \
	'documents the C lint architecture'
require_text docs/architecture/build-and-test.md 'tools/cppcheck-suppressions.txt' \
	'documents the lint baseline path'
require_text packaging/xmms.desktop 'Name=XMMS Classic' \
	'uses current branding in the desktop entry'
require_text packaging/xmms.desktop 'Exec=xmms %U' \
	'preserves the xmms executable name'
require_absent_text packaging/xmms.desktop 'Encoding=' \
	'does not use the obsolete desktop Encoding key'
require_text packaging/xmms.desktop 'StartupWMClass=xmms' \
	'associates XMMS windows with the launcher explicitly'
require_text xmms/main.c '"XMMS_Player"' \
	'keeps the player window name the launcher entry matches'
require_text xmms/skinnedwin.c '"xmms"' \
	'keeps the window class the launcher entry matches'
require_absent_file xmms/xmms.desktop \
	'drops the legacy desktop entry'
require_absent_file xmms/xmms.wmconfig \
	'drops the legacy wmconfig menu entry'
require_absent_text xmms/Makefile.am 'xmms.desktop' \
	'does not ship the legacy desktop entry'
require_absent_text xmms/Makefile.am 'xmms.wmconfig' \
	'does not ship the legacy wmconfig menu entry'
require_text tools/build-deb.sh 'dpkg-buildpackage --build=binary --no-sign' \
	'builds unsigned binary Debian packages'
require_text tools/build-deb.sh "grep 'undefined symbol: .*_ZGV'" \
	'checks packaged MP3 plugin vector math linkage'
require_text tools/build-deb.sh 'lintian --fail-on error' \
	'runs Debian package policy checks from make deb'
require_absent_text tools/build-deb.sh 'sudo' \
	'never elevates privileges from make deb'
require_text .github/workflows/release-linux-packages.yml 'workflow_dispatch:' \
	'builds distribution packages only on manual dispatch'
require_absent_text .github/workflows/release-linux-packages.yml 'pull_request:' \
	'does not build release artifacts for pull requests'
require_absent_text .github/workflows/release-linux-packages.yml 'push:' \
	'does not build release artifacts on push'
require_text .github/workflows/release-linux-packages.yml \
	'linuxmintd/mint22.3-amd64@sha256:f71f1a261ef2957022ae74ad2b89ebbc8fcb2f25e40d8d7cdb599aa9e2748a8e' \
	'pins the Linux Mint 22.3 build image'
require_text .github/workflows/release-linux-packages.yml \
	'ubuntu@sha256:7c2884fd32770fc6c173b78e0dc2278a2851d89f5447919edbc45475ac55dd6a' \
	'pins the Ubuntu 26.04 amd64 build image'
require_text .github/workflows/release-linux-packages.yml 'target_id: ubuntu' \
	'adds an Ubuntu package target'
require_text .github/workflows/release-linux-packages.yml 'target_release: "26.04"' \
	'identifies Ubuntu 26.04'
require_text .github/workflows/release-linux-packages.yml 'target_codename: resolute' \
	'identifies Ubuntu Resolute'
require_text .github/workflows/release-linux-packages.yml \
	'deb_revision: 1~ubuntu26.04' \
	'uses an Ubuntu 26.04 package revision'
require_text .github/workflows/release-linux-packages.yml \
	'${ASSET_SUFFIX}_amd64.deb' \
	'checks target-specific downloadable package names'
require_text .github/workflows/release-linux-packages.yml \
	'xmms-${{ inputs.version }}-${{ matrix.asset_suffix }}-amd64' \
	'uploads distinct target artifacts'
require_text .github/workflows/release-linux-packages.yml \
	'official-package-repositories.list' \
	'verifies the Linux Mint package repository configured by the image'
require_text .github/workflows/release-linux-packages.yml \
	'codename="${TARGET_CODENAME}"' \
	'verifies the Linux Mint image codename'
require_absent_text .github/workflows/release-linux-packages.yml \
	'/etc/linuxmint/info' \
	'does not require desktop-only Linux Mint identity metadata'
require_text .github/workflows/release-linux-packages.yml 'deb_distribution: zena' \
	'marks package metadata for Linux Mint Zena'
require_text .github/workflows/release-linux-packages.yml \
	'deb_revision: 1~linuxmint22.3' \
	'uses a Linux Mint package revision'
require_text .github/workflows/release-linux-packages.yml \
	'PACKAGES-SHA256SUMS' \
	'publishes package checksums'
require_text .github/workflows/release-linux-packages.yml \
	'PACKAGE-METADATA.txt' \
	'publishes package provenance and control metadata'
require_text .github/workflows/release-linux-packages.yml \
	'actions/upload-artifact' \
	'uploads target release artifacts'
require_text .github/workflows/release-linux-packages.yml 'validate-release:' \
	'validates the selected release before package builds'
require_text .github/workflows/release-linux-packages.yml \
	'refs/tags/v${VERSION}' \
	'requires the matching version tag'
require_text .github/workflows/release-linux-packages.yml \
	'git cat-file -t "refs/tags/${GITHUB_REF_NAME}"' \
	'requires an annotated release tag'
require_text .github/workflows/release-linux-packages.yml \
	'git merge-base --is-ancestor "${GITHUB_SHA}" origin/main' \
	'requires the tagged commit on main'
require_text .github/workflows/release-linux-packages.yml \
	'needs: [validate-release]' \
	'gates package builds on release validation'
require_text .github/workflows/release-linux-packages.yml 'create-release:' \
	'adds final release assembly'
require_text .github/workflows/release-linux-packages.yml \
	'needs: [validate-release, build-package, build-snap]' \
	'gates release assembly on both package variants and the snap'
require_text .github/workflows/release-linux-packages.yml 'contents: write' \
	'grants release write permission explicitly'
require_text .github/workflows/release-linux-packages.yml \
	'actions/download-artifact@3e5f45b2cfb9172054b4087a40e8e0b5a5461e7c' \
	'pins artifact downloads'
require_text .github/workflows/release-linux-packages.yml \
	'sha256sum --check SHA256SUMS' \
	're-verifies downloaded package artifacts'
require_text .github/workflows/release-linux-packages.yml 'RELEASE-METADATA.txt' \
	'publishes combined release provenance'
require_text .github/workflows/release-linux-packages.yml 'gh release create' \
	'creates a GitHub Release'
require_text .github/workflows/release-linux-packages.yml '--verify-tag' \
	'prevents implicit release tag creation'
require_text .github/workflows/release-linux-packages.yml '--draft' \
	'leaves release publication to a maintainer'
require_text .github/workflows/release-linux-packages.yml \
	'--json isDraft' \
	'checks existing release mutability'
require_text .github/workflows/release-linux-packages.yml \
	'GH_REPO: ${{ github.repository }}' \
	'selects the release repository without a checkout'
require_text .github/workflows/release-linux-packages.yml \
	'gh release upload "${RELEASE_TAG}" --clobber' \
	'allows safe draft repair on rerun'
require_text packaging/debian/control 'Package: xmms' \
	'defines the Debian runtime package'
require_text packaging/debian/control 'Package: libxmms-dev' \
	'defines the Debian development package'
require_text packaging/debian/rules './configure' \
	'configures the Debian build explicitly'
require_text packaging/debian/rules 'override_dh_autoreconf:' \
	'preserves the shipped legacy Autotools files'
require_text packaging/debian/rules 'optimize=-lto' \
	'disables LTO for the legacy bundled libtool'
require_text packaging/debian/rules '-Wno-error=incompatible-pointer-types' \
	'permits legacy GTK callbacks with newer Ubuntu GCC'
require_text packaging/debian/rules 'DEB_BUILD_OPTIONS' \
	'honors Debian package test controls'
require_absent_text Makefile.am 'xmms.spec' \
	'does not ship legacy RPM package metadata'
require_absent_text Makefile.am 'packaging/rpm' \
	'does not ship modern RPM package recipes'

# Application icon set. packaging/icons and the XPM renditions are generated
# from xmms/app-icon.png by tools/generate-app-icon.py.
require_file tools/generate-app-icon.py
require_file xmms/app-icon.png
require_text Makefile.am 'tools/generate-app-icon.py' \
	'distributes the application icon generator'
require_text Makefile.in 'tools/generate-app-icon.py' \
	'ships the generated distribution rule for the icon generator'
require_text xmms/Makefile.am 'app-icon.png' \
	'distributes the master application artwork'
require_text xmms/Makefile.in 'app-icon.png' \
	'ships the generated distribution rule for the master artwork'
require_text packaging/debian/xmms.install 'usr/share/icons/hicolor/' \
	'packages the themed launcher icons'
require_text packaging/debian/rules 'packaging/icons/hicolor' \
	'installs the themed launcher icons'
for size in 16 22 24 32 36 48 64 72 96 128 192 256 512; do
	require_file "packaging/icons/hicolor/${size}x${size}/apps/xmms.png"
done
require_text Makefile.am 'packaging/icons/hicolor/512x512/apps/xmms.png' \
	'distributes the themed launcher icons'
require_text Makefile.in 'packaging/icons/hicolor/512x512/apps/xmms.png' \
	'ships the generated distribution rule for the launcher icons'
require_text Makefile.am 'tests/test-app-icon.c' \
	'distributes the application icon regression test'
require_text Makefile.in 'tests/test-app-icon.c' \
	'ships the generated distribution rule for the icon regression test'
require_text tests/Makefile 'test-app-icon:' \
	'runs the application icon e2e test from make check'
require_text Visualization/sanalyzer/xmms_logo.xpm '"250 100 ' \
	'sizes the spectrum analyzer background to its window'
require_text Visualization/blur_scope/xmms_logo.xpm '"256 128 ' \
	'sizes the Blur Scope background to its window'

require_text Makefile.am 'tools/build-snap.sh' \
	'builds snaps through the shared helper'
require_text Makefile.in 'tools/build-snap.sh' \
	'ships the generated snap build target'
require_text Makefile.am 'tools/check-snap.sh' \
	'checks packed snaps through the shared helper'
require_text Makefile.in 'tools/check-snap.sh' \
	'ships the generated snap check target'
require_text snap/snapcraft.yaml 'name: xmms-classic' \
	'uses the registered Snap Store name'
require_text snap/snapcraft.yaml 'base: core24' \
	'builds the snap on core24'
require_text snap/snapcraft.yaml 'confinement: strict' \
	'ships the snap under strict confinement'
require_text snap/snapcraft.yaml 'grade: stable' \
	'declares a stable-grade snap recipe'
require_text snap/snapcraft.yaml 'adopt-info: xmms' \
	'adopts the version from the Autotools part'
require_text snap/snapcraft.yaml '--prefix=/snap/xmms-classic/current/usr' \
	'compiles snap-relative plugin and data paths'
require_text snap/snapcraft.yaml 'XMMS_FONT_PATH=' \
	'exports the staged bitmap font directory in the launcher'
require_text snap/snapcraft.yaml 'xfonts-base' \
	'stages the X bitmap fonts used by the skinned UI'
require_text snap/snapcraft.yaml 'libgtk-4-1' \
	'stages the GTK 4 runtime'
require_text snap/snapcraft.yaml 'libasound2t64' \
	'stages the ALSA runtime'
require_text snap/snapcraft.yaml 'audio-playback' \
	'requests audio playback access'
require_text tools/check-snap.sh 'setuid/setgid' \
	'gates setuid and setgid payload entries'
require_text tools/check-snap.sh 'desktop-file-validate' \
	'validates the snap desktop entry'
require_text .github/workflows/release-linux-packages.yml 'build-snap:' \
	'builds the snap in the release workflow'
require_text .github/workflows/release-linux-packages.yml \
	'tools/check-snap.sh' \
	'gates the release snap with the local checker'
require_text .github/workflows/release-linux-packages.yml \
	'xmms-classic_${VERSION}_amd64.snap' \
	'names the snap release asset'
require_text .github/workflows/release-linux-packages.yml \
	'needs: [validate-release, build-package, build-snap]' \
	'assembles the release only after the snap succeeds'
require_text .github/workflows/release-linux-packages.yml \
	'./xmms-classic_*.snap' \
	'checksums the snap in the release manifest'
require_text .github/workflows/snap-publish.yml 'workflow_dispatch:' \
	'publishes snaps only on manual dispatch'
require_absent_text .github/workflows/snap-publish.yml 'push:' \
	'does not publish snaps on push'
require_absent_text .github/workflows/snap-publish.yml 'pull_request:' \
	'does not publish snaps for pull requests'
require_text .github/workflows/snap-publish.yml 'default: edge' \
	'defaults snap publishing to the edge channel'
require_text .github/workflows/snap-publish.yml \
	'canonical/action-publish@214b86e5ca036ead1668c79afb81e550e6c54d40' \
	'pins the snap store publish action'
require_text .github/workflows/snap-publish.yml \
	'SNAPCRAFT_STORE_CREDENTIALS' \
	'uses the snap-scoped store credential'
require_text .github/workflows/snap-publish.yml \
	'api.snapcraft.io/v2/snaps/info/$SNAP_NAME' \
	'verifies the channel serves the published version'

if test "$failures" -ne 0; then
	echo "$failures package recipe checks failed" >&2
	exit 1
fi
