#!/bin/sh
# Contract tests for the offline FFmpeg enabled/minimal build checks
# (xmms-classic-tqz.16): pinned FFmpeg 6.1 floors, FFmpeg 6.1/8.x CI matrix,
# minimal builds without FFmpeg, fixture-backed decoder tests without skips,
# and the result checker that rejects unexpected test or TAP skips.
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

require_absent_text()
{
	file=$1
	text=$2
	description=$3
	if test -f "$srcdir/$file" &&
		! grep -F -- "$text" "$srcdir/$file" >/dev/null; then
		ok "$description"
	else
		not_ok "$description"
	fi
}

for file in \
	Input/meson.build \
	tests/meson.build \
	tests/expected-inventory.json \
	tests/test-ffmpeg-probe.c \
	tests/test-ffmpeg-decoder.c \
	tests/test-ffmpeg-builds.sh \
	tools/ffmpeg-build-check.sh \
	tools/check-ffmpeg-results.py \
	ci/Dockerfile \
	.github/workflows/ci.yml \
	.github/workflows/ci-image.yml \
	docs/BUILDING.md \
	docs/TESTING.md \
	docs/ffaudio-formats.md \
	docs/ffaudio-migration.md; do
	require_file "$file"
done

require_text Input/meson.build "'libavformat': '60.16.100'" \
	'enforces the FFmpeg 6.1 libavformat floor'
require_text Input/meson.build "'libavcodec': '60.31.102'" \
	'enforces the FFmpeg 6.1 libavcodec floor'
require_text Input/meson.build "'libavutil': '58.29.100'" \
	'enforces the FFmpeg 6.1 libavutil floor'
require_text Input/meson.build "'libswresample': '4.12.100'" \
	'enforces the FFmpeg 6.1 libswresample floor'
require_text Input/meson.build 'FFmpeg 6.1 or newer' \
	'reports the FFmpeg 6.1 requirement'
require_text Input/meson.build 'if not get_option('"'"'ffaudio'"'"').disabled()' \
	'skips the FFmpeg probe when ffaudio is disabled'
require_text Input/meson.build 'have_ffmpeg = false' \
	'starts with FFmpeg disabled in minimal configurations'
require_absent_text meson.build 'vorbisfile' \
	'removes the retired libvorbisfile dependency'
require_absent_text snap/snapcraft.yaml 'libvorbisfile3' \
	'removes the retired libvorbisfile runtime package'
require_text meson_options.txt "'aac'" \
	'keeps the retired AAC build option accepted for compatibility'
require_text meson_options.txt 'deprecated: true' \
	'warns when the deprecated AAC option is set'
require_text docs/BUILDING.md '-Daac=...' \
	'documents the deprecated no-op AAC option'

require_text tests/test-ffmpeg-probe.c 'audio-fixture' \
	'uses the shared fixture helper in the probe test'
require_text tests/test-ffmpeg-decoder.c 'audio-fixture' \
	'uses the shared fixture helper in the decoder test'
require_absent_text tests/test-ffmpeg-probe.c 'g_test_skip' \
	'probe test fails instead of skipping'
require_absent_text tests/test-ffmpeg-probe.c 'ffmpeg CLI unavailable' \
	'probe test always generates its fixtures'
require_absent_text tests/test-ffmpeg-decoder.c 'g_test_skip' \
	'decoder test fails instead of skipping'
require_absent_text tests/test-ffmpeg-decoder.c 'have_ffmpeg' \
	'decoder test always generates its fixtures'
require_text tests/test-ffmpeg-decoder.c 'AV_VERSION_INT(60, 16, 100)' \
	'decoder test asserts the libavformat 6.1 floor'
require_text tests/test-ffmpeg-decoder.c 'AV_VERSION_INT(60, 31, 102)' \
	'decoder test asserts the libavcodec 6.1 floor'
require_text tests/test-ffmpeg-decoder.c 'AV_VERSION_INT(58, 29, 100)' \
	'decoder test asserts the libavutil 6.1 floor'
require_text tests/test-ffmpeg-decoder.c 'AV_VERSION_INT(4, 12, 100)' \
	'decoder test asserts the libswresample 6.1 floor'
require_text tests/meson.build "audio_fixture_sources" \
	'links the shared fixture helper into FFmpeg tests'

require_text tools/ffmpeg-build-check.sh 'ffmpeg-build-check.sh enabled' \
	'documents the enabled build check'
require_text tools/ffmpeg-build-check.sh '-Dffaudio=enabled' \
	'enables ffaudio explicitly'
require_text tools/ffmpeg-build-check.sh '-Dffaudio=disabled' \
	'disables FFmpeg features for the minimal build'
require_text tools/ffmpeg-build-check.sh 'check-ffmpeg-results.py enabled' \
	'checks enabled test results for skips'
require_text tools/ffmpeg-build-check.sh '--suite audio-fast' \
	'runs the shared fast audio suite in enabled builds'
require_text tools/ffmpeg-build-check.sh '--require-suite audio-fast' \
	'validates every test selected by the fast audio suite'
require_text tools/check-ffmpeg-results.py '--require-suite' \
	'derives required results from the inventory suite labels'
require_text tools/ffmpeg-build-check.sh 'check-ffmpeg-results.py minimal' \
	'checks documented minimal skips'
require_text tools/ffmpeg-build-check.sh 'ffmpeg-build-check: enabled FFmpeg checks passed' \
	'reports enabled success'
