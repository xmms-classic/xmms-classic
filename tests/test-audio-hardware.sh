#!/bin/sh
# Contract and deterministic behavior tests for real audio hardware and live
# radio release validation. No real audio device or network is used: static
# wiring checks always run; dynamic checks use --dry-run and a stubbed player
# speaking the XMMS control protocol over a private socket.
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

for file in \
	Justfile \
	CHANGELOG.md \
	docs/audio-hardware-validation.md \
	docs/TESTING.md \
	docs/PACKAGING.md \
	docs/releases.md \
	docs/dev-profiles.md \
	tools/audio-hardware.py \
	tests/test-audio-hardware.sh
do
	require_file "$file"
done

require_text Justfile 'test-audio-hardware *args:' \
	'exposes explicit just test-audio-hardware'
require_text Justfile 'tools/audio-hardware.py' \
	'routes just test-audio-hardware through the helper'
require_text Justfile 'test-radio-live url *args:' \
	'exposes separately opt-in just test-radio-live with an explicit URL'
require_text Justfile '--live-station "$url"' \
	'passes the explicit live station URL to the helper'

require_text tools/audio-hardware.py 'short_clip' \
	'checks the short clip'
require_text tools/audio-hardware.py 'ordinary_clip' \
	'checks the ordinary clip'
require_text tools/audio-hardware.py 'playlist_advance_after_drain' \
	'checks playlist advance after drain'
require_text tools/audio-hardware.py 'pause' 'checks pause'
require_text tools/audio-hardware.py 'seek' 'checks seek'
require_text tools/audio-hardware.py 'stop' 'checks stop'
require_text tools/audio-hardware.py 'station_metadata' \
	'checks real station metadata only when opted in'
require_text tools/audio-hardware.py 'station_cancellation' \
	'checks station cancellation only when opted in'
require_text tools/audio-hardware.py 'unavailable' 'records unavailable checks'
require_text tools/audio-hardware.py 'aplay' 'probes ALSA tools and devices'
require_text tools/audio-hardware.py 'pipewire' 'probes PipeWire tools and server'
require_text tools/audio-hardware.py 'sanitize_station_url' \
	'sanitizes station URLs'
require_text tools/audio-hardware.py 'dpkg-deb' 'stages Debian package artifacts'
require_text tools/audio-hardware.py '--appimage-extract' \
	'stages AppImage artifacts'
require_text tools/audio-hardware.py 'unsquashfs' 'stages Snap artifacts'
require_text tools/audio-hardware.py '--dry-run' \
	'offers a no-sound no-network dry run'

require_text docs/audio-hardware-validation.md 'just test-audio-hardware' \
	'documents the hardware validation command'
require_text docs/audio-hardware-validation.md 'just test-radio-live' \
	'documents the opt-in live station command'
require_text docs/audio-hardware-validation.md 'ALSA' \
	'documents ALSA validation'
require_text docs/audio-hardware-validation.md 'PipeWire' \
	'documents PipeWire-backed ALSA validation'
require_text docs/audio-hardware-validation.md 'unavailable' \
	'documents unavailable check recording'
require_text docs/audio-hardware-validation.md 'station credentials' \
	'documents keeping station credentials out of release records'
require_text docs/audio-hardware-validation.md 'personal' \
	'documents keeping personal paths out of release records'
require_text docs/audio-hardware-validation.md 'Automated CI never runs' \
	'documents the CI safety rule'
require_text docs/releases.md 'audio-hardware-validation.md' \
	'links hardware validation from the release process'
require_text docs/TESTING.md 'audio-hardware-validation.md' \
	'links hardware validation from the testing guide'
require_text docs/PACKAGING.md 'audio-hardware-validation.md' \
	'links hardware validation from the packaging guide'
require_text docs/dev-profiles.md 'just test-audio-hardware' \
	'documents hardware validation in the Just command reference'

require_absent_text tools/ci-steps.sh 'test-audio-hardware' \
	'keeps hardware validation out of shared CI steps'
