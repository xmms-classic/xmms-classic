#!/usr/bin/env python3
"""Opt-in real audio hardware and live radio release validation.

This tool is deliberately outside automated CI: it plays audible clips on a
real ALSA or PipeWire-backed ALSA device and may open an explicitly requested
public station URL. Automated tests exercise only --help, --list-checks,
--dry-run and stubbed launchers.
"""
from __future__ import annotations

import argparse
import array
import datetime
import hashlib
import json
import math
import os
import pwd
import re
import shutil
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import time
import urllib.parse
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
VERSION = (ROOT / "VERSION").read_text(encoding="utf-8").strip()
SCHEMA = "xmms-audio-hardware-v1"
DEFAULT_REPORT = "dist/reports/audio-hardware-report.json"
CLIP_RATE = 48000
CLIP_CHANNELS = 2
SHORT_SECONDS = 1.5
ORDINARY_SECONDS = 5.0
CHECK_NAMES = [
    "short_clip",
    "ordinary_clip",
    "playlist_advance_after_drain",
    "pause",
    "seek",
    "stop",
]
LIVE_CHECK_NAMES = ["station_metadata", "station_cancellation"]

# Values from libxmms/ctrlproto.h. The wire protocol is add-only.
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
PROTOCOL_VERSION = 1

GLIBC_BUNDLED = (
    "libc.so.6",
    "libm.so.6",
    "libpthread.so.0",
    "libdl.so.2",
    "librt.so.1",
    "libresolv.so.2",
    "libutil.so.1",
    "libanl.so.1",
    "libBrokenLocale.so.1",
    "libmvec.so.1",
    "libnsl.so.1",
    "libthread_db.so.1",
    "libnss_compat.so.2",
    "libnss_dns.so.2",
    "libnss_files.so.2",
    "libnss_hesiod.so.2",
)


class UsageError(Exception):
    pass


class CheckError(Exception):
    pass


def utcnow() -> str:
    return datetime.datetime.now(datetime.timezone.utc).strftime(
        "%Y-%m-%dT%H:%M:%SZ"
    )


def first_line(text: str) -> str:
    for line in (text or "").splitlines():
        line = line.strip()
        if line:
            return line
    return ""


def run_capture(
    argv: list[str],
    *,
    env: dict[str, str] | None = None,
    cwd: str | None = None,
    timeout: float = 10.0,
) -> tuple[int, str]:
    try:
        completed = subprocess.run(
            argv,
            env=env,
            cwd=cwd,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
            errors="replace",
            timeout=timeout,
        )
        return completed.returncode, completed.stdout.strip()
    except subprocess.TimeoutExpired as exc:
        output = exc.stdout or ""
        if isinstance(output, bytes):
            output = output.decode("utf-8", "replace")
        return 124, output.strip()
    except OSError:
        return 127, ""


def sanitize_station_url(raw: str) -> str:
    if not raw or any(ch.isspace() or ord(ch) < 32 for ch in raw):
        raise UsageError(
            "live station URL must be an explicit http:// or https:// URL"
        )
    parts = urllib.parse.urlsplit(raw)
    if parts.scheme not in ("http", "https") or not parts.hostname:
        raise UsageError(
            "live station URL must be an explicit http:// or https:// URL"
        )
    host = parts.hostname
    if ":" in host and not host.startswith("["):
        host = f"[{host}]"
    port = f":{parts.port}" if parts.port else ""
    return f"{parts.scheme}://{host}{port}"


def sanitize_text(
    text: str, *, paths_to_redact: list[str] | None = None, raw_url: str | None = None
) -> str:
    value = text or ""
    for path in sorted(
        {p for p in (paths_to_redact or []) if p and len(p) > 1},
        key=len,
        reverse=True,
    ):
        value = value.replace(path, "<path>")
    home = str(Path.home())
    if home and len(home) > 1:
        value = value.replace(home, "$HOME")
    if raw_url:
        try:
            value = value.replace(raw_url, sanitize_station_url(raw_url))
        except UsageError:
            value = value.replace(raw_url, "<station>")
    value = re.sub(r"(https?://)[^/\s@]+@", r"\1", value)
    return re.sub(r"[\x00-\x08\x0b-\x1f\x7f]", "?", value)


def make_clip(path: Path, seconds: float, frequency: float, amplitude: int) -> None:
    frames = int(round(CLIP_RATE * seconds))
    samples = array.array("h")
    for i in range(frames):
        value = int(
            amplitude
            * 0.6
            * math.sin(2.0 * math.pi * frequency * i / CLIP_RATE)
        )
        samples.append(value)
        samples.append(value)
    with wave.open(str(path), "wb") as wav:
        wav.setnchannels(CLIP_CHANNELS)
        wav.setsampwidth(2)
        wav.setframerate(CLIP_RATE)
        wav.writeframes(samples.tobytes())


def write_config(user_dir: Path, device: str) -> None:
    user_dir.mkdir(parents=True, exist_ok=True)
    (user_dir / "config").write_text(
        "\n".join(
            [
                "[xmms]",
                "player_visible=TRUE",
                "playlist_visible=FALSE",
                "equalizer_visible=FALSE",
                "skin_autoscale=FALSE",
                "no_playlist_advance=FALSE",
                "shuffle=FALSE",
                "repeat=FALSE",
                "get_info_on_load=FALSE",
                "get_info_on_demand=FALSE",
                "playlist_position=0",
                "",
                "[ALSA]",
                f"pcm_device={device}",
                "soft_volume=FALSE",
                "volume_left=100",
                "volume_right=100",
                "debug=TRUE",
                "",
            ]
        ),
        encoding="utf-8",
    )


def write_playlist(user_dir: Path, entries: list[str]) -> None:
    user_dir.mkdir(parents=True, exist_ok=True)
    (user_dir / "xmms.m3u").write_text(
        "".join(f"{entry}\n" for entry in entries), encoding="utf-8"
    )


def parse_aplay_list(output: str) -> dict[str, str]:
    devices: dict[str, str] = {}
    current: str | None = None
    for raw in output.splitlines():
        if not raw.strip():
            continue
        if not raw[0].isspace() and not raw.startswith("#"):
            current = raw.strip()
            devices[current] = ""
        elif current is not None:
            description = raw.strip()
            devices[current] = (
                f"{devices[current]} {description}".strip()
                if devices[current]
                else description
            )
    return devices


