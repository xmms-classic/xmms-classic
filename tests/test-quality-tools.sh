#!/bin/sh
# Contract tests for the changed-code formatting and analysis tooling:
# clang-format, clang-tidy, ShellCheck, shfmt, actionlint, Meson format, Just
# format, version pins, honest skips and the mandatory Cppcheck baseline.
# Static wiring checks always run. Dynamic scenarios use stubbed tools in a
# temporary Git repository and report themselves skipped when git or python3
# is unavailable (for example in the pinned CI image).
set -eu

srcdir=$(CDPATH='' cd -- "${1:-.}" && pwd -P)
tools=$srcdir/tools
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
	_file=$1
	_text=$2
	_description=$3
	if test -f "$srcdir/$_file" &&
		grep -F -- "$_text" "$srcdir/$_file" >/dev/null; then
		ok "$_description"
	else
		not_ok "$_description"
	fi
}

require_absent_text()
{
	_file=$1
	_text=$2
	_description=$3
	if test -f "$srcdir/$_file" &&
		! grep -F -- "$_text" "$srcdir/$_file" >/dev/null; then
		ok "$_description"
	else
		not_ok "$_description"
	fi
}

require_log()
{
	if grep -F -- "$1" "$STUB_LOG" >/dev/null; then
		ok "$2"
	else
		not_ok "$2 (missing in stub log: $1)"
	fi
}

require_no_log()
{
	if grep -F -- "$1" "$STUB_LOG" >/dev/null; then
		not_ok "$2 (unexpected in stub log: $1)"
	else
		ok "$2"
	fi
}

require_out()
{
	if printf '%s\n' "$1" | grep -F -- "$2" >/dev/null; then
		ok "$3"
	else
		not_ok "$3 (missing output: $2)"
	fi
}

for file in \
	.clang-format \
	.clang-tidy \
	meson.format \
	tools/run-quality.py \
	tools/run-c-lint.sh \
	tools/check-cppcheck-suppressions.py \
	tools/check-scope.sh \
	tools/find-test-targets.py \
	tools/cppcheck-suppressions.txt \
	tests/test-quality-tools.sh; do
	require_file "$file"
done

require_text .editorconfig 'indent_style = tab' \
	'keeps tab indentation in .editorconfig'
require_text .editorconfig 'indent_size = 8' \
	'keeps eight-column indentation in .editorconfig'
require_text .clang-format 'UseTab: Always' \
	'configures clang-format to use tabs'
require_text .clang-format 'IndentWidth: 8' \
	'configures clang-format with eight-column indentation'
require_text .clang-format 'TabWidth: 8' \
	'configures clang-format with eight-column tab width'
require_text .clang-tidy 'bugprone-*' \
	'phases in clang-tidy bug-prone checks'
require_text .clang-tidy 'WarningsAsErrors' \
	'promotes clang-tidy warnings to errors'
require_text meson.format 'indent_by = "  "' \
	'matches the two-space Meson style'
require_text tools/run-c-lint.sh '--error-exitcode=1' \
	'keeps the mandatory Cppcheck failure exit'
require_text tools/run-c-lint.sh 'tools/cppcheck-suppressions.txt' \
	'keeps the reviewed Cppcheck suppression baseline'
require_text tools/run-c-lint.sh 'check-cppcheck-suppressions.py' \
	'validates the Cppcheck suppression baseline for stale rows'
require_text tools/run-c-lint.sh 'just pinned lint' \
	'points host Cppcheck runs at the pinned profile before push'
require_text docs/dev-profiles.md 'just pinned lint' \
	'documents the pinned lint pre-push path'
require_text Justfile 'lint *args:' 'exposes just lint'
require_text Justfile 'checks-for-diff base=' 'exposes just checks-for-diff'
require_text Justfile 'format *args:' 'exposes just format'
require_text Justfile 'format-check *args:' 'exposes just format-check'
require_text Justfile 'clang-tidy *args:' 'exposes just clang-tidy'
require_text Justfile 'tools/run-quality.py' \
	'routes Just quality recipes through the shared helper'
for dist_file in .clang-format .clang-tidy meson.format docs/dev-profiles.md tests/meson.build tools/run-quality.py tests/test-quality-tools.sh; do
	require_file "$dist_file"
done
require_text tests/meson.build "'test-quality-tools'" \
	'registers the quality contract test with Meson'
require_text tests/meson.build 'test-quality-tools.sh' \
	'runs the quality contract test from Meson'
require_text tests/expected-inventory.json '"test-quality-tools"' \
	'records the quality contract test in the expected inventory'
require_text docs/dev-profiles.md 'just lint' 'documents just lint'
require_text docs/dev-profiles.md 'just checks-for-diff' \
	'documents just checks-for-diff'
require_text docs/dev-profiles.md 'cppcheck skipped: no changed C sources' \
	'documents the no-C Cppcheck skip'
require_text docs/dev-profiles.md 'just format-check' \
	'documents just format-check'
require_text docs/dev-profiles.md 'just clang-tidy' \
	'documents just clang-tidy'
require_text docs/dev-profiles.md 'XMMS_QUALITY_BASE' \
	'documents the configurable quality base'
require_text docs/dev-profiles.md 'origin/main' \
	'documents the default merge-base ref'
require_text docs/dev-profiles.md 'shellcheck' 'documents ShellCheck'
require_text docs/dev-profiles.md 'actionlint' 'documents actionlint'
require_text docs/dev-profiles.md 'meson format' \
	'documents the Meson formatter check'
require_text docs/dev-profiles.md 'just --fmt' \
	'documents the Just formatter check'
require_text tools/run-quality.py '22.1.8' \
	'pins the tested clang-format and clang-tidy versions'
require_text tools/run-quality.py '0.11.0' \
	'pins the tested ShellCheck version'
require_text tools/run-quality.py '3.14.1' \
	'pins the tested shfmt version'
require_text tools/run-quality.py '1.7.7' \
	'pins the tested actionlint version'
require_text tools/run-quality.py '1.10.1' \
	'pins the tested Meson version'
require_text tools/run-quality.py '1.45.0' \
	'pins the tested Just version'
require_absent_text .github/workflows/pages.yml 'paths: *site-paths' \
	'keeps workflow path lists valid for actionlint'
require_absent_text .github/workflows/pages.yml 'mkdir -p -m 700' \
	'keeps the SSH key directory mode check clean for ShellCheck'

if ! command -v git >/dev/null 2>&1 ||
	! command -v python3 >/dev/null 2>&1; then
	ok "quality helper reports missing tools and version failures (skipped: git or python3 not available)"
	ok "clang-format checks only changed lines and untracked files (skipped: git or python3 not available)"
	ok "clang-format rejects misformatted changed code and formats only changed lines (skipped: git or python3 not available)"
	ok "renamed files use only their new changed lines (skipped: git or python3 not available)"
	ok "clang-tidy uses the compilation database and changed-line filter (skipped: git or python3 not available)"
	ok "just lint exercises Cppcheck and all available quality checks (skipped: git or python3 not available)"
	ok "just lint skips absent optional tools cleanly (skipped: git or python3 not available)"
	ok "just lint fails old tools and present diagnostics (skipped: git or python3 not available)"
	exit "$failures"
fi

python_bin=$(command -v python3)
dir=$(mktemp -d "${TMPDIR:-/tmp}/xmms-quality-test.XXXXXX")
trap 'rm -rf "$dir"' EXIT HUP INT TERM

