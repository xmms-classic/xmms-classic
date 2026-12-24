#!/bin/sh
# Contract tests for the required dual-build CI wiring
# (xmms-classic-9bj.9.3): `just ci` and the workflows share the step
# commands in tools/ci-steps.sh, the required gates summary gates on the
# Meson worker beside the pinned-image workers, both build definitions
# stay wired until cutover, and the local entry points keep credentials
# and publishing out of local runs. Static checks only, so the test runs
# in the pinned CI image without git, just, meson or clang.
#
# Run from just test or directly: tests/test-dual-ci.sh <top_srcdir>
set -eu

srcdir=$(cd "${1:?usage: tests/test-dual-ci.sh <top_srcdir>}" && pwd -P)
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
	if test -f "$srcdir/$file" && grep -F -- "$text" "$srcdir/$file" >/dev/null; then
		not_ok "$description"
	else
		ok "$description"
	fi
}

job_gate()
{
	file=$1
	job=$2
	awk -v job="$job" '
		/^jobs:/ { in_jobs = 1; next }
		in_jobs && /^  [A-Za-z0-9_-]+:/ {
			name = $1
			sub(/:$/, "", name)
			cur = name
			next
		}
		in_jobs && cur == job && /^    needs:/ { needs = $0 }
		in_jobs && cur == job && /^    if:/ { cond = $0 }
		END {
			if (needs ~ /needs: triage/ &&
				cond ~ /needs\.triage\.outputs\.code == .true./)
				print "gated"
			else if (needs == "" && cond == "")
				print "ungated"
			else
				print "partial"
		}
	' "$srcdir/$file"
}

expect_classify()
{
	description=$1
	expected=$2
	event=$3
	input=$4
	actual=$(printf '%s' "$input" |
		sh "$srcdir/tools/classify-changes.sh" "$event") || actual="error"
	if [ "$actual" = "$expected" ]; then
		ok "$description"
	else
		not_ok "$description (got $actual, expected $expected)"
	fi
}

for file in \
	Justfile \
	tools/ci-steps.sh \
	tools/classify-changes.sh \
	tools/dev-ci.sh \
	.github/workflows/release-gates.yml
do
	require_file "$file"
done

# ci.yml is not shipped in the source archive; the other workflows are,
# so its wiring is checked only from the checkout (test-package-recipes
# guards ci.yml the same way).
if [ -f .github/workflows/ci.yml ]; then
	require_file ".github/workflows/ci.yml"
else
	ok "includes .github/workflows/ci.yml (skipped: not shipped in this tree)"
fi

require_text Justfile 'ci:' 'exposes ci in the Justfile'
require_text Justfile 'tools/dev-ci.sh' 'routes just ci through dev-ci.sh'
require_text tools/dev-ci.sh 'tools/ci-steps.sh' \
	'runs the shared step commands locally'
require_text tools/dev-ci.sh 'offline source archive verification' \
	'runs the offline archive step'
require_text tools/dev-ci.sh 'meson-test build/ci audio-fast' \
	'runs the same fast audio selection as pull request CI'

require_text .github/workflows/release-gates.yml 'tools/ci-steps.sh' \
	'shares the step commands with the release gates'
require_text .github/workflows/release-gates.yml 'tools/classify-changes.sh' \
	'shares the changed-path classifier with the release gates'

# The shared classifier keeps docs/site-only pull requests off the heavy
# path: docs/*, site/* and *.md are docs; anything else, empty input and
# non-pull_request events take the heavy tier.
expect_classify 'classifies docs-only paths as the fast tier' false \
	pull_request 'docs/releases.md
'
expect_classify 'classifies site-only paths as the fast tier' false \
	pull_request 'site/index.html
'
expect_classify 'classifies markdown paths as the fast tier' false \
	pull_request 'README.md
'
expect_classify 'classifies mixed docs and code paths as the heavy tier' true \
	pull_request 'docs/releases.md
