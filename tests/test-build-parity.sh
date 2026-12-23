#!/bin/sh
# Contract and fixture tests for phase 9 build parity validation
# (xmms-classic-9bj.10.1): staged manifest comparison with explicit
# exceptions and phase 0 benchmark threshold enforcement.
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
	file=$1
	text=$2
	description=$3
	if test -f "$srcdir/$file" &&
		grep -F -- "$text" "$srcdir/$file" >/dev/null; then
		ok "$description"
	else
		not_ok "$description"
	fi
}

for file in \
	Justfile \
	docs/parity-validation.md \
	docs/measurements/parity-validation.json \
	docs/inventory/manifests/parity-exceptions.json \
	docs/inventory/manifests/install-default.txt \
	docs/inventory/manifests/install-minimal.txt \
	docs/inventory/manifests/install-release.txt \
	tools/check-build-parity.py \
	tools/bench-meson.py \
	tests/test-build-parity.sh; do
	require_file "$file"
done

require_text tools/check-build-parity.py 'DEFAULT_EXCEPTIONS' \
	'loads the explicit manifest exception file'
require_text tools/check-build-parity.py 'is not explicitly approved' \
	'rejects unapproved exceptions'
require_text tools/check-build-parity.py 'unapproved' \
	'fails on unlisted manifest differences'
require_text tools/check-build-parity.py 'TARGETS' \
	'encodes the phase 9 timing targets'
require_text tools/check-build-parity.py 'REGRESSION_RATIO' \
	'detects material clean-build regressions'
require_text tools/check-build-parity.py 'MEMORY_BUDGET_KIB' \
	'enforces a peak-memory budget'
require_text tools/check-build-parity.py 'benchmark_exceptions' \
	'requires explicit benchmark exceptions'
require_text tools/check-build-parity.py 'no_change_build' \
	'compares no-change rebuild timings'
require_text tools/bench-meson.py 'CCACHE_DISABLE' \
	'measures the uncached native scenarios'
require_text tools/bench-meson.py 'XMMS_CCACHE' \
	'measures uncached concurrent worktree builds'
require_text tools/bench-meson.py '["just", "build", "debug"]' \
	'measures concurrent builds through the shared scheduler'
require_text tools/bench-meson.py 'shared_header_rebuild' \
	'measures shared-header rebuilds'
require_text tools/bench-meson.py 'single_plugin_rebuild' \
	'measures single-plugin rebuilds'
require_text tools/bench-meson.py 'focused_test_build' \
	'measures focused test builds'

require_text docs/inventory/manifests/parity-exceptions.json \
	'"approved": true' 'records explicit approval for each exception'
require_text docs/inventory/manifests/parity-exceptions.json \
	'libtool-metadata-removed' 'documents the removed .la metadata'
require_text docs/inventory/manifests/parity-exceptions.json \
	'pkg-config-metadata-added' 'documents the added pkg-config metadata'
require_text docs/inventory/manifests/parity-exceptions.json \
	'shared-header-graph' 'documents the approved shared-header benchmark exception'
require_text docs/parity-validation.md 'just bench-build' \
	'documents the required bench-build verification'
require_text docs/parity-validation.md 'just ci' \
	'documents the required CI verification'
require_text docs/parity-validation.md 'build-baseline.json' \
	'links the stored phase 0 baseline'
require_text docs/parity-validation.md 'install-default.txt' \
	'links the stored phase 0 manifests'
require_text docs/parity-validation.md 'parity-exceptions.json' \
	'documents every approved discrepancy'
require_text docs/measurements/parity-validation.json '"manifests"' \
	'stores manifest comparison evidence'
require_text docs/measurements/parity-validation.json '"benchmarks"' \
	'stores benchmark comparison evidence'
require_text tests/Makefile 'test-build-parity:' \
	'registers the parity contract test with Autotools'
require_text tests/meson.build "'test-build-parity'" \
	'registers the parity contract test with Meson'
require_text tests/expected-inventory.json '"test-build-parity"' \
	'records the parity contract test in the expected inventory'

for dist_file in \
	docs/parity-validation.md \
	docs/measurements/parity-validation.json \
	docs/inventory/manifests/install-default.txt \
	docs/inventory/manifests/install-minimal.txt \
	docs/inventory/manifests/install-release.txt \
	docs/inventory/manifests/parity-exceptions.json \
	tests/test-build-parity.sh \
	tools/check-build-parity.py \
	tools/bench-meson.py; do
	require_text Makefile.am "$dist_file" "Makefile.am distributes $dist_file"
	require_text Makefile.in "$dist_file" "Makefile.in ships $dist_file"
done