realbin=$dir/realbin
mkdir -p "$realbin"
for _tool in sh dirname basename git python3 cat sed awk grep head tail mkdir cp mv rm mktemp; do
	_where=$(command -v "$_tool" 2>/dev/null || true)
	if [ -n "$_where" ]; then
		ln -s "$_where" "$realbin/$_tool"
	fi
done

stubbin=$dir/stubbin
mkdir -p "$stubbin"

write_stub()
{
	_name=$1
	cat >"$stubbin/$_name"
	chmod +x "$stubbin/$_name"
}

write_stub cppcheck <<'EOF'
#!/bin/sh
if [ "${1:-}" = --version ]; then
	printf 'Cppcheck 2.13.0\n'
	exit 0
fi
printf 'cppcheck %s\n' "$*" >> "${STUB_LOG:-/dev/null}"
if [ -n "${STUB_CPPCHECK_DIAG:-}" ]; then
	printf '%s\n' "$STUB_CPPCHECK_DIAG"
fi
if [ "${STUB_CPPCHECK_FAIL:-0}" -ne 0 ]; then
	printf 'stub cppcheck diagnostic\n' >&2
	exit "$STUB_CPPCHECK_FAIL"
fi
exit 0
EOF

write_stub clang-format <<'EOF'
#!/bin/sh
if [ "${1:-}" = --version ]; then
	printf 'Ubuntu clang-format version %s\n' "${STUB_CLANG_FORMAT_VERSION:-22.1.8}"
	exit 0
fi
printf 'clang-format %s\n' "$*" >> "${STUB_LOG:-/dev/null}"
if [ "${STUB_CLANG_FORMAT_RC:-0}" -ne 0 ]; then
	printf 'error: stub clang-format difference\n' >&2
fi
exit "${STUB_CLANG_FORMAT_RC:-0}"
EOF

write_stub clang-tidy <<'EOF'
#!/bin/sh
if [ "${1:-}" = --version ]; then
	printf 'Ubuntu LLVM version %s\n' "${STUB_CLANG_TIDY_VERSION:-22.1.8}"
	exit 0
fi
printf 'clang-tidy %s\n' "$*" >> "${STUB_LOG:-/dev/null}"
if [ "${STUB_CLANG_TIDY_RC:-0}" -ne 0 ]; then
	printf 'error: stub clang-tidy diagnostic\n' >&2
fi
exit "${STUB_CLANG_TIDY_RC:-0}"
EOF

write_stub shellcheck <<'EOF'
#!/bin/sh
if [ "${1:-}" = --version ]; then
	printf 'ShellCheck - shell script analysis tool\nversion: %s\n' "${STUB_SHELLCHECK_VERSION:-0.11.0}"
	exit 0
fi
printf 'shellcheck %s\n' "$*" >> "${STUB_LOG:-/dev/null}"
_file=
for _arg in "$@"; do
	_file=$_arg
done
if [ -n "${STUB_SHELLCHECK_LINE:-}" ]; then
	printf '%s:%s:1: warning: stub shellcheck diagnostic [SC9999]\n' \
		"$_file" "$STUB_SHELLCHECK_LINE"
	exit 1
fi
exit 0
EOF

write_stub shfmt <<'EOF'
#!/bin/sh
if [ "${1:-}" = --version ]; then
	printf '%s\n' "${STUB_SHFMT_VERSION:-3.14.1}"
	exit 0
fi
printf 'shfmt %s\n' "$*" >> "${STUB_LOG:-/dev/null}"
_file=
for _arg in "$@"; do
	_file=$_arg
done
_n=0
while IFS= read -r _line; do
	_n=$((_n + 1))
	if [ -n "${STUB_SHFMT_DIFF_LINE:-}" ] &&
		[ "$_n" -eq "$STUB_SHFMT_DIFF_LINE" ]; then
		printf '%s \n' "$_line"
	else
		printf '%s\n' "$_line"
	fi
done <"$_file"
EOF

write_stub actionlint <<'EOF'
#!/bin/sh
if [ "${1:-}" = --version ]; then
	printf '%s\n' "${STUB_ACTIONLINT_VERSION:-1.7.7}"
	exit 0
fi
printf 'actionlint %s\n' "$*" >> "${STUB_LOG:-/dev/null}"
if [ "${STUB_ACTIONLINT_RC:-0}" -ne 0 ]; then
	printf 'stub actionlint diagnostic\n' >&2
fi
exit "${STUB_ACTIONLINT_RC:-0}"
EOF

write_stub meson <<'EOF'
#!/bin/sh
if [ "${1:-}" = --version ]; then
	printf '%s\n' "${STUB_MESON_VERSION:-1.10.1}"
	exit 0
fi
printf 'meson %s\n' "$*" >> "${STUB_LOG:-/dev/null}"
_target=
for _arg in "$@"; do
	case $_arg in
		*.build | *.options | meson_options.txt)
			_target=$_arg
			;;
	esac
done
_n=0
while IFS= read -r _line; do
	_n=$((_n + 1))
	if [ -n "${STUB_MESON_DIFF_LINE:-}" ] &&
		[ "$_n" -eq "$STUB_MESON_DIFF_LINE" ]; then
		printf '%s # changed\n' "$_line"
	else
		printf '%s\n' "$_line"
	fi
done <"$_target"
EOF

write_stub just <<'EOF'
#!/bin/sh
if [ "${1:-}" = --version ]; then
	printf 'just %s\n' "${STUB_JUST_VERSION:-1.45.0}"
	exit 0
fi
printf 'just %s\n' "$*" >> "${STUB_LOG:-/dev/null}"
if [ "${STUB_JUST_FMT_RC:-0}" -ne 0 ]; then
	printf 'Formatted justfile differs from original.\n'
fi
exit "${STUB_JUST_FMT_RC:-0}"
EOF

export STUB_LOG="$dir/stub.log"
: >"$STUB_LOG"

repo=$dir/repo
mkdir -p "$repo/tools" "$repo/tests" "$repo/xmms" "$repo/.github/workflows"
cp "$tools/run-quality.py" "$repo/tools/run-quality.py"
cp "$tools/run-c-lint.sh" "$repo/tools/run-c-lint.sh"
cp "$tools/check-cppcheck-suppressions.py" \
	"$repo/tools/check-cppcheck-suppressions.py"
: >"$repo/tools/cppcheck-suppressions.txt"
cp "$srcdir/meson.format" "$repo/meson.format"
cp "$srcdir/.clang-format" "$repo/.clang-format"
chmod +x "$repo/tools/run-quality.py" "$repo/tools/run-c-lint.sh"
printf 'build/\n' >"$repo/.gitignore"
printf 'int main(void)\n{\n\treturn 0;\n}\n' >"$repo/xmms/base.c"
printf 'int untouched(void)\n{\n\treturn 1;\n}\n' >"$repo/xmms/untouched.c"
printf '#!/bin/sh\necho base\n' >"$repo/tools/base.sh"
printf 'x = 1\n' >"$repo/tests/meson.build"
printf 'name: Base\non: push\njobs:\n  base:\n    runs-on: ubuntu-24.04\n    steps:\n      - run: echo base\n' \
	>"$repo/.github/workflows/base.yml"
printf 'base:\n    @echo base\n' >"$repo/Justfile"
git init -q -b main "$repo"
git -C "$repo" add .
git -C "$repo" -c user.name=Test -c user.email=test@example.com \
	commit -q -m base
git -C "$repo" update-ref refs/remotes/origin/main HEAD