src/main.c
'
expect_classify 'classifies code paths as the heavy tier' true \
	pull_request 'src/main.c
'
expect_classify 'does not treat a docs-like prefix as docs' true \
	pull_request 'docs-extra/file
'
expect_classify 'keeps empty input on the heavy tier' true pull_request ''
expect_classify 'keeps manual dispatches on the heavy tier' true \
	workflow_dispatch 'docs/releases.md
'
if [ "$(sh "$srcdir/tools/classify-changes.sh" pull_request docs/a.md site/b.md)" = false ]; then
	ok 'accepts changed paths as arguments'
else
	not_ok 'accepts changed paths as arguments'
fi
# The ${{ }} below is a GitHub Actions template literal, not a shell
# expression; it is matched verbatim.
# shellcheck disable=SC2016
require_text .github/workflows/release-gates.yml \
	'[ "${{ needs.meson.result }}" = success ]' \
	'gates the required summary on the Meson worker'
require_text .github/workflows/release-gates.yml 'meson dual build:' \
	'reports the dual build in the gates summary'
require_text .github/workflows/release-gates.yml 'meson-setup build/ci-clang clang' \
	'setups the Clang tree in the gates'
if [ -f .github/workflows/ci.yml ]; then
	require_text .github/workflows/ci.yml 'tools/ci-steps.sh' \
		'shares the step commands with ci.yml'
	require_text .github/workflows/ci.yml 'tools/classify-changes.sh' \
		'shares the changed-path classifier with ci.yml'
	require_text .github/workflows/ci.yml 'meson-test build/ci audio-fast' \
		'runs the shared fast audio selection on pull requests'
	for job in ffmpeg-enabled ffmpeg-minimal meson; do
		if [ "$(job_gate .github/workflows/ci.yml "$job")" = gated ]; then
			ok "gates the heavy CI job $job on the classifier"
		else
			not_ok "gates the heavy CI job $job on the classifier"
		fi
	done
	for job in encoding comment-ratio file-length; do
		if [ "$(job_gate .github/workflows/ci.yml "$job")" = ungated ]; then
			ok "keeps the required CI job $job unconditional"
		else
			not_ok "keeps the required CI job $job unconditional"
		fi
	done
else
	ok "shares the step commands with ci.yml (skipped: not shipped in this tree)"
	ok "shares the changed-path classifier with ci.yml (skipped: not shipped in this tree)"
	ok "runs the shared fast audio selection on pull requests (skipped: not shipped in this tree)"
	for job in ffmpeg-enabled ffmpeg-minimal meson; do
		ok "gates the heavy CI job $job on the classifier (skipped: not shipped in this tree)"
	done
	for job in encoding comment-ratio file-length; do
		ok "keeps the required CI job $job unconditional (skipped: not shipped in this tree)"
	done
fi

for step in \
	lint \
	meson-setup \
	meson-build \
	meson-rebuild \
	meson-test
do
	require_text tools/ci-steps.sh "$step" "defines the $step step"
done

require_absent_text .github/workflows/release-gates.yml \
	'meson (experimental)' \
	'no longer reports the dual build as experimental'
require_absent_text tools/dev-ci.sh 'GITHUB_TOKEN' \
	'keeps credentials out of local runs'
require_absent_text tools/dev-ci.sh 'secrets.' \
	'keeps publishing secrets out of local runs'
require_absent_text tools/ci-steps.sh 'secrets.' \
	'keeps publishing secrets out of the shared steps'
require_absent_text tools/ci-steps.sh 'autotools-' \
	'retires the legacy Autotools CI steps'
require_absent_text .github/workflows/release-gates.yml 'autotools-' \
	'retires the legacy Autotools release-gate steps'
require_absent_text Justfile 'bench-build.py' \
	'retires the Autotools benchmark helper'

if [ "$failures" -eq 0 ]; then
	echo "test-dual-ci: all checks passed"
	exit 0
fi
echo "test-dual-ci: $failures check(s) failed" >&2
exit 1
