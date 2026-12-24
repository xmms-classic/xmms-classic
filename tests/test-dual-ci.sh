#!/bin/sh
# Contract tests for the dual build and shared local and CI commands.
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

expect_scope()
{
	description=$1
	expected=$2
	event=$3
	input=$4
	actual=$(printf '%s' "$input" |
		sh "$srcdir/tools/classify-changes.sh" --scope "$event") || actual="error"
	if [ "$actual" = "$expected" ]; then
		ok "$description"
	else
		not_ok "$description (got $actual, expected $expected)"
	fi
}

for file in \
	Justfile \
	tools/check-scope.sh \
	tools/ci-steps.sh \
	tools/classify-changes.sh \
	tools/dev-ci.sh \
	tools/meson-test-selection.sh \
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
require_text tools/dev-ci.sh 'meson-test build/ci "$test_selection"' \
	'runs the selected local PR or full path through shared CI steps'
require_text tools/dev-ci.sh 'XMMS_TEST_SELECTION:-full' \
	'keeps local CI unrestricted by default'
require_text tools/ci-steps.sh 'meson-test-selection.sh' \
	'routes PR and full selections through the shared helper'
require_text tools/ci-steps.sh '-Daac=enabled -Dffaudio=enabled' \
	'enables AAC and ffaudio in required CI profiles'
require_text tools/ci-steps.sh 'pr-audio-fast.json' \
	'validates strict fast-audio results in combined PR runs'
require_text tools/ci-steps.sh 'ci-audio-fast.json' \
	'validates strict fast-audio results in direct CI runs'
require_text .github/workflows/release-gates.yml \
	'TEST_SELECTION: ${{ github.event_name == '\''pull_request'\'' && '\''pr'\'' || '\''full'\'' }}' \
	'selects PR tests by event and keeps manual dispatches unrestricted'
require_text .github/workflows/release-gates.yml \
	'XMMS_ARCHIVE_TEST_SELECTION="$TEST_SELECTION"' \
	'applies the same event selection to offline archive tests'
gates=.github/workflows/release-gates.yml
require_text "$gates" 'cc: [gcc, clang]' 'runs GCC and Clang as matrix jobs'
require_text "$gates" 'fail-fast: false' 'lets both compilers report failures'
require_text "$gates" 'COMPILER: ${{ matrix.cc }}' 'selects the matrix compiler'
require_text "$gates" 'BUILD_DIR: build/ci-${{ matrix.cc }}' \
	'uses a compiler-specific build directory'
require_text "$gates" 'meson-setup "$BUILD_DIR" "$COMPILER"' \
	'configures Meson with the selected compiler'
require_text "$gates" 'meson-build "$BUILD_DIR"' 'builds the selected tree'
require_text "$gates" 'meson-test "$BUILD_DIR" "$TEST_SELECTION"' \
	'uses the event selection for both compilers'
require_text "$gates" "inputs.force-fail == 'meson'" \
	'keeps the manual Meson failure switch'
require_text "$gates" 'needs: [triage, build-test, archive, meson]' \
	'waits for the compiler matrix, lint and archive'
if [ "$(grep -c '^      TEST_SELECTION:' "$srcdir/.github/workflows/release-gates.yml")" -eq 2 ]; then
	ok 'sets the event selection for archive and dual-build jobs'
else
	not_ok 'sets the event selection for archive and dual-build jobs'
fi

require_text .github/workflows/release-gates.yml 'tools/ci-steps.sh' \
	'shares the step commands with the release gates'
require_text .github/workflows/release-gates.yml 'tools/classify-changes.sh' \
	'shares the changed-path classifier with the release gates'

# The shared classifier keeps docs, site, markdown, and agent-tooling pull
# requests off the player heavy path: docs/*, site/*, *.md, .agents/*, .opencode/*
# and tools/opencode/* are non-player; other paths, empty input and
# non-pull_request events take the player tier.
expect_classify 'classifies docs-only paths as the fast tier' false \
	pull_request 'docs/releases.md
'
expect_classify 'classifies site-only paths as the fast tier' false \
	pull_request 'site/index.html
'
expect_classify 'classifies markdown paths as the fast tier' false \
	pull_request 'README.md
'
expect_classify 'classifies agent skill paths as the fast tier' false \
	pull_request '.agents/skills/implement/SKILL.md
'
expect_classify 'classifies project OpenCode plugin paths as the fast tier' false \
	pull_request '.opencode/plugins/repeated-read-guard.js
'
expect_classify 'classifies OpenCode report tooling as the fast tier' false \
	pull_request 'tools/opencode/session_report.py
tools/opencode/fixtures/session-report-events.json
'
expect_classify 'classifies mixed docs and agent tooling as the fast tier' false \
	pull_request 'docs/releases.md
tools/opencode/replay.py
'
expect_classify 'classifies mixed docs and code paths as the heavy tier' true \
	pull_request 'docs/releases.md
src/main.c
'
expect_classify 'classifies code paths as the heavy tier' true \
	pull_request 'src/main.c
'
expect_classify 'keeps release tooling scripts on the heavy tier' true \
	pull_request 'tools/ci-steps.sh