require_text tools/ffmpeg-build-check.sh 'ffmpeg-build-check: minimal FFmpeg checks passed' \
	'reports minimal success'
require_text tools/ffmpeg-build-check.sh 'test-ffaudio-format-policy' \
	'runs the independent format contract in enabled builds'
require_text tools/ffmpeg-build-check.sh '--require test-ffaudio-format-policy' \
	'requires the format contract result in enabled builds'
require_text tools/ffmpeg-build-check.sh 'meson install' \
	'stages plugin installation during FFmpeg checks'
require_text tools/ffmpeg-build-check.sh 'usr/lib/xmms/Input/libffaudio.so' \
	'verifies the staged ffaudio plugin'
require_text tools/ffmpeg-build-check.sh 'get_iplugin_eq_db_v1' \
	'verifies the equalizer plugin export in staging'
require_text tools/ffmpeg-build-check.sh 'readelf -d' \
	'checks player and SDK linkage'
require_text tools/ffmpeg-build-check.sh 'libxmms.so' \
	'checks the installed SDK library'
require_text tools/ffmpeg-build-check.sh 'xmms-classic --version' \
	'smoke checks the staged player'
require_absent_text tools/ffmpeg-build-check.sh 'configure.in' \
	'does not reintroduce Autotools configure checks'
require_absent_text tools/ffmpeg-build-check.sh 'Makefile.am' \
	'does not reintroduce Autotools build files'

for eq_case in \
	/ffaudio/eq/native-gains \
	/ffaudio/eq/native-channel-isolation \
	/ffaudio/mp3/eq-channel-isolation \
	/ffaudio/eq/legacy-callback-parity \
	/ffaudio/eq-db-extension \
	/ffaudio/vorbis/equalizer-with-replaygain \
	/ffaudio/vorbis/equalizer-mono-bypass \
	/ffaudio/vorbis/equalizer-preamp-distinct \
	/ffaudio/vorbis/replaygain-legacy-parity; do
	require_text tests/expected-inventory.json "\"$eq_case\"" \
		"requires the equalizer case $eq_case in enabled builds"
done
require_text tests/expected-inventory.json '"exact_cases": true' \
	'enforces exact ffaudio TAP cases'
require_text tests/test-ffaudio-eq-native.c 'test_native_channel_isolation_stream' \
	'covers stereo isolation with native dB gains'
require_text tests/test-ffaudio-eq.c 'test_eq_db_extension' \
	'covers the optional equalizer plugin export'

require_text tools/ci-steps.sh 'ffmpeg-enabled)' \
	'exposes the enabled FFmpeg step in shared CI'
require_text tools/ci-steps.sh 'ffmpeg-minimal)' \
	'exposes the minimal FFmpeg step in shared CI'
require_text tools/dev-ci.sh 'ffmpeg-enabled build/ci-ffmpeg' \
	'runs enabled FFmpeg checks in just ci'
require_text tools/dev-ci.sh 'ffmpeg-minimal build/ci-ffmpeg-minimal' \
	'runs minimal FFmpeg checks in just ci'

require_text .github/workflows/ci.yml 'ffmpeg-build-check.sh enabled' \
	'runs enabled FFmpeg checks on pull requests'
require_text .github/workflows/ci.yml 'ffmpeg-build-check.sh minimal' \
	'runs minimal FFmpeg checks on pull requests'
require_text .github/workflows/ci.yml 'series: "6.1"' \
	'exercises FFmpeg 6.1 in CI'
require_text .github/workflows/ci.yml 'series: "8"' \
	'exercises FFmpeg 8.x in CI'
require_text .github/workflows/ci.yml 'os: ubuntu-26.04' \
	'runs the FFmpeg 8.x check on Ubuntu 26.04'
require_text .github/workflows/ci.yml 'pull_request:' \
	'keeps the fast FFmpeg checks on pull requests'

require_text ci/Dockerfile 'libavcodec-dev' \
	'installs FFmpeg development packages in the pinned image'
require_text ci/Dockerfile 'libavformat-dev' \
	'installs libavformat development files in the pinned image'
require_text ci/Dockerfile 'pkg-config --atleast-version=60.16.100 libavformat' \
	'verifies the FFmpeg 6.1 floors while building the image'
require_text ci/Dockerfile 'glib-networking' \
	'installs the HTTPS runtime dependency in the pinned image'
require_text .github/workflows/ci-image.yml 'ffmpeg-build-check.sh versions 6.1' \
	'verifies FFmpeg 6.1 when building the image'
require_text .github/workflows/ci-image.yml 'ffmpeg-build-check.sh enabled build/image-enabled' \
	'runs the enabled build check in the pinned image'
require_text .github/workflows/ci-image.yml 'ffmpeg-build-check.sh minimal build/image-minimal' \
	'runs the minimal build check in the pinned image'

require_text tools/source-archive.sh 'libffaudio.so' \
	'verifies the staged ffaudio plugin in the offline archive'
require_text tools/source-archive.sh 'get_iplugin_eq_db_v1' \
	'verifies the equalizer plugin export in the offline archive'
require_text tools/source-archive.sh 'check_no_ffmpeg' \
	'verifies player and SDK linkage in the offline archive'
require_text tools/source-archive.sh 'Input/ffaudio/policy.c' \
	'requires ffaudio sources in the offline archive'
require_text .github/workflows/release-gates.yml 'tools/source-archive.sh' \
	'keeps offline archive verification in release gates'