require_absent_text tools/ci-steps.sh 'test-radio-live' \
	'keeps live radio validation out of shared CI steps'
require_absent_text tools/dev-ci.sh 'test-audio-hardware' \
	'keeps hardware validation out of just ci'
require_absent_text tools/dev-ci.sh 'test-radio-live' \
	'keeps live radio validation out of just ci'
for workflow in "$srcdir"/.github/workflows/*.yml; do
	if [ -f "$workflow" ]; then
		base=$workflow
		require_absent_text "${base#"$srcdir/"}" 'test-audio-hardware' \
			"keeps hardware validation out of ${base##*/}"
		require_absent_text "${base#"$srcdir/"}" 'test-radio-live' \
			"keeps live radio validation out of ${base##*/}"
		require_absent_text "${base#"$srcdir/"}" 'audio-hardware.py' \
			"keeps the audio hardware helper out of ${base##*/}"
	fi
done

if ! command -v python3 >/dev/null 2>&1; then
	ok "audio hardware help, dry-run and stub validation (skipped: python3 not available)"
	exit "$failures"
fi

python_bin=$(command -v python3)
if [ -f "$srcdir/tests/meson.build" ] &&
	grep -Fq "'test-audio-hardware'" "$srcdir/tests/meson.build" &&
	grep -Fq 'test-audio-hardware.sh' "$srcdir/tests/meson.build" &&
	grep -Fq '"test-audio-hardware"' "$srcdir/tests/expected-inventory.json"; then
	ok "registers the audio hardware contract test with Meson and the inventory"
else
	not_ok "registers the audio hardware contract test with Meson and the inventory"
fi

if command -v just >/dev/null 2>&1; then
	rc=0
	out=$(just --justfile "$srcdir/Justfile" --list 2>&1) || rc=$?
	if [ "$rc" -eq 0 ] &&
		printf '%s\n' "$out" | grep -q 'test-audio-hardware' &&
		printf '%s\n' "$out" | grep -q 'test-radio-live'; then
		ok "just lists the opt-in audio hardware and radio commands"
	else
		not_ok "just lists the opt-in audio hardware and radio commands (rc $rc)"
	fi
else
	ok "just lists the opt-in audio hardware and radio commands (skipped: just not available)"
fi

dir=$(mktemp -d "${TMPDIR:-/tmp}/xmms-audio-hardware-test.XXXXXX")
trap 'rm -rf "$dir"' EXIT HUP INT TERM

rc=0
out=$("$python_bin" "$tools/audio-hardware.py" --help 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	printf '%s\n' "$out" | grep -Fq -- '--backend' &&
	printf '%s\n' "$out" | grep -Fq -- '--artifact' &&
	printf '%s\n' "$out" | grep -Fq -- '--live-station' &&
	printf '%s\n' "$out" | grep -Fq 'Never run by automated CI'; then
	ok "help documents backends, packaged artifacts, live station opt-in and CI safety"
else
	not_ok "help documents backends, packaged artifacts, live station opt-in and CI safety (rc $rc)"
fi

rc=0
out=$("$python_bin" "$tools/audio-hardware.py" --list-checks 2>&1) || rc=$?
missing_check=
for check in short_clip ordinary_clip playlist_advance_after_drain pause seek stop station_metadata station_cancellation; do
	if ! printf '%s\n' "$out" | grep -Fq "$check"; then
		missing_check=1
	fi
done
if [ "$rc" -eq 0 ] && [ -z "$missing_check" ]; then
	ok "list-checks reports the deterministic and live check names"
else
	not_ok "list-checks reports the deterministic and live check names (rc $rc)"
fi

stubbin=$dir/stubbin
mkdir -p "$stubbin"
cat >"$stubbin/aplay" <<'EOF'
#!/bin/sh
case ${1:-} in
	--version)
		printf 'aplay: version 1.2.11 by Jaroslav Kysela <perex@perex.cz>\n'
		;;
	-L)
		printf '%s\n' \
			'null' \
			'    Discard all samples' \
			'default' \
			'    Default ALSA Output (currently PipeWire Media Server)' \
			'pipewire' \
			'    PipeWire Sound Server' \
			'hw:CARD=Test,DEV=0' \
			'    Test Card, Test PCM' \
			'    Direct hardware device without any conversions'
		;;
	-l)
		printf 'card 0: Test [Test Card], device 0: Test PCM []\n'
		;;
	*)
		printf 'aplay stub\n'
		;;
