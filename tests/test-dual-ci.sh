#!/bin/sh
# Contract tests for the release-gate build and shared local and CI commands.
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

require_apt_timeouts()
{
	file=$1
	min=$2
	if awk -v min="$min" '
		function finish() {
			if (multi && (step == "" || step + 0 < min + 0 ||
				(job_cap != "" && step + 0 > job_cap + 0))) {
				print job
				bad = 1
			}
			multi = 0
		}
		/^  [A-Za-z0-9_-]+:/ { finish(); job = $1; sub(/:$/, "", job); job_cap = "" }
		/^    timeout-minutes:/ { job_cap = $2 }
		/^      - / { finish(); step = "" }
		/^        timeout-minutes:/ { step = $2 }
		/ci-apt\.sh install[[:space:]]*\\$/ { multi = 1 }
		END { finish(); exit bad }
	' "$srcdir/$file" >/dev/null; then
		ok "$file: multi-package apt install steps fit the job cap"
	else
		not_ok "$file: multi-package apt install steps have a timeout within the job cap"
	fi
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

expect_packages()
{
	description=$1
	expected=$2
	event=$3
	input=$4
	actual=$(printf '%s\n' "$input" |
		sh "$srcdir/tools/classify-changes.sh" --packages "$event") || actual="error"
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

extract_gates_summary()
{
	awk '
		/^  gates:/ { in_gates = 1; next }
		in_gates && /^  [A-Za-z0-9_-]+:/ { exit }
		in_gates && /^      - name: Evaluate gates/ { in_step = 1; next }
		in_gates && in_step && /^        run: \|/ { in_run = 1; next }
		in_gates && in_run && /^          / {
			sub(/^          /, "")
			print
			next
		}
		in_gates && in_run && !/^          / { exit }
	' "$srcdir/.github/workflows/release-gates.yml"
}

expect_summary()
{
	description=$1
	expected=$2
	tri_res=$3
	tri_scope=$4
	code=$5
	packages=$6
	tool_res=$7
	lint_res=$8
	archive_res=$9
	meson_res=${10}
	rendered=$(extract_gates_summary | sed \
		-e "s|\${{ needs.triage.result }}|$tri_res|g" \
		-e "s|\${{ needs.triage.outputs.scope }}|$tri_scope|g" \
		-e "s|\${{ needs.triage.outputs.code }}|$code|g" \
		-e "s|\${{ needs.triage.outputs.packages }}|$packages|g" \
		-e "s|\${{ needs.tooling.result }}|$tool_res|g" \
		-e "s|\${{ needs.build-test.result }}|$lint_res|g" \
		-e "s|\${{ needs.archive.result }}|$archive_res|g" \
		-e "s|\${{ needs.meson.result }}|$meson_res|g")
	rc=0
	out=$(printf '%s\n' "$rendered" | sh 2>&1) || rc=$?
	matched=false
	if [ "$expected" = pass ] && [ "$rc" -eq 0 ]; then
		matched=true
	elif [ "$expected" = fail ] && [ "$rc" -ne 0 ]; then
		matched=true
	fi
	if [ "$matched" = true ]; then
		ok "$description"
	else
		not_ok "$description (rc $rc)"
		printf '%s\n' "$out" >&2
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
	'applies the event selection to offline archive verification'
gates=.github/workflows/release-gates.yml
require_text "$gates" 'COMPILER: clang' 'builds the gate with Clang'
require_text "$gates" 'BUILD_DIR: build/ci-clang' \
	'uses a compiler-specific build directory'
require_text "$gates" 'meson-setup "$BUILD_DIR" "$COMPILER"' \
	'configures Meson with the selected compiler'
require_text "$gates" 'meson-build "$BUILD_DIR"' 'builds the selected tree'
require_text "$gates" 'meson-test "$BUILD_DIR" "$TEST_SELECTION"' \
	'uses the event selection for the compiler worker'
require_text "$gates" "inputs.force-fail == 'meson'" \
	'keeps the manual Meson failure switch'
require_text "$gates" 'needs: [triage, tooling, build-test, archive, meson]' \
	'waits for the tooling worker, compiler worker, lint and archive'
require_text .github/workflows/nightly.yml 'meson-test' \
	'keeps nightly GCC build and test coverage'
if [ "$(grep -c '^      TEST_SELECTION:' "$srcdir/.github/workflows/release-gates.yml")" -eq 2 ]; then
	ok 'sets the event selection for archive and build jobs'
else
	not_ok 'sets the event selection for archive and build jobs'
fi

require_text .github/workflows/release-gates.yml 'tools/ci-steps.sh' \
	'shares the step commands with the release gates'
require_text .github/workflows/release-gates.yml 'tools/classify-changes.sh' \
	'shares the changed-path classifier with the release gates'
require_text .github/workflows/release-gates.yml \
	'scope: ${{ steps.classify.outputs.scope }}' \
	'publishes the classified scope from triage'
require_text .github/workflows/release-gates.yml \
	"needs.triage.outputs.scope == 'agent-tooling'" \
	'gates the tooling worker on agent-tooling scope'
require_text .github/workflows/release-gates.yml \
	'sh tools/ci-steps.sh tooling-tests' \
	'runs the shared tooling contract tests'
require_text .github/workflows/release-gates.yml \
	'sh tools/ci-apt.sh install just' \
	'installs just for the tooling contract tests'
require_text .github/workflows/release-gates.yml \
	'needs.tooling.result' \
	'checks the tooling worker in the gates summary'
require_text .github/workflows/release-gates.yml \
	'Archive verification failed; see the archive job.' \
	'reports archive failures in the required summary'
expect_summary 'accepts a valid staged archive summary' pass \
	success player true true success success success success
expect_summary 'fails the required summary when archive validation fails' fail \
	success player true true success success failure success
expect_summary 'accepts a player change with archive deferred' pass \
	success player true false success success skipped success
expect_summary 'rejects an unexpected archive failure when deferred' fail \
	success player true false success success failure success
expect_summary 'rejects a skipped required archive check' fail \
	success player true true success success skipped success
expect_summary 'accepts an agent-tooling fast path' pass \
	success agent-tooling false false success skipped skipped skipped

# The shared classifier keeps docs, site, markdown, and explicit agent-tooling
# paths off the player heavy path. Local Just commands, developer and agent
# tooling scripts, and their contract tests are agent tooling; shared CI,
# guard, release and packaging paths stay on the player tier.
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
expect_classify 'keeps pre-push hook changes on the heavy tier' true \
	pull_request '.beads/hooks/pre-push
'
expect_classify 'keeps guard script changes on the heavy tier' true \
	pull_request 'tools/check-file-length.py
'
expect_classify 'keeps release tooling changes on the heavy tier' true \
	pull_request 'tools/prepare-release.sh
'
expect_classify 'keeps CI contract tests on the heavy tier' true \
	pull_request 'tests/test-dual-ci.sh
'
for agent_path in \
	Justfile \
	tools/dev-just.sh \
	tools/worktree-profile.sh \
	tools/run-quality.py \
	tools/check-scope.sh \
	tools/find-test-targets.py \
	tools/ci-wait.sh \
	tools/test-skip-hints.py \
	tests/test-dev-just.sh \
	tests/test-dev-scheduler.sh \
	tests/test-quality-tools.sh \
	tests/test-ci-wait.sh \
	tests/test-verification-gates.sh
do
	expect_classify "classifies $agent_path as agent tooling" false \
		pull_request "$agent_path
"
	expect_scope "reports agent-tooling scope for $agent_path" agent-tooling \
		pull_request "$agent_path
"
done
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
for workflow in ci release-gates nightly package-rehearsal release-linux-packages; do
	file=".github/workflows/$workflow.yml"
	if [ -f "$srcdir/$file" ]; then
		require_apt_timeouts "$file" 15
	else
		ok "$file: apt install timeouts (skipped: not shipped in this tree)"
	fi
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
expect_packages 'skips archive for player-only changes' false \
	pull_request 'xmms/main.c'
expect_packages 'runs archive for packaging changes' true \
	pull_request 'packaging/debian/rules'
expect_packages 'runs archive for build definition changes' true \
	pull_request 'tests/meson.build'
expect_packages 'runs archive for workflow changes' true \
	pull_request '.github/workflows/release-gates.yml'
expect_packages 'keeps manual dispatches on archive and package paths' true \
	workflow_dispatch ''
require_text .github/workflows/release-gates.yml \
	"needs.triage.outputs.packages == 'true'" \
	'gates the archive worker on packaging inputs'
require_text .github/workflows/nightly.yml 'tools/source-archive.sh dist' \
	'retains offline archive verification nightly'
require_text .github/workflows/package-rehearsal.yml 'cron:' \
	'retains package rehearsal coverage nightly'
require_text .github/workflows/release-gates.yml 'actions/cache' \
	'caches Clang compilation between runs'
require_text .github/workflows/release-gates.yml 'XMMS_CI_CCACHE' \
	'enables compiler caching for the Clang worker'
# The ${{ }} below is a GitHub Actions template literal, not a shell
# expression; it is matched verbatim.
# shellcheck disable=SC2016
require_text .github/workflows/release-gates.yml \
	'[ "${{ needs.meson.result }}" = success ]' \
	'gates the required summary on the Meson worker'
require_text .github/workflows/release-gates.yml 'meson build:' \
	'reports the compiler build in the gates summary'
if [ -f .github/workflows/ci.yml ]; then
	require_text .github/workflows/ci.yml 'tools/ci-steps.sh' \
		'shares the step commands with ci.yml'
	require_text .github/workflows/ci.yml 'tools/classify-changes.sh' \
		'shares the changed-path classifier with ci.yml'
	require_text .github/workflows/ci.yml 'meson-rebuild build/ffmpeg-enabled' \
		'keeps the incremental rebuild check in the consolidated enabled job'
	require_absent_text .github/workflows/ci.yml 'meson-test build/ci audio-fast' \
		'does not repeat the enabled fast audio suite in a duplicate CI job'
	for job in ffmpeg-enabled ffmpeg-minimal; do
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
	ok "keeps the incremental rebuild check in the consolidated enabled job (skipped: not shipped in this tree)"
	ok "does not repeat the enabled fast audio suite in a duplicate CI job (skipped: not shipped in this tree)"
	for job in ffmpeg-enabled ffmpeg-minimal; do
		ok "gates the heavy CI job $job on the classifier (skipped: not shipped in this tree)"
	done
	for job in encoding comment-ratio file-length; do
		ok "keeps the required CI job $job unconditional (skipped: not shipped in this tree)"
	done
fi

for step in \
	tooling-tests \
	lint \
	meson-setup \
	meson-build \
	meson-rebuild \
	meson-test
do
	require_text tools/ci-steps.sh "$step" "defines the $step step"
done
for tooling_test in \
	tests/test-dev-just.sh \
	tests/test-dev-scheduler.sh \
	tests/test-verification-gates.sh \
	tests/test-quality-tools.sh \
	tests/test-ci-wait.sh \
	tests/test-dual-ci.sh
do
	require_text tools/ci-steps.sh "$tooling_test" \
		"runs $tooling_test in tooling-tests"
done
require_text tools/ci-steps.sh 'tools/opencode/test_session_report.py' \
	'runs the OpenCode session report tests in tooling-tests'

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
	grep -Fq 'test -C build/test --no-rebuild test-charset-repair test-ctrlproto' "$dir/pr.log" &&
	grep -Fq 'test-golden-parity test-prefsclient test-prefsclient-baseline' "$dir/pr.log" &&
	! grep -q 'test-c-lint' "$dir/pr.log" &&
	grep -Fxq 'test -C build/test --no-rebuild --suite audio-fast --print-errorlogs --logbase pr-audio-fast' "$dir/pr.log" &&
	grep -Fq 'meson-test-selection: pr core' "$dir/pr.out"; then
	ok 'PR selection runs an explicit core and separate fast-audio invocation'
else
	not_ok "PR selection runs an explicit core and separate fast-audio invocation (rc $rc)"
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

mkdir -p "$dir/build/test/meson-logs" "$dir/failbin"
printf '%s\n' '#!/bin/sh' 'exit 1' > "$dir/failbin/meson"
chmod +x "$dir/failbin/meson"
printf '%s\n' '{"name":"old - schema","stdout":"old-schema-payload\n","stderr":"old-schema-error\n","result":"FAIL"}' \
	> "$dir/build/test/meson-logs/testlog.json"
rc=0
PATH="$dir/failbin:$PATH" \
	sh "$srcdir/tools/meson-test-selection.sh" "$dir/build/test" full \
	--no-rebuild > "$dir/fail.out" 2>&1 || rc=$?
if [ "$rc" -eq 1 ] &&
	grep -Fq 'old-schema-payload' "$dir/fail.out" &&
	grep -Fq 'old-schema-error' "$dir/fail.out"; then
	ok 'failed-log dump supports Meson logs without is_fail'
else
	not_ok "failed-log dump supports Meson logs without is_fail (rc $rc)"
fi

if PATH="$dir/failbin:$PATH" sh "$srcdir/tools/meson-test-selection.sh" \
	"$dir/build/test" pr --no-rebuild > "$dir/pr-fail.out" 2>&1; then
	not_ok 'a required PR test failure stops the selection'
else
	ok 'a required PR test failure stops the selection'
fi

mkdir -p "$dir/build/drag/meson-logs"
printf '%s\n' \
	'{"name":"test-first-drag-e2e","stdout":"not ok - first drag assertion failed\n","stderr":"drag diagnostic marker: stationary-press\n","result":"FAIL"}' \
	> "$dir/build/drag/meson-logs/testlog.json"
rc=0
PATH="$dir/failbin:$PATH" sh "$srcdir/tools/meson-test-selection.sh" \
	"$dir/build/drag" full --no-rebuild > "$dir/drag-fail.out" 2>&1 || rc=$?
if [ "$rc" -ne 0 ] &&
	grep -Fq 'not ok - first drag assertion failed' "$dir/drag-fail.out" &&
	grep -Fq 'drag diagnostic marker: stationary-press' "$dir/drag-fail.out"; then
	ok 'a failing drag assertion still fails its selected player check with diagnostics'
else
	not_ok "a failing drag assertion still fails its selected player check with diagnostics (rc $rc)"
	cat "$dir/drag-fail.out" >&2
fi

if [ "$failures" -eq 0 ]; then
	echo "test-dual-ci: all checks passed"
	exit 0
fi
echo "test-dual-ci: $failures check(s) failed" >&2
exit 1
