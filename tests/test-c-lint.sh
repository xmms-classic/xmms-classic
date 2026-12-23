#!/bin/sh
set -eu

srcdir=${1:-.}
# Normalize to absolute so the expected run-c-lint.sh arguments match
# regardless of how the caller spells the source directory (in-tree
# builds pass a relative top_srcdir, VPATH/distcheck builds an
# absolute one).
srcdir=$(CDPATH= cd -- "$srcdir" && pwd)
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

output_file=$(mktemp)
tmpdir=$(mktemp -d)
trap 'rm -f "$output_file"; rm -rf "$tmpdir"' EXIT HUP INT TERM

if PATH=/nonexistent "$srcdir/tools/run-c-lint.sh" >"$output_file" 2>&1; then
	not_ok "fails when Cppcheck is unavailable"
elif grep -F 'Cppcheck is required' "$output_file" >/dev/null; then
	ok "explains the missing Cppcheck prerequisite"
else
	not_ok "explains the missing Cppcheck prerequisite"
fi

mkdir -p "$tmpdir/bin"
cat >"$tmpdir/bin/cppcheck" <<'EOF'
#!/bin/sh
printf '%s\n' "$@" >"$CPPCHECK_ARGS_FILE"
EOF
chmod +x "$tmpdir/bin/cppcheck"

args_file="$tmpdir/cppcheck-args"
if CPPCHECK_ARGS_FILE="$args_file" PATH="$tmpdir/bin:$PATH" \
	"$srcdir/tools/run-c-lint.sh"; then
	ok "runs Cppcheck for the maintained source tree"
else
	not_ok "runs Cppcheck for the maintained source tree"
fi

for argument in \
	'--enable=warning,performance,portability' \
	'--error-exitcode=1' \
	'--library=gnu' \
	'--library=gtk' \
	'--library=posix' \
	'-DN_(String)=String' \
	'-D_(String)=String' \
	"--suppressions-list=$srcdir/tools/cppcheck-suppressions.txt" \
	"$srcdir/xmms" \
	"$srcdir/prefs" \
	"$srcdir/tests"
do
	if grep -Fx -- "$argument" "$args_file" >/dev/null; then
		ok "passes $argument"
	else
		not_ok "passes $argument"
	fi
done

if grep -Fx -- "$srcdir/intl" "$args_file" >/dev/null; then
	not_ok "excludes generated intl sources"
else
	ok "excludes generated intl sources"
fi

if grep -Fx -- "-i$srcdir/vis/plugins/christmas_santa_dj/third_party" "$args_file" \
	>/dev/null; then
	ok "excludes vendored third_party headers"
else
	not_ok "excludes vendored third_party headers"
fi

if grep -Fx -- "-i$srcdir/Input/ffaudio/third_party" "$args_file" \
	>/dev/null; then
	ok "excludes vendored Input third_party headers"
else
	not_ok "excludes vendored Input third_party headers"
fi

# just lint scans the checkout; source archive verification scans the unpacked sources too.
if [ -z "${2:-}" ] || [ "$srcdir" != "$(CDPATH= cd -- "$2" && pwd)" ]; then
	if "$srcdir/tools/run-c-lint.sh" >"$output_file" 2>&1; then
		ok "accepts the reviewed legacy baseline"
	else
		cat "$output_file" >&2
		not_ok "accepts the reviewed legacy baseline"
	fi
fi

fixture_root="$tmpdir/fixture-project"
mkdir -p "$fixture_root/tools"
for directory in Effect General Input Output Visualization libxmms prefs tests wmxmms xmms
do
	mkdir -p "$fixture_root/$directory"
done
cp "$srcdir/tools/run-c-lint.sh" "$fixture_root/tools/run-c-lint.sh"
: >"$fixture_root/tools/cppcheck-suppressions.txt"
echo 'int main(void) { return 0; }' >"$fixture_root/xmms/clean.c"
if "$fixture_root/tools/run-c-lint.sh" >"$output_file" 2>&1; then
	ok "accepts clean code"
else
	cat "$output_file" >&2
	not_ok "accepts clean code"
fi
rm "$fixture_root/xmms/clean.c"
cat >"$fixture_root/xmms/new-diagnostic.c" <<'EOF'
int main(void)
{
	int value;
	return value;
}
EOF

if "$fixture_root/tools/run-c-lint.sh" >"$output_file" 2>&1; then
	not_ok "rejects a representative new diagnostic"
elif grep -F '[uninitvar]' "$output_file" >/dev/null; then
	ok "rejects a representative new diagnostic"
else
	cat "$output_file" >&2
	not_ok "reports the representative new diagnostic"
fi

if test "$failures" -ne 0; then
	echo "$failures C lint checks failed" >&2
	exit 1
fi