def asound_cards() -> list[str]:
    try:
        text = Path("/proc/asound/cards").read_text(
            encoding="utf-8", errors="replace"
        )
    except OSError:
        return []
    cards = []
    for line in text.splitlines():
        if re.match(r"^\s*\d+\s+\[", line):
            cards.append(line.strip())
    return cards


def alsa_default_is_pipewire() -> bool:
    for path in (
        Path("/usr/share/alsa/alsa.conf.d/99-pipewire-default.conf"),
        Path("/etc/asound.conf"),
        Path.home() / ".asoundrc",
    ):
        try:
            text = path.read_text(encoding="utf-8", errors="replace")
        except OSError:
            continue
        if re.search(
            r"pcm\.!default\s*\{[^}]*\btype\s+pipewire\b",
            text,
            re.IGNORECASE | re.DOTALL,
        ):
            return True
    return False


def probe_alsa(device: str) -> dict:
    info: dict = {
        "name": "alsa",
        "requested_device": device,
        "versions": {},
        "available": False,
        "reason": None,
        "device_description": None,
    }
    rc, out = run_capture(["aplay", "--version"])
    if rc == 0 and out:
        info["versions"]["aplay"] = first_line(out)
    rc, out = run_capture(["pkg-config", "--modversion", "alsa"])
    if rc == 0 and out:
        info["versions"]["alsa_pkg_config"] = first_line(out)
    try:
        kernel = Path("/proc/asound/version").read_text(
            encoding="utf-8", errors="replace"
        )
        if first_line(kernel):
            info["versions"]["asound_kernel_module"] = first_line(kernel)
    except OSError:
        pass

    if shutil.which("aplay") is None:
        info["reason"] = "aplay is unavailable; cannot probe ALSA devices"
        return info
    rc, out = run_capture(["aplay", "-L"])
    if rc != 0:
        info["reason"] = "aplay -L failed; cannot probe ALSA devices"
        return info
    devices = parse_aplay_list(out)
    description = devices.get(device)
    if description is None and re.match(r"^(?:plughw|hw):\d+", device):
        cards = asound_cards()
        match = re.match(r"^(?:plughw|hw):(\d+)", device)
        if match and any(
            re.match(rf"^\s*{re.escape(match.group(1))}\s+\[", card)
            for card in cards
        ):
            description = f"card {match.group(1)}"
    if description is None:
        info["reason"] = f"ALSA device {device!r} was not found by aplay -L"
        return info
    info["device_description"] = description
    info["available"] = True
    return info


def probe_pipewire(device: str) -> dict:
    info: dict = {
        "name": "pipewire",
        "requested_device": device,
        "versions": {},
        "available": False,
        "reason": None,
        "device_description": None,
    }
    for tool, key in (
        ("pipewire", "pipewire"),
        ("pipewire-pulse", "pipewire_pulse"),
        ("pulseaudio", "pulseaudio"),
        ("pactl", "pactl"),
        ("wpctl", "wpctl"),
    ):
        rc, out = run_capture([tool, "--version"])
        if rc == 0 and out:
            info["versions"][key] = first_line(out)
    rc, out = run_capture(["pkg-config", "--modversion", "alsa"])
    if rc == 0 and out:
        info["versions"]["alsa_pkg_config"] = first_line(out)

    if shutil.which("aplay") is None:
        info["reason"] = "aplay is unavailable; cannot probe ALSA devices"
        return info
    rc, out = run_capture(["aplay", "-L"])
    if rc != 0:
        info["reason"] = "aplay -L failed; cannot probe ALSA devices"
        return info
    devices = parse_aplay_list(out)
    if device not in devices:
        info["reason"] = f"ALSA device {device!r} was not found by aplay -L"
        return info
    info["device_description"] = devices[device]

    default_description = devices.get("default", "").lower()
    device_is_pipewire = "pipewire" in device.lower()
    default_is_pipewire = (
        "pipewire" in default_description
        or device_is_pipewire
        or (device == "default" and alsa_default_is_pipewire())
    )
    if not default_is_pipewire:
        info["reason"] = (
            "ALSA default is not PipeWire-backed; pass --pipewire-device pipewire "
            "or select the host PipeWire ALSA default"
        )
        return info

    server_name = ""
    server_version = ""
    server_ok = False
    if shutil.which("wpctl"):
        rc, out = run_capture(["wpctl", "status"])
        server_ok = rc == 0 and "pipewire" in out.lower()
    if not server_ok and shutil.which("pactl"):
        rc, out = run_capture(["pactl", "info"])
        if rc == 0:
            for line in out.splitlines():
                if line.startswith("Server Name:"):
                    server_name = line.split(":", 1)[1].strip()
                elif line.startswith("Server Version:"):
                    server_version = line.split(":", 1)[1].strip()
            server_ok = "pipewire" in server_name.lower()
    if server_name:
        info["server_name"] = server_name
    if server_version:
        info["server_version"] = server_version
    if not server_ok:
        info["reason"] = "PipeWire server is not reachable"
        return info
    info["available"] = True
    return info


def probe_backends(args: argparse.Namespace) -> dict:
    return {
        "alsa": probe_alsa(args.alsa_device),
        "pipewire": probe_pipewire(args.pipewire_device),
    }


def control_header(cmd: int, data: bytes) -> bytes:
    return struct.pack("<HHI", PROTOCOL_VERSION, cmd, len(data)) + data


def recv_exact(sock: socket.socket, count: int) -> bytes:
    chunks = []
    left = count
    while left > 0:
        chunk = sock.recv(left)
        if not chunk:
            raise CheckError("control socket closed unexpectedly")
        chunks.append(chunk)
        left -= len(chunk)
    return b"".join(chunks)


def recv_frame(sock: socket.socket) -> bytes:
    header = recv_exact(sock, 8)
    version, length = struct.unpack("<H2xI", header)
    if version != PROTOCOL_VERSION:
        raise CheckError(f"unexpected control protocol version {version}")
    return recv_exact(sock, length) if length else b""