esac
EOF
cat >"$stubbin/pkg-config" <<'EOF'
#!/bin/sh
if [ "${1:-}" = --modversion ] && [ "${2:-}" = alsa ]; then
	printf '1.2.11\n'
	exit 0
fi
exit 1
EOF
cat >"$stubbin/pipewire" <<'EOF'
#!/bin/sh
if [ "${1:-}" = --version ]; then
	printf 'pipewire\nCompiled with libpipewire 1.0.0\n'
	exit 0
fi
exit 1
EOF
cat >"$stubbin/pipewire-pulse" <<'EOF'
#!/bin/sh
printf 'pipewire-pulse 1.0.0\n'
EOF
cat >"$stubbin/pactl" <<'EOF'
#!/bin/sh
case ${1:-} in
	--version) printf 'pactl 16.1\n' ;;
	info)
		printf 'Server Name: PulseAudio (on PipeWire 1.0.0)\n'
		printf 'Server Version: 15.0.0\n'
		;;
esac
EOF
cat >"$stubbin/wpctl" <<'EOF'
#!/bin/sh
case ${1:-} in
	--version) printf 'wpctl 1.0.0\n' ;;
	status) printf "PipeWire 'pipewire-0' [1.0.0]\n" ;;
esac
EOF
chmod +x "$stubbin/aplay" "$stubbin/pkg-config" "$stubbin/pipewire" \
	"$stubbin/pipewire-pulse" "$stubbin/pactl" "$stubbin/wpctl"