require_text docs/TESTING.md 'ffmpeg-build-check.sh' \
	'documents the FFmpeg build checks'
require_text docs/TESTING.md 'FFmpeg 6.1' \
	'documents FFmpeg 6.1 and 8.x coverage'
require_text docs/TESTING.md 'test-ffaudio-format-policy' \
	'documents format contracts in enabled checks'
require_text docs/BUILDING.md 'libswresample-dev' \
	'documents the FFmpeg development packages'
require_text docs/BUILDING.md 'ffaudio-formats.md' \
	'links the published format matrix'
require_text docs/ffaudio-formats.md 'Equalizer availability by decoder' \
	'publishes equalizer availability by decoder'
require_text docs/ffaudio-formats.md 'enabled by default' \
	'documents that standard builds enable ffaudio and require FFmpeg'
require_text docs/ffaudio-formats.md '-Dffaudio=disabled' \
	'documents the minimal-build FFmpeg opt-out'
require_text docs/ffaudio-formats.md '-Dffaudio=enabled' \
	'documents explicit ffaudio configuration in CI'
require_text docs/ffaudio-formats.md '60.16.100' \
	'documents the FFmpeg dependency floors'
require_text docs/ffaudio-formats.md 'GPL-2.0-or-later' \
	'documents license terms'
require_text docs/ffaudio-formats.md 'Tested limits' \
	'documents tested format limits'
require_text docs/ffaudio-migration.md '60.16.100' \
	'records the verified FFmpeg 6.1 floors'
require_text docs/ffaudio-migration.md 'ffaudio-formats.md' \
	'links the published format matrix'
require_text docs/architecture/equalizer-migration.md 'test-ffaudio-format-policy' \
	'records CI equalizer and format coverage'
require_text tests/expected-inventory.json '"test-ffmpeg-builds"' \
	'records the FFmpeg build contract test in the inventory'

if ! command -v python3 >/dev/null 2>&1; then
	ok "result checker accepts complete enabled results (skipped: python3 not available)"
	ok "result checker rejects an unexpected SKIP (skipped: python3 not available)"
	ok "result checker rejects a skipped TAP case (skipped: python3 not available)"
	ok "result checker rejects a missing required case (skipped: python3 not available)"
	ok "result checker accepts documented minimal skips (skipped: python3 not available)"
	ok "result checker rejects an undocumented minimal skip (skipped: python3 not available)"
	exit "$failures"
fi

dir=$(mktemp -d "${TMPDIR:-/tmp}/xmms-ffmpeg-build-test.XXXXXX")
trap 'rm -rf "$dir"' EXIT HUP INT TERM
checker=$tools/check-ffmpeg-results.py

cat > "$dir/enabled-pass.json" <<'JSON'
{"name":"test-ffmpeg-decoder","result":"OK","stdout":"1..2\nok 1 /ffmpeg/decoder/pcm\nok 2 /ffmpeg/decoder/cancel\n","stderr":""}
JSON
rc=0
out=$(python3 "$checker" enabled --results "$dir/enabled-pass.json" \
	--require test-ffmpeg-decoder 2>&1) || rc=$?
if [ "$rc" -eq 0 ] && printf '%s\n' "$out" | grep -q 'enabled results verified'; then
	ok "result checker accepts complete enabled results"
else
	not_ok "result checker accepts complete enabled results (rc $rc)"
	printf '%s\n' "$out" >&2
fi

cat > "$dir/fast-baseline.json" <<'JSON'
{"tests":{"test-ffmpeg-decoder":{"suites":["audio","audio-fast"],"required_cases":["/ffmpeg/decoder/pcm","/ffmpeg/decoder/cancel"]}}}
JSON
rc=0
out=$(python3 "$checker" enabled --results "$dir/enabled-pass.json" \
	--baseline "$dir/fast-baseline.json" --require-suite audio-fast 2>&1) || rc=$?
if [ "$rc" -eq 0 ] && printf '%s\n' "$out" | grep -q 'enabled results verified'; then
	ok "result checker accepts results required by a suite"
else
	not_ok "result checker accepts results required by a suite (rc $rc)"
	printf '%s\n' "$out" >&2
fi
rc=0
out=$(python3 "$checker" enabled --results "$dir/enabled-pass.json" \
	--baseline "$dir/fast-baseline.json" --require-suite audio-missing 2>&1) || rc=$?
if [ "$rc" -ne 0 ] && printf '%s\n' "$out" | grep -q 'audio-missing'; then
	ok "result checker rejects an empty required suite"
else
	not_ok "result checker rejects an empty required suite (rc $rc)"
	printf '%s\n' "$out" >&2
fi

cat > "$dir/two-suite-baseline.json" <<'JSON'
{"tests":{"test-ffmpeg-decoder":{"suites":["audio-fast"],"required_cases":["/ffmpeg/decoder/pcm","/ffmpeg/decoder/cancel"]},"test-ffaudio-format-policy":{"suites":["audio-fast"],"required_cases":["/ffaudio/policy/coverage"]}}}
JSON
cat > "$dir/format-policy-pass.json" <<'JSON'
{"name":"test-ffaudio-format-policy","result":"OK","stdout":"1..1\nok 1 /ffaudio/policy/coverage\n","stderr":""}
JSON
rc=0
out=$(python3 "$checker" enabled \
	--results "$dir/enabled-pass.json" \
	--results "$dir/format-policy-pass.json" \
	--baseline "$dir/two-suite-baseline.json" \
	--require-suite audio-fast \
	--require test-ffaudio-format-policy 2>&1) || rc=$?
