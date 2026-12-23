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

# Whole-line variant, for names that are prefixes of other names
# (xmms-classic vs xmms-classic-dev).
require_line()
{
	file=$1
	text=$2
	description=$3
	if test -f "$srcdir/$file" && grep -Fx -- "$text" "$srcdir/$file" >/dev/null; then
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
	packaging/santa-dj-visualization.desktop \
	packaging/debian/control \
	packaging/debian/copyright \
	packaging/debian/xmms-classic-dev.install \
	packaging/debian/rules \
	packaging/debian/source/format \
	packaging/debian/xmms-classic.docs \
	packaging/debian/xmms-classic.install \
	packaging/debian/xmms-classic.lintian-overrides \
	tools/build-appimage.sh \
	tools/build-deb.sh \
	tools/build-snap.sh \
	tools/check-appimage.sh \
	tools/check-snap.sh \
	snap/snapcraft.yaml \
	VERSION \
	tools/prepare-release.sh \
	libxmms/xmms_paths.h \
	xmms-classic.pc.in \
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
require_text tests/Makefile 'export GTK_A11Y ?= none' \
	'disables the accessibility bus in headless test runs'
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
	require_text .github/workflows/ci.yml 'comment-ratio-guard' \
		'enforces the comment ratio in CI'
	require_text tools/ci-steps.sh 'check-comment-ratio.py' \
		'shares the comment ratio checker with just ci'
	require_text tools/ci-steps.sh 'test-comment-guard.sh' \
		'shares the comment guard contract tests with just ci'
fi
require_text tests/Makefile 'test-file-length-guard:' \
	'runs file length guard contract tests from make check'
if [ -f .beads/hooks/pre-push ]; then
	require_text .beads/hooks/pre-push 'check-file-length.py' \
		'wires the file length guard into pre-push'
fi
if [ -f .github/workflows/ci.yml ]; then
	require_text .github/workflows/ci.yml 'file-length-guard' \
		'enforces the file length limit in CI'
	require_text tools/ci-steps.sh 'check-file-length.py' \
		'shares the file length checker with just ci'
	require_text tools/ci-steps.sh 'test-file-length-guard.sh' \
		'shares the file length guard contract tests with just ci'
fi
require_text docs/architecture/build-and-test.md 'check-file-length.py' \
	'documents the file length guard'
require_text Makefile.am 'tools/build-deb.sh' \
	'builds Debian packages through the shared helper'
require_text Makefile.am '.github/workflows/release-linux-packages.yml' \
	'distributes the Linux package workflow'
require_text Makefile.in '.github/workflows/release-linux-packages.yml' \
	'ships the generated Linux workflow distribution rule'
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
require_text packaging/debian/control ' dbus-x11,' \
	'declares the session bus helper as a Debian test dependency'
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
require_text packaging/xmms.desktop 'Exec=xmms-classic %U' \
	'launches the xmms-classic executable from the desktop entry'
require_text packaging/debian/xmms-classic.install 'usr/bin/xmms-classic' \
	'installs the xmms-classic executable in the runtime package'
require_text xmms/Makefile.am 'bin_PROGRAMS = xmms-classic' \
	'builds the player executable as xmms-classic'
require_text xmms/Makefile.in 'bin_PROGRAMS = xmms-classic$(EXEEXT)' \
	'ships the generated xmms-classic build rule'
require_text tools/build-deb.sh 'usr/bin/xmms-classic' \
	'checks the packaged xmms-classic executable'
require_text tools/check-snap.sh 'usr/bin/xmms-classic' \
	'gates the snap payload for the xmms-classic executable'
require_text tools/check-appimage.sh 'usr/bin/xmms-classic' \
	'gates the AppImage payload for the xmms-classic executable'
require_text .github/workflows/release-linux-packages.yml 'xmms-classic --version' \
	'checks the installed xmms-classic binary in the package smoke test'
require_absent_text packaging/xmms.desktop 'Encoding=' \
	'does not use the obsolete desktop Encoding key'
require_text packaging/xmms.desktop 'StartupWMClass=xmms' \
	'associates XMMS windows with the launcher explicitly'
require_text packaging/xmms.desktop 'Actions=show-all-windows;show-skinned-windows;' \
	'exposes launcher window actions'
require_text packaging/xmms.desktop 'Exec=xmms-classic --show-all-windows' \
	'wires the Show All Windows launcher action'
require_text packaging/xmms.desktop 'Exec=xmms-classic --show-skinned-windows' \
	'wires the Show Skinned Windows launcher action'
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
require_line tools/build-deb.sh \
	'xmms-classic ($version-$revision) $distribution; urgency=medium' \
	'writes an epoch-free changelog entry under the new source name'
require_line tools/build-deb.sh \
	'test "$(dpkg-deb --field "$runtime" Package)" = xmms-classic' \
	'verifies the built runtime package name'
require_line tools/build-deb.sh \
	'test "$(dpkg-deb --field "$devel" Package)" = xmms-classic-dev' \
	'verifies the built development package name'
require_line tools/build-deb.sh \
	'test "$(dpkg-deb --field "$runtime" Version)" = "$version-$revision"' \
	'verifies the epoch-free package version'
require_absent_text tools/build-deb.sh '1:$version-$revision' \
	'does not build an epoch-prefixed version'
require_text .github/workflows/release-linux-packages.yml 'workflow_dispatch:' \
	'builds distribution packages only on manual dispatch'
require_absent_text .github/workflows/release-linux-packages.yml 'pull_request:' \
	'does not build release artifacts for pull requests'
require_absent_text .github/workflows/release-linux-packages.yml 'push:' \
	'does not build release artifacts on push'
require_text .github/workflows/release-linux-packages.yml \
	'ci-noble@sha256:' \
	'pins the CI build image by digest'
if [ -f ci/Dockerfile ]; then
	require_text ci/Dockerfile \
		'ubuntu@sha256:261d8cb462e9e7dba34577fd5e443220b1d9cc650157958bbab4523a5c5124e2' \
		'pins the Ubuntu 24.04 LTS amd64 base image'
	require_text ci/Dockerfile 'dbus-x11' \
		'preinstalls the session bus helper in the CI image'
fi
require_text .github/workflows/release-linux-packages.yml 'target_id: ubuntu' \
	'adds an Ubuntu package target'
require_text .github/workflows/release-linux-packages.yml 'target_name: Ubuntu 24.04 LTS' \
	'identifies Ubuntu 24.04 LTS'
require_text .github/workflows/release-linux-packages.yml 'target_release: "24.04"' \
	'identifies Ubuntu 24.04'
require_text .github/workflows/release-linux-packages.yml 'target_codename: noble' \
	'identifies Ubuntu Noble'
require_text .github/workflows/release-linux-packages.yml 'deb_distribution: noble' \
	'marks package metadata for Ubuntu Noble'
require_text .github/workflows/release-linux-packages.yml \
	'deb_revision: 1~ubuntu24.04' \
	'uses an Ubuntu 24.04 package revision'
require_text .github/workflows/release-linux-packages.yml 'asset_suffix: ubuntu24.04' \
	'names Ubuntu 24.04 release assets'
require_text .github/workflows/release-linux-packages.yml 'expected_libc: "2.39"' \
	'checks the Ubuntu 24.04 glibc baseline'
require_text .github/workflows/release-linux-packages.yml 'carry_source: true' \
	'carries the source archive with the Ubuntu package artifact'
require_absent_text .github/workflows/release-linux-packages.yml 'linuxmint' \
	'does not include a Linux Mint release target'
require_absent_text .github/workflows/release-linux-packages.yml 'Linux Mint' \
	'does not document Linux Mint release packages'
require_absent_text .github/workflows/release-linux-packages.yml 'mint22.3' \
	'does not build release packages on Linux Mint 22.3'
require_absent_text .github/workflows/release-linux-packages.yml 'ubuntu26.04' \
	'does not build release packages on Ubuntu 26.04'
require_text .github/workflows/release-linux-packages.yml \
	'${ASSET_SUFFIX}_amd64.deb' \
	'checks target-specific downloadable package names'
require_text .github/workflows/release-linux-packages.yml \
	'xmms-classic_${VERSION}-1.${ASSET_SUFFIX}_amd64.deb' \
	'names the published runtime package artifact'
require_text .github/workflows/release-linux-packages.yml \
	'xmms-classic-dev_${VERSION}-1.${ASSET_SUFFIX}_amd64.deb' \
	'names the published development package artifact'
require_absent_text .github/workflows/release-linux-packages.yml \
	'release-artifacts/xmms_${VERSION}' \
	'does not publish the legacy runtime package artifact'
require_absent_text .github/workflows/release-linux-packages.yml \
	'release-artifacts/libxmms-dev_${VERSION}' \
	'does not publish the legacy development package artifact'
require_text .github/workflows/release-linux-packages.yml \
	'dpkg-deb --raw-extract' \
	'repacks the payload under the legacy package name'
require_text .github/workflows/release-linux-packages.yml \
	'apt-get install -y "${legacy_root}/xmms.deb"' \
	'installs the legacy package before the renamed pair'
require_text .github/workflows/release-linux-packages.yml \
	"if dpkg-query -W -f='\${Status}' xmms 2>/dev/null | grep -q '^install ok installed\$'; then" \
	'fails the release if the legacy package is still installed'
require_text .github/workflows/release-linux-packages.yml \
	'xmms-${{ inputs.version }}-${{ matrix.asset_suffix }}-amd64' \
	'uploads target release artifacts'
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
	'needs: [validate-release, build-package, build-snap, build-appimage]' \
	'gates release assembly on packages, snap, and AppImage'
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
require_text .github/workflows/release-linux-packages.yml \
	'anchore/sbom-action@dfcb83b97731532d72be422cbc51ee64adb6fd56' \
	'generates the release SPDX SBOM with a pinned action'
require_text .github/workflows/release-linux-packages.yml \
	'actions/attest-build-provenance@4d101475d8b20a2381f78447822ac1eab6504dd8' \
	'attests release provenance with a pinned action'
require_text .github/workflows/release-linux-packages.yml \
	'output-file: release-assets/SPDX-SBOM.json' \
	'writes the SPDX SBOM into the release assets'
require_text .github/workflows/release-linux-packages.yml './SPDX-SBOM.json' \
	'covers the SPDX SBOM in the release checksum manifest'
require_text .github/workflows/release-linux-packages.yml \
	'subject-path: release-assets/*' \
	'attests every assembled release asset'
require_text .github/workflows/release-linux-packages.yml 'id-token: write' \
	'grants the OIDC token for provenance attestations'
require_text .github/workflows/release-linux-packages.yml 'attestations: write' \
	'grants attestation write permission explicitly'
require_text docs/releases.md 'SPDX SBOM' \
	'documents the release SPDX SBOM'
require_text docs/releases.md 'gh attestation verify' \
	'documents verifying release provenance'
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
require_line packaging/debian/control 'Source: xmms-classic' \
	'names the Debian source package xmms-classic'
require_line packaging/debian/control 'Package: xmms-classic' \
	'defines the Debian runtime package'
require_line packaging/debian/control 'Package: xmms-classic-dev' \
	'defines the Debian development package'
require_text packaging/debian/control 'xmms-classic (= ${binary:Version})' \
	'ties the development package to the runtime package version'
require_text packaging/debian/xmms-classic-dev.install \
	'usr/lib/*/pkgconfig/xmms-classic.pc' \
	'packages the pkg-config metadata in the development package'
require_text Makefile.am 'pkgconfig_DATA = xmms-classic.pc' \
	'installs the pkg-config metadata from Autotools'
require_text Makefile.in 'install-pkgconfigDATA' \
	'ships the generated pkg-config install rule'
require_text configure.in 'xmms-classic.pc' \
	'generates the pkg-config metadata from configure'
require_line packaging/debian/control 'Conflicts: xmms' \
	'conflicts with the legacy xmms runtime package'
require_line packaging/debian/control 'Replaces: xmms' \
	'takes over the files of the legacy xmms runtime package'
require_line packaging/debian/control 'Breaks: xmms' \
	'breaks the legacy xmms runtime package on upgrade'
require_line packaging/debian/control 'Conflicts: libxmms-dev' \
	'conflicts with the legacy libxmms-dev development package'
require_line packaging/debian/control 'Replaces: libxmms-dev' \
	'takes over the files of the legacy libxmms-dev development package'
require_line packaging/debian/control 'Breaks: libxmms-dev' \
	'breaks the legacy libxmms-dev development package on upgrade'
require_absent_file packaging/debian/xmms.install \
	'does not ship the legacy runtime .install file'
require_absent_file packaging/debian/xmms.docs \
	'does not ship the legacy runtime .docs file'
require_absent_file packaging/debian/xmms.lintian-overrides \
	'does not ship the legacy runtime lintian overrides'
require_absent_file packaging/debian/libxmms-dev.install \
	'does not ship the legacy development .install file'
require_text Makefile.am 'packaging/debian/xmms-classic.install' \
	'distributes the renamed runtime .install file'
require_text Makefile.in 'packaging/debian/xmms-classic.install' \
	'ships the generated distribution rule for the renamed runtime .install file'
require_text README.md 'sudo apt install ./' \
	'documents installing the release packages with apt'
require_text README.md 'legacy `xmms` and `libxmms-dev`' \
	'documents the update path from the legacy packages'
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
require_text packaging/debian/rules \
	'--libdir=/usr/lib/$$(dpkg-architecture -qDEB_HOST_MULTIARCH)' \
	'keeps the Ubuntu 24.04 amd64 multiarch library path in Debian builds'
require_text packaging/debian/xmms-classic.install 'usr/lib/*/libxmms.so.1*' \
	'packages the runtime library in the multiarch library directory'
require_text packaging/debian/xmms-classic.install 'usr/lib/*/xmms/' \
	'packages plugins with multiarch paths'
require_text packaging/debian/xmms-classic-dev.install 'usr/lib/*/libxmms.so' \
	'packages the development linker file with multiarch paths'
require_text tools/package.sh 'tools/build-deb.sh' \
	'wires the shared deb recipe through build-deb.sh'
require_text tools/package.sh 'tools/source-archive.sh" create' \
	'creates a source archive for the shared deb recipe'
require_absent_text tools/package.sh 'deb recipe is reserved' \
	'no longer reserves the deb recipe'
require_text tools/build-deb.sh \
	'ghcr.io/xmms-classic/xmms-classic/ci-noble@sha256:7dc77834c54234b00e33c7ae78ce3d486748527ca25d9c6e8023c8526a96ad15' \
	'pins the Ubuntu 24.04 CI image for containerized Debian builds'
require_text tools/build-deb.sh 'DEB_HOST_MULTIARCH' \
	'checks the multiarch library paths in built packages'
require_text tools/build-deb.sh 'package-smoke.sh' \
	'runs shared staged smoke checks on the isolated Debian install'
require_text tools/build-deb.sh '--checks playback,discovery,helpers' \
	'smoke tests playback, discovery, and helpers in the installed packages'
require_text tools/build-deb.sh 'dpkg --root=' \
	'installs both Debian packages in an isolated root'
require_text tools/build-deb.sh 'xmms_remote_is_running' \
	'builds an SDK fixture against the installed development package'
require_text tools/build-deb.sh 'removal --keep' \
	'verifies package removal preserves unrelated files'
require_text tools/build-deb.sh 'unset DISPLAY WAYLAND_DISPLAY XAUTHORITY' \
	'keeps Debian package smoke checks off the caller display'
require_text tools/build-deb.sh 'timeout xvfb-run' \
	'requires the headless Xvfb playback helper'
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
require_text packaging/debian/xmms-classic.install 'usr/share/icons/hicolor/' \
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
require_text packaging/santa-dj-visualization.desktop 'Icon=santa-dj-visualization' \
	'publishes the Santa DJ launcher icon'
require_text packaging/santa-dj-visualization.desktop 'StartupWMClass=santa-dj-visualization' \
	'associates the Santa DJ window with its launcher entry'
require_text packaging/debian/xmms-classic.install 'usr/share/applications/santa-dj-visualization.desktop' \
	'packages the Santa DJ launcher entry'
require_file vis/plugins/christmas_santa_dj/assets/christmas_santa_dj_icon.png
require_text vis/plugins/christmas_santa_dj/Makefile.am 'assets/christmas_santa_dj_icon.png' \
	'distributes and installs the Santa DJ icon asset'
for size in 16 22 24 32 36 48 64 72 96 128 192 256 512; do
	require_file "packaging/icons/hicolor/${size}x${size}/apps/santa-dj-visualization.png"
done
require_text tests/Makefile 'test-vis-app-icon:' \
	'runs the Santa DJ icon e2e test from make check'
require_text Visualization/sanalyzer/xmms_logo.xpm '"250 100 ' \
	'sizes the spectrum analyzer background to its window'
require_text Visualization/blur_scope/xmms_logo.xpm '"256 128 ' \
	'sizes the Blur Scope background to its window'

require_text General/coverviewerxp/cvr_plugin.c 'get_gplugin_info' \
	'defines the General plugin entry point used by CoverViewerXP'
require_text General/Makefile.am 'ALL_PLUGINS = ir joystick song_change coverviewerxp' \
	'builds the CoverViewerXP General plugin'
require_text General/coverviewerxp/Makefile.am 'libcoverviewerxp.la' \
	'installs the CoverViewerXP General plugin module'
require_text General/coverviewerxp/Makefile.am 'coverviewerxpdata_DATA' \
	'installs the CoverViewerXP runtime assets'
require_text General/coverviewerxp/Makefile.am 'Input/libaudio-tags.a' \
	'links CoverViewerXP through the non-FFmpeg audio tags wrapper'
require_text tests/test-plugin-linkage.sh 'CoverViewerXP' \
	'checks CoverViewerXP linkage without FFmpeg'
require_text tests/test-abi-compat.sh 'check_no_ffmpeg "$path"' \
	'checks all General plugins for direct FFmpeg linkage'
require_text tools/build-deb.sh 'packaged host or CoverViewerXP links directly to FFmpeg' \
	'checks packaged host and CoverViewerXP for direct FFmpeg linkage'
require_text General/coverviewerxp/cvr_paths.c 'xmms_user_path("Covers")' \
	'places cover images in the overridable user state directory'
require_text General/coverviewerxp/cvr_paths.c 'xmms_user_path("Lyrics")' \
	'places lyrics in the overridable user state directory'
require_text General/coverviewerxp/cvr_paths.c 'XMMS_DATA_DIR' \
	'honours the AppImage data directory override for CoverViewerXP assets'
require_text tools/check-snap.sh 'usr/lib/xmms/General/libcoverviewerxp.so' \
	'gates the CoverViewerXP plugin in the snap payload'
require_text tools/check-appimage.sh 'usr/lib/xmms/General/libcoverviewerxp.so' \
	'gates the CoverViewerXP plugin in the AppImage payload'
require_text prefs/prefs_about.c 'CONTRIBUTORS_URL' \
	'links the About window to CONTRIBUTORS.md'
require_text CONTRIBUTORS.md 'Eric "Caligari" Villani' \
	'credits the CoverViewerXP upstream author in CONTRIBUTORS.md'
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
require_text snap/snapcraft.yaml 'SNAPCRAFT_PROJECT_DIR/VERSION' \
	'reads the Snap version from VERSION'
require_text tools/check-appimage.sh '$root/VERSION' \
	'checks the AppImage version against VERSION'
require_text tools/check-snap.sh '$root/VERSION' \
	'checks the Snap version against VERSION'
require_text snap/snapcraft.yaml \
	'./configure --prefix=/usr --libdir=/usr/lib --enable-portable' \
	'compiles portable executable-relative paths from a staged /usr prefix'
require_text snap/snapcraft.yaml 'make install DESTDIR="$CRAFT_PART_INSTALL"' \
	'stages the portable install directly into the snap part'
require_absent_text snap/snapcraft.yaml '--prefix=/snap/xmms-classic/current/usr' \
	'does not compile the snap mount prefix into the payload'
require_text snap/snapcraft.yaml 'XMMS_FONT_PATH=' \
	'exports the staged bitmap font directory in the launcher'
require_text snap/snapcraft.yaml 'xfonts-base' \
	'stages the X bitmap fonts used by the skinned UI'
require_text snap/snapcraft.yaml '      - unzip' \
	'stages unzip so the skin loader can read zipped .wsz skins in strict confinement'
require_text tools/check-snap.sh 'usr/bin/unzip' \
	'gates the staged unzip binary in the snap payload'
require_text snap/snapcraft.yaml 'libgtk-4-1' \
	'stages the GTK 4 runtime'
require_text snap/snapcraft.yaml 'libasound2t64' \
	'stages the ALSA runtime'
require_text snap/snapcraft.yaml 'libasound2-plugins' \
	'builds the ALSA PulseAudio plugin for the snap'
require_text snap/snapcraft.yaml 'libasound_module_pcm_pulse.so' \
	'copies the ALSA PulseAudio plugin into the snap'
require_text snap/snapcraft.yaml 'ALSA_PLUGIN_DIR=' \
	'exports the staged ALSA plugin directory in the snap launcher'
require_text snap/snapcraft.yaml 'PULSE_SERVER=' \
	'exports the host PulseAudio socket in the snap launcher'
require_text snap/snapcraft.yaml 'XMMS_SOCKET_ABSTRACT=1' \
	'exports the abstract control socket flag in the snap launcher'
require_text snap/snapcraft.yaml 'GTK_A11Y=none' \
	'disables the accessibility bus in the snap launcher'
require_text snap/snapcraft.yaml 'GSK_RENDERER=cairo' \
	'forces the stable Cairo renderer for snap popup menus'
require_text snap/snapcraft.yaml 'GIO_MODULE_DIR=' \
	'points GIO at the staged settings backend modules'
require_text snap/snapcraft.yaml 'gio-querymodules' \
	'builds the staged GIO module cache'
require_text snap/snapcraft.yaml 'gsettings-desktop-schemas' \
	'stages the desktop GSettings schemas for theme and color-scheme reads'
require_text snap/snapcraft.yaml 'dconf-gsettings-backend' \
	'stages the dconf GSettings backend'
require_text snap/snapcraft.yaml 'yaru-theme-gtk' \
	'stages the Yaru GTK 4 theme used by the desktop color scheme'
require_text snap/snapcraft.yaml \
	'breeze-cursor-theme_6.7.5-0ubuntu1_all.deb' \
	'stages the Breeze cursor theme used by Kubuntu'
require_text snap/snapcraft.yaml \
	'sha256/68817c8939489bb7f8022875504fad41118b59693e6cfb7c2a58d8daf969845e' \
	'pins the Breeze cursor theme package checksum'
require_text snap/snapcraft.yaml 'source-type: deb' \
	'extracts the Breeze cursor theme package into the snap'
require_text snap/snapcraft.yaml \
	'export XDG_CONFIG_HOME="$SNAP_USER_DATA/.config"' \
	'points XDG_CONFIG_HOME at the snap user config'
require_text snap/snapcraft.yaml \
	'ln -s "$SNAP_REAL_HOME/.config/dconf/user" "$XDG_CONFIG_HOME/dconf/user"' \
	'mirrors host GSettings so snaps follow the desktop cursor theme and size'
require_text snap/snapcraft.yaml \
	'ln -s "$SNAP_REAL_HOME/.config/gtk-4.0/settings.ini" "$XDG_CONFIG_HOME/gtk-4.0/settings.ini"' \
	'mirrors host GTK 4 settings for the desktop cursor theme and size'
require_text snap/snapcraft.yaml '      - gsettings' \
	'requests the gsettings plug for host desktop settings'
require_text snap/snapcraft.yaml 'audio-playback' \
	'requests audio playback access'
require_text snap/snapcraft.yaml '      - network' \
	'requests network access for internet radio streaming'
require_text snap/snapcraft.yaml '      - network-bind' \
	'requests network-bind so seccomp allows listen on the control socket'
require_text snap/snapcraft.yaml 'XMMS_USER_DIR="$SNAP_USER_COMMON/.xmms"' \
	'keeps snap settings in the persistent snap common directory'
require_absent_text snap/snapcraft.yaml 'interface: personal-files' \
	'does not request the privileged personal-files interface'
require_absent_text snap/snapcraft.yaml '$HOME/.xmms' \
	'does not request host ~/.xmms access in the snap recipe'
require_text snap/snapcraft.yaml 'usr/lib/pkgconfig' \
	'prunes pkg-config metadata from the runtime snap'
require_text tools/package.sh 'build-snap.sh" "$root" "$dist_dir/snap"' \
	'routes just package snap through the shared snap helper'
require_text tools/package.sh 'package_snap' \
	'wires the Snap recipe into the shared package command'
require_text tools/package.sh 'snap-SHA256SUMS' \
	'writes the Snap checksum under dist/checksums'
require_text tools/package.sh 'snap-report.txt' \
	'writes the Snap checker report under dist/reports'
require_text tools/build-snap.sh '$root/dist/snap' \
	'defaults the snap build output to the shared dist layout'
require_text tools/check-snap.sh '$root/dist/snap' \
	'defaults the snap checker to the shared dist layout'
require_text tools/check-snap.sh 'package-smoke.sh' \
	'runs the shared staged-package smoke checks on the snap'
require_text tools/check-snap.sh '$ORIGIN/../lib' \
	'gates the portable snap library path'
require_text tools/check-snap.sh 'removal' \
	'runs the staged removal smoke check on the snap'
require_text docs/PACKAGING.md 'just package snap' \
	'documents the shared Snap recipe'
require_text docs/PACKAGING.md 'snap-report.txt' \
	'documents the Snap report artifact'
require_text tools/check-snap.sh 'lib/pkgconfig' \
	'gates the absence of pkg-config metadata in the snap'
require_text tools/check-snap.sh 'XMMS_USER_DIR=' \
	'gates the snap user directory export'
require_text tools/check-snap.sh 'personal-files' \
	'gates the absence of the personal-files declaration'
require_text tools/check-snap.sh 'setuid/setgid' \
	'gates setuid and setgid payload entries'
require_text tools/check-snap.sh 'desktop-file-validate' \
	'validates the snap desktop entry'
require_text tools/check-snap.sh 'GSK_RENDERER=cairo' \
	'gates the snap Cairo renderer export'
require_text tools/check-snap.sh 'gschemas.compiled' \
	'gates the compiled GSettings schema payload'
require_text tools/check-snap.sh 'libdconfsettings.so' \
	'gates the staged dconf GSettings backend'
require_text tools/check-snap.sh 'Yaru-purple-dark' \
	'gates the staged Yaru dark GTK theme'
require_text tools/check-snap.sh 'usr/share/icons/breeze_cursors/cursors/default' \
	'gates the staged Breeze cursor theme'
require_text tools/check-snap.sh 'ln -s "$SNAP_REAL_HOME/.config/dconf/user"' \
	'gates the host GSettings mirror in the snap launcher'
require_text tools/check-snap.sh \
	'ln -s "$SNAP_REAL_HOME/.config/gtk-4.0/settings.ini"' \
	'gates the host GTK 4 settings mirror in the snap launcher'
require_text tools/check-snap.sh 'SNAP_REAL_HOME.*\.xmms' \
	'keeps host ~/.xmms out of the snap launcher'
require_text .github/workflows/release-linux-packages.yml 'build-snap:' \
	'builds the snap in the release workflow'
require_text .github/workflows/release-linux-packages.yml \
	'tools/check-snap.sh' \
	'gates the release snap with the local checker'
require_text .github/workflows/release-linux-packages.yml \
	'xmms-classic_${VERSION}_amd64.snap' \
	'names the snap release asset'
require_text .github/workflows/release-linux-packages.yml \
	'needs: [validate-release, build-package, build-snap, build-appimage]' \
	'assembles the release only after all artifacts succeed'
require_text .github/workflows/release-linux-packages.yml \
	'./xmms-classic_*.snap' \
	'checksums the snap in the release manifest'

require_text Makefile.am 'tools/build-appimage.sh' \
	'builds AppImages through the shared helper'
require_text Makefile.am 'tools/check-appimage.sh' \
	'checks AppImages through the shared helper'
require_text Makefile.am 'appimage:' \
	'exposes a top-level make appimage target'
require_text Makefile.am 'check-appimage:' \
	'exposes a top-level make check-appimage target'
require_text Makefile.am 'APPIMAGE_OUTPUT_DIR' \
	'defines an AppImage output directory'
require_text Makefile.in 'tools/build-appimage.sh' \
	'ships the generated AppImage build target'
require_text Makefile.in 'tools/check-appimage.sh' \
	'ships the generated AppImage check target'
require_text Makefile.in 'appimage:' \
	'ships the generated appimage target'
require_text Makefile.in 'check-appimage:' \
	'ships the generated check-appimage target'
require_text Makefile.in 'APPIMAGE_OUTPUT_DIR' \
	'ships the generated AppImage output directory variable'
require_text meson_options.txt "option('portable'" \
	'exposes the portable resource option in Meson'
require_text meson.build '-DXMMS_PORTABLE' \
	'defines portable resource lookup in Meson'
require_text configure.in '--enable-portable' \
	'exposes the portable resource option in Autotools'
require_text configure.in 'XMMS_PORTABLE' \
	'defines portable resource lookup in Autotools'
require_text libxmms/Makefile.am 'xmms_paths.h' \
	'distributes the runtime path override header'
require_text libxmms/Makefile.in 'xmms_paths.h' \
	'ships the generated rule for the runtime path override header'
require_text libxmms/Makefile.am 'xentry.h visclient.h' \
	'declares xentry.h in the public header set'
require_text libxmms/Makefile.in 'xentry.h visclient.h' \
	'installs the same declared public header set from Autotools'
require_text tests/Makefile 'test-xmms-paths:' \
	'runs the runtime path override unit test from make check'
require_text Makefile.am 'tests/test-xmms-paths.c' \
	'distributes the runtime path override regression test'
require_text Makefile.in 'tests/test-xmms-paths.c' \
	'ships the generated distribution rule for the path override test'
require_text tools/build-appimage.sh \
	'e8c1169c4af66c3184d7ee110713d4be04befe671fa358e2c1591ee840553b03' \
	'pins the appimagetool checksum'
require_text tools/build-appimage.sh 'APPIMAGETOOL' \
	'accepts a pre-downloaded appimagetool after checksum verification'
require_text tools/build-appimage.sh '--appimage-extract-and-run' \
	'runs appimagetool without FUSE'
require_text tools/build-appimage.sh '--no-appstream' \
	'creates AppImages without AppStream metadata'
require_text tools/build-appimage.sh 'XMMS_APPIMAGE_IN_CONTAINER' \
	'supports the Ubuntu 24.04 container fallback'
require_text tools/build-appimage.sh 'XMMS_PLUGIN_DIR=' \
	'exports the relocatable plugin directory from AppRun'
require_text tools/build-appimage.sh 'XMMS_DATA_DIR=' \
	'exports the relocatable data directory from AppRun'
require_text tools/build-appimage.sh 'XMMS_LOCALE_DIR=' \
	'exports the relocatable locale directory from AppRun'
require_text tools/build-appimage.sh 'GDK_PIXBUF_MODULE_FILE=' \
	'exports the runtime gdk-pixbuf loader cache'
require_text tools/build-appimage.sh 'FONTCONFIG_FILE=' \
	'exports the runtime fontconfig configuration'
require_text tools/build-appimage.sh 'libasound2-plugins' \
	'installs the ALSA PulseAudio plugin in the AppImage build container'
require_text tools/build-appimage.sh 'libpulse0' \
	'installs the PulseAudio client library in the AppImage build container'
require_text tools/build-appimage.sh 'sha256sum tar unzip' \
	'requires unzip when building the AppImage'
require_text tools/build-appimage.sh 'install -m 755 "$unzip_bin"' \
	'stages unzip inside the AppImage'
require_text tools/build-appimage.sh 'libasound_module_pcm_pulse.so' \
	'stages the ALSA PulseAudio PCM plugin'
require_text tools/build-appimage.sh 'libasound_module_ctl_pulse.so' \
	'stages the ALSA PulseAudio control plugin'
require_text tools/build-appimage.sh 'xmms-pulse-default.conf' \
	'stages the PulseAudio ALSA default override'
require_text tools/build-appimage.sh 'pcm.!default' \
	'routes the default ALSA PCM through PulseAudio when available'
require_text tools/build-appimage.sh 'ctl.!default' \
	'routes the default ALSA control device through PulseAudio when available'
require_text tools/build-appimage.sh 'ALSA_PLUGIN_DIR=' \
	'exports the staged ALSA plugin directory from AppRun'
require_text tools/build-appimage.sh 'PULSE_SERVER=' \
	'exports the host PulseAudio socket from AppRun'
require_text tools/build-appimage.sh 'pulse_socket=' \
	'detects the host PulseAudio socket in AppRun'
require_text tools/check-appimage.sh 'usr/bin/unzip' \
	'gates the staged unzip binary in the AppImage payload'
require_text tools/check-appimage.sh 'libasound_module_pcm_pulse.so' \
	'gates the ALSA PulseAudio PCM plugin in the AppImage payload'
require_text tools/check-appimage.sh 'libasound_module_ctl_pulse.so' \
	'gates the ALSA PulseAudio control plugin in the AppImage payload'
require_text tools/check-appimage.sh 'xmms-pulse-default.conf' \
	'gates the PulseAudio ALSA default override in the AppImage payload'
require_text tools/check-appimage.sh 'type pulse' \
	'gates the PulseAudio ALSA routing'
require_text tools/check-appimage.sh 'libpulse.so.*' \
	'gates the bundled PulseAudio client library'
require_text tools/check-appimage.sh 'XMMS_SOCKET_ABSTRACT=' \
	'rejects snap-only launcher settings in the AppImage'
require_text .github/workflows/release-linux-packages.yml '            libasound2-plugins \' \
	'installs the ALSA PulseAudio plugin for the release AppImage build'
require_text .github/workflows/release-linux-packages.yml '            libpulse0 \' \
	'installs the PulseAudio client library for the release AppImage build'
require_text .github/workflows/release-linux-packages.yml '            unzip \' \
	'installs unzip for the release AppImage build'
require_text tools/build-appimage.sh 'usr/lib/pkgconfig' \
	'prunes pkg-config metadata from the runtime AppImage'
require_text tools/build-appimage.sh '--enable-portable' \
	'builds the AppImage with portable resource discovery'
require_text tools/build-appimage.sh 'XMMS_PLUGIN_DIR:-' \
	'preserves user plugin directory overrides in AppRun'
require_text tools/build-appimage.sh 'XMMS_DATA_DIR:-' \
	'preserves user data directory overrides in AppRun'
require_text tools/build-appimage.sh 'XMMS_LOCALE_DIR:-' \
	'preserves user locale directory overrides in AppRun'
require_text tools/check-appimage.sh 'usr/lib/pkgconfig' \
	'gates the absence of pkg-config metadata in the AppImage'
require_text tools/check-appimage.sh 'package-smoke.sh' \
	'runs the shared staged-package smoke checks from the AppImage checker'
require_text tools/check-appimage.sh 'XMMS Classic relocated' \
	'relocates the extracted AppImage before verification'
require_text tools/package.sh 'package_appimage' \
	'wires the AppImage recipe into the shared package command'
require_text tools/package.sh 'appimage-SHA256SUMS' \
	'writes the AppImage checksum under dist/checksums'
require_text tools/package.sh 'appimage-report.txt' \
	'writes the AppImage checker report under dist/reports'
require_text tools/package-smoke.sh 'check_skin' \
	'shares the zipped .wsz skin smoke check'
require_text tools/package-smoke.sh 'write_wsz_fixture' \
	'generates the zipped .wsz skin fixture'
require_text docs/PACKAGING.md 'just package appimage' \
	'documents the shared AppImage recipe'
require_text docs/PACKAGING.md 'appimage-report.txt' \
	'documents the AppImage report artifact'
require_text docs/PACKAGING.md 'skin' \
	'documents the shared skin smoke check'
require_text .github/workflows/release-linux-packages.yml 'xvfb' \
	'installs Xvfb for AppImage smoke verification'
require_text tools/check-appimage.sh '414902' \
	'checks the type-2 AppImage magic'
require_text tools/check-appimage.sh '--appimage-extract' \
	'extracts the AppImage without FUSE'
require_text tools/check-appimage.sh 'desktop-file-validate' \
	'validates the AppImage desktop entry'
require_text tools/check-appimage.sh 'XMMS_PLUGIN_DIR' \
	'checks embedded relocatable path overrides'
require_text tools/check-appimage.sh 'AppRun' \
	'checks AppRun launcher and exports'
require_text .github/workflows/release-linux-packages.yml 'build-appimage:' \
	'builds the AppImage in the release workflow'
require_text .github/workflows/release-linux-packages.yml \
	'tools/build-appimage.sh' \
	'builds the release AppImage with the local helper'
require_text .github/workflows/release-linux-packages.yml \
	'tools/check-appimage.sh' \
	'gates the release AppImage with the local checker'
require_text .github/workflows/release-linux-packages.yml \
	'xmms-classic_${VERSION}_amd64.AppImage' \
	'names the AppImage release asset'
require_text .github/workflows/release-linux-packages.yml \
	'xmms-classic_*.AppImage' \
	'checksums the AppImage in the release manifest'
require_text .github/workflows/release-linux-packages.yml 'APPIMAGE-SHA256SUMS' \
	'verifies the AppImage artifact checksum'
require_text .github/workflows/release-linux-packages.yml \
	'xmms-${{ inputs.version }}-appimage-amd64' \
	'uploads the AppImage release artifact'
require_text docs/releases.md 'make appimage' \
	'documents the local AppImage build'
require_text docs/releases.md 'make check-appimage' \
	'documents the local AppImage gate'
require_text docs/releases.md 'PulseAudio/PipeWire' \
	'documents the AppImage audio release smoke check'
require_text README.md 'make appimage' \
	'documents the AppImage build in the README'
require_text docs/architecture/skins.md 'the snap and AppImage bundle it' \
	'documents bundled unzip for zipped skins'
require_text README.md 'bundled by the snap and AppImage' \
	'documents bundled unzip in the runtime requirements'
require_text CHANGELOG.md 'The AppImage now routes the default ALSA PCM' \
	'keeps the AppImage changes in the changelog'

require_text .github/workflows/snap-publish.yml 'workflow_dispatch:' 	'publishes snaps only on manual dispatch'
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
require_text .github/workflows/snap-publish.yml 'is still a draft' \
	'refuses to promote a snap from a draft release'
require_text docs/releases.md 'refuses a draft release' \
	'documents the draft refusal before snap promotion'

if test "$failures" -ne 0; then
	echo "$failures package recipe checks failed" >&2
	exit 1
fi