class ControlClient:
    def __init__(self, env: dict[str, str], *, abstract: bool = False) -> None:
        self.tmpdir = env.get("TMPDIR", "/tmp")
        try:
            self.user = pwd.getpwuid(os.getuid()).pw_name
        except KeyError:
            self.user = env.get("USER", "user")
        self.abstract = abstract
        self.instance = env.get("SNAP_INSTANCE_NAME", "xmms-classic")

    def address(self) -> str:
        if self.abstract:
            return f"\0snap.{self.instance}.xmms_{self.user}.0"
        return os.path.join(self.tmpdir, f"xmms_{self.user}.0")

    def request(
        self,
        cmd: int,
        data: bytes = b"",
        *,
        expect_reply: bool = False,
        timeout: float = 3.0,
    ) -> bytes:
        sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        try:
            sock.settimeout(timeout)
            sock.connect(self.address())
            sock.sendall(control_header(cmd, data))
            first = recv_frame(sock)
            if expect_reply:
                recv_frame(sock)
                return first
            return b""
        except OSError as exc:
            raise CheckError(f"control socket error: {exc}") from exc
        finally:
            sock.close()

    def command(self, cmd: int, data: bytes = b"", *, timeout: float = 3.0) -> None:
        self.request(cmd, data, expect_reply=False, timeout=timeout)

    def get_int(self, cmd: int) -> int:
        reply = self.request(cmd, expect_reply=True)
        if len(reply) < 4:
            raise CheckError("control getter returned no integer")
        return struct.unpack("<i", reply[:4])[0]

    def get_string(self, cmd: int, pos: int | None = None) -> str:
        data = struct.pack("<I", pos) if pos is not None else b""
        reply = self.request(cmd, data, expect_reply=True)
        return reply.split(b"\0", 1)[0].decode("utf-8", "replace")

    def ping(self, timeout: float = 0.5) -> bool:
        try:
            self.command(CMD_PING, timeout=timeout)
            return True
        except CheckError:
            return False


class Target:
    def __init__(
        self,
        kind: str,
        label: str,
        launcher: Path | None,
        stage: Path | None = None,
        artifact_name: str | None = None,
        artifact_sha256: str | None = None,
    ) -> None:
        self.kind = kind
        self.label = label
        self.launcher = launcher
        self.stage = stage
        self.artifact_name = artifact_name
        self.artifact_sha256 = artifact_sha256

    def report_entry(self) -> dict:
        entry = {"kind": self.kind, "label": self.label}
        if self.artifact_name:
            entry["artifact"] = self.artifact_name
        if self.artifact_sha256:
            entry["sha256"] = self.artifact_sha256
        return entry


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def find_stage_launcher(stage: Path) -> tuple[Path, str]:
    for relative, kind in (
        ("AppRun", "appimage"),
        ("bin/xmms-launcher", "snap"),
        ("usr/bin/xmms-classic", "deb"),
    ):
        candidate = stage / relative
        if candidate.is_file() and os.access(candidate, os.X_OK):
            return candidate, kind
    raise UsageError(
        f"no packaged launcher found under stage directory: {stage.name}"
    )


def stage_snap_cache_repairs(stage: Path) -> None:
    for relative in (
        "usr/lib/x86_64-linux-gnu/gdk-pixbuf-2.0/2.10.0/loaders.cache",
        "etc/fonts/fonts.conf",
        "usr/lib/x86_64-linux-gnu/gio/modules/giomodule.cache",
    ):
        path = stage / relative
        if path.is_file():
            try:
                text = path.read_text(encoding="utf-8", errors="replace")
            except OSError:
                continue
            path.write_text(
                text.replace("/snap/xmms-classic/current", str(stage)),
                encoding="utf-8",
            )
    for name in GLIBC_BUNDLED:
        for directory in (
            stage / "usr/lib/x86_64-linux-gnu",
            stage / "usr/lib",
        ):
            try:
                (directory / name).unlink()
            except OSError:
                pass
    for loader in (
        stage / "usr/lib64/ld-linux-x86-64.so.2",
        stage / "usr/lib/x86_64-linux-gnu/ld-linux-x86-64.so.2",
    ):
        try:
            loader.unlink()
        except OSError:
            pass


def stage_artifact(artifact: Path, work: Path) -> Target:
    name = artifact.name
    if name.endswith(".deb"):
        stage = work / "stage-deb"
        stage.mkdir()
        rc, out = run_capture(["dpkg-deb", "-x", str(artifact), str(stage)], timeout=120)
        if rc != 0:
            raise UsageError(f"could not extract Debian package: {first_line(out)}")
        launcher, _ = find_stage_launcher(stage)
        return Target(
            "deb",
            "deb",
            launcher,
            stage,
            artifact_name=name,
            artifact_sha256=sha256_file(artifact),
        )
    if name.endswith(".AppImage"):
        extract = work / "appimage-extract"
        extract.mkdir()
        rc, out = run_capture(
            [str(artifact), "--appimage-extract"],
            cwd=str(extract),
            timeout=120,
        )
        stage = extract / "squashfs-root"
        if rc != 0 or not stage.is_dir():
            raise UsageError(
                f"could not extract AppImage: {first_line(out) or 'no squashfs-root'}"
            )
        launcher, _ = find_stage_launcher(stage)
        return Target(
            "appimage",
            "appimage",
            launcher,
            stage,
            artifact_name=name,
            artifact_sha256=sha256_file(artifact),
        )
    if name.endswith(".snap"):
        stage = work / "stage-snap"
        rc, out = run_capture(
            ["unsquashfs", "-no-progress", "-d", str(stage), str(artifact)],
            timeout=120,
        )
        if rc != 0:
            raise UsageError(f"could not extract Snap: {first_line(out)}")
        stage_snap_cache_repairs(stage)
        launcher, _ = find_stage_launcher(stage)
        return Target(
            "snap",
            "snap",
            launcher,
            stage,
            artifact_name=name,
            artifact_sha256=sha256_file(artifact),
        )
    raise UsageError(f"unsupported packaged artifact suffix: {name}")


def discover_format(fmt: str) -> Path:
    patterns = {
        "deb": f"dist/deb/xmms-classic_{VERSION}*.deb",
        "appimage": f"dist/appimage/xmms-classic_{VERSION}_*.AppImage",
        "snap": f"dist/snap/xmms-classic_{VERSION}_*.snap",
    }
    matches = sorted(ROOT.glob(patterns[fmt]))
    if fmt == "deb":
        matches = [p for p in matches if "xmms-classic-dev" not in p.name]
    if len(matches) != 1:
        raise UsageError(
            f"expected one {fmt} artifact matching {patterns[fmt]}, found {len(matches)}; "
            "run `just package all` or pass --artifact/--stage/--launcher"
        )
    return matches[0]


def infer_launcher_kind(launcher: Path) -> str:
    text = str(launcher)
    if launcher.name == "AppRun" or launcher.name.endswith(".AppImage"):
        return "appimage"
    if (
        launcher.name == "xmms-launcher"
        or text.startswith("/snap/")
        or "/snap/" in text
    ):
        return "snap"
    if launcher.name == "xmms-classic":
        return "launcher"
    return "launcher"