if [ "$rc" -eq 0 ] && printf '%s\n' "$out" | grep -q 'enabled results verified'; then
	ok "result checker accepts merged enabled and format contract results"
else
	not_ok "result checker accepts merged enabled and format contract results (rc $rc)"
	printf '%s\n' "$out" >&2
fi
rc=0
out=$(python3 "$checker" enabled --results "$dir/enabled-pass.json" \
	--baseline "$dir/two-suite-baseline.json" \
	--require-suite audio-fast \
	--require test-ffaudio-format-policy 2>&1) || rc=$?
if [ "$rc" -ne 0 ] && printf '%s\n' "$out" | grep -q 'test-ffaudio-format-policy: missing executed result'; then
	ok "result checker requires the format contract result"
else
	not_ok "result checker requires the format contract result (rc $rc)"
	printf '%s\n' "$out" >&2
fi

cat > "$dir/enabled-pass-old-meson.json" <<'JSON'
{"name":"xmms-classic:audio+unit / test-ffmpeg-decoder","result":"OK","stdout":"1..2\nok 1 /ffmpeg/decoder/pcm\nok 2 /ffmpeg/decoder/cancel\n","stderr":""}
JSON
rc=0
out=$(python3 "$checker" enabled --results "$dir/enabled-pass-old-meson.json" \
	--require test-ffmpeg-decoder 2>&1) || rc=$?
if [ "$rc" -eq 0 ] && printf '%s\n' "$out" | grep -q 'enabled results verified'; then
	ok "result checker accepts older Meson suite-prefixed names"
else
	not_ok "result checker accepts older Meson suite-prefixed names (rc $rc)"
	printf '%s\n' "$out" >&2
fi

cat > "$dir/enabled-skip.json" <<'JSON'
{"name":"test-ffmpeg-decoder","result":"SKIP","stdout":"","stderr":"test-ffmpeg-decoder: SKIP (FFmpeg unavailable)\n"}
JSON
rc=0
out=$(python3 "$checker" enabled --results "$dir/enabled-skip.json" \
	--require test-ffmpeg-decoder 2>&1) || rc=$?
if [ "$rc" -ne 0 ] && printf '%s\n' "$out" | grep -q "expected OK"; then
	ok "result checker rejects an unexpected SKIP"
else
	not_ok "result checker rejects an unexpected SKIP (rc $rc)"
	printf '%s\n' "$out" >&2
fi

cat > "$dir/enabled-case-skip.json" <<'JSON'
{"name":"test-ffmpeg-decoder","result":"OK","stdout":"1..2\nok 1 /ffmpeg/decoder/pcm\nok 2 /ffmpeg/decoder/cancel # SKIP missing fixture\n","stderr":""}
JSON
rc=0
out=$(python3 "$checker" enabled --results "$dir/enabled-case-skip.json" \
	--require test-ffmpeg-decoder 2>&1) || rc=$?
if [ "$rc" -ne 0 ] && printf '%s\n' "$out" | grep -q "unexpected skipped TAP case"; then
	ok "result checker rejects a skipped TAP case"
else
	not_ok "result checker rejects a skipped TAP case (rc $rc)"
	printf '%s\n' "$out" >&2
fi

cat > "$dir/enabled-missing-case.json" <<'JSON'
{"name":"test-ffmpeg-decoder","result":"OK","stdout":"1..1\nok 1 /ffmpeg/decoder/pcm\n","stderr":""}
JSON
rc=0
out=$(python3 "$checker" enabled --results "$dir/enabled-missing-case.json" \
	--require test-ffmpeg-decoder 2>&1) || rc=$?
if [ "$rc" -ne 0 ] && printf '%s\n' "$out" | grep -q "missing required TAP case /ffmpeg/decoder/cancel"; then
	ok "result checker rejects a missing required case"
else
	not_ok "result checker rejects a missing required case (rc $rc)"
	printf '%s\n' "$out" >&2
fi

cat > "$dir/exact-baseline.json" <<'JSON'
{"tests":{"test-ffaudio":{"suites":["audio-fast"],"required_cases":["/ffaudio/policy/coverage"],"exact_cases":true}}}
JSON
cat > "$dir/exact-extra.json" <<'JSON'
{"name":"test-ffaudio","result":"OK","stdout":"1..2\nok 1 /ffaudio/policy/coverage\nok 2 /ffaudio/policy/wav/pcm_s16le/unlisted\n","stderr":""}
JSON
rc=0
out=$(python3 "$checker" enabled --results "$dir/exact-extra.json" \
	--baseline "$dir/exact-baseline.json" --require test-ffaudio 2>&1) || rc=$?
if [ "$rc" -ne 0 ] && printf '%s\n' "$out" | grep -q 'unlisted executed TAP case /ffaudio/policy/wav/pcm_s16le/unlisted'; then
	ok "result checker rejects an unlisted exact-policy case"
else
	not_ok "result checker rejects an unlisted exact-policy case (rc $rc)"
	printf '%s\n' "$out" >&2
fi

cat > "$dir/inventory-exact-baseline.json" <<'JSON'
{"smoke":[],"tests":{"test-ffaudio":{"suites":["audio-fast"],"policy":"required","required_cases":["/ffaudio/policy/coverage"],"exact_cases":true}}}
JSON
rc=0
out=$(python3 "$tools/check-test-inventory.py" \
	--baseline "$dir/inventory-exact-baseline.json" \
	--results "$dir/exact-extra.json" 2>&1) || rc=$?