if ! command -v python3 >/dev/null 2>&1; then
	ok "manifest comparison accepts approved differences (skipped: python3 not available)"
	ok "manifest comparison rejects unlisted differences (skipped: python3 not available)"
	ok "benchmark comparison accepts met targets (skipped: python3 not available)"
	ok "benchmark comparison rejects missed targets (skipped: python3 not available)"
	ok "benchmark comparison rejects material regressions (skipped: python3 not available)"
	exit "$failures"
fi

dir=$(mktemp -d "${TMPDIR:-/tmp}/xmms build parity üñïçødé.XXXXXX")
trap 'rm -rf "$dir"' EXIT HUP INT TERM

cat > "$dir/expected.txt" <<'EOF'
./usr/local/bin/xmms-classic
./usr/local/include/xmms/plugin.h
./usr/local/lib/libxmms.a
./usr/local/lib/libxmms.so.1
./usr/local/lib/xmms/Input/libwav.la
./usr/local/lib/xmms/Input/libwav.so
EOF

mkdir -p \
	"$dir/stage/usr/local/bin" \
	"$dir/stage/usr/local/include/xmms" \
	"$dir/stage/usr/local/lib/pkgconfig" \
	"$dir/stage/usr/local/lib/xmms/Input" \
	"$dir/stage/usr/local/share/applications"
touch \
	"$dir/stage/usr/local/bin/xmms-classic" \
	"$dir/stage/usr/local/include/xmms/plugin.h" \
	"$dir/stage/usr/local/include/xmms/xentry.h" \
	"$dir/stage/usr/local/lib/libxmms.so.1" \
	"$dir/stage/usr/local/lib/pkgconfig/xmms-classic.pc" \
	"$dir/stage/usr/local/lib/xmms/Input/libwav.so" \
	"$dir/stage/usr/local/share/applications/xmms.desktop"