def resolve_targets(args: argparse.Namespace, work: Path) -> list[Target]:
    selectors = [
        bool(args.artifact),
        bool(args.stage),
        bool(args.launcher),
        bool(args.format),
    ]
    if sum(selectors) > 1:
        raise UsageError(
            "choose one target selector: --format, --artifact, --stage or --launcher"
        )
    if args.stage:
        stage = Path(args.stage).resolve()
        if not stage.is_dir():
            raise UsageError(f"stage directory not found: {args.stage}")
        launcher, kind = find_stage_launcher(stage)
        return [Target(kind, kind, launcher, stage)]
    if args.launcher:
        launcher = Path(args.launcher).resolve()
        if not launcher.is_file() or not os.access(launcher, os.X_OK):
            raise UsageError(f"launcher is not executable: {args.launcher}")
        kind = infer_launcher_kind(launcher)
        return [Target(kind, "launcher", launcher)]
    if args.artifact:
        targets = []
        for raw in args.artifact:
            artifact = Path(raw).resolve()
            if not artifact.is_file():
                raise UsageError(f"artifact not found: {raw}")
            work_sub = Path(tempfile.mkdtemp(prefix="artifact-", dir=work))
            targets.append(stage_artifact(artifact, work_sub))
        return targets
    if args.format:
        formats = (
            ["deb", "appimage", "snap"]
            if args.format == "all"
            else [args.format]
        )
        targets = []
        for fmt in formats:
            artifact = discover_format(fmt)
            work_sub = Path(tempfile.mkdtemp(prefix=f"{fmt}-", dir=work))
            targets.append(stage_artifact(artifact, work_sub))
        return targets
    discovered = []
    for fmt in ("deb", "appimage", "snap"):
        try:
            artifact = discover_format(fmt)
        except UsageError:
            continue
        work_sub = Path(tempfile.mkdtemp(prefix=f"{fmt}-", dir=work))
        discovered.append(stage_artifact(artifact, work_sub))
    if not discovered:
        raise UsageError(
            "no packaged release artifacts found under dist/; run "
            "`just package all` or pass --artifact, --stage or --launcher"
        )
    return discovered


def dry_run_targets(args: argparse.Namespace) -> list[Target]:
    if args.stage:
        stage = Path(args.stage).resolve()
        if not stage.is_dir():
            raise UsageError(f"stage directory not found: {args.stage}")
        launcher, kind = find_stage_launcher(stage)
        return [Target(kind, kind, launcher, stage)]
    if args.launcher:
        launcher = Path(args.launcher).resolve()
        if not launcher.is_file() or not os.access(launcher, os.X_OK):
            raise UsageError(f"launcher is not executable: {args.launcher}")
        return [Target(infer_launcher_kind(launcher), "launcher", launcher)]
    if args.artifact:
        targets = []
        for raw in args.artifact:
            artifact = Path(raw).resolve()
            if not artifact.is_file():
                raise UsageError(f"artifact not found: {raw}")
            name = artifact.name
            if name.endswith(".deb"):
                kind = "deb"
            elif name.endswith(".AppImage"):
                kind = "appimage"
            elif name.endswith(".snap"):
                kind = "snap"
            else:
                raise UsageError(f"unsupported packaged artifact suffix: {name}")
            targets.append(
                Target(
                    kind,
                    kind,
                    None,
                    artifact_name=name,
                    artifact_sha256=sha256_file(artifact),
                )
            )
        return targets
    if args.format:
        formats = (
            ["deb", "appimage", "snap"]
            if args.format == "all"
            else [args.format]
        )
        targets = []
        for fmt in formats:
            artifact = discover_format(fmt)
            targets.append(
                Target(
                    fmt,
                    fmt,
                    None,
                    artifact_name=artifact.name,
                    artifact_sha256=sha256_file(artifact),
                )
            )
        return targets
    discovered = []
    for fmt in ("deb", "appimage", "snap"):
        try:
            artifact = discover_format(fmt)
        except UsageError:
            continue
        discovered.append(
            Target(
                fmt,
                fmt,
                None,
                artifact_name=artifact.name,
                artifact_sha256=sha256_file(artifact),
            )
        )
    if not discovered:
        raise UsageError(
            "no packaged release artifacts found under dist/; run "
            "`just package all` or pass --artifact, --stage or --launcher"
        )
    return discovered


def stage_layout_env(target: Target, env: dict[str, str]) -> None:
    stage = target.stage
    if stage is None:
        return
    candidates = list(sorted(stage.glob("usr/lib/*/xmms")))
    candidates.append(stage / "usr/lib/xmms")
    for candidate in candidates:
        if candidate.is_dir():
            env["XMMS_PLUGIN_DIR"] = str(candidate)
            break
    for key, relative in (
        ("XMMS_DATA_DIR", "usr/share/xmms"),
        ("XMMS_LOCALE_DIR", "usr/share/locale"),
    ):
        candidate = stage / relative
        if candidate.is_dir():
            env[key] = str(candidate)
    lib_dirs = []
    for relative in (
        "usr/lib/x86_64-linux-gnu",
        "usr/lib/aarch64-linux-gnu",
        "usr/lib",
    ):
        candidate = stage / relative
        if candidate.is_dir():
            lib_dirs.append(str(candidate))
    if lib_dirs:
        existing = env.get("LD_LIBRARY_PATH", "")
        env["LD_LIBRARY_PATH"] = ":".join(
            lib_dirs + ([existing] if existing else [])
        )
    if target.kind == "snap":
        env["SNAP"] = str(stage)
        env["SNAP_INSTANCE_NAME"] = "xmms-classic"
        env["LD_LIBRARY_PATH"] = ":".join(
            [str(stage / "usr/lib/x86_64-linux-gnu")]
            + ([env["LD_LIBRARY_PATH"]] if env.get("LD_LIBRARY_PATH") else [])
        )