run_q()
{
	_rq_path=$1
	shift
	(
		cd "$repo" || exit 1
		PATH="$_rq_path" "$python_bin" "$repo/tools/run-quality.py" "$@"
	)
}

controlled_path=$stubbin:$realbin

# Changed C line 4 only; untouched.c must not be checked.
printf 'int main(void)\n{\n\treturn 0;\n\tint extra = 1;\n}\n' \
	>"$repo/xmms/base.c"
: >"$STUB_LOG"
rc=0
out=$(run_q "$controlled_path" format-check 2>&1) || rc=$?
if [ "$rc" -eq 0 ]; then
	ok "clang-format checks changed code"
else
	not_ok "clang-format checks changed code (rc $rc: $out)"
fi
require_log 'clang-format --style=file --lines=4:4 --dry-run --Werror xmms/base.c' \
	'passes only the changed line range to clang-format'
require_no_log 'xmms/untouched.c' \
	'skips unchanged C files'

: >"$STUB_LOG"
export STUB_CLANG_FORMAT_RC=1
rc=0
out=$(run_q "$controlled_path" format-check 2>&1) || rc=$?
unset STUB_CLANG_FORMAT_RC
if [ "$rc" -ne 0 ] && printf '%s\n' "$out" |
	grep -F 'clang-format found differences in xmms/base.c' >/dev/null; then
	ok "clang-format rejects misformatted changed code"
else
	not_ok "clang-format rejects misformatted changed code (rc $rc)"
fi

: >"$STUB_LOG"
rc=0
out=$(run_q "$controlled_path" format 2>&1) || rc=$?
if [ "$rc" -eq 0 ]; then
	ok "just format style invocation succeeds"
else
	not_ok "just format style invocation succeeds (rc $rc: $out)"
fi
require_log 'clang-format --style=file --lines=4:4 -i xmms/base.c' \
	'formats only changed lines in place'
require_no_log 'xmms/untouched.c' \
	'does not rewrite unchanged files'

# Untracked new C file is checked in full.
printf 'int new_file(void)\n{\n\treturn 2;\n}\n' >"$repo/xmms/new.c"
: >"$STUB_LOG"
rc=0
out=$(run_q "$controlled_path" format-check 2>&1) || rc=$?
if [ "$rc" -eq 0 ]; then
	ok "clang-format includes untracked new files"
else
	not_ok "clang-format includes untracked new files (rc $rc: $out)"
fi
require_log '--lines=1:4 --dry-run --Werror xmms/new.c' \
	'checks all lines of an untracked new file'
rm "$repo/xmms/new.c"

# --all also checks untouched files.
: >"$STUB_LOG"
rc=0
out=$(run_q "$controlled_path" format-check --all 2>&1) || rc=$?
if [ "$rc" -eq 0 ]; then
	ok "format-check --all checks every C file"
else
	not_ok "format-check --all checks every C file (rc $rc: $out)"
fi
require_log '--lines=1:4 --dry-run --Werror xmms/untouched.c' \
	'--all includes unchanged files'