if [ "$rc" -ne 0 ] && printf '%s\n' "$out" | grep -q 'unlisted executed case /ffaudio/policy/wav/pcm_s16le/unlisted'; then
	ok "inventory checker rejects an unlisted exact-policy case"
else
	not_ok "inventory checker rejects an unlisted exact-policy case (rc $rc)"
	printf '%s\n' "$out" >&2
fi

cat > "$dir/exact-pass.json" <<'JSON'
{"name":"test-ffaudio","result":"OK","stdout":"1..1\nok 1 /ffaudio/policy/coverage\n","stderr":""}
JSON
rc=0
out=$(python3 "$checker" enabled --results "$dir/exact-pass.json" \
	--baseline "$dir/exact-baseline.json" --require test-ffaudio 2>&1) || rc=$?
if [ "$rc" -eq 0 ] && printf '%s\n' "$out" | grep -q 'enabled results verified'; then
	ok "result checker accepts a complete exact-policy result"
else
	not_ok "result checker accepts a complete exact-policy result (rc $rc)"
	printf '%s\n' "$out" >&2
fi

cat > "$dir/exact-allowed-baseline.json" <<'JSON'
{"tests":{"test-ffaudio":{"suites":["audio-fast"],"required_cases":["/ffaudio/policy/coverage"],"exact_cases":true,"allowed_case_skips":[{"case":"/ffaudio/policy/archive-only","reason":"source is not a Git worktree"}]}}}
JSON
cat > "$dir/inventory-exact-allowed-baseline.json" <<'JSON'
{"smoke":[],"tests":{"test-ffaudio":{"suites":["audio-fast"],"policy":"required","required_cases":["/ffaudio/policy/coverage"],"exact_cases":true,"allowed_case_skips":[{"case":"/ffaudio/policy/archive-only","reason":"source is not a Git worktree"}]}}}
JSON
cat > "$dir/exact-allowed.json" <<'JSON'
{"name":"test-ffaudio","result":"OK","stdout":"1..2\nok 1 /ffaudio/policy/coverage\nok 2 /ffaudio/policy/archive-only\n","stderr":""}
JSON
rc=0
out=$(python3 "$checker" enabled --results "$dir/exact-allowed.json" \
	--baseline "$dir/exact-allowed-baseline.json" --require test-ffaudio 2>&1) || rc=$?
if [ "$rc" -eq 0 ] && printf '%s\n' "$out" | grep -q 'enabled results verified'; then
	ok "result checker accepts an executed allowed case under exact policy"
else
	not_ok "result checker accepts an executed allowed case under exact policy (rc $rc)"
	printf '%s\n' "$out" >&2
fi
rc=0
out=$(python3 "$tools/check-test-inventory.py" \
	--baseline "$dir/inventory-exact-allowed-baseline.json" \
	--results "$dir/exact-allowed.json" 2>&1) || rc=$?
if [ "$rc" -eq 0 ] && printf '%s\n' "$out" | grep -q 'executed results match'; then
	ok "inventory checker accepts an executed allowed case under exact policy"
else
	not_ok "inventory checker accepts an executed allowed case under exact policy (rc $rc)"
	printf '%s\n' "$out" >&2
fi

cat > "$dir/exact-duplicate.json" <<'JSON'
{"name":"test-ffaudio","result":"OK","stdout":"1..2\nok 1 /ffaudio/policy/coverage\nok 2 /ffaudio/policy/coverage\n","stderr":""}
JSON
rc=0
out=$(python3 "$checker" enabled --results "$dir/exact-duplicate.json" \
	--baseline "$dir/exact-baseline.json" --require test-ffaudio 2>&1) || rc=$?
if [ "$rc" -ne 0 ] && printf '%s\n' "$out" | grep -q 'duplicate TAP case /ffaudio/policy/coverage'; then
	ok "result checker rejects a duplicate TAP identity"
else
	not_ok "result checker rejects a duplicate TAP identity (rc $rc)"
	printf '%s\n' "$out" >&2
fi

rc=0
out=$(python3 "$tools/check-test-inventory.py" \
	--baseline "$dir/inventory-exact-baseline.json" \
	--results "$dir/exact-duplicate.json" 2>&1) || rc=$?
if [ "$rc" -ne 0 ] && printf '%s\n' "$out" | grep -q 'duplicate TAP case /ffaudio/policy/coverage'; then
	ok "inventory checker rejects a duplicate TAP identity"
else
	not_ok "inventory checker rejects a duplicate TAP identity (rc $rc)"
	printf '%s\n' "$out" >&2
fi

python3 - "$srcdir/tests/expected-inventory.json" "$dir" <<'PY'
import json
import sys
from pathlib import Path

baseline = json.loads(Path(sys.argv[1]).read_text())
entry = baseline["tests"]["test-ffaudio-variations"]
out = Path(sys.argv[2])
cases = entry["required_cases"] + ["/ffaudio-variations/wav/pcm_s16le/unlisted"]
stdout = "".join(f"ok {index} {case}\n" for index, case in enumerate(cases, 1))
(out / "variation-extra.json").write_text(json.dumps({
    "name": "test-ffaudio-variations",
    "result": "OK",
    "stdout": stdout,
    "stderr": "",
}))
(out / "variation-inventory.json").write_text(json.dumps({
    "smoke": [],
    "tests": {"test-ffaudio-variations": entry},
}))
PY
rc=0
out=$(python3 "$checker" enabled --results "$dir/variation-extra.json" \
	--baseline "$srcdir/tests/expected-inventory.json" \
	--require test-ffaudio-variations 2>&1) || rc=$?