def build_run_env(target: Target, work: Path, device: str) -> dict[str, str]:
    env = os.environ.copy()
    for key in (
        "XMMS_SOCKET_ABSTRACT",
        "XMMS_PLUGIN_DIR",
        "XMMS_DATA_DIR",
        "XMMS_LOCALE_DIR",
        "XMMS_FONT_PATH",
        "LD_LIBRARY_PATH",
        "GDK_PIXBUF_MODULE_FILE",
        "FONTCONFIG_FILE",
        "GIO_MODULE_DIR",
        "GSETTINGS_SCHEMA_DIR",
        "ALSA_CONFIG_PATH",
        "ALSA_CONFIG_DIR",
        "ALSA_PLUGIN_DIR",
    ):
        env.pop(key, None)
    env["HOME"] = str(work / "h")
    env["TMPDIR"] = str(work / "t")
    env["XDG_CONFIG_HOME"] = str(work / "c")
    env["XDG_CACHE_HOME"] = str(work / "k")
    env["XDG_DATA_HOME"] = str(work / "d")
    env["XMMS_USER_DIR"] = str(work / "u")
    env["GTK_A11Y"] = "none"
    env["LC_ALL"] = "C.UTF-8"
    env["MALLOC_PERTURB_"] = "0"
    if target.kind == "snap":
        common = work / "sc"
        env["SNAP"] = str(target.stage) if target.stage else env.get("SNAP", "")
        env["SNAP_USER_COMMON"] = str(common)
        env["SNAP_USER_DATA"] = str(work / "sd")
        env["SNAP_REAL_HOME"] = str(work / "h")
        env["SNAP_INSTANCE_NAME"] = "xmms-classic"
        env["XMMS_USER_DIR"] = str(common / ".xmms")
    for directory in (
        Path(env["HOME"]),
        Path(env["TMPDIR"]),
        Path(env["XDG_CONFIG_HOME"]),
        Path(env["XDG_CACHE_HOME"]),
        Path(env["XDG_DATA_HOME"]),
        Path(env["XMMS_USER_DIR"]),
    ):
        directory.mkdir(parents=True, exist_ok=True)
    if target.kind == "snap":
        Path(env["SNAP_USER_DATA"]).mkdir(parents=True, exist_ok=True)
    stage_layout_env(target, env)
    write_config(Path(env["XMMS_USER_DIR"]), device)
    fallback = Path(env["HOME"]) / ".xmms"
    if fallback != Path(env["XMMS_USER_DIR"]):
        write_config(fallback, device)
    return env


class PlayerSession:
    def __init__(
        self,
        target: Target,
        env: dict[str, str],
        log_path: Path,
        *,
        abstract: bool,
        startup_timeout: float = 20.0,
    ) -> None:
        self.target = target
        self.env = env
        self.log_path = log_path
        self.control = ControlClient(env, abstract=abstract)
        self.abstract = abstract
        self.startup_timeout = startup_timeout
        self.proc: subprocess.Popen | None = None
        self.log_handle = None

    def __enter__(self) -> "PlayerSession":
        launcher = self.target.launcher
        if launcher is None or not launcher.exists():
            raise CheckError("packaged launcher is unavailable")
        xvfb = shutil.which("xvfb-run", path=self.env.get("PATH"))
        if xvfb:
            argv = [xvfb, "-a", str(launcher)]
        elif self.env.get("DISPLAY"):
            argv = [str(launcher)]
        else:
            raise CheckError("no DISPLAY and xvfb-run is unavailable")
        self.log_handle = self.log_path.open("wb")
        try:
            self.proc = subprocess.Popen(
                argv,
                env=self.env,
                stdout=self.log_handle,
                stderr=subprocess.STDOUT,
                start_new_session=True,
            )
        except OSError as exc:
            self.log_handle.close()
            self.log_handle = None
            raise CheckError(f"could not start packaged launcher: {exc}") from exc
        deadline = time.monotonic() + self.startup_timeout
        while time.monotonic() < deadline:
            if self.proc.poll() is not None:
                status = self.proc.returncode
                self.close()
                tail = ""
                try:
                    tail = sanitize_text(
                        self.log_path.read_text(
                            encoding="utf-8", errors="replace"
                        )[:400]
                    )
                except OSError:
                    pass
                detail = (
                    f"player exited with status {status} before the control "
                    "socket started"
                )
                if tail:
                    lines = [line for line in tail.splitlines() if line.strip()]
                    if lines:
                        detail += f": {lines[-1]}"
                raise CheckError(detail)
            if self.control.ping():
                return self
            time.sleep(0.1)
        self.close()
        raise CheckError("timed out waiting for the player control socket")

    def __exit__(self, exc_type, exc, tb) -> None:
        self.close()

    def close(self) -> None:
        if self.proc is not None:
            try:
                self.control.command(CMD_QUIT, timeout=1.0)
            except CheckError:
                pass
            try:
                self.proc.wait(timeout=2.0)
            except subprocess.TimeoutExpired:
                try:
                    os.killpg(self.proc.pid, signal.SIGTERM)
                except OSError:
                    pass
                try:
                    self.proc.wait(timeout=1.5)
                except subprocess.TimeoutExpired:
                    try:
                        os.killpg(self.proc.pid, signal.SIGKILL)
                    except OSError:
                        pass
                    try:
                        self.proc.wait(timeout=1.0)
                    except subprocess.TimeoutExpired:
                        pass
            self.proc = None
        if self.log_handle is not None:
            self.log_handle.close()
            self.log_handle = None

    def playing(self) -> bool:
        return bool(self.control.get_int(CMD_IS_PLAYING))

    def paused(self) -> bool:
        return bool(self.control.get_int(CMD_IS_PAUSED))

    def position(self) -> int:
        return self.control.get_int(CMD_GET_PLAYLIST_POS)

    def time_ms(self) -> int:
        return self.control.get_int(CMD_GET_OUTPUT_TIME)

    def set_position(self, pos: int) -> None:
        self.control.command(CMD_SET_PLAYLIST_POS, struct.pack("<I", pos))

    def play(self) -> None:
        self.control.command(CMD_PLAY)

    def pause_command(self) -> None:
        self.control.command(CMD_PAUSE)

    def stop(self) -> None:
        self.control.command(CMD_STOP)

    def seek_ms(self, value: int) -> None:
        self.control.command(CMD_JUMP_TO_TIME, struct.pack("<I", value))


def wait_until(predicate, timeout: float, interval: float = 0.05) -> bool:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        try:
            if predicate():
                return True
        except CheckError:
            raise
        time.sleep(interval)
    return False