fake_launcher=$dir/fake-xmms
{
	printf '#!%s\n' "$python_bin"
	cat <<'PY'
import os
import struct
import sys
import time
import wave

CMD_PLAY = 2
CMD_PAUSE = 3
CMD_STOP = 4
CMD_IS_PLAYING = 5
CMD_IS_PAUSED = 6
CMD_GET_PLAYLIST_POS = 7
CMD_SET_PLAYLIST_POS = 8
CMD_GET_PLAYLIST_LENGTH = 9
CMD_GET_OUTPUT_TIME = 11
CMD_JUMP_TO_TIME = 12
CMD_GET_PLAYLIST_TITLE = 18
CMD_PING = 31
CMD_QUIT = 49
VERSION = 1

user = os.environ.get("USER", "user")
try:
    import pwd
    user = pwd.getpwuid(os.getuid()).pw_name
except KeyError:
    pass
tmpdir = os.environ["TMPDIR"]
userdir = os.environ["XMMS_USER_DIR"]
playlist = []
for candidate in (
    os.path.join(userdir, "xmms.m3u"),
    os.path.join(os.environ.get("HOME", ""), ".xmms", "xmms.m3u"),
):
    try:
        with open(candidate, encoding="utf-8") as handle:
            playlist = [line.strip() for line in handle if line.strip()]
        break
    except OSError:
        pass

durations = []
for entry in playlist:
    if entry.startswith("http://") or entry.startswith("https://"):
        durations.append(None)
    else:
        try:
            with wave.open(entry, "rb") as wav:
                durations.append(int(round(1000 * wav.getnframes() / wav.getframerate())))
        except (OSError, wave.Error):
            durations.append(0)

state = {
    "pos": 0,
    "playing": False,
    "paused": False,
    "base": 0,
    "started": time.monotonic(),
    "stream_started": 0.0,
}


def current_duration():
    if not playlist:
        return 0
    duration = durations[state["pos"]]
    return duration


def elapsed_ms():
    if not state["playing"]:
        return 0
    if state["paused"]:
        return state["base"]
    return state["base"] + int((time.monotonic() - state["started"]) * 1000)


def tick():
    if not state["playing"] or state["paused"]:
        return
    duration = current_duration()
    if duration is None:
        return
    current = elapsed_ms()
    if current >= duration:
        if state["pos"] + 1 < len(playlist):
            state["pos"] += 1
            state["base"] = 0
            state["started"] = time.monotonic()
            state["paused"] = False
            state["playing"] = True
            state["stream_started"] = 0.0
        else:
            state["playing"] = False
            state["base"] = 0
            state["paused"] = False


def title_for_current():
    if not playlist:
        return ""
    entry = playlist[state["pos"]]
    if entry.startswith("http://") or entry.startswith("https://"):
        if state["playing"] and time.monotonic() - state["stream_started"] >= 0.35:
            return "Fixture Station - Live Track"
        path = entry.split("?", 1)[0].rstrip("/")
        return os.path.basename(path) or entry
    return os.path.basename(entry)


def handle(cmd, data):
    if cmd == CMD_PING:
        return None
    if cmd == CMD_IS_PLAYING:
        tick()
        return ("int", 1 if state["playing"] else 0)
    if cmd == CMD_IS_PAUSED:
        return ("int", 1 if state["paused"] else 0)
    if cmd == CMD_GET_PLAYLIST_POS:
        tick()
        return ("int", state["pos"])
    if cmd == CMD_GET_PLAYLIST_LENGTH:
        return ("int", len(playlist))
    if cmd == CMD_GET_OUTPUT_TIME:
        tick()
        if not state["playing"]:
            return ("int", 0)
        return ("int", max(0, elapsed_ms()))
    if cmd == CMD_GET_PLAYLIST_TITLE:
        pos = struct.unpack("<I", data[:4])[0] if len(data) >= 4 else state["pos"]
        if pos < len(playlist):
            entry = playlist[pos]
            if pos == state["pos"]:
                return ("str", title_for_current())
            if entry.startswith("http"):
                return ("str", os.path.basename(entry.split("?", 1)[0].rstrip("/")) or entry)
            return ("str", os.path.basename(entry))
        return ("str", "")
    if cmd == CMD_PLAY:
        if state["paused"]:
            state["paused"] = False
            state["started"] = time.monotonic()
        elif playlist:
            state["playing"] = True
            state["paused"] = False
            state["base"] = 0
            state["started"] = time.monotonic()
            state["stream_started"] = time.monotonic()
    elif cmd == CMD_PAUSE:
        if state["playing"]:
            if not state["paused"]:
                state["base"] = elapsed_ms()
                state["paused"] = True
            else:
                state["paused"] = False
                state["started"] = time.monotonic()
    elif cmd == CMD_STOP:
        state["playing"] = False
        state["paused"] = False
        state["base"] = 0
    elif cmd == CMD_SET_PLAYLIST_POS:
        pos = struct.unpack("<I", data[:4])[0] if len(data) >= 4 else 0
        if pos < len(playlist):
            state["pos"] = pos
        state["playing"] = False
        state["paused"] = False
        state["base"] = 0
    elif cmd == CMD_JUMP_TO_TIME:
        target = struct.unpack("<I", data[:4])[0] if len(data) >= 4 else 0
        state["base"] = target
        state["started"] = time.monotonic()
        state["paused"] = False
        state["playing"] = True
    elif cmd == CMD_QUIT:
        return None
    return None


def frame(payload):
    return struct.pack("<H2xI", VERSION, len(payload)) + payload


import socket
path = os.path.join(tmpdir, f"xmms_{user}.0")
try:
    os.unlink(path)
except OSError:
    pass
server = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
server.bind(path)
server.listen(32)
while True:
    conn, _ = server.accept()
    with conn:
        header = b""
        while len(header) < 8:
            chunk = conn.recv(8 - len(header))
            if not chunk:
                break
            header += chunk
        if len(header) < 8:
            continue
        _, cmd, length = struct.unpack("<HHI", header)
        data = b""
        while len(data) < length:
            chunk = conn.recv(length - len(data))
            if not chunk:
                break
            data += chunk
        result = handle(cmd, data)
        if cmd == CMD_QUIT:
            conn.sendall(frame(b""))
            break
        if result is not None:
            kind, value = result
            if kind == "int":
                payload = struct.pack("<i", value)
            else:
                payload = value.encode("utf-8") + b"\0"
            conn.sendall(frame(payload) + frame(b""))
        else:
            conn.sendall(frame(b""))
PY
} >"$fake_launcher"
chmod +x "$fake_launcher"