if [ "$rc" -ne 0 ] && printf '%s\n' "$out" | grep -q 'unlisted executed TAP case /ffaudio-variations/wav/pcm_s16le/unlisted'; then
	ok "result checker rejects an unlisted shared-variation case"
else
	not_ok "result checker rejects an unlisted shared-variation case (rc $rc)"
	printf '%s\n' "$out" >&2
fi
rc=0
out=$(python3 "$tools/check-test-inventory.py" \
	--baseline "$dir/variation-inventory.json" \
	--results "$dir/variation-extra.json" 2>&1) || rc=$?
if [ "$rc" -ne 0 ] && printf '%s\n' "$out" | grep -q 'unlisted executed case /ffaudio-variations/wav/pcm_s16le/unlisted'; then
	ok "inventory checker rejects an unlisted shared-variation case"
else
	not_ok "inventory checker rejects an unlisted shared-variation case (rc $rc)"
	printf '%s\n' "$out" >&2
fi

cat > "$dir/output-baseline.json" <<'JSON'
{"tests":{"test-audio-output":{"suites":["audio-fast"],"required_cases":["/audio-output/ffaudio/short-clip"]}}}
JSON
cat > "$dir/output-extra.json" <<'JSON'
{"name":"test-audio-output","result":"OK","stdout":"1..2\nok 1 /audio-output/ffaudio/short-clip\nok 2 /audio-output/ffaudio/unlisted-but-allowed\n","stderr":""}
JSON
rc=0
out=$(python3 "$checker" enabled --results "$dir/output-extra.json" \
	--baseline "$dir/output-baseline.json" --require test-audio-output 2>&1) || rc=$?
if [ "$rc" -eq 0 ] && printf '%s\n' "$out" | grep -q 'enabled results verified'; then
	ok "result checker keeps non-exact output cases optional"
else
	not_ok "result checker keeps non-exact output cases optional (rc $rc)"
	printf '%s\n' "$out" >&2
fi

mkdir -p "$dir/minimal-build"
cat > "$dir/minimal-pass.json" <<'JSON'
{"name":"test-ffaudio","result":"SKIP","stdout":"","stderr":"test-ffaudio: SKIP (ffaudio plugin omitted)\n"}
{"name":"test-abi-compat","result":"OK","stdout":"","stderr":""}
JSON
rc=0
out=$(python3 "$checker" minimal --results "$dir/minimal-pass.json" \
	--feature-root "$dir/minimal-build" \
	--skip-test test-ffaudio --require test-abi-compat 2>&1) || rc=$?
if [ "$rc" -eq 0 ] && printf '%s\n' "$out" | grep -q 'minimal results verified'; then
	ok "result checker accepts documented minimal skips"
else
	not_ok "result checker accepts documented minimal skips (rc $rc)"
	printf '%s\n' "$out" >&2
fi

cat > "$dir/minimal-bad-skip.json" <<'JSON'
{"name":"test-ffaudio","result":"SKIP","stdout":"","stderr":"test-ffaudio: SKIP (not the documented reason)\n"}
JSON
rc=0
out=$(python3 "$checker" minimal --results "$dir/minimal-bad-skip.json" \
	--feature-root "$dir/minimal-build" \
	--skip-test test-ffaudio 2>&1) || rc=$?
if [ "$rc" -ne 0 ] && printf '%s\n' "$out" | grep -q "undocumented skip reason"; then
	ok "result checker rejects an undocumented minimal skip"
else
	not_ok "result checker rejects an undocumented minimal skip (rc $rc)"
	printf '%s\n' "$out" >&2
fi

if ! command -v cc >/dev/null 2>&1 ||
	! command -v readelf >/dev/null 2>&1 ||
	! command -v nm >/dev/null 2>&1; then
	ok "ffmpeg-build-check rejects staged ABI and linkage failures (skipped: cc, readelf or nm unavailable)"
else
	check_root=$dir/ffmpeg-check
	mkdir -p "$check_root/stub-lib"
	declared_version=$(tr -d '\r\n' < "$srcdir/VERSION")
	good_stage=$check_root/good-stage
	mkdir -p \
		"$good_stage/usr/bin" \
		"$good_stage/usr/include/xmms" \
		"$good_stage/usr/lib/pkgconfig" \
		"$good_stage/usr/lib/xmms/Input" \
		"$good_stage/usr/lib/xmms/General" \
		"$good_stage/usr/share/xmms/coverviewerxp"

	cat > "$check_root/player.c" <<EOF
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
	if (argc > 1 && strcmp(argv[1], "--version") == 0)
		puts("xmms-classic $declared_version");
	return 0;
}
EOF
	cc "$check_root/player.c" -o "$good_stage/usr/bin/xmms-classic" ||
		exit 1
	cat > "$good_stage/usr/bin/xmms-config" <<EOF
#!/bin/sh
case \${1:-} in
	--version) printf '$declared_version\n' ;;
	*) exit 0 ;;