class Reporter:
    def __init__(self) -> None:
        self.results: list[dict] = []

    def add(
        self,
        target: Target,
        backend: str,
        check: str,
        status: str,
        detail: str | None = None,
        **extra,
    ) -> None:
        entry = {
            "target": target.label,
            "backend": backend,
            "check": check,
            "status": status,
        }
        if detail:
            entry["detail"] = detail
        for key, value in extra.items():
            if value is not None:
                entry[key] = value
        self.results.append(entry)

    def record_unavailable(
        self,
        target: Target,
        backend: str,
        reason: str,
        *,
        live_station: bool,
        station: str | None,
    ) -> None:
        status = "unavailable"
        for check in CHECK_NAMES:
            self.add(target, backend, check, status, reason)
        if live_station:
            for check in LIVE_CHECK_NAMES:
                self.add(
                    target,
                    backend,
                    check,
                    status,
                    reason,
                    station=station,
                )


def run_playback_checks(
    target: Target,
    backend: str,
    device: str,
    base_work: Path,
    reporter: Reporter,
    *,
    dry_run: bool,
    paths_to_redact: list[str],
) -> None:
    if dry_run:
        for check in CHECK_NAMES:
            reporter.add(target, backend, check, "planned")
        return
    work = Path(tempfile.mkdtemp(prefix="p-", dir=base_work))
    short_clip = work / "short.wav"
    ordinary_clip = work / "ordinary.wav"
    make_clip(short_clip, SHORT_SECONDS, 440.0, 6000)
    make_clip(ordinary_clip, ORDINARY_SECONDS, 660.0, 6000)
    env = build_run_env(target, work, device)
    write_playlist(Path(env["XMMS_USER_DIR"]), [str(short_clip), str(ordinary_clip)])
    fallback = Path(env["HOME"]) / ".xmms"
    if fallback != Path(env["XMMS_USER_DIR"]):
        write_playlist(fallback, [str(short_clip), str(ordinary_clip)])
    log_path = work / "player.log"
    abstract = target.kind == "snap"

    def note(check: str, status: str, detail: str | None = None, **extra) -> None:
        reporter.add(
            target,
            backend,
            check,
            status,
            sanitize_text(detail, paths_to_redact=paths_to_redact)
            if detail
            else None,
            **extra,
        )

    try:
        with PlayerSession(target, env, log_path, abstract=abstract) as player:
            def run_check(name: str, function) -> None:
                started = time.monotonic()
                try:
                    extra = function(player) or {}
                    note(
                        name,
                        "passed",
                        duration_ms=int((time.monotonic() - started) * 1000),
                        **extra,
                    )
                except (CheckError, OSError, ValueError) as exc:
                    try:
                        player.stop()
                    except CheckError:
                        pass
                    note(
                        name,
                        "failed",
                        f"{exc}",
                        duration_ms=int((time.monotonic() - started) * 1000),
                    )

            def check_short(player: PlayerSession) -> dict:
                player.set_position(0)
                player.play()
                if not wait_until(
                    lambda: player.playing() and player.time_ms() > 0, 8.0
                ):
                    raise CheckError("short clip did not start advancing")
                observed = player.time_ms()
                if observed > int(SHORT_SECONDS * 1000) + 1500:
                    raise CheckError(f"short clip reported time {observed} ms")
                player.stop()
                if not wait_until(lambda: not player.playing(), 3.0):
                    raise CheckError("short clip did not stop")
                return {"observed_time_ms": observed}

            def check_ordinary(player: PlayerSession) -> dict:
                player.set_position(1)
                player.play()
                if not wait_until(
                    lambda: player.playing() and player.time_ms() > 0, 8.0
                ):
                    raise CheckError("ordinary clip did not start advancing")
                observed = player.time_ms()
                if observed > int(ORDINARY_SECONDS * 1000) + 1500:
                    raise CheckError(f"ordinary clip reported time {observed} ms")
                player.stop()
                if not wait_until(lambda: not player.playing(), 3.0):
                    raise CheckError("ordinary clip did not stop")
                return {"observed_time_ms": observed}

            def check_advance(player: PlayerSession) -> dict:
                player.set_position(0)
                player.play()
                started = time.monotonic()
                if not wait_until(
                    lambda: player.position() == 1 and player.playing(),
                    SHORT_SECONDS + 8.0,
                ):
                    raise CheckError(
                        "playlist did not advance after the short clip drained"
                    )
                if not wait_until(lambda: player.time_ms() > 0, 5.0):
                    raise CheckError("advanced playlist entry did not begin playing")
                elapsed = int((time.monotonic() - started) * 1000)
                player.stop()
                if not wait_until(lambda: not player.playing(), 3.0):
                    raise CheckError("advanced playlist entry did not stop")
                return {"position": 1, "advance_ms": elapsed}

            def check_pause(player: PlayerSession) -> dict:
                player.set_position(1)
                player.play()
                if not wait_until(
                    lambda: player.playing() and player.time_ms() > 300, 8.0
                ):
                    raise CheckError("ordinary clip did not start before pause")
                player.pause_command()
                if not wait_until(lambda: player.paused(), 3.0):
                    raise CheckError("pause state was not reported")
                frozen = player.time_ms()
                time.sleep(0.7)
                after = player.time_ms()
                if abs(after - frozen) > 350:
                    raise CheckError(
                        f"time advanced while paused ({frozen} -> {after} ms)"
                    )
                player.pause_command()
                if not wait_until(lambda: not player.paused(), 3.0):
                    raise CheckError("playback did not resume from pause")
                if not wait_until(lambda: player.time_ms() >= after + 150, 4.0):
                    raise CheckError("time did not advance after resuming pause")
                player.stop()
                if not wait_until(lambda: not player.playing(), 3.0):
                    raise CheckError("paused clip did not stop")
                return {"frozen_time_ms": frozen, "resumed_time_ms": player.time_ms()}

            def check_seek(player: PlayerSession) -> dict:
                player.set_position(1)
                player.play()
                if not wait_until(
                    lambda: player.playing() and player.time_ms() > 300, 8.0
                ):
                    raise CheckError("ordinary clip did not start before seek")
                player.seek_ms(3000)
                if not wait_until(
                    lambda: 2500 <= player.time_ms() <= 4500, 6.0
                ):
                    raise CheckError(
                        f"seek to 3000 ms landed at {player.time_ms()} ms"
                    )
                observed = player.time_ms()
                player.stop()
                if not wait_until(lambda: not player.playing(), 3.0):
                    raise CheckError("seeked clip did not stop")
                return {"seek_target_ms": 3000, "observed_time_ms": observed}

            def check_stop(player: PlayerSession) -> dict:
                player.set_position(1)
                player.play()
                if not wait_until(
                    lambda: player.playing() and player.time_ms() > 0, 8.0
                ):
                    raise CheckError("ordinary clip did not start before stop")
                started = time.monotonic()
                player.stop()
                if not wait_until(lambda: not player.playing(), 3.0):
                    raise CheckError("stop did not clear playback state")
                if not wait_until(lambda: not player.paused(), 1.0):
                    raise CheckError("stop left the player paused")
                if not player.control.ping(timeout=1.0):
                    raise CheckError("player stopped responding after stop")
                return {
                    "stop_ms": int((time.monotonic() - started) * 1000),
                    "time_ms_after_stop": player.time_ms(),
                }

            run_check("short_clip", check_short)
            run_check("ordinary_clip", check_ordinary)
            run_check("playlist_advance_after_drain", check_advance)
            run_check("pause", check_pause)
            run_check("seek", check_seek)
            run_check("stop", check_stop)
    except CheckError as exc:
        for name in CHECK_NAMES:
            if not any(
                item["target"] == target.label
                and item["backend"] == backend
                and item["check"] == name
                for item in reporter.results
            ):
                note(name, "failed", f"{exc}")