stage=$dir/stage
mkdir -p "$stage/usr/bin"
cp "$fake_launcher" "$stage/usr/bin/xmms-classic"
chmod +x "$stage/usr/bin/xmms-classic"

run_tool()
{
	env -u XMMS_SOCKET_ABSTRACT -u XMMS_PLUGIN_DIR -u XMMS_DATA_DIR \
		-u XMMS_LOCALE_DIR -u LD_LIBRARY_PATH PATH="$stubbin" \
		HOME="$dir/home" TMPDIR="$dir/tool-tmp" DISPLAY=:fixture \
		"$python_bin" "$tools/audio-hardware.py" "$@"
}

mkdir -p "$dir/home" "$dir/tool-tmp"

dry_report=$dir/dry.json
rc=0
out=$(run_tool --dry-run --stage "$stage" --backend both \
	--alsa-device hw:CARD=Test,DEV=0 --pipewire-device default \
	--live-station 'http://alice:s3cret@station.example:8080/live/token?key=abc#frag' \
	--report "$dry_report" 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	"$python_bin" - "$dry_report" "$dir" <<'PY'
import json
import sys
report_path, private_root = sys.argv[1], sys.argv[2]
raw = open(report_path, encoding="utf-8").read()
data = json.loads(raw)
assert data["schema"] == "xmms-audio-hardware-v1"
assert data["dry_run"] is True
alsa = data["environment"]["backends"]["alsa"]
pipewire = data["environment"]["backends"]["pipewire"]
assert alsa["available"] is True and "aplay" in alsa["versions"]
assert pipewire["available"] is True and "pipewire" in pipewire["versions"]
assert alsa["requested_device"] == "hw:CARD=Test,DEV=0"
assert pipewire["requested_device"] == "default"
assert data["live_station"]["enabled"] is True
assert data["live_station"]["station"] == "http://station.example:8080"
statuses = {(r["backend"], r["check"]): r["status"] for r in data["results"]}
assert len(statuses) == 16
assert all(status == "planned" for status in statuses.values())
for forbidden in ("s3cret", "token", "key=abc", "alice", private_root):
    assert forbidden not in raw, f"report leaked {forbidden!r}"
PY
then
	ok "dry-run records both backends, versions and planned checks without leaking secrets or paths"
else
	not_ok "dry-run records both backends, versions and planned checks without leaking secrets or paths (rc $rc)"
	printf '%s\n' "$out" >&2
fi

unavailable_bin=$dir/unavailable-bin
mkdir -p "$unavailable_bin"
cat >"$unavailable_bin/aplay" <<'EOF'
#!/bin/sh
case ${1:-} in
	--version) printf 'aplay: version 1.2.11\n' ;;
	-L)
		printf 'default\n    Default ALSA Output (PulseAudio)\n'
		printf 'hw:CARD=Test,DEV=0\n    Test Card, Test PCM\n'
		;;
esac
EOF
cat >"$unavailable_bin/pkg-config" <<'EOF'
#!/bin/sh
printf '1.2.11\n'
EOF
cat >"$unavailable_bin/wpctl" <<'EOF'
#!/bin/sh
exit 1
EOF
cat >"$unavailable_bin/pactl" <<'EOF'
#!/bin/sh
exit 1
EOF
chmod +x "$unavailable_bin/aplay" "$unavailable_bin/pkg-config" \
	"$unavailable_bin/wpctl" "$unavailable_bin/pactl"