'
expect_classify 'keeps workflow changes on the heavy tier' true \
	pull_request '.github/workflows/ci.yml
'
expect_classify 'keeps quality tooling changes on the heavy tier' true \
	pull_request 'tools/run-quality.py
'
expect_classify 'keeps pre-push hook changes on the heavy tier' true \
	pull_request '.beads/hooks/pre-push
'
expect_classify 'does not treat a docs-like prefix as docs' true \
	pull_request 'docs-extra/file
'
expect_classify 'keeps similarly named tooling on the heavy tier' true \
	pull_request 'tools/opencode-extra/test.py
'
expect_classify 'keeps mixed player and OpenCode changes on the heavy tier' true \
	pull_request 'xmms/main.c
.opencode/plugins/repeated-read-guard.js
'
for workflow in ci release-gates; do
	require_text ".github/workflows/$workflow.yml" 'git diff --name-only --no-renames' \
		"$workflow classifies both sides of a rename"
done
expect_classify 'keeps empty input on the heavy tier' true pull_request ''
expect_classify 'keeps manual dispatches on the heavy tier' true \
	workflow_dispatch 'docs/releases.md
'
if [ "$(sh "$srcdir/tools/classify-changes.sh" pull_request docs/a.md site/b.md)" = false ]; then
	ok 'accepts changed paths as arguments'
else
	not_ok 'accepts changed paths as arguments'
fi
expect_scope 'reports docs scope for docs-only paths' docs \
	pull_request 'docs/releases.md
'
expect_scope 'reports agent-tooling scope for OpenCode tooling' agent-tooling \
	pull_request 'tools/opencode/session_report.py
'
expect_scope 'reports agent-tooling scope for project plugins' agent-tooling \
	pull_request '.opencode/plugins/repeated-read-guard.js
'
expect_scope 'reports player scope for mixed tooling and player paths' player \
	pull_request 'tools/opencode/replay.py
src/main.c
'
expect_scope 'reports player scope for manual dispatches' player \
	workflow_dispatch 'docs/releases.md
'
if [ "$(sh "$srcdir/tools/classify-changes.sh" --scope pull_request docs/a.md tools/opencode/b.py)" = agent-tooling ]; then
	ok 'accepts --scope with changed paths as arguments'
else
	not_ok 'accepts --scope with changed paths as arguments'
fi
# The ${{ }} below is a GitHub Actions template literal, not a shell
# expression; it is matched verbatim.
# shellcheck disable=SC2016
require_text .github/workflows/release-gates.yml \
	'[ "${{ needs.meson.result }}" = success ]' \
	'gates the required summary on the Meson worker'
require_text .github/workflows/release-gates.yml 'meson dual build:' \
	'reports the dual build in the gates summary'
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

dir=$(mktemp -d "${TMPDIR:-/tmp}/xmms-selection-test.XXXXXX")
trap 'rm -rf "$dir"' EXIT HUP INT TERM
mkdir -p "$dir/bin"
cat > "$dir/bin/meson" <<'EOF'
#!/bin/sh
printf '%s\n' "$*" >> "$MESON_STUB_LOG"
EOF
chmod +x "$dir/bin/meson"

rc=0
: > "$dir/pr.log"
PATH="$dir/bin:$PATH" MESON_STUB_LOG="$dir/pr.log" \
	sh "$srcdir/tools/meson-test-selection.sh" build/test pr --no-rebuild \
	> "$dir/pr.out" 2>&1 || rc=$?
if [ "$rc" -eq 0 ] && [ "$(wc -l < "$dir/pr.log")" -eq 2 ] &&
	grep -Fxq 'test -C build/test --no-rebuild --no-suite audio --print-errorlogs --logbase pr-non-audio' "$dir/pr.log" &&
	grep -Fxq 'test -C build/test --no-rebuild --suite audio-fast --print-errorlogs --logbase pr-audio-fast' "$dir/pr.log" &&
	grep -Fq 'meson-test-selection: pr' "$dir/pr.out"; then
	ok 'PR selection runs separate non-audio and fast-audio invocations'
else
	not_ok "PR selection runs separate non-audio and fast-audio invocations (rc $rc)"
fi

rc=0
: > "$dir/full.log"
PATH="$dir/bin:$PATH" MESON_STUB_LOG="$dir/full.log" \
	sh "$srcdir/tools/meson-test-selection.sh" build/test full --no-rebuild \
	> "$dir/full.out" 2>&1 || rc=$?
if [ "$rc" -eq 0 ] && [ "$(wc -l < "$dir/full.log")" -eq 1 ] &&
	grep -Fxq 'test -C build/test --no-rebuild --print-errorlogs' "$dir/full.log" &&
	grep -Fq 'meson-test-selection: full' "$dir/full.out"; then
	ok 'full selection keeps one unrestricted Meson invocation'
else
	not_ok "full selection keeps one unrestricted Meson invocation (rc $rc)"
fi

if [ "$failures" -eq 0 ]; then
	echo "test-dual-ci: all checks passed"
	exit 0
fi
echo "test-dual-ci: $failures check(s) failed" >&2
exit 1