esac
EOF
	chmod +x "$good_stage/usr/bin/xmms-config"
	: > "$good_stage/usr/bin/xmms-prefs"
	: > "$good_stage/usr/bin/xmms-vis"
	: > "$good_stage/usr/bin/wmxmms"
	printf '#define XMMS_PLUGIN_VERSION 1\nget_iplugin_eq_db_v1\n' \
		> "$good_stage/usr/include/xmms/plugin.h"
	printf 'Name: xmms-classic\nVersion: %s\n' "$declared_version" \
		> "$good_stage/usr/lib/pkgconfig/xmms-classic.pc"
	: > "$good_stage/usr/include/xmms/xmmsctrl.h"
	: > "$good_stage/usr/lib/xmms/General/libcoverviewerxp.so"
	: > "$good_stage/usr/share/xmms/coverviewerxp/empty_cover.jpg"

	cat > "$check_root/marker.c" <<'EOF'
int xmms_marker(void) { return 0; }
EOF
	cat > "$check_root/avcodec.c" <<'EOF'
int avcodec_marker(void) { return 0; }
EOF
	cc -shared -fPIC -Wl,-soname,libxmms.so.1 \
		"$check_root/marker.c" \
		-o "$good_stage/usr/lib/libxmms.so.1" || exit 1
	cc -shared -fPIC -Wl,-soname,libavcodec.so.60 \
		"$check_root/avcodec.c" \
		-o "$check_root/stub-lib/libavcodec.so.60" || exit 1

	cat > "$check_root/tonegen.c" <<'EOF'
void *get_iplugin_info(void) { return (void *)0; }
EOF
	cc -shared -fPIC -Wl,-soname,libtonegen.so \
		"$check_root/tonegen.c" \
		-o "$good_stage/usr/lib/xmms/Input/libtonegen.so" || exit 1
	cat > "$check_root/ffaudio.c" <<'EOF'
void *get_iplugin_info(void) { return (void *)0; }
void *get_iplugin_eq_db_v1(void *plugin) { return plugin; }
EOF
	cc -shared -fPIC -Wl,-soname,libffaudio.so \
		-L"$check_root/stub-lib" -Wl,--no-as-needed \
		-l:libavcodec.so.60 "$check_root/ffaudio.c" \
		-o "$good_stage/usr/lib/xmms/Input/libffaudio.so" || exit 1
	cat > "$check_root/audio-tags.c" <<'EOF'
void *xmms_audio_artwork_provider_read(void) { return (void *)0; }
void *xmms_audio_tags_provider_read(void) { return (void *)0; }
EOF
	cc -shared -fPIC -Wl,-soname,libxmms-audio-tags.so \
		"$check_root/audio-tags.c" \
		-o "$good_stage/usr/lib/xmms/libxmms-audio-tags.so" || exit 1

	minimal_stage=$check_root/minimal-stage
	cp -a "$good_stage" "$minimal_stage"
	rm -f "$minimal_stage/usr/lib/xmms/Input/libffaudio.so" \
		"$minimal_stage/usr/lib/xmms/libxmms-audio-tags.so"

	fake_bin=$check_root/bin
	mkdir -p "$fake_bin"
	cat > "$fake_bin/ffmpeg" <<'EOF'
#!/bin/sh
printf 'ffmpeg version 6.1.1 Copyright\n'
EOF
	cat > "$fake_bin/ffprobe" <<'EOF'
#!/bin/sh
exit 0
EOF
	cat > "$fake_bin/pkg-config" <<'EOF'
#!/bin/sh
case ${1:-} in
	--modversion) printf '60.16.100\n' ;;
	--atleast-version=*) exit 0 ;;
	*) exit 1 ;;
esac
EOF
	cat > "$fake_bin/python3" <<'EOF'
#!/bin/sh
exit 0
EOF
	cat > "$fake_bin/meson" <<'EOF'
#!/bin/sh
sub=${1:-}
shift || true
build_dir=
logbase=
while [ "$#" -gt 0 ]; do
	case $1 in
		-C|--logbase)
			if [ "$1" = -C ]; then
				build_dir=$2
			else
				logbase=$2
			fi
			shift 2
			;;
		*) shift ;;
	esac
done
case $sub in
	setup) exit 0 ;;
	compile)
		if [ -n "${FAKE_ARTIFACT:-}" ] && [ -n "$build_dir" ]; then
			mkdir -p "$build_dir/$(dirname "$FAKE_ARTIFACT")"
			: > "$build_dir/$FAKE_ARTIFACT"
		fi
		exit 0
		;;
	test)
		mkdir -p "$build_dir/meson-logs"
		: > "$build_dir/meson-logs/$logbase.json"
		exit 0
		;;
	install)
		mkdir -p "${DESTDIR:?}"
		cp -a "$FAKE_STAGE/." "$DESTDIR/"
		exit 0
		;;
	*) exit 0 ;;
