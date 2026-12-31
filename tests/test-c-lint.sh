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
if [ -z "${XMMS_C_LINT_BASELINE_DONE:-}" ] &&
	{ [ -z "${2:-}" ] || [ "$srcdir" != "$(CDPATH= cd -- "$2" && pwd)" ]; }; then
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
cp "$srcdir/tools/check-cppcheck-suppressions.py" \
	"$fixture_root/tools/check-cppcheck-suppressions.py"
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
elif grep -F -e '[uninitvar]' \
	-e "new Cppcheck diagnostic 'uninitvar:xmms/new-diagnostic.c:" \
	"$output_file" >/dev/null; then
	ok "rejects a representative new diagnostic"
else
	cat "$output_file" >&2
	not_ok "reports the representative new diagnostic"
fi

cat >"$fixture_root/tools/cppcheck-suppressions.txt" <<'EOF'
uninitvar:xmms/missing.c:1 # stale path
EOF
if "$fixture_root/tools/run-c-lint.sh" >"$output_file" 2>&1; then
	not_ok "rejects a suppression for a missing file"
elif grep -F 'file does not exist' "$output_file" >/dev/null; then
	ok "rejects a suppression for a missing file"
else
	cat "$output_file" >&2
	not_ok "reports a suppression for a missing file"
fi
cat >"$fixture_root/tools/cppcheck-suppressions.txt" <<'EOF'
uninitvar:xmms/new-diagnostic.c:99 # stale line
EOF
if "$fixture_root/tools/run-c-lint.sh" >"$output_file" 2>&1; then
	not_ok "rejects a suppression past the end of a file"
elif grep -F 'file has 5 lines' "$output_file" >/dev/null; then
	ok "rejects a suppression past the end of a file"
else
	cat "$output_file" >&2
	not_ok "reports a suppression past the end of a file"
fi

cat >"$fixture_root/xmms/script.sh" <<'EOF'
#!/bin/sh
exit 0
EOF
cat >"$fixture_root/tools/cppcheck-suppressions.txt" <<'EOF'
uninitvar:xmms/script.sh:1 # not C
EOF
if "$fixture_root/tools/run-c-lint.sh" >"$output_file" 2>&1; then
	not_ok "rejects a suppression for a non-C file"
elif grep -F 'not a C source or header' "$output_file" >/dev/null; then
	ok "rejects a suppression for a non-C file"
else
	cat "$output_file" >&2
	not_ok "reports a suppression for a non-C file"
fi
mkdir -p "$fixture_root/Input/ffaudio/third_party"
echo '/* vendored */' >"$fixture_root/Input/ffaudio/third_party/vendor.h"
cat >"$fixture_root/tools/cppcheck-suppressions.txt" <<'EOF'
uninitvar:Input/ffaudio/third_party/vendor.h:1 # vendored
EOF
if "$fixture_root/tools/run-c-lint.sh" >"$output_file" 2>&1; then
	not_ok "rejects a suppression for a vendored third_party path"
elif grep -F 'vendored third_party path' "$output_file" >/dev/null; then
	ok "rejects a suppression for a vendored third_party path"
else
	cat "$output_file" >&2
	not_ok "reports a suppression for a vendored third_party path"
fi
cat >"$fixture_root/tools/cppcheck-suppressions.txt" <<'EOF'
uninitvar:xmms/new-diagnostic.c:1 # active diagnostic
EOF
cat >"$tmpdir/diagnostics" <<'EOF'
xmms/new-diagnostic.c:1:9: warning: Variable 'value' is not assigned a value. [uninitvar]
EOF
if python3 "$srcdir/tools/check-cppcheck-suppressions.py" \
	--root "$fixture_root" \
	--suppressions "$fixture_root/tools/cppcheck-suppressions.txt" \
	--diagnostics "$tmpdir/diagnostics" >"$output_file" 2>&1; then
	ok "accepts a suppression matching an active diagnostic"
else
	cat "$output_file" >&2
	not_ok "accepts a suppression matching an active diagnostic"
fi
cat >"$tmpdir/diagnostics" <<'EOF'
xmms/new-diagnostic.c:2:9: warning: Variable 'value' is not assigned a value. [uninitvar]
EOF
if python3 "$srcdir/tools/check-cppcheck-suppressions.py" \
	--root "$fixture_root" \
	--suppressions "$fixture_root/tools/cppcheck-suppressions.txt" \
	--diagnostics "$tmpdir/diagnostics" >"$output_file" 2>&1; then
	not_ok "rejects a stale suppression with no active diagnostic"
elif grep -F 'no active Cppcheck diagnostic' "$output_file" >/dev/null; then
	ok "rejects a stale suppression with no active diagnostic"
else
	cat "$output_file" >&2
	not_ok "reports a stale suppression with no active diagnostic"
fi
mkdir -p "$tmpdir/pinned-bin"
cat >"$tmpdir/pinned-bin/cppcheck" <<'EOF'
#!/bin/sh
if [ "${1:-}" = --version ]; then
	echo "Cppcheck 2.13.0"
	exit 0
fi
_suppressions=
for _arg in "$@"; do
	case $_arg in
		--suppressions-list=*) _suppressions=${_arg#*=} ;;
	esac
done
if [ "$_suppressions" = /dev/null ]; then
	echo "xmms/new-diagnostic.c:2:9: warning: stub diagnostic [uninitvar]"
fi
exit 0
EOF
chmod +x "$tmpdir/pinned-bin/cppcheck"
cat >"$fixture_root/tools/cppcheck-suppressions.txt" <<'EOF'
uninitvar:xmms/new-diagnostic.c:1 # stale line for pinned diagnostic
EOF
if PATH="$tmpdir/pinned-bin:$PATH" \
	"$fixture_root/tools/run-c-lint.sh" >"$output_file" 2>&1; then
	not_ok "pinned Cppcheck profile rejects a stale suppression baseline"
elif grep -F 'no active Cppcheck diagnostic' "$output_file" >/dev/null; then
	ok "pinned Cppcheck profile rejects a stale suppression baseline"
else
	cat "$output_file" >&2
	not_ok "reports a stale suppression baseline in the pinned profile"
fi
: >"$fixture_root/tools/cppcheck-suppressions.txt"

if test "$failures" -ne 0; then
	echo "$failures C lint checks failed" >&2
	exit 1
fi