# Explicit format commands require clang-format and fail actionably.
rc=0
out=$(run_q "$realbin" format-check 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -F 'clang-format is required' >/dev/null; then
	ok "explicit format-check requires clang-format with an install hint"
else
	not_ok "explicit format-check requires clang-format with an install hint (rc $rc)"
fi

# Renames use the new path only for lines that actually changed.
rename_repo=$dir/rename-repo
mkdir -p "$rename_repo/tools" "$rename_repo/xmms"
cp "$tools/run-quality.py" "$rename_repo/tools/run-quality.py"
cp "$srcdir/.clang-format" "$rename_repo/.clang-format"
chmod +x "$rename_repo/tools/run-quality.py"
printf 'int old_name(void)\n{\n\treturn 0;\n}\n' >"$rename_repo/xmms/old.c"
git init -q -b main "$rename_repo"
git -C "$rename_repo" add .
git -C "$rename_repo" -c user.name=Test -c user.email=test@example.com \
	commit -q -m base
git -C "$rename_repo" update-ref refs/remotes/origin/main HEAD
git -C "$rename_repo" mv xmms/old.c xmms/renamed.c
: >"$STUB_LOG"
rc=0
out=$(
	cd "$rename_repo" || exit 1
	PATH="$controlled_path" "$python_bin" "$rename_repo/tools/run-quality.py" \
		format-check 2>&1
) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -F 'no changed C sources' >/dev/null; then
	ok "pure renames do not check untouched content"
else
	not_ok "pure renames do not check untouched content (rc $rc)"
fi
printf 'int old_name(void)\n{\n\treturn 0;\n\treturn 1;\n}\n' \
	>"$rename_repo/xmms/renamed.c"
: >"$STUB_LOG"
rc=0
out=$(
	cd "$rename_repo" || exit 1
	PATH="$controlled_path" "$python_bin" "$rename_repo/tools/run-quality.py" \
		format-check 2>&1
) || rc=$?
if [ "$rc" -eq 0 ]; then
	ok "renamed files check their changed lines under the new path"
else
	not_ok "renamed files check their changed lines under the new path (rc $rc: $out)"
fi
require_log '--lines=4:4 --dry-run --Werror xmms/renamed.c' \
	'reports the renamed path and changed line'
require_no_log 'xmms/old.c' 'does not report the old renamed path'

# clang-tidy uses the Meson compilation database and changed-line filter.
mkdir -p "$repo/build/debug"
printf '[]\n' >"$repo/build/debug/compile_commands.json"
: >"$STUB_LOG"
rc=0
out=$(run_q "$controlled_path" clang-tidy 2>&1) || rc=$?
if [ "$rc" -eq 0 ]; then
	ok "clang-tidy checks changed C translation units"
else
	not_ok "clang-tidy checks changed C translation units (rc $rc: $out)"
fi
require_log 'clang-tidy -p build/debug --quiet --warnings-as-errors=*' \
	'uses the Meson profile directory and warnings-as-errors'
require_log '--line-filter=[{"name":"xmms/base.c","lines":[[4,4]]}' \
	'filters clang-tidy diagnostics to changed lines'
require_log 'xmms/base.c' 'passes the changed translation unit to clang-tidy'

: >"$STUB_LOG"
export STUB_CLANG_TIDY_RC=1
rc=0
out=$(run_q "$controlled_path" clang-tidy 2>&1) || rc=$?
unset STUB_CLANG_TIDY_RC
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" |
	grep -F 'clang-tidy reported diagnostics in changed code' >/dev/null; then
	ok "clang-tidy rejects a deliberate changed-code diagnostic"
else
	not_ok "clang-tidy rejects a deliberate changed-code diagnostic (rc $rc)"
fi

rm "$repo/build/debug/compile_commands.json"
rc=0
out=$(run_q "$controlled_path" clang-tidy 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -F 'just setup debug' >/dev/null &&
	printf '%s\n' "$out" | grep -F 'compile_commands.json' >/dev/null; then
	ok "clang-tidy gives an actionable message when the compilation database is missing"
else
	not_ok "clang-tidy gives an actionable message when the compilation database is missing (rc $rc)"
fi
printf '[]\n' >"$repo/build/debug/compile_commands.json"

rc=0
out=$(run_q "$realbin" clang-tidy 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -F 'clang-tidy is required' >/dev/null; then
	ok "explicit clang-tidy requires the tool with an install hint"
else
	not_ok "explicit clang-tidy requires the tool with an install hint (rc $rc)"
fi

# Full lint run: Cppcheck plus all pinned checks on changed files.
printf '#!/bin/sh\necho base\necho changed\n' >"$repo/tools/base.sh"
printf '#!/bin/sh\necho new\n' >"$repo/tools/new.sh"
printf '#!/bin/sh\necho new test\n' >"$repo/tests/test-new.sh"
printf 'x = 1\ny = 2\n' >"$repo/tests/meson.build"

: >"$STUB_LOG"
rc=0
out=$(run_q "$controlled_path" lint 2>&1) || rc=$?
if [ "$rc" -eq 0 ]; then
	ok "lint runs Cppcheck and all available quality checks"
else
	not_ok "lint runs Cppcheck and all available quality checks (rc $rc: $out)"
fi
require_log 'cppcheck --quiet' 'runs the mandatory Cppcheck baseline'
require_log 'clang-format --style=file --lines=4:4 --dry-run --Werror xmms/base.c' \
	'runs changed-code clang-format during lint'
require_log 'clang-tidy -p build/debug' 'runs changed-code clang-tidy during lint'
require_log 'shellcheck --norc --format=gcc tools/base.sh' \
	'runs ShellCheck on changed tools scripts'
require_log 'shellcheck --norc --format=gcc tools/new.sh' \
	'runs ShellCheck on untracked tools scripts'
require_log 'shellcheck --norc --format=gcc tests/test-new.sh' \
	'runs ShellCheck on changed tests scripts'
require_log 'shfmt -i 0 -fn -ci tools/base.sh' \
	'runs shfmt on changed shell scripts'
require_log 'actionlint -no-color .github/workflows/base.yml' \
	'runs actionlint on all workflow files'
require_log 'meson format -c meson.format tests/meson.build' \
	'runs meson format on changed Meson files'
require_log 'just --unstable --fmt --check' \
	'runs just --fmt --check during lint'
require_out "$out" 'meson format ok: tests/meson.build' \
	'checks Meson formatting on changed lines'
if printf '%s\n' "$out" |
	grep -F 'meson format ok: tests/meson.build (lines' >/dev/null; then
	not_ok "normal lint omits passing Meson format line ranges"
else
	ok "normal lint omits passing Meson format line ranges"
fi
: >"$STUB_LOG"
rc=0
out=$(run_q "$controlled_path" lint --verbose 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" |
	grep -F 'meson format ok: tests/meson.build (lines 2)' >/dev/null; then
	ok "lint --verbose restores passing Meson format line ranges"
else
	not_ok "lint --verbose restores passing Meson format line ranges (rc $rc: $out)"
fi
rm "$repo/tools/new.sh" "$repo/tests/test-new.sh"

# Missing optional tools are summarized once on normal runs; Cppcheck still runs.
missingbin=$dir/missingbin
mkdir -p "$missingbin"
cp "$stubbin/cppcheck" "$missingbin/cppcheck"
chmod +x "$missingbin/cppcheck"
: >"$STUB_LOG"
rc=0
out=$(run_q "$missingbin:$realbin" lint 2>&1) || rc=$?
if [ "$rc" -eq 0 ]; then
	ok "lint skips absent optional tools cleanly"
else
	not_ok "lint skips absent optional tools cleanly (rc $rc: $out)"
fi
if printf '%s\n' "$out" |
	grep -F 'skipped optional tools (not installed): clang-format, clang-tidy, shellcheck, shfmt, actionlint, meson format, just' >/dev/null &&
	printf '%s\n' "$out" | grep -F 'just doctor' >/dev/null &&
	printf '%s\n' "$out" | grep -F -- '--verbose' >/dev/null &&
	! printf '%s\n' "$out" | grep -F 'skip clang-format' >/dev/null &&
	! printf '%s\n' "$out" | grep -F 'sudo apt install' >/dev/null; then
	ok "lint collapses missing optional tools into one compact summary"
else
	not_ok "lint collapses missing optional tools into one compact summary (out: $out)"
fi
require_log 'cppcheck --quiet' 'keeps mandatory Cppcheck running while skipping optional tools'

: >"$STUB_LOG"
rc=0
out=$(run_q "$missingbin:$realbin" lint --verbose 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -F 'skip clang-format' >/dev/null &&
	printf '%s\n' "$out" | grep -F 'sudo apt install clang-format' >/dev/null &&
	printf '%s\n' "$out" | grep -F 'skip meson format' >/dev/null &&
	printf '%s\n' "$out" | grep -F 'install just >= 1.22.0' >/dev/null &&
	! printf '%s\n' "$out" |
	grep -F 'skipped optional tools (not installed):' >/dev/null; then
	ok "lint --verbose shows per-tool install hints instead of the summary"
else
	not_ok "lint --verbose shows per-tool install hints instead of the summary (rc $rc: $out)"
fi
for _skip in \
	"skip clang-tidy" \
	"skip shellcheck" \
	"skip shfmt" \
	"skip actionlint"; do
	if printf '%s\n' "$out" | grep -F "$_skip" >/dev/null; then
		ok "verbose lint reports $_skip"
	else
		not_ok "verbose lint reports $_skip"
	fi
done

# Present tools with an old version fail instead of skipping.
export STUB_SHELLCHECK_VERSION=0.8.0
rc=0
out=$(run_q "$controlled_path" lint 2>&1) || rc=$?
unset STUB_SHELLCHECK_VERSION
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -F 'shellcheck 0.8.0 is older than required 0.9.0' >/dev/null; then
	ok "lint fails a present tool below its pinned minimum"
else
	not_ok "lint fails a present tool below its pinned minimum (rc $rc)"
fi

# Meson 1.3.2/1.4 lacks the formatter; explain the skip rather than failing.
export STUB_MESON_VERSION=1.4.0
rc=0
out=$(run_q "$controlled_path" lint 2>&1) || rc=$?
unset STUB_MESON_VERSION
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -F "skip meson format: meson 1.4.0 lacks 'meson format'" >/dev/null; then
	ok "lint explains the Meson formatter skip for older Meson"
else
	not_ok "lint explains the Meson formatter skip for older Meson (rc $rc)"
fi

# Present diagnostics fail, including changed-line filters for shell and Meson.
export STUB_SHELLCHECK_LINE=1
rc=0
out=$(run_q "$controlled_path" lint 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -F 'pre-existing finding(s) outside changed lines ignored' >/dev/null; then
	ok "ShellCheck ignores diagnostics on unchanged lines"
else
	not_ok "ShellCheck ignores diagnostics on unchanged lines (rc $rc)"
fi
export STUB_SHELLCHECK_LINE=3
rc=0
out=$(run_q "$controlled_path" lint 2>&1) || rc=$?
unset STUB_SHELLCHECK_LINE
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -F '[SC9999]' >/dev/null; then
	ok "ShellCheck fails diagnostics on changed lines"
else
	not_ok "ShellCheck fails diagnostics on changed lines (rc $rc)"
fi

export STUB_SHFMT_DIFF_LINE=1
rc=0
out=$(run_q "$controlled_path" lint 2>&1) || rc=$?
if [ "$rc" -eq 0 ]; then
	ok "shfmt ignores formatting differences on unchanged lines"
else
	not_ok "shfmt ignores formatting differences on unchanged lines (rc $rc: $out)"
fi
export STUB_SHFMT_DIFF_LINE=3
rc=0
out=$(run_q "$controlled_path" lint 2>&1) || rc=$?
unset STUB_SHFMT_DIFF_LINE
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -F 'shfmt found formatting differences in changed lines' >/dev/null; then
	ok "shfmt rejects formatting differences on changed lines"
else
	not_ok "shfmt rejects formatting differences on changed lines (rc $rc)"
fi

export STUB_MESON_DIFF_LINE=1
rc=0
out=$(run_q "$controlled_path" lint 2>&1) || rc=$?
if [ "$rc" -eq 0 ]; then
	ok "meson format ignores formatting differences on unchanged lines"
else
	not_ok "meson format ignores formatting differences on unchanged lines (rc $rc: $out)"
fi
export STUB_MESON_DIFF_LINE=2
rc=0
out=$(run_q "$controlled_path" lint 2>&1) || rc=$?
unset STUB_MESON_DIFF_LINE
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" |
	grep -F 'meson format found formatting differences in changed lines of tests/meson.build (lines 2)' >/dev/null &&
	printf '%s\n' "$out" | grep -F '+y = 2 # changed' >/dev/null; then
	ok "meson format rejects formatting differences on changed lines with ranges and diff"
else
	not_ok "meson format rejects formatting differences on changed lines with ranges and diff (rc $rc)"
fi

export STUB_ACTIONLINT_RC=1
rc=0
out=$(run_q "$controlled_path" lint 2>&1) || rc=$?
unset STUB_ACTIONLINT_RC
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -F 'actionlint reported workflow diagnostics' >/dev/null; then
	ok "actionlint fails on reported workflow diagnostics"
else
	not_ok "actionlint fails on reported workflow diagnostics (rc $rc)"
fi

export STUB_JUST_FMT_RC=1
rc=0
out=$(run_q "$controlled_path" lint 2>&1) || rc=$?
unset STUB_JUST_FMT_RC
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -F 'just --fmt --check reported Justfile formatting differences' >/dev/null; then
	ok "just --fmt --check fails on formatting differences"
else
	not_ok "just --fmt --check fails on formatting differences (rc $rc)"
fi

export STUB_CPPCHECK_FAIL=1
rc=0
out=$(run_q "$controlled_path" lint 2>&1) || rc=$?
unset STUB_CPPCHECK_FAIL
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -F 'Cppcheck is the mandatory baseline gate' >/dev/null; then
	ok "lint fails when the mandatory Cppcheck baseline fails"
else
	not_ok "lint fails when the mandatory Cppcheck baseline fails (rc $rc)"
fi

# No changed C sources: skip whole-tree Cppcheck, keep changed-code checks.
git -C "$repo" checkout -- xmms/base.c
mkdir -p "$repo/docs"
printf 'scope note\n' >"$repo/docs/scope.md"
: >"$STUB_LOG"
rc=0
out=$(run_q "$controlled_path" lint 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -F 'cppcheck skipped: no changed C sources' >/dev/null &&
	! grep -F 'cppcheck --quiet' "$STUB_LOG" >/dev/null; then
	ok "lint skips whole-tree Cppcheck when no C source changed"
else
	not_ok "lint skips whole-tree Cppcheck when no C source changed (rc $rc: $out)"
fi

# --all still exercises whole-tree Cppcheck on tracked C sources once under
# the pinned 2.13.0 profile, using the captured diagnostics for both new
# diagnostics and stale suppression validation.
: >"$STUB_LOG"
rc=0
out=$(run_q "$controlled_path" lint --all 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	grep -F 'cppcheck --quiet' "$STUB_LOG" >/dev/null &&
	[ "$(grep -c '^cppcheck ' "$STUB_LOG")" -eq 1 ] &&
	printf '%s\n' "$out" | grep -F 'cppcheck baseline passed' >/dev/null; then
	ok "lint --all keeps the whole-tree Cppcheck baseline in one pinned scan"
else
	not_ok "lint --all keeps the whole-tree Cppcheck baseline in one pinned scan (rc $rc: $out)"
fi

: >"$STUB_LOG"
rc=0
out=$(STUB_CPPCHECK_DIAG='xmms/base.c:4:5: warning: Stub new diagnostic [uninitvar]' \
	run_q "$controlled_path" lint --all 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" |
	grep -F "new Cppcheck diagnostic 'uninitvar:xmms/base.c:4'" >/dev/null &&
	[ "$(grep -c '^cppcheck ' "$STUB_LOG")" -eq 1 ]; then
	ok "pinned lint rejects an unsuppressed diagnostic from its single scan"
else
	not_ok "pinned lint rejects an unsuppressed diagnostic from its single scan (rc $rc: $out)"
fi

# Shared local scope selector reports docs, agent tooling, and player checks.
git -C "$repo" mv xmms/base.c docs/base.md
: >"$STUB_LOG"
if run_q "$controlled_path" lint >/dev/null 2>&1 &&
	grep -F 'cppcheck --quiet' "$STUB_LOG" >/dev/null; then
	ok "lint runs Cppcheck when a rename removes a C source"
else
	not_ok "lint runs Cppcheck when a rename removes a C source"
fi

scope_repo=$dir/scope-repo
mkdir -p "$scope_repo/tools" "$scope_repo/docs" "$scope_repo/.opencode" \
	"$scope_repo/src" "$scope_repo/tests" "$scope_repo/xmms" \
	"$scope_repo/Input/ffmpeg" "$scope_repo/Effect/echo_plugin" \
	"$scope_repo/packaging/debian" "$scope_repo/.github/workflows"
cp "$tools/classify-changes.sh" "$scope_repo/tools/classify-changes.sh"
cp "$tools/check-scope.sh" "$scope_repo/tools/check-scope.sh"
cp "$tools/find-test-targets.py" "$scope_repo/tools/find-test-targets.py"
cp "$tools/meson-test-selection.sh" "$scope_repo/tools/meson-test-selection.sh"
cp "$srcdir/tests/expected-inventory.json" "$scope_repo/tests/expected-inventory.json"
printf 'base\n' >"$scope_repo/README.md"
printf 'int main(void) { return 0; }\n' >"$scope_repo/src/main.c"
printf 'base\n' >"$scope_repo/xmms/mainwin.c"
printf 'base\n' >"$scope_repo/Input/ffmpeg/probe.c"
printf 'base\n' >"$scope_repo/Effect/echo_plugin/echo.c"
printf 'base\n' >"$scope_repo/packaging/debian/rules"
printf 'base\n' >"$scope_repo/.github/workflows/release-gates.yml"
printf 'base\n' >"$scope_repo/meson.build"
printf 'base\n' >"$scope_repo/tests/test-ctrlserver-order.c"
printf 'base\n' >"$scope_repo/tests/test-playlist-notify-late.c"
printf 'base\n' >"$scope_repo/tests/test-ffaudio-playlist-identity.c"
cat >"$scope_repo/tests/meson.build" <<'EOF'
exe = executable(
  'test-ctrlserver',
  files('test-ctrlserver.c', 'test-ctrlserver-order.c'),
  install: false,
)
test(
  'test-ctrlserver', test_runner,
  args: ['--', tests_build_dir / 'test-ctrlserver'],
)
exe = executable(
  'test-playlist-model',
  files('test-playlist-model.c', 'test-playlist-notify-late.c'),
  install: false,
)
test(
  'test-playlist-model', test_runner,
  args: ['--', tests_build_dir / 'test-playlist-model'],
)
exe = executable(
  'test-ffaudio-playlist',
  files('test-ffaudio-playlist.c', 'test-ffaudio-playlist-identity.c'),
  install: false,
)
test(
  'test-ffaudio-playlist', test_runner,
  args: ['--', tests_build_dir / 'test-ffaudio-playlist'],
)
EOF
git init -q -b main "$scope_repo"
git -C "$scope_repo" add .
git -C "$scope_repo" -c user.name=Test -c user.email=test@example.com \
	commit -q -m base
git -C "$scope_repo" update-ref refs/remotes/origin/main HEAD

printf 'note\n' >"$scope_repo/docs/note.md"
rc=0
out=$(cd "$scope_repo" && git add -N docs/note.md && \
	sh tools/check-scope.sh origin/main 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -F 'Scope: docs' >/dev/null &&
	! printf '%s\n' "$out" | grep -F 'just lint' >/dev/null; then
	ok "check-scope reports docs scope without player lint"
else
	not_ok "check-scope reports docs scope without player lint (rc $rc: $out)"
fi
rm "$scope_repo/docs/note.md"

printf 'export {}\n' >"$scope_repo/.opencode/plugin.js"
rc=0
out=$(cd "$scope_repo" && sh tools/check-scope.sh origin/main 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -F 'Scope: agent-tooling' >/dev/null &&
	printf '%s\n' "$out" | grep -F 'python3 tools/opencode/replay.py' >/dev/null &&
	printf '%s\n' "$out" | grep -F 'python3 -m unittest tools/opencode/test_session_report.py' >/dev/null &&
	! printf '%s\n' "$out" | grep -F 'just lint' >/dev/null; then
	ok "check-scope reports OpenCode tooling checks without player lint"
else
	not_ok "check-scope reports OpenCode tooling checks without player lint (rc $rc: $out)"
fi
rm "$scope_repo/.opencode/plugin.js"

printf '#!/bin/sh\n' >"$scope_repo/tools/dev-just.sh"
rc=0
out=$(cd "$scope_repo" && sh tools/check-scope.sh origin/main 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -F 'Scope: agent-tooling' >/dev/null &&
	printf '%s\n' "$out" | grep -F '  sh tests/test-dev-just.sh .' >/dev/null &&
	! printf '%s\n' "$out" | grep -F 'python3 tools/opencode/replay.py' >/dev/null &&
	! printf '%s\n' "$out" | grep -F 'just lint' >/dev/null; then
	ok "check-scope maps local tooling paths to focused contract tests"
else
	not_ok "check-scope maps local tooling paths to focused contract tests (rc $rc: $out)"
fi
rm "$scope_repo/tools/dev-just.sh"

printf '#!/bin/sh\n' >"$scope_repo/tools/ci-wait.sh"
rc=0
out=$(cd "$scope_repo" && sh tools/check-scope.sh origin/main 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -F 'Scope: agent-tooling' >/dev/null &&
	printf '%s\n' "$out" | grep -F '  sh tests/test-ci-wait.sh .' >/dev/null &&
	! printf '%s\n' "$out" | grep -F 'sh tests/test-dev-just.sh .' >/dev/null; then
	ok "check-scope selects only the matching tooling contract test"
else
	not_ok "check-scope selects only the matching tooling contract test (rc $rc: $out)"
fi
rm "$scope_repo/tools/ci-wait.sh"

printf '#!/bin/sh\n' >"$scope_repo/tools/dev-extra.sh"
rc=0
out=$(cd "$scope_repo" && sh tools/check-scope.sh origin/main 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -F 'Scope: agent-tooling' >/dev/null &&
	printf '%s\n' "$out" | grep -F 'Run the standalone tests for the changed tooling' >/dev/null; then
	ok "check-scope keeps a tooling fallback when no contract test matches"
else
	not_ok "check-scope keeps a tooling fallback when no contract test matches (rc $rc: $out)"
fi
rm "$scope_repo/tools/dev-extra.sh"

printf 'int main(void) { return 1; }\n' >"$scope_repo/src/main.c"
rc=0
out=$(cd "$scope_repo" && sh tools/check-scope.sh origin/main 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -F 'Scope: player' >/dev/null &&
	printf '%s\n' "$out" | grep -F 'just lint' >/dev/null &&
	printf '%s\n' "$out" | grep -F 'just pinned lint' >/dev/null &&
	printf '%s\n' "$out" | grep -F 'just test <name> (or just smoke when no focused test fits)' >/dev/null; then
	ok "check-scope reports player checks and fallback guidance for unmatched sources"
else
	not_ok "check-scope reports player checks and fallback guidance for unmatched sources (rc $rc: $out)"
fi
git -C "$scope_repo" checkout -- src/main.c

printf 'changed\n' >>"$scope_repo/tests/test-ctrlserver-order.c"
printf 'changed\n' >>"$scope_repo/tests/test-playlist-notify-late.c"
printf 'changed\n' >>"$scope_repo/tests/test-ffaudio-playlist-identity.c"
rc=0
out=$(cd "$scope_repo" && sh tools/check-scope.sh origin/main 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -F 'Scope: player' >/dev/null &&
	printf '%s\n' "$out" | grep -Fx '  just test test-ctrlserver test-ffaudio-playlist test-playlist-model' >/dev/null &&
	! printf '%s\n' "$out" | grep -F 'just test <name>' >/dev/null; then
	ok "check-scope maps test sources to concrete registered targets"
else
	not_ok "check-scope maps test sources to concrete registered targets (rc $rc: $out)"
fi
rc=0
targets=$(cd "$scope_repo" && python3 tools/find-test-targets.py \
	tests/test-ctrlserver-order.c tests/test-ffaudio-playlist-identity.c \
	tests/unknown.c 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	[ "$targets" = "test-ctrlserver test-ffaudio-playlist" ]; then
	ok "find-test-targets maps changed sources and ignores unmatched paths"
else
	not_ok "find-test-targets maps changed sources and ignores unmatched paths (rc $rc: $targets)"
fi
rc=0
separated=$(cd "$scope_repo" && python3 tools/find-test-targets.py --separate \
	tests/test-ctrlserver-order.c tests/unknown.c 2>&1) || rc=$?
if [ "$rc" -eq 0 ] && [ "$separated" = "direct: test-ctrlserver" ]; then
	ok "find-test-targets --separate prints unique matches as direct targets"
else
	not_ok "find-test-targets --separate prints unique matches as direct targets (rc $rc: $separated)"
fi
git -C "$scope_repo" checkout -- tests/test-ctrlserver-order.c \
	tests/test-playlist-notify-late.c tests/test-ffaudio-playlist-identity.c
rc=0
out=$(cd "$scope_repo" && sh tools/check-scope.sh origin/main 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -F 'no changed files' >/dev/null; then
	ok "check-scope reports no changed files cleanly"
else
	not_ok "check-scope reports no changed files cleanly (rc $rc: $out)"
fi

printf 'changed\n' >>"$scope_repo/tests/test-ctrlserver-order.c"
cp "$scope_repo/tests/meson.build" "$dir/scope-meson-backup"
printf "executable('test-broken', files('test-broken.c'\n" \
	>"$scope_repo/tests/meson.build"
rc=0
(cd "$scope_repo" && sh tools/check-scope.sh origin/main) \
	>"$dir/scope-warn.out" 2>"$dir/scope-warn.err" || rc=$?
if [ "$rc" -eq 0 ] &&
	grep -F 'just test <name>' "$dir/scope-warn.out" >/dev/null &&
	grep -F 'check-scope: warning:' "$dir/scope-warn.err" >/dev/null &&
	grep -F 'cannot parse' "$dir/scope-warn.err" >/dev/null; then
	ok "check-scope warns on target-mapping parse errors and keeps fallback guidance"
else
	not_ok "check-scope warns on target-mapping parse errors and keeps fallback guidance (rc $rc)"
fi
cp "$dir/scope-meson-backup" "$scope_repo/tests/meson.build"
git -C "$scope_repo" checkout -- tests/test-ctrlserver-order.c

git -C "$scope_repo" checkout -qb upstream
printf 'int upstream;\n' >>"$scope_repo/src/main.c"
git -C "$scope_repo" -c user.name=Test -c user.email=test@example.com \
	commit -qam upstream
git -C "$scope_repo" checkout -q main
printf 'docs\n' >>"$scope_repo/README.md"
git -C "$scope_repo" -c user.name=Test -c user.email=test@example.com \
	commit -qam docs
if (cd "$scope_repo" && sh tools/check-scope.sh upstream) | grep -qx 'Scope: docs'; then
	ok "ignores C changes unique to the upstream branch"
else
	not_ok "ignores C changes unique to the upstream branch"
fi
git -C "$scope_repo" mv src/main.c docs/main.md
if (cd "$scope_repo" && sh tools/check-scope.sh upstream) | grep -qx 'Scope: player'; then
	ok "classifies a staged move from C to docs as a player change"
else
	not_ok "classifies a staged move from C to docs as a player change"
fi

scope_reset()
{
	git -C "$scope_repo" reset -q --hard origin/main
	git -C "$scope_repo" clean -qfd
}

scope_reset
printf 'changed\n' >>"$scope_repo/xmms/mainwin.c"
rc=0
out=$(cd "$scope_repo" && sh tools/check-scope.sh origin/main 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -F 'Affected areas: window' >/dev/null &&
	printf '%s\n' "$out" | grep -F '  window: xmms/mainwin.c' >/dev/null &&
	printf '%s\n' "$out" | grep -F 'Matching local and CI test selection (XMMS_CHANGE_AREAS=window)' >/dev/null &&
	printf '%s\n' "$out" | grep -F 'test-window-positions' >/dev/null &&
	printf '%s\n' "$out" | grep -F 'deferred area tests' >/dev/null &&
	printf '%s\n' "$out" | grep -F 'just pinned lint' >/dev/null; then
	ok "check-scope reports affected areas, reasons, matching selection and deferrals"
else
	not_ok "check-scope reports affected areas, reasons, matching selection and deferrals (rc $rc: $out)"
fi
scope_reset

printf 'changed\n' >>"$scope_repo/xmms/mainwin.c"
printf 'changed\n' >>"$scope_repo/Input/ffmpeg/probe.c"
rc=0
out=$(cd "$scope_repo" && sh tools/check-scope.sh origin/main 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -F 'Affected areas: window audio' >/dev/null &&
	printf '%s\n' "$out" | grep -F '  window: xmms/mainwin.c' >/dev/null &&
	printf '%s\n' "$out" | grep -F '  audio: Input/ffmpeg/probe.c' >/dev/null &&
	printf '%s\n' "$out" | grep -F 'test-window-positions' >/dev/null &&
	printf '%s\n' "$out" | grep -F 'test-output-core' >/dev/null; then
	ok "check-scope unions mixture areas in local and CI selection"
else
	not_ok "check-scope unions mixture areas in local and CI selection (rc $rc: $out)"
fi
scope_reset

git -C "$scope_repo" mv Input/ffmpeg/probe.c Effect/echo_plugin/renamed.c
rc=0
out=$(cd "$scope_repo" && sh tools/check-scope.sh origin/main 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -F 'Affected areas: audio plugins' >/dev/null &&
	printf '%s\n' "$out" | grep -F '  audio: Input/ffmpeg/probe.c' >/dev/null &&
	printf '%s\n' "$out" | grep -F '  plugins: Effect/echo_plugin/renamed.c' >/dev/null; then
	ok "check-scope classifies both sides of a rename conservatively"
else
	not_ok "check-scope classifies both sides of a rename conservatively (rc $rc: $out)"
fi
scope_reset

git -C "$scope_repo" rm -q xmms/mainwin.c
rc=0
out=$(cd "$scope_repo" && sh tools/check-scope.sh origin/main 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -F 'Affected areas: window' >/dev/null &&
	printf '%s\n' "$out" | grep -F '  window: xmms/mainwin.c' >/dev/null; then
	ok "check-scope classifies a deletion by its removed path"
else
	not_ok "check-scope classifies a deletion by its removed path (rc $rc: $out)"
fi
scope_reset

printf 'new\n' >"$scope_repo/packaging/debian/untracked-rule"
rc=0
out=$(cd "$scope_repo" && sh tools/check-scope.sh origin/main 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -F 'Affected areas: packaging' >/dev/null &&
	printf '%s\n' "$out" | grep -F '  packaging: packaging/debian/untracked-rule' >/dev/null &&
	printf '%s\n' "$out" | grep -F 'test-package-recipes' >/dev/null; then
	ok "check-scope classifies untracked local files"
else
	not_ok "check-scope classifies untracked local files (rc $rc: $out)"
fi
scope_reset

mkdir -p "$scope_repo/unknown"
printf 'new\n' >"$scope_repo/unknown/file.bin"
rc=0
out=$(cd "$scope_repo" && sh tools/check-scope.sh origin/main 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -F 'Affected areas: window audio plugins packaging ci build' >/dev/null &&
	printf '%s\n' "$out" | grep -F 'Fallback: unknown/file.bin (conservative: all areas)' >/dev/null &&
	printf '%s\n' "$out" | grep -F 'test-window-positions' >/dev/null &&
	printf '%s\n' "$out" | grep -F 'test-output-core' >/dev/null; then
	ok "check-scope uses all areas as a conservative fallback for unknown paths"
else
	not_ok "check-scope uses all areas as a conservative fallback for unknown paths (rc $rc: $out)"
fi
scope_reset

rc=0
out=$(cd "$scope_repo" && sh tools/check-scope.sh no-such-base 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -F 'check-scope: warning: base ref' >/dev/null &&
	printf '%s\n' "$out" | grep -F 'Scope: player' >/dev/null &&
	printf '%s\n' "$out" | grep -F 'Affected areas: window audio plugins packaging ci build' >/dev/null &&
	printf '%s\n' "$out" | grep -F 'just pinned lint' >/dev/null; then
	ok "check-scope uses a conservative player fallback when the base is unavailable"
else
	not_ok "check-scope uses a conservative player fallback when the base is unavailable (rc $rc: $out)"
fi

parser_fixture=$dir/parser-fixture
mkdir -p "$parser_fixture/tests/shared"
for fixture_file in test-alpha.c test-alpha-extra.c test-loop-one.c \
	test-loop-two.c shared/foreach-helper.c test-branch-enabled.c \
	test-branch-disabled.c test-multi-branch.c; do
	printf '/* fixture */\n' >"$parser_fixture/tests/$fixture_file"
done
cat >"$parser_fixture/tests/meson.build" <<'EOF'
test_runner = find_program('meson/run-test.sh')
prefix = 'test-'
alpha_suffix = '-extra'
alpha_name = prefix + 'alpha'
loop_tests = [
  'test-loop-one',
  'test-loop-two',
]
alpha_files = files(
  alpha_name + '.c',
  alpha_name + alpha_suffix + '.c',
)

executable(
  alpha_name,
  alpha_files,
  install: false,
)
test(
  alpha_name, test_runner,
  args: ['--', tests_build_dir / alpha_name],
)

foreach name : loop_tests
  exe = executable(
    name,
    files(name + '.c', 'shared/foreach-helper.c'),
    install: false,
  )
  test(
    name, test_runner,
    args: ['--', tests_build_dir / name],
  )
endforeach

if get_option('coverviewerxp').disabled()
  exe = executable(
    'test-branch',
    files('test-branch-enabled.c'),
    install: false,
  )
  test(
    'test-branch', test_runner,
    args: ['--', tests_build_dir / 'test-branch'],
  )
else
  exe = executable(
    'test-branch',
    files('test-branch-disabled.c'),
    install: false,
  )
  test(
    'test-branch', test_runner,
    args: ['--skip', 'test-branch: SKIP'],
  )
endif

executable(
  'test-multi',
  files('test-multi-branch.c'),
  install: false,
)
if get_option('ffaudio').enabled()
  test(
    'test-multi', test_runner,
    args: ['--', tests_build_dir / 'test-multi'],
  )
else
  test(
    'test-multi', test_runner,
    args: ['--skip', 'test-multi: SKIP'],
  )
endif
EOF

check_parser_case()
{
	_parser_path=$1
	_parser_expected=$2
	_parser_desc=$3
	rc=0
	out=$(python3 "$tools/find-test-targets.py" \
		--root "$parser_fixture" "$_parser_path" 2>&1) || rc=$?
	if [ "$rc" -eq 0 ] && [ "$out" = "$_parser_expected" ]; then
		ok "$_parser_desc"
	else
		not_ok "$_parser_desc (rc $rc: $out)"
	fi
}

check_parser_case tests/test-alpha.c test-alpha \
	"find-test-targets resolves assigned and concatenated executable names"
check_parser_case tests/test-alpha-extra.c test-alpha \
	"find-test-targets resolves concatenated sources from variable assignment"
check_parser_case tests/test-loop-one.c test-loop-one \
	"find-test-targets expands foreach-generated tests"
check_parser_case tests/shared/foreach-helper.c \
	"test-loop-one test-loop-two" \
	"find-test-targets maps shared foreach fixtures to every generated test"
check_parser_case tests/test-branch-enabled.c test-branch \
	"find-test-targets maps enabled conditional branch sources"
check_parser_case tests/test-branch-disabled.c test-branch \
	"find-test-targets maps disabled conditional branch sources"
check_parser_case tests/test-multi-branch.c test-multi \
	"find-test-targets handles multiple conditional test branches per target"

rc=0
out=$(python3 "$tools/find-test-targets.py" --root "$parser_fixture" \
	--separate tests/test-alpha.c 2>&1) || rc=$?
if [ "$rc" -eq 0 ] && [ "$out" = "direct: test-alpha" ]; then
	ok "find-test-targets --separate keeps direct targets on the direct line"
else
	not_ok "find-test-targets --separate keeps direct targets on the direct line (rc $rc: $out)"
fi
rc=0
out=$(python3 "$tools/find-test-targets.py" --root "$parser_fixture" \
	--separate tests/shared/foreach-helper.c 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	[ "$out" = "shared: test-loop-one test-loop-two" ]; then
	ok "find-test-targets --separate lists shared helper targets separately"
else
	not_ok "find-test-targets --separate lists shared helper targets separately (rc $rc: $out)"
fi

many_repo=$dir/many-scope-repo
mkdir -p "$many_repo/tools" "$many_repo/tests/shared"
cp "$tools/classify-changes.sh" "$many_repo/tools/classify-changes.sh"
cp "$tools/check-scope.sh" "$many_repo/tools/check-scope.sh"
cp "$tools/find-test-targets.py" "$many_repo/tools/find-test-targets.py"
printf '/* shared helper */\n' >"$many_repo/tests/shared/helper.c"
{
	printf "test_runner = find_program('meson/run-test.sh')\n"
	printf 'many_tests = [\n'
	_many=1
	while [ "$_many" -le 12 ]; do
		printf "  'test-many-%s',\n" "$_many"
		printf '/* fixture */\n' >"$many_repo/tests/test-many-$_many.c"
		_many=$((_many + 1))
	done
	printf ']\n'
	printf 'foreach name : many_tests\n'
	printf '  exe = executable(\n'
	printf '    name,\n'
	printf "    files(name + '.c', 'shared/helper.c'),\n"
	printf '    install: false,\n'
	printf '  )\n'
	printf '  test(\n'
	printf '    name, test_runner,\n'
	printf "    args: ['--', tests_build_dir / name],\n"
	printf '  )\n'
	printf 'endforeach\n'
} >"$many_repo/tests/meson.build"
git init -q -b main "$many_repo"
git -C "$many_repo" add .
git -C "$many_repo" -c user.name=Test -c user.email=test@example.com \
	commit -q -m base
git -C "$many_repo" update-ref refs/remotes/origin/main HEAD
rc=0
out=$(python3 "$tools/find-test-targets.py" --root "$many_repo" \
	--separate tests/shared/helper.c 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -F 'shared: test-many-1 ' >/dev/null &&
	printf '%s\n' "$out" | grep -F 'test-many-12' >/dev/null &&
	! printf '%s\n' "$out" | grep -F 'direct:' >/dev/null &&
	[ "$(printf '%s\n' "$out" | awk '{count += NF} END {print count + 0}')" -eq 13 ]; then
	ok "find-test-targets --separate groups many shared-file targets on one shared line"
else
	not_ok "find-test-targets --separate groups many shared-file targets on one shared line (rc $rc: $out)"
fi

printf 'changed\n' >>"$many_repo/tests/shared/helper.c"
rc=0
out=$(cd "$many_repo" && sh tools/check-scope.sh origin/main 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -F 'Scope: player' >/dev/null &&
	printf '%s\n' "$out" | grep -F 'Shared-file targets: 12 tests' >/dev/null &&
	printf '%s\n' "$out" | grep -F 'just smoke' >/dev/null &&
	! printf '%s\n' "$out" | grep -F 'just test test-many' >/dev/null &&
	! printf '%s\n' "$out" | grep -F 'just test <name> (or just smoke' >/dev/null; then
	ok "check-scope keeps many shared-file targets off the direct just test line"
else
	not_ok "check-scope keeps many shared-file targets off the direct just test line (rc $rc: $out)"
fi
printf 'changed\n' >>"$many_repo/tests/test-many-1.c"
rc=0
out=$(cd "$many_repo" && sh tools/check-scope.sh origin/main 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -Fx '  just test test-many-1' >/dev/null &&
	printf '%s\n' "$out" | grep -F 'Shared-file targets: 11 tests' >/dev/null; then
	ok "check-scope separates direct targets from shared-file targets"
else
	not_ok "check-scope separates direct targets from shared-file targets (rc $rc: $out)"
fi

bad_meson=$dir/bad-tests-meson.build
printf "executable('test-broken', files('test-broken.c'\n" >"$bad_meson"
rc=0
out=$(python3 "$tools/find-test-targets.py" --tests-meson "$bad_meson" \
	tests/test-broken.c 2>&1) || rc=$?
if [ "$rc" -eq 2 ] &&
	printf '%s\n' "$out" | grep -F 'cannot parse' >/dev/null; then
	ok "find-test-targets exits 2 on malformed Meson input"
else
	not_ok "find-test-targets exits 2 on malformed Meson input (rc $rc: $out)"
fi

if test "$failures" -ne 0; then
	echo "$failures quality tool checks failed" >&2
	exit 1
fi