esac
EOF
	chmod +x "$fake_bin/ffmpeg" "$fake_bin/ffprobe" \
		"$fake_bin/pkg-config" "$fake_bin/python3" "$fake_bin/meson"

	run_ffmpeg_check()
	{
		label=$1
		mode=$2
		stage_dir=$3
		expect=$4
		artifact=${5:-}
		build_dir=$check_root/build-$(printf '%s' "$label" | tr ' /' '--')
		rc=0
		if [ "$mode" = enabled ]; then
			PATH="$fake_bin:$PATH" FAKE_STAGE="$stage_dir" \
				FAKE_ARTIFACT="$artifact" XMMS_CI_JOBS=1 \
				sh "$tools/ffmpeg-build-check.sh" enabled \
				"$build_dir" 6.1 > "$check_root/last.out" 2>&1 || rc=$?
		else
			PATH="$fake_bin:$PATH" FAKE_STAGE="$stage_dir" \
				FAKE_ARTIFACT="$artifact" XMMS_CI_JOBS=1 \
				sh "$tools/ffmpeg-build-check.sh" minimal \
				"$build_dir" > "$check_root/last.out" 2>&1 || rc=$?
		fi
		if [ "$expect" = pass ]; then
			if [ "$rc" -eq 0 ]; then
				ok "$label"
			else
				not_ok "$label (rc $rc)"
				sed -n '1,40p' "$check_root/last.out" >&2
			fi
		elif [ "$rc" -ne 0 ]; then
			ok "$label"
		else
			not_ok "$label unexpectedly passed"
			sed -n '1,40p' "$check_root/last.out" >&2
		fi
	}

	run_ffmpeg_check "ffmpeg-build-check accepts a valid enabled stage" \
		enabled "$good_stage" pass

	case_export=$check_root/case-export
	cp -a "$good_stage" "$case_export"
	cat > "$check_root/noeq.c" <<'EOF'
void *get_iplugin_info(void) { return (void *)0; }
EOF
	cc -shared -fPIC -Wl,-soname,libffaudio.so \
		-L"$check_root/stub-lib" -Wl,--no-as-needed \
		-l:libavcodec.so.60 "$check_root/noeq.c" \
		-o "$case_export/usr/lib/xmms/Input/libffaudio.so" || exit 1
	run_ffmpeg_check "ffmpeg-build-check rejects a missing ffaudio export" \
		enabled "$case_export" fail

	case_soname=$check_root/case-soname
	cp -a "$good_stage" "$case_soname"
	cc -shared -fPIC -Wl,-soname,wrong.so \
		-L"$check_root/stub-lib" -Wl,--no-as-needed \
		-l:libavcodec.so.60 "$check_root/ffaudio.c" \
		-o "$case_soname/usr/lib/xmms/Input/libffaudio.so" || exit 1
	run_ffmpeg_check "ffmpeg-build-check rejects a wrong plugin SONAME" \
		enabled "$case_soname" fail

	case_linkage=$check_root/case-linkage
	cp -a "$good_stage" "$case_linkage"
	cc -shared -fPIC -Wl,-soname,libffaudio.so \
		"$check_root/ffaudio.c" \
		-o "$case_linkage/usr/lib/xmms/Input/libffaudio.so" || exit 1
	run_ffmpeg_check "ffmpeg-build-check rejects missing FFmpeg linkage" \
		enabled "$case_linkage" fail

	case_retired=$check_root/case-retired
	cp -a "$good_stage" "$case_retired"
	: > "$case_retired/usr/lib/xmms/Input/libwav.so"
	run_ffmpeg_check "ffmpeg-build-check rejects a retired staged plugin" \
		enabled "$case_retired" fail

	case_tags=$check_root/case-tags
	cp -a "$good_stage" "$case_tags"
	cat > "$check_root/noart.c" <<'EOF'
void *xmms_audio_tags_provider_read(void) { return (void *)0; }
EOF
	cc -shared -fPIC -Wl,-soname,libxmms-audio-tags.so \
		"$check_root/noart.c" \
		-o "$case_tags/usr/lib/xmms/libxmms-audio-tags.so" || exit 1
	run_ffmpeg_check "ffmpeg-build-check rejects a missing audio-tags export" \
		enabled "$case_tags" fail

	case_missing=$check_root/case-missing
	cp -a "$good_stage" "$case_missing"
	rm -f "$case_missing/usr/lib/xmms/General/libcoverviewerxp.so"
	run_ffmpeg_check "ffmpeg-build-check rejects a missing staged file" \
		enabled "$case_missing" fail

	run_ffmpeg_check "ffmpeg-build-check accepts a valid minimal stage" \
		minimal "$minimal_stage" pass

	case_minimal_aac=$check_root/case-minimal-aac
	cp -a "$minimal_stage" "$case_minimal_aac"
	: > "$case_minimal_aac/usr/lib/xmms/Input/libaac.so"
	run_ffmpeg_check "ffmpeg-build-check rejects a retired minimal plugin" \
		minimal "$case_minimal_aac" fail

	case_minimal_ff=$check_root/case-minimal-ff
	cp -a "$minimal_stage" "$case_minimal_ff"
	: > "$case_minimal_ff/usr/lib/xmms/Input/libffaudio.so"
	run_ffmpeg_check "ffmpeg-build-check rejects ffaudio in a minimal stage" \
		minimal "$case_minimal_ff" fail

	run_ffmpeg_check "ffmpeg-build-check rejects an unexpected minimal artifact" \
		minimal "$minimal_stage" fail Input/libffaudio.so

	case_minimal_missing=$check_root/case-minimal-missing
	cp -a "$minimal_stage" "$case_minimal_missing"
	rm -f "$case_minimal_missing/usr/lib/xmms/Input/libtonegen.so"
	run_ffmpeg_check "ffmpeg-build-check rejects a missing minimal stage binary" \
		minimal "$case_minimal_missing" fail
fi

if [ "$failures" -ne 0 ]; then
	echo "$failures FFmpeg build checks failed" >&2
	exit 1
fi