def run_live_checks(
    target: Target,
    backend: str,
    device: str,
    station_url: str,
    station_safe: str,
    base_work: Path,
    reporter: Reporter,
    *,
    metadata_timeout: float,
    cancel_limit: float,
    paths_to_redact: list[str],
) -> None:
    def note(check: str, status: str, detail: str | None = None, **extra) -> None:
        reporter.add(
            target,
            backend,
            check,
            status,
            sanitize_text(
                detail,
                paths_to_redact=paths_to_redact,
                raw_url=station_url,
            )
            if detail
            else None,
            station=station_safe,
            **extra,
        )

    work = Path(tempfile.mkdtemp(prefix="l-", dir=base_work))
    env = build_run_env(target, work, device)
    playlist = [station_url]
    write_playlist(Path(env["XMMS_USER_DIR"]), playlist)
    fallback = Path(env["HOME"]) / ".xmms"
    if fallback != Path(env["XMMS_USER_DIR"]):
        write_playlist(fallback, playlist)
    log_path = work / "player.log"
    abstract = target.kind == "snap"

    try:
        with PlayerSession(target, env, log_path, abstract=abstract) as player:
            initial_title = ""
            try:
                initial_title = player.control.get_string(
                    CMD_GET_PLAYLIST_TITLE, 0
                )
            except CheckError:
                pass
            player.set_position(0)
            player.play()
            started = time.monotonic()
            observed_title = ""
            metadata_ok = False
            while time.monotonic() - started < metadata_timeout:
                try:
                    title = player.control.get_string(CMD_GET_PLAYLIST_TITLE, 0)
                except CheckError:
                    break
                if (
                    title
                    and title != initial_title
                    and title != station_url
                    and title != os.path.basename(
                        urllib.parse.urlsplit(station_url).path
                    )
                ):
                    observed_title = title
                    metadata_ok = True
                    break
                time.sleep(0.1)
            elapsed_ms = int((time.monotonic() - started) * 1000)
            if metadata_ok:
                safe_title = sanitize_text(
                    observed_title,
                    paths_to_redact=paths_to_redact,
                    raw_url=station_url,
                )[:160]
                note(
                    "station_metadata",
                    "passed",
                    observed_title=safe_title,
                    waited_ms=elapsed_ms,
                )
            else:
                note(
                    "station_metadata",
                    "failed",
                    f"no station metadata observed within {metadata_timeout:g} s",
                    waited_ms=elapsed_ms,
                )
            try:
                player.stop()
            except CheckError:
                pass
    except CheckError as exc:
        note("station_metadata", "failed", f"{exc}")

    cancel_work = Path(tempfile.mkdtemp(prefix="c-", dir=base_work))
    env = build_run_env(target, cancel_work, device)
    write_playlist(Path(env["XMMS_USER_DIR"]), playlist)
    fallback = Path(env["HOME"]) / ".xmms"
    if fallback != Path(env["XMMS_USER_DIR"]):
        write_playlist(fallback, playlist)
    try:
        with PlayerSession(
            target, env, cancel_work / "player.log", abstract=abstract
        ) as player:
            player.set_position(0)
            player.play()
            time.sleep(0.25)
            started = time.monotonic()
            player.stop()
            stopped = wait_until(lambda: not player.playing(), cancel_limit, 0.02)
            elapsed = (time.monotonic() - started) * 1000
            if not stopped:
                note(
                    "station_cancellation",
                    "failed",
                    f"stop did not cancel the station within {cancel_limit:g} s",
                    cancel_ms=int(round(elapsed)),
                )
            elif not player.control.ping(timeout=1.0):
                note(
                    "station_cancellation",
                    "failed",
                    "player stopped responding after cancelling the station",
                    cancel_ms=int(round(elapsed)),
                )
            else:
                note(
                    "station_cancellation",
                    "passed",
                    cancel_ms=int(round(elapsed)),
                )
    except CheckError as exc:
        note("station_cancellation", "failed", f"{exc}")


