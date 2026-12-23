# Real audio hardware and live radio validation

`just test-audio-hardware` is the explicit, opt-in release-validation
procedure for playback on a real ALSA device and on a PipeWire-backed ALSA
device. It exercises packaged builds: the `.deb`, `.AppImage` and `.snap`
artifacts produced by `just package all` (or an extracted stage passed with
`--stage`). Live station validation stays separate and opt-in with an explicit
URL through `just test-radio-live URL`.

The command plays audible clips on the selected output device. Live station
checks open the URL you pass. Automated CI never runs it and never opens public
streams or plays sound; the automated contract test uses `--help`,
`--list-checks`, `--dry-run` and stubbed launchers only.

## Commands

```sh
just package all

# Validate both direct ALSA and PipeWire-backed ALSA on all packaged artifacts.
just test-audio-hardware --backend both --format all \
  --alsa-device hw:CARD=PCH,DEV=0 --pipewire-device default \
  --report dist/reports/audio-hardware-report.json

# One backend and one packaged artifact.
just test-audio-hardware --backend alsa --format deb --alsa-device hw:0,0
just test-audio-hardware --backend pipewire --format deb \
  --pipewire-device pipewire

# Preview the plan, environment and unavailable checks without launching or network.
just test-audio-hardware --dry-run --stage PATH --backend both

# Explicitly opt in to live station metadata and cancellation checks.
XMMS_LIVE_STATION_URL='https://station.example/stream' \
  just test-radio-live "$XMMS_LIVE_STATION_URL" --format deb --backend pipewire
```

With no target selector, `just test-audio-hardware` discovers the packaged
artifacts for the current `VERSION` under `dist/deb`, `dist/appimage` and
`dist/snap` and tests every artifact it finds. If none are present it exits
with instructions to run `just package all` or pass `--artifact`, `--stage` or
`--launcher`. `--launcher` is for local debugging or an installed package;
release evidence must come from a packaged artifact.

| Option | Meaning |
| --- | --- |
| `--backend alsa\|pipewire\|both` | Backends to validate; default `both`. |
| `--alsa-device DEVICE` | Direct ALSA PCM device; default `hw:0,0`. `hw:CARD=...` and `plughw:...` are also accepted. |
| `--pipewire-device DEVICE` | PipeWire-backed ALSA PCM device; default `default`. Use `pipewire` when the ALSA default is not selected through PipeWire. |
| `--format deb\|appimage\|snap\|all` | Locate the current version's packaged artifact(s) under `dist/`. |
| `--artifact PATH` | Explicit `.deb`, `.AppImage` or `.snap`; repeatable. The tool extracts it into a temporary stage. |
| `--stage DIR` | Already extracted packaged stage (`AppRun`, `bin/xmms-launcher` or `usr/bin/xmms-classic`). |
| `--launcher PATH` | Explicit executable for local debugging. |
| `--live-station URL` | Opt-in live station metadata and cancellation checks; `test-radio-live` passes this flag. |
| `--station-metadata-timeout SEC` | Metadata wait bound; default `20`. |
| `--cancel-limit SEC` | Live station stop/cancellation bound; default `1.5`. |
| `--report PATH` | JSON report path; default `dist/reports/audio-hardware-report.json`. `-` prints JSON. |
| `--dry-run` | Records targets, backend versions, availability and planned/unavailable checks without launching the player, playing sound or opening a stream. |
| `--list-checks` | Prints the check names and exits. |

## What is validated

For each target and requested backend the player runs with an isolated `HOME`,
`TMPDIR`, `XMMS_USER_DIR` and config, while preserving the caller's runtime
directory for PipeWire/PulseAudio socket access. The ALSA plugin is configured
with the selected device. A deterministic playlist of a short 1.5 s clip and an
ordinary 5 s clip exercises the control socket and the output pipeline:

| Check | What it verifies |
| --- | --- |
| `short_clip` | The short clip starts, advances its clock and stops. |
| `ordinary_clip` | The ordinary clip starts, advances its clock and stops. |
| `playlist_advance_after_drain` | The short clip drains naturally and the playlist advances to the next entry, which starts playing. |
| `pause` | Pause freezes the reported time, resume continues from there and stop clears playback. |
| `seek` | A seek on the ordinary clip lands in the requested range. |
| `stop` | Stop clears playing/paused state and the player still answers control commands. |

Before launching, the tool records ALSA and PipeWire tool/library/kernel
versions, the requested device and its `aplay -L` description, whether the ALSA
default resolves to PipeWire and the PipeWire server identity when available.
If a requested backend cannot be probed — missing probing tools, no matching
ALSA device, no PipeWire-backed ALSA default or no reachable PipeWire server —
the report records `status: unavailable` with the reason for every affected
check and the command exits nonzero. Unavailable is not treated as a pass.

### Packaged build routing

`--artifact` extracts each package into a temporary stage: `dpkg-deb -x` for
DEBs, the AppImage's `--appimage-extract` for portable images, and
`unsquashfs` with the same staged-cache repairs as `tools/check-snap.sh` for
snaps. `--stage` accepts the resulting layout. The launcher is run under
`xvfb-run -a` when available, otherwise an existing `DISPLAY`; playback still
goes to the real selected audio device.

The AppImage and snap recipes route the ALSA default through the PulseAudio
socket when one is available; on a PipeWire desktop that socket is served by
PipeWire (`pipewire-pulse`). Use the DEB with `--pipewire-device default` or
`pipewire` when validating the system ALSA PipeWire plugin directly, and use
`--alsa-device hw:CARD=...` for a direct hardware PCM that bypasses ALSA
default routing.

## Live station validation

Live checks are never implied by `just test-audio-hardware`. Run
`just test-radio-live URL` (or pass `--live-station URL`) only when you
deliberately want to contact a station:

- `station_metadata` plays the URL and waits for the playlist title to change
  from the URL/basename to station metadata within the configured timeout.
- `station_cancellation` starts the station and verifies that stop cancels
  playback within the configured limit and the player still answers control
  commands.

Use the environment variable form shown above when the URL may appear in shell
history. The report records only `scheme://host[:port]` for the station and
never the userinfo, path, query string or fragment. Do not commit station
URLs, tokens, cookies or credentials.

## Recording release results

The JSON report uses schema `xmms-audio-hardware-v1`. It contains:

- `version`, `recorded_at`, `dry_run` and `targets` (artifact kind, basename
  and SHA-256; no local artifact paths);
- `environment.backends.alsa` and `environment.backends.pipewire` with tool
  and library versions, requested device, device description, availability and
  any unavailable reason;
- `live_station` (`enabled`, sanitized `station`, requested check names);
- `results` with one `passed`, `failed`, `unavailable` or `planned` entry per
  target, backend and check, including timings and sanitized details;
- `summary` status counts.

The tool redacts the repository root, `$HOME` and temporary work paths from the
report and terminal diagnostics. Review the report before sharing it and avoid
pasting shell logs that contain local paths. A release record can be kept in
the release PR or draft notes with this compact form:

```text
Audio hardware validation — XMMS Classic <VERSION> (<commit/tag>)
Artifacts: xmms-classic_<version>-1~ubuntu24.04_amd64.deb (<sha256>), ...
Backend: alsa device=hw:CARD=PCH,DEV=0; aplay/alsa <version>; kernel module <version>
Backend: pipewire device=default; pipewire <version>; server <name/version>
Checks: short_clip PASS, ordinary_clip PASS, playlist_advance_after_drain PASS,
        pause PASS, seek PASS, stop PASS
Unavailable: <backend/check + reason, or none>
Live station: <host> metadata PASS; cancellation PASS (<ms>), or not requested
Report: dist/reports/audio-hardware-report.json
```

Do not include personal home or temporary paths, local checkout locations,
machine-specific usernames, full stream URLs, station credentials, tokens or
cookies in the recorded result. The report file under `dist/reports/` is
ignored by Git; attach or summarize only the sanitized contents if a release
record needs them.