unavailable_report=$dir/unavailable.json
rc=0
out=$(env PATH="$unavailable_bin" HOME="$dir/home" TMPDIR="$dir/tool-tmp" \
	"$python_bin" "$tools/audio-hardware.py" --dry-run --stage "$stage" \
	--backend pipewire --report "$unavailable_report" 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	"$python_bin" - "$unavailable_report" <<'PY'
import json
import sys
data = json.load(open(sys.argv[1], encoding="utf-8"))
backend = data["environment"]["backends"]["pipewire"]
assert backend["available"] is False
assert backend["reason"]
assert data["results"]
assert all(r["status"] == "unavailable" for r in data["results"])
assert all(r["backend"] == "pipewire" for r in data["results"])
assert all(r.get("detail") for r in data["results"])
PY
then
	ok "unavailable PipeWire backend is recorded with a reason instead of passing"
else
	not_ok "unavailable PipeWire backend is recorded with a reason instead of passing (rc $rc)"
	printf '%s\n' "$out" >&2
fi

rc=0
out=$(run_tool --dry-run --stage "$stage" --live-station 'file:///tmp/not-http' \
	--report "$dir/invalid.json" 2>&1) || rc=$?
if [ "$rc" -ne 0 ] &&
	printf '%s\n' "$out" | grep -Fq 'http:// or https://'; then
	ok "rejects a non-HTTP live station URL without printing it"
else
	not_ok "rejects a non-HTTP live station URL without printing it (rc $rc)"
fi

playback_report=$dir/playback.json
rc=0
out=$(run_tool --stage "$stage" --backend both \
	--alsa-device hw:CARD=Test,DEV=0 --pipewire-device default \
	--report "$playback_report" 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	"$python_bin" - "$playback_report" <<'PY'
import json
import sys
data = json.load(open(sys.argv[1], encoding="utf-8"))
assert data["dry_run"] is False
assert data["live_station"]["enabled"] is False
checks = ["short_clip", "ordinary_clip", "playlist_advance_after_drain", "pause", "seek", "stop"]
statuses = {(r["backend"], r["check"]): r["status"] for r in data["results"]}
for backend in ("alsa", "pipewire"):
    for check in checks:
        assert statuses[(backend, check)] == "passed", (backend, check, statuses.get((backend, check)))
assert not any(r["check"].startswith("station_") for r in data["results"])
PY
then
	ok "stub playback validates clips, drain advance, pause, seek and stop for both backends"
else
	not_ok "stub playback validates clips, drain advance, pause, seek and stop for both backends (rc $rc)"
	printf '%s\n' "$out" >&2
fi

live_report=$dir/live.json
rc=0
out=$(run_tool --stage "$stage" --backend alsa \
	--alsa-device hw:CARD=Test,DEV=0 \
	--live-station 'http://bob:hunter2@radio.example.invalid/live?token=topsecret' \
	--report "$live_report" 2>&1) || rc=$?
if [ "$rc" -eq 0 ] &&
	"$python_bin" - "$live_report" "$dir" <<'PY'
import json
import sys
report_path, private_root = sys.argv[1], sys.argv[2]
raw = open(report_path, encoding="utf-8").read()
data = json.loads(raw)
assert data["live_station"]["enabled"] is True
assert data["live_station"]["station"] == "http://radio.example.invalid"
statuses = {r["check"]: r["status"] for r in data["results"]}
assert statuses["station_metadata"] == "passed"
assert statuses["station_cancellation"] == "passed"
assert statuses["short_clip"] == "passed"
for forbidden in ("hunter2", "topsecret", "bob", "token=", private_root):
    assert forbidden not in raw, f"report leaked {forbidden!r}"
PY
then
	ok "explicit live station validation checks metadata and cancellation with sanitized evidence"
else
	not_ok "explicit live station validation checks metadata and cancellation with sanitized evidence (rc $rc)"
	printf '%s\n' "$out" >&2
fi

if test "$failures" -ne 0; then
	echo "$failures audio hardware validation checks failed" >&2
	exit 1
fi
echo "test-audio-hardware: all checks passed"