def parse_args(argv: list[str]) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        prog="audio-hardware.py",
        description=(
            "Release validation on real ALSA and PipeWire-backed ALSA audio "
            "hardware using packaged builds. Never run by automated CI; "
            "plays audible sound and opens a public stream only with "
            "--live-station or the separate test-radio-live recipe."
        ),
    )
    parser.add_argument(
        "--backend",
        choices=["both", "alsa", "pipewire"],
        default="both",
        help="audio backend(s) to validate (default: both)",
    )
    parser.add_argument(
        "--alsa-device",
        default=os.environ.get("XMMS_ALSA_DEVICE", "hw:0,0"),
        help="direct ALSA PCM device for the ALSA backend (default: hw:0,0)",
    )
    parser.add_argument(
        "--pipewire-device",
        default=os.environ.get("XMMS_PIPEWIRE_DEVICE", "default"),
        help="PipeWire-backed ALSA PCM device (default: default)",
    )
    parser.add_argument(
        "--format",
        choices=["deb", "appimage", "snap", "all"],
        help="select packaged artifact(s) under dist/ for the current VERSION",
    )
    parser.add_argument(
        "--artifact",
        action="append",
        default=[],
        metavar="PATH",
        help="packaged .deb, .AppImage or .snap artifact (repeatable)",
    )
    parser.add_argument(
        "--stage",
        metavar="DIR",
        help="extracted packaged stage directory",
    )
    parser.add_argument(
        "--launcher",
        metavar="PATH",
        help="explicit launcher executable (for local or installed-package checks)",
    )
    parser.add_argument(
        "--live-station",
        metavar="URL",
        help="explicit opt-in station URL; run station metadata and cancellation checks",
    )
    parser.add_argument(
        "--station-metadata-timeout",
        type=float,
        default=20.0,
        metavar="SEC",
        help="seconds to wait for live station metadata (default: 20)",
    )
    parser.add_argument(
        "--cancel-limit",
        type=float,
        default=1.5,
        metavar="SEC",
        help="maximum live station cancellation latency in seconds (default: 1.5)",
    )
    parser.add_argument(
        "--report",
        default=DEFAULT_REPORT,
        metavar="PATH",
        help=f"JSON report path (default: {DEFAULT_REPORT}; - prints JSON)",
    )
    parser.add_argument(
        "--dry-run",
        action="store_true",
        help="record the plan, environment and unavailable checks without launching or network",
    )
    parser.add_argument(
        "--list-checks",
        action="store_true",
        help="print check names and exit without touching hardware or network",
    )
    args = parser.parse_args(argv)
    if args.station_metadata_timeout <= 0:
        raise UsageError("--station-metadata-timeout must be positive")
    if args.cancel_limit <= 0:
        raise UsageError("--cancel-limit must be positive")
    if not args.alsa_device or not args.pipewire_device:
        raise UsageError("device names must not be empty")
    if args.live_station is not None:
        try:
            sanitize_station_url(args.live_station)
        except UsageError:
            raise
    return args


def print_summary(report: dict, report_path: str) -> None:
    for entry in report["results"]:
        status = entry["status"]
        prefix = "ok" if status == "passed" else (
            "planned" if status == "planned" else (
                "unavailable" if status == "unavailable" else "not ok"
            )
        )
        line = (
            f"{prefix} - {entry['target']} {entry['backend']} "
            f"{entry['check']} ({status})"
        )
        if entry.get("detail"):
            line += f": {entry['detail']}"
        if prefix in ("ok", "planned", "unavailable"):
            print(line)
        else:
            print(line, file=sys.stderr)
    if report_path != "-":
        print(f"audio-hardware: report written to {report_path}")


def main(argv: list[str]) -> int:
    try:
        args = parse_args(argv)
    except UsageError as exc:
        print(f"audio-hardware: error: {exc}", file=sys.stderr)
        return 2
    if args.list_checks:
        for name in CHECK_NAMES:
            print(name)
        for name in LIVE_CHECK_NAMES:
            print(f"{name} (requires --live-station URL)")
        return 0

    station_raw = args.live_station
    station_safe = None
    if station_raw is not None:
        try:
            station_safe = sanitize_station_url(station_raw)
        except UsageError as exc:
            print(f"audio-hardware: error: {exc}", file=sys.stderr)
            return 2

    selected_backends = (
        ["alsa", "pipewire"] if args.backend == "both" else [args.backend]
    )
    report: dict = {
        "schema": SCHEMA,
        "recorded_at": utcnow(),
        "version": VERSION,
        "dry_run": bool(args.dry_run),
        "targets": [],
        "environment": {
            "platform": sys.platform,
            "kernel": os.uname().release,
            "machine": os.uname().machine,
            "backends": {},
        },
        "live_station": {
            "enabled": station_raw is not None,
            "station": station_safe,
            "checks": LIVE_CHECK_NAMES if station_raw is not None else [],
        },
        "results": [],
    }
    paths_to_redact = [str(ROOT), str(Path.home()), os.getcwd()]
    temp_parent = "/tmp" if os.path.isdir("/tmp") and os.access("/tmp", os.W_OK) else None
    work_root = Path(
        tempfile.mkdtemp(prefix="xmms-ah-", dir=temp_parent)
    )
    paths_to_redact.append(str(work_root))
    try:
        try:
            targets = (
                dry_run_targets(args)
                if args.dry_run
                else resolve_targets(args, work_root)
            )
        except UsageError as exc:
            print(f"audio-hardware: error: {exc}", file=sys.stderr)
            return 2
        report["targets"] = [target.report_entry() for target in targets]
        for target in targets:
            if target.stage:
                paths_to_redact.append(str(target.stage))

        backends = probe_backends(args)
        for name in ("alsa", "pipewire"):
            report["environment"]["backends"][name] = backends[name]

        reporter = Reporter()
        for target in targets:
            for backend in selected_backends:
                info = backends[backend]
                if not info["available"]:
                    reporter.record_unavailable(
                        target,
                        backend,
                        info.get("reason") or "backend unavailable",
                        live_station=station_raw is not None,
                        station=station_safe,
                    )
                    continue
                device = (
                    args.alsa_device
                    if backend == "alsa"
                    else args.pipewire_device
                )
                run_playback_checks(
                    target,
                    backend,
                    device,
                    work_root,
                    reporter,
                    dry_run=args.dry_run,
                    paths_to_redact=paths_to_redact,
                )
                if station_raw is not None:
                    if args.dry_run:
                        for check in LIVE_CHECK_NAMES:
                            reporter.add(
                                target,
                                backend,
                                check,
                                "planned",
                                station=station_safe,
                            )
                    else:
                        run_live_checks(
                            target,
                            backend,
                            device,
                            station_raw,
                            station_safe,
                            work_root,
                            reporter,
                            metadata_timeout=args.station_metadata_timeout,
                            cancel_limit=args.cancel_limit,
                            paths_to_redact=paths_to_redact,
                        )
        report["results"] = reporter.results
        report["summary"] = {
            status: sum(
                1 for item in reporter.results if item["status"] == status
            )
            for status in sorted({item["status"] for item in reporter.results})
        }
        report = json.loads(
            sanitize_text(
                json.dumps(report, indent=2),
                paths_to_redact=paths_to_redact,
                raw_url=station_raw,
            )
            + "\n"
        )
        if args.report == "-":
            print(json.dumps(report, indent=2))
        else:
            report_path = Path(args.report)
            report_path.parent.mkdir(parents=True, exist_ok=True)
            report_path.write_text(
                json.dumps(report, indent=2) + "\n", encoding="utf-8"
            )
            print_summary(report, args.report)
        if args.dry_run:
            return 0
        return 0 if all(
            item["status"] == "passed" for item in report["results"]
        ) else 1
    finally:
        shutil.rmtree(work_root, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