rc=0
out=$(python3 "$tools/check-build-parity.py" manifest \
	--config default --stage-default "$dir/stage" \
	--manifest "$dir/expected.txt" \
	--exceptions "$srcdir/docs/inventory/manifests/parity-exceptions.json" \
	--json-out "$dir/manifest.json" 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -q 'approved differences 5' &&
	python3 -c 'import json,sys; d=json.load(open(sys.argv[1])); assert len(d["manifests"][0]["unapproved"]) == 0' "$dir/manifest.json"; then
	ok "manifest comparison accepts approved differences"
else
	not_ok "manifest comparison accepts approved differences (rc $rc)"
	printf '%s\n' "$out" >&2
fi

touch "$dir/stage/usr/local/bin/unreviewed-extra"
rc=0
out=$(python3 "$tools/check-build-parity.py" manifest \
	--config default --stage-default "$dir/stage" \
	--manifest "$dir/expected.txt" \
	--exceptions "$srcdir/docs/inventory/manifests/parity-exceptions.json" 2>&1) || rc=$?
if [ "$rc" -ne 0 ] && printf '%s\n' "$out" | grep -q 'unapproved added path usr/local/bin/unreviewed-extra'; then
	ok "manifest comparison rejects unlisted differences"
else
	not_ok "manifest comparison rejects unlisted differences (rc $rc)"
	printf '%s\n' "$out" >&2
fi

cat > "$dir/baseline.json" <<'EOF'
{
  "native": {
    "default": {
      "configure": [{"elapsed_seconds": 20.0, "cpu_seconds": 19.0, "max_rss_kb": 40000}],
      "scenarios": {
        "clean_build": [{"elapsed_seconds": 36.0, "cpu_seconds": 120.0, "max_rss_kb": 160000}],
        "no_change_build": [{"elapsed_seconds": 1.0, "cpu_seconds": 1.0, "max_rss_kb": 11000}],
        "single_source_rebuild": [{"elapsed_seconds": 4.0, "cpu_seconds": 5.0, "max_rss_kb": 110000}],
        "single_plugin_rebuild": [{"elapsed_seconds": 2.0, "cpu_seconds": 2.0, "max_rss_kb": 110000}],
        "shared_header_rebuild": [{"elapsed_seconds": 8.0, "cpu_seconds": 39.0, "max_rss_kb": 130000}],
        "focused_test_build": [{"elapsed_seconds": 0.7, "cpu_seconds": 0.7, "max_rss_kb": 94000}],
        "focused_test_run": [{"elapsed_seconds": 0.03, "cpu_seconds": 0.01, "max_rss_kb": 24000}]
      }
    }
  }
}
EOF

write_current()
{
	clean=$1
	nochange=$2
	sed -e "s/@@CLEAN@@/$clean/" -e "s/@@NOCHANGE@@/$nochange/" <<'EOF' > "$dir/current.json"
{
  "meson": {
    "default": {
      "configure": [{"elapsed_seconds": 10.0, "cpu_seconds": 9.0, "max_rss_kb": 40000}],
      "scenarios": {
        "clean_build": [{"elapsed_seconds": @@CLEAN@@, "cpu_seconds": 100.0, "max_rss_kb": 160000}],
        "no_change_build": [{"elapsed_seconds": @@NOCHANGE@@, "cpu_seconds": 0.3, "max_rss_kb": 11000}],
        "single_source_rebuild": [{"elapsed_seconds": 1.0, "cpu_seconds": 1.0, "max_rss_kb": 110000}],
        "single_plugin_rebuild": [{"elapsed_seconds": 0.5, "cpu_seconds": 0.5, "max_rss_kb": 110000}],
        "shared_header_rebuild": [{"elapsed_seconds": 8.0, "cpu_seconds": 30.0, "max_rss_kb": 130000}],
        "focused_test_build": [{"elapsed_seconds": 0.4, "cpu_seconds": 0.4, "max_rss_kb": 94000}],
        "focused_test_run": [{"elapsed_seconds": 0.02, "cpu_seconds": 0.01, "max_rss_kb": 24000}]
      }
    }
  }
}
EOF
}

write_current 30.0 0.2
rc=0
out=$(python3 "$tools/check-build-parity.py" benchmarks \
	--baseline "$dir/baseline.json" --current "$dir/current.json" \
	--configs default --json-out "$dir/bench.json" 2>&1) || rc=$?
if [ "$rc" -eq 0 ] && printf '%s\n' "$out" | grep -q 'parity benchmarks: OK'; then
	ok "benchmark comparison accepts met targets"
else
	not_ok "benchmark comparison accepts met targets (rc $rc)"
	printf '%s\n' "$out" >&2
fi

write_current 30.0 1.0
rc=0
out=$(python3 "$tools/check-build-parity.py" benchmarks \
	--baseline "$dir/baseline.json" --current "$dir/current.json" \
	--configs default 2>&1) || rc=$?
if [ "$rc" -ne 0 ] && printf '%s\n' "$out" | grep -q 'target <= 0.30x'; then
	ok "benchmark comparison rejects missed targets"
else
	not_ok "benchmark comparison rejects missed targets (rc $rc)"
	printf '%s\n' "$out" >&2
fi

write_current 50.0 0.2
rc=0
out=$(python3 "$tools/check-build-parity.py" benchmarks \
	--baseline "$dir/baseline.json" --current "$dir/current.json" \
	--configs default 2>&1) || rc=$?
if [ "$rc" -ne 0 ] && printf '%s\n' "$out" | grep -q 'material elapsed regression'; then
	ok "benchmark comparison rejects material regressions"
else
	not_ok "benchmark comparison rejects material regressions (rc $rc)"
	printf '%s\n' "$out" >&2
fi

write_current 30.0 0.2
sed 's/"shared_header_rebuild": \[{"elapsed_seconds": 8.0/"shared_header_rebuild": [{"elapsed_seconds": 10.0/' \
	"$dir/current.json" > "$dir/current-exception.json"
rc=0
out=$(python3 "$tools/check-build-parity.py" benchmarks \
	--baseline "$dir/baseline.json" --current "$dir/current-exception.json" \
	--configs default \
	--exceptions "$srcdir/docs/inventory/manifests/parity-exceptions.json" 2>&1) || rc=$?
if [ "$rc" -eq 0 ] && printf '%s\n' "$out" | grep -q 'approved exception (shared-header-graph)'; then
	ok "benchmark comparison applies an approved exception within its ratio"
else
	not_ok "benchmark comparison applies an approved exception within its ratio (rc $rc)"
	printf '%s\n' "$out" >&2
fi

sed 's/"shared_header_rebuild": \[{"elapsed_seconds": 8.0/"shared_header_rebuild": [{"elapsed_seconds": 11.0/' \
	"$dir/current.json" > "$dir/current-exception-over.json"
rc=0
out=$(python3 "$tools/check-build-parity.py" benchmarks \
	--baseline "$dir/baseline.json" --current "$dir/current-exception-over.json" \
	--configs default \
	--exceptions "$srcdir/docs/inventory/manifests/parity-exceptions.json" 2>&1) || rc=$?
if [ "$rc" -ne 0 ] && printf '%s\n' "$out" | grep -q 'material elapsed regression'; then
	ok "benchmark comparison rejects a ratio above the approved exception"
else
	not_ok "benchmark comparison rejects a ratio above the approved exception (rc $rc)"
	printf '%s\n' "$out" >&2
fi

if [ "$failures" -ne 0 ]; then
	echo "$failures build parity checks failed" >&2
	exit 1
fi
