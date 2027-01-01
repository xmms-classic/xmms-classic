#!/usr/bin/env python3
"""Inspect staged XMMS Classic packages for ffaudio, licensing and footprint.

The audit records what is actually present in a staged native install or a
Debian, AppImage or Snap artifact: the staged input plugin exports, direct
FFmpeg shared-library linkage, embedded distro package versions, actual codec
availability through the staged libavcodec/libavformat, installed and artifact
sizes, and the license/source/update obligations recorded for the package
format. It never claims a codec, dependency or license check passed when its inputs are
unavailable: a missing codec probe fails the audit, or produces a partial
report when explicitly allowed; unresolved linked FFmpeg libraries, license
gaps, non-free FFmpeg builds, missing or unparseable FFmpeg configure
configuration, and missing staged notices also fail the audit.
"""
from __future__ import annotations

import argparse
import datetime
import hashlib
import json
import os
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SCHEMA = "xmms-package-audit-v1"
EXPECTED_PLUGIN_EXPORTS = {
    "Input/libffaudio.so": ["get_iplugin_eq_db_v1", "get_iplugin_info"],

}
FFMPEG_NEEDED = [
    "libavcodec",
    "libavformat",
    "libavutil",
    "libswresample",
]
FFMPEG_LIBRARY_PREFIXES = FFMPEG_NEEDED + [
    "libavfilter",
    "libavdevice",
    "libswscale",
    "libpostproc",
    "libavresample",
]
REQUIRED_PROJECT_NOTICE = "usr/share/doc/xmms-classic/copyright"
EXPECTED_DEMUXERS = [
    "wav", "flac", "mp3", "ogg", "mov", "aac", "aiff", "wv", "mpc",
    "mpc8", "ac3", "eac3", "ape", "asf",
]
EXPECTED_DECODERS = [
    "pcm_u8", "pcm_s16le", "pcm_s24le", "pcm_s32le", "pcm_f32le",
    "pcm_f64le", "pcm_alaw", "pcm_mulaw", "mp1", "mp2", "mp3",
    "mp3float", "flac", "vorbis", "opus", "aac", "alac", "wavpack",
    "mpc7", "mpc8", "ac3", "eac3", "ape", "wmav1", "wmav2",
]
PACKAGE_NOTE_RE = re.compile(
    rb'\{"type":"deb","os":"[^"]*","name":"[^"]*",'
    rb'"version":"[^"]*","architecture":"[^"]*"\}'
)
LICENSE_MAP = {
    "xmms-classic": {
        "license": "GPL-2.0-or-later",
        "source": "https://github.com/xmms-classic/xmms-classic",
        "obligation": "Provide corresponding source for the GPL-2.0-or-later "
        "player, bundled modules and modifications under the same license.",
    },
    "ffmpeg": {
        "license": "GPL-2.0-or-later",
        "source": "https://ffmpeg.org",
        "obligation": "Ubuntu/Debian FFmpeg is built with --enable-gpl, so the "
        "shared libraries are GPL-2.0-or-later (upstream LGPL-2.1-or-later "
        "parts included). Distribute the license text and offer corresponding "
        "source for the exact distro package version; no non-free components "
        "are enabled in the Ubuntu build.",
    },
    "audacious-plugins": {
        "license": "GPL-2.0-or-later",
        "source": "https://github.com/audacious-media-player/audacious-plugins/"
        "tree/89f8f505de72c0797879720e9c810459a923c0c4/src/ffaudio",
        "obligation": "The imported ffaudio core and header are unmodified "
        "GPL-2.0-or-later files from Audacious Plugins 3.2.4 revision 89f8f50; "
        "preserve the credits and source link.",
    },
    "gtk4": {
        "license": "LGPL-2.1-or-later",
        "source": "https://gitlab.gnome.org/GNOME/gtk",
    },
    "glib2.0": {
        "license": "LGPL-2.1-or-later",
        "source": "https://gitlab.gnome.org/GNOME/glib",
    },
    "gdk-pixbuf": {
        "license": "LGPL-2.1-or-later",
        "source": "https://gitlab.gnome.org/GNOME/gdk-pixbuf",
    },
    "alsa-lib": {
        "license": "LGPL-2.1-or-later",
        "source": "https://www.alsa-project.org/",
    },
    "pulseaudio": {
        "license": "LGPL-2.1-or-later",
        "source": "https://www.pulseaudio.org/",
    },
    "libvorbis": {
        "license": "BSD-3-Clause",
        "source": "https://xiph.org/vorbis/",
    },
    "libmikmod": {
        "license": "LGPL-2.1-or-later",
        "source": "https://mikmod.sourceforge.net/",
    },
    "libepoxy": {
        "license": "MIT",
        "source": "https://github.com/anholt/libepoxy",
    },
    "gcc": {
        "license": "GPL-3.0-or-later WITH GCC-exception-3.1",
        "source": "https://gcc.gnu.org/",
    },
    "libx11": {
        "license": "MIT",
        "source": "https://gitlab.freedesktop.org/xorg/lib/libx11",
    },
    "wayland": {
        "license": "MIT",
        "source": "https://gitlab.freedesktop.org/wayland/wayland",
    },
    "zlib": {
        "license": "Zlib",
        "source": "https://zlib.net/",
    },
}
UPDATE_PROCESS = {
    "deb": "Install and update xmms-classic through the Ubuntu/Debian package "
    "repository. FFmpeg and the other runtime libraries are distribution "
    "shared libraries updated by normal distro security updates; the player "
    "is rebuilt for a new release.",
    "appimage": "Replace the AppImage from a new GitHub Release. The bundled "
    "FFmpeg shared libraries are copied from the Ubuntu 24.04 build image when "
    "the AppImage is rebuilt; there is no built-in auto-updater.",
    "snap": "Install and refresh the strict core24 snap through the Snap Store "
    "channel (latest/edge by default). A new snap revision rebuilds the "
    "payload and stages the Ubuntu 24.04 FFmpeg shared libraries; the store "
    "refresh replaces the old revision.",
    "native": "Rebuild from source against the host distribution's FFmpeg "
    "shared libraries and update them with the host package manager.",
}
SOURCE_OBLIGATIONS = [
    "XMMS Classic is GPL-2.0-or-later; ship COPYING and provide the "
    "corresponding source for the built revision and modifications.",
    "The imported Input/ffaudio/third_party/audacious core and header are "
    "unmodified GPL-2.0-or-later files from Audacious Plugins 3.2.4 "
    "revision 89f8f50; keep the credits and source link in CONTRIBUTING.md "
    "and packaging/debian/copyright.",
    "FFmpeg shared libraries are distribution packages (GPL-2.0-or-later "
    "because Ubuntu/Debian enables GPL parts). Keep the distro copyright "
    "notice and offer the exact distro source package; Debian/AppImage/Snap "
    "must not bundle a private FFmpeg fork or non-free components.",
    "Other bundled runtime libraries (GTK 4, GLib, GStreamer-independent GIO, "
    "ALSA/PulseAudio, Vorbis, MikMod, X11/Wayland and image loaders) remain "
    "under their distro package licenses; keep any bundled license notices "
    "and update them only by rebuilding the artifact from the distro archive.",
]


class AuditError(Exception):
    pass


def utcnow() -> str:
    return datetime.datetime.now(datetime.timezone.utc).strftime(
        "%Y-%m-%dT%H:%M:%SZ"
    )


def run(argv: list[str], *, env: dict[str, str] | None = None,
        cwd: str | None = None, timeout: float = 120.0) -> tuple[int, str]:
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
        return completed.returncode, completed.stdout
    except FileNotFoundError:
        return 127, f"missing command: {argv[0]}"
    except subprocess.TimeoutExpired:
        return 124, f"command timed out: {' '.join(argv)}"


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def extract_artifact(artifact: Path, work: Path) -> Path:
    name = artifact.name
    if name.endswith(".deb"):
        stage = work / "stage-deb"
        stage.mkdir()
        rc, out = run(["dpkg-deb", "-x", str(artifact), str(stage)])
        if rc != 0:
            raise AuditError(f"could not extract Debian package: {out.strip()}")
        return stage
    if name.endswith(".AppImage"):
        extract = work / "appimage-extract"
        extract.mkdir()
        rc, out = run(
            [str(artifact), "--appimage-extract"], cwd=str(extract), timeout=120
        )
        stage = extract / "squashfs-root"
        if rc != 0 or not stage.is_dir():
            raise AuditError(
                f"could not extract AppImage: {out.strip() or 'no squashfs-root'}"
            )
        return stage
    if name.endswith(".snap"):
        stage = work / "stage-snap"
        rc, out = run(
            ["unsquashfs", "-no-progress", "-d", str(stage), str(artifact)]
        )
        if rc != 0:
            raise AuditError(f"could not extract Snap: {out.strip()}")
        return stage
    raise AuditError(f"unsupported artifact suffix: {artifact.name}")


def is_elf(path: Path) -> bool:
    try:
        with path.open("rb") as handle:
            return handle.read(4) == b"\x7fELF"
    except OSError:
        return False


def readelf_dynamic(path: Path) -> tuple[str | None, list[str]]:
    rc, out = run(["readelf", "-d", str(path)])
    if rc != 0:
        return None, []
    soname = None
    needed: list[str] = []
    for line in out.splitlines():
        match = re.search(r"\(SONAME\).*\[([^\]]+)\]", line)
        if match:
            soname = match.group(1)
        match = re.search(r"\(NEEDED\).*\[([^\]]+)\]", line)
        if match:
            needed.append(match.group(1))
    return soname, needed


def dynamic_symbols(path: Path) -> list[str]:
    rc, out = run(["readelf", "--dyn-syms", "--wide", str(path)])
    if rc != 0:
        return []
    symbols: set[str] = set()
    for line in out.splitlines():
        fields = line.split()
        if len(fields) < 8 or not fields[0].rstrip(":").isdigit():
            continue
        if fields[6] == "UND":
            continue
        if fields[3] not in ("FUNC", "OBJECT", "NOTYPE"):
            continue
        if fields[4] not in ("GLOBAL", "WEAK"):
            continue
        name = fields[7].split("@", 1)[0]
        if name:
            symbols.add(name)
    return sorted(symbols)


def package_notes(path: Path) -> list[dict[str, str]]:
    try:
        data = path.read_bytes()
    except OSError:
        return []
    notes = []
    seen = set()
    for match in PACKAGE_NOTE_RE.finditer(data):
        raw = match.group(0).decode("utf-8", "replace")
        if raw in seen:
            continue
        seen.add(raw)
        try:
            note = json.loads(raw)
        except json.JSONDecodeError:
            continue
        if note.get("name") and note.get("version"):
            notes.append(note)
    return notes


def staged_notice_paths(root: Path, name: str) -> list[Path]:
    names = [name]
    if name.startswith("gcc-") and not name.endswith("-base"):
        # Ubuntu GCC runtime ELF notes name the gcc-N source package while
        # the installed copyright file lives under gcc-N-base.
        names.append(f"{name}-base")
    paths = []
    for candidate in names:
        paths.append(root / "usr" / "share" / "doc" / candidate / "copyright")
        paths.append(
            root / "usr" / "local" / "share" / "doc" / candidate / "copyright"
        )
    return paths


def staged_notice_available(root: Path, name: str) -> bool:
    for candidate in staged_notice_paths(root, name):
        try:
            if candidate.is_file() and candidate.stat().st_size > 0:
                return True
        except OSError:
            continue
    return False


def copyright_licenses(name: str, copyright_root: Path) -> list[str]:
    candidate = next(
        (path for path in staged_notice_paths(copyright_root, name)
         if path.is_file()),
        None,
    )
    if candidate is None:
        return []
    licenses = []
    for line in candidate.read_text(encoding="utf-8", errors="replace").splitlines():
        if line.startswith("License:"):
            value = line.split(":", 1)[1].strip()
            if value and value not in licenses:
                licenses.append(value)
    return licenses


def is_ffmpeg_library(name: str) -> bool:
    return any(
        name.startswith(prefix + ".so")
        for prefix in FFMPEG_LIBRARY_PREFIXES
    )


def is_ffmpeg_package(name: str) -> bool:
    return (
        name == "ffmpeg"
        or name.startswith(tuple(FFMPEG_LIBRARY_PREFIXES))
    )


def license_record(name: str, copyright_root: Path) -> dict[str, object]:
    lookup = "ffmpeg" if is_ffmpeg_package(name) else name
    if lookup.startswith("gcc-"):
        lookup = "gcc"
    mapped = LICENSE_MAP.get(lookup)
    if mapped:
        record = dict(mapped)
        record["source_kind"] = "reviewed-map"
        return record
    licenses = copyright_licenses(name, copyright_root)
    if licenses:
        return {
            "license": " / ".join(licenses),
            "source": f"package {name}",
            "source_kind": "copyright-file",
        }
    return {
        "license": "unknown",
        "source": f"package {name}",
        "source_kind": "unmapped",
        "gap": f"copyright metadata for package {name} was not available "
               "at audit time",
    }


def guess_package_sources(files: dict[str, list[str]]) -> list[str]:
    # Debian/Ubuntu shared libraries are not always annotated with source
    # package names; use common source-package prefixes as a fallback only for
    # reporting, never as a verified license result.
    names = []
    for name in files:
        if name.startswith("libav") or name.startswith("libswresample"):
            names.append("ffmpeg")
        elif name in LICENSE_MAP:
            names.append(name)
    return sorted(set(names))


def find_plugin_dir(stage: Path) -> Path:
    candidates = sorted(stage.glob("usr/lib/*/xmms"))
    candidates += [stage / "usr/lib/xmms"]
    candidates += sorted(stage.glob("usr/local/lib/*/xmms"))
    candidates += [stage / "usr/local/lib/xmms"]
    for candidate in candidates:
        if (candidate / "Input").is_dir():
            return candidate
    raise AuditError(f"cannot find staged XMMS plugin directory under {stage}")


def find_lib_dirs(stage: Path) -> list[Path]:
    dirs = []
    for path in [stage / "usr/lib", stage / "lib",
                 stage / "usr/local/lib"] + sorted(
        stage.glob("usr/lib/*-linux-gnu")
    ) + sorted(stage.glob("usr/local/lib/*-linux-gnu")):
        if path.is_dir():
            dirs.append(path)
    return dirs


def resolve_library(stage: Path, needed_name: str, lib_dirs: list[Path]) -> Path | None:
    for directory in lib_dirs:
        candidate = directory / needed_name
        if candidate.exists():
            return candidate
    return None


def parse_ffmpeg_config(raw: bytes) -> str | None:
    try:
        text = raw.decode("ascii")
    except UnicodeDecodeError:
        return None
    if any(ord(char) < 32 or ord(char) > 126 for char in text):
        return None
    text = text.strip()
    if not text:
        return None
    try:
        tokens = shlex.split(text)
    except ValueError:
        return None
    if not tokens:
        return None
    if not all(token.startswith("-") for token in tokens):
        return None
    if not any(token.startswith("--prefix=") for token in tokens):
        return None
    return text


def extract_ffmpeg_configs(data: bytes) -> tuple[list[str], bool]:
    """Return complete configure strings and whether a malformed one appeared."""
    configs: list[str] = []
    saw_prefix = False
    search = 0
    while True:
        index = data.find(b"--prefix=", search)
        if index < 0:
            break
        search = index + len(b"--prefix=")
        if index > 0 and data[index - 1] not in b"\x00 \t\r\n":
            continue
        start = data.rfind(b"\x00", 0, index) + 1
        end = data.find(b"\x00", index)
        if end < 0:
            end = len(data)
        saw_prefix = True
        config = parse_ffmpeg_config(data[start:end])
        if config is not None and config not in configs:
            configs.append(config)
    return configs, saw_prefix


def ffmpeg_runtime_info(paths: list[Path]) -> dict[str, object]:
    version = None
    configs: list[str] = []
    statuses: list[str] = []
    inspected: list[dict[str, str]] = []
    for path in paths:
        try:
            data = path.read_bytes()
        except OSError:
            statuses.append("missing")
            inspected.append({"path": str(path), "status": "missing"})
            continue
        if version is None:
            match = re.search(rb"FFmpeg version ([0-9][0-9A-Za-z.+:~-]*)", data)
            if match:
                version = match.group(1).decode("ascii", "replace")
        found, prefix_seen = extract_ffmpeg_configs(data)
        if found:
            status = "ok"
            for config in found:
                if config not in configs:
                    configs.append(config)
        elif prefix_seen:
            status = "unparseable"
        else:
            status = "missing"
        statuses.append(status)
        inspected.append({"path": str(path), "status": status})
    if paths and all(status == "ok" for status in statuses):
        config_status = "ok"
    elif "unparseable" in statuses:
        config_status = "unparseable"
    else:
        config_status = "missing"
    config = configs[0] if config_status == "ok" and configs else None
    enable_gpl = False
    nonfree: bool | None = None
    if config is not None:
        enable_gpl = any(
            "--enable-gpl" in set(shlex.split(candidate))
            for candidate in configs
        )
        nonfree = any(
            "--enable-nonfree" in set(shlex.split(candidate))
            for candidate in configs
        )
    return {
        "runtime_version": version,
        "build_config": config,
        "build_config_status": config_status,
        "enable_gpl": enable_gpl,
        "nonfree": nonfree,
        "libraries": inspected,
    }


def dpkg_package_for_path(path: Path) -> tuple[str, str] | None:
    if shutil.which("dpkg-query") is None:
        return None
    package = None
    candidates = [path]
    try:
        resolved = path.resolve()
        if resolved != path:
            candidates.append(resolved)
    except OSError:
        pass
    for candidate in candidates:
        rc, out = run(["dpkg-query", "-S", str(candidate)])
        if rc != 0 or ":" not in out:
            continue
        package = out.splitlines()[0].split(":", 1)[0].strip()
        if package:
            break
    if not package:
        return None
    rc, version = run(
        ["dpkg-query", "-W", "-f=${Version}", package]
    )
    if rc != 0 or not version.strip():
        return None
    return package, version.strip()


GLIBC_NAMES = (
    "ld-linux", "libc.so", "libm.so", "libpthread.so", "libdl.so",
    "librt.so", "libresolv.so", "libutil.so", "libnsl.so", "libanl.so",
    "libBrokenLocale.so", "libmvec.so", "libthread_db.so", "libnss_",
    "libgcc_s.so",
)


def make_filtered_library_dir(stage: Path, target: Path) -> None:
    """Expose staged libraries without overriding the audit host's glibc."""
    target.mkdir(parents=True, exist_ok=True)
    for directory in find_lib_dirs(stage):
        for entry in sorted(directory.iterdir()):
            name = entry.name
            if any(name.startswith(prefix) for prefix in GLIBC_NAMES):
                continue
            if not entry.exists() and not entry.is_symlink():
                continue
            destination = target / name
            if destination.exists() or destination.is_symlink():
                continue
            try:
                destination.symlink_to(entry.resolve())
            except OSError:
                continue


def resolved_dependencies(stage: Path, plugin: Path) -> dict[str, Path | None]:
    resolved: dict[str, Path | None] = {}
    with tempfile.TemporaryDirectory(
        prefix="xmms-audit-libs-"
    ) as filtered:
        filtered_dir = Path(filtered)
        make_filtered_library_dir(stage, filtered_dir)
        env = os.environ.copy()
        paths = [str(filtered_dir)]
        if env.get("LD_LIBRARY_PATH"):
            paths.append(env["LD_LIBRARY_PATH"])
        env["LD_LIBRARY_PATH"] = ":".join(paths)
        rc, out = run(["ldd", str(plugin)], env=env)
        if rc != 0 and not out:
            return resolved
        for line in out.splitlines():
            match = re.match(r"\s*(\S+)\s+=>\s+(.+)$", line)
            if not match:
                continue
            name = match.group(1)
            target = match.group(2).strip()
            path_match = re.match(r"(/\S+)", target)
            if not path_match:
                resolved[name] = None
                continue
            path = Path(path_match.group(1))
            try:
                path = path.resolve()
            except OSError:
                pass
            resolved[name] = path
    return resolved


def probe_codecs(stage: Path, plugin: Path) -> dict[str, object]:
    lib_dirs = find_lib_dirs(stage)
    filtered = tempfile.TemporaryDirectory(prefix="xmms-audit-probe-")
    filtered_dir = Path(filtered.name)
    make_filtered_library_dir(stage, filtered_dir)
    env = os.environ.copy()
    env["LD_LIBRARY_PATH"] = ":".join(
        [str(filtered_dir)]
        + ([env["LD_LIBRARY_PATH"]] if env.get("LD_LIBRARY_PATH") else [])
    )
    libavcodec = resolve_library(stage, "libavcodec.so", lib_dirs)
    if libavcodec is None:
        for directory in lib_dirs:
            matches = sorted(directory.glob("libavcodec.so.*"))
            if matches:
                libavcodec = matches[0]
                break
    libavformat = resolve_library(stage, "libavformat.so", lib_dirs)
    if libavformat is None:
        for directory in lib_dirs:
            matches = sorted(directory.glob("libavformat.so.*"))
            if matches:
                libavformat = matches[0]
                break
    if libavcodec is None or libavformat is None:
        rc, out = run(["ldd", str(plugin)], env=env)
        for line in out.splitlines():
            match = re.match(r"\s*(lib(?:avcodec|avformat)\.so[^ ]*)\s+=>\s+(/\S+)", line)
            if not match:
                continue
            if match.group(1).startswith("libavcodec"):
                libavcodec = Path(match.group(2))
            elif match.group(1).startswith("libavformat"):
                libavformat = Path(match.group(2))
    if libavcodec is None or libavformat is None or not libavcodec.exists() or not libavformat.exists():
        filtered.cleanup()
        return {
            "status": "unavailable",
            "reason": "staged FFmpeg libraries were not resolvable from the "
            "audit environment; run the audit inside the matching package "
            "environment or inspect a bundled artifact",
            "demuxers": {name: None for name in EXPECTED_DEMUXERS},
            "decoders": {name: None for name in EXPECTED_DECODERS},
            "missing": [],
        }
    child = r"""
import ctypes, json, sys
libavcodec = ctypes.CDLL(sys.argv[1], mode=ctypes.RTLD_GLOBAL)
libavformat = ctypes.CDLL(sys.argv[2], mode=ctypes.RTLD_GLOBAL)
libavcodec.avcodec_find_decoder_by_name.restype = ctypes.c_void_p
libavcodec.avcodec_find_decoder_by_name.argtypes = [ctypes.c_char_p]
libavformat.av_find_input_format.restype = ctypes.c_void_p
libavformat.av_find_input_format.argtypes = [ctypes.c_char_p]
demuxers = json.loads(sys.argv[3])
decoders = json.loads(sys.argv[4])
result = {
    "demuxers": {name: bool(libavformat.av_find_input_format(name.encode())) for name in demuxers},
    "decoders": {name: bool(libavcodec.avcodec_find_decoder_by_name(name.encode())) for name in decoders},
}
print(json.dumps(result))
"""
    rc, out = run(
        [
            sys.executable,
            "-c",
            child,
            str(libavcodec),
            str(libavformat),
            json.dumps(EXPECTED_DEMUXERS),
            json.dumps(EXPECTED_DECODERS),
        ],
        env=env,
        timeout=30,
    )
    filtered.cleanup()
    if rc != 0:
        return {
            "status": "unavailable",
            "reason": f"codec probe could not load staged FFmpeg libraries: "
            f"{out.strip().splitlines()[-1] if out.strip() else 'unknown'}",
            "demuxers": {name: None for name in EXPECTED_DEMUXERS},
            "decoders": {name: None for name in EXPECTED_DECODERS},
            "missing": [],
        }
    try:
        data = json.loads(out.strip().splitlines()[-1])
    except (json.JSONDecodeError, IndexError):
        return {
            "status": "unavailable",
            "reason": f"codec probe produced unexpected output: {out.strip()}",
            "demuxers": {name: None for name in EXPECTED_DEMUXERS},
            "decoders": {name: None for name in EXPECTED_DECODERS},
            "missing": [],
        }
    missing = [
        f"demuxer:{name}" for name, present in data["demuxers"].items() if not present
    ] + [
        f"decoder:{name}" for name, present in data["decoders"].items() if not present
    ]
    return {
        "status": "failed" if missing else "passed",
        "reason": "missing codecs: " + ", ".join(missing) if missing else None,
        "demuxers": data["demuxers"],
        "decoders": data["decoders"],
        "missing": missing,
        "libavcodec": str(libavcodec),
        "libavformat": str(libavformat),
    }


FORBIDDEN_PAYLOAD_NAMES = {
    "uv", "uvx", "pytest", "pyproject.toml", "uv.lock",
}
FORBIDDEN_PAYLOAD_COMPONENTS = {
    ".venv", ".uv-cache", ".worktrees", "worktree-profiles",
}


def forbidden_payload_entries(stage: Path) -> list[str]:
    """Return staged paths that would ship a developer or test environment."""
    found: list[str] = []
    for dirpath, dirnames, filenames in os.walk(stage):
        dirnames.sort()
        for name in list(dirnames) + sorted(filenames):
            path = Path(dirpath) / name
            rel = str(path.relative_to(stage))
            parts = Path(rel).parts
            if name in FORBIDDEN_PAYLOAD_NAMES or any(
                part in FORBIDDEN_PAYLOAD_COMPONENTS
                or part.startswith(("pytest-", "uv-", "_pytest"))
                for part in parts
            ):
                found.append(rel)
    return sorted(set(found))


def audit(stage: Path, format_name: str, artifact: Path | None,
          version: str, revision: str, copyright_root: Path,
          allow_unavailable_codec_probe: bool) -> dict[str, object]:
    if not stage.is_dir():
        raise AuditError(f"stage directory not found: {stage}")
    for tool in ("readelf",):
        if shutil.which(tool) is None:
            raise AuditError(f"required audit tool not found: {tool}")
    plugin_dir = find_plugin_dir(stage)
    plugin_exports: dict[str, list[str]] = {}
    plugin_details: dict[str, dict[str, object]] = {}
    errors: list[str] = []
    runtime_env_found = forbidden_payload_entries(stage)
    for rel in runtime_env_found:
        errors.append(
            f"package payload contains a runtime/test environment path: {rel}"
        )
    if not staged_notice_available(stage, "xmms-classic"):
        errors.append(f"missing required staged notice: {REQUIRED_PROJECT_NOTICE}")
    for relative, expected in EXPECTED_PLUGIN_EXPORTS.items():
        path = plugin_dir / relative
        if not path.is_file():
            errors.append(f"missing staged plugin: {relative}")
            continue
        exports = dynamic_symbols(path)
        plugin_exports[relative] = exports
        soname, needed = readelf_dynamic(path)
        plugin_details[relative] = {
            "soname": soname,
            "needed": needed,
            "size_bytes": path.stat().st_size,
            "sha256": sha256_file(path),
        }
        for symbol in expected:
            if symbol not in exports:
                errors.append(f"{relative} does not export {symbol}")
    for retired in (
        "Input/libaac.so",
        "Input/libmpg123.so",
        "Input/libvorbis.so",
        "Input/libwav.so",
    ):
        if (plugin_dir / retired).exists():
            errors.append(f"retired staged plugin is present: {retired}")

    ffaudio_path = plugin_dir / "Input/libffaudio.so"
    linked_ffmpeg = False
    linked_libraries: list[str] = []
    if ffaudio_path.is_file():
        _, needed = readelf_dynamic(ffaudio_path)
        linked_libraries = [
            name for name in needed
            if is_ffmpeg_library(name)
        ]
        linked_ffmpeg = all(
            any(name.startswith(prefix + ".so") for name in needed)
            for prefix in FFMPEG_NEEDED
        )
        if not linked_ffmpeg:
            errors.append(
                "Input/libffaudio.so does not link all four FFmpeg shared "
                "libraries (libavformat, libavcodec, libavutil, libswresample)"
            )
    else:
        errors.append("missing staged Input/libffaudio.so")

    # Inspect staged ELF shared libraries and executables.
    elf_paths: list[Path] = []
    for base in [stage / "usr", stage / "bin"]:
        if not base.is_dir():
            continue
        for dirpath, dirnames, filenames in os.walk(base):
            dirnames.sort()
            for filename in sorted(filenames):
                path = Path(dirpath) / filename
                if path.is_symlink() or not path.is_file():
                    continue
                if ".so" in filename or path.parent.name == "bin":
                    if is_elf(path):
                        elf_paths.append(path)

    packages_by_note: dict[tuple[str, str, str], dict[str, object]] = {}
    libraries: list[dict[str, object]] = []
    installed_size = 0
    seen_files: set[Path] = set()
    for dirpath, dirnames, filenames in os.walk(stage):
        dirnames.sort()
        for filename in sorted(filenames):
            path = Path(dirpath) / filename
            if path.is_symlink():
                continue
            try:
                stat = path.stat()
            except OSError:
                continue
            if path not in seen_files:
                seen_files.add(path)
                installed_size += stat.st_size

    for path in elf_paths:
        try:
            stat = path.stat()
        except OSError:
            continue
        rel = str(path.relative_to(stage))
        soname, needed = readelf_dynamic(path)
        if soname is None and ".so" not in path.name:
            # Still record package notes for executables in packages below.
            pass
        if ".so" in path.name:
            libraries.append({
                "path": rel,
                "soname": soname,
                "size_bytes": stat.st_size,
                "sha256": sha256_file(path),
                "needed": needed,
            })
        for note in package_notes(path):
            key = (
                str(note["name"]),
                str(note["version"]),
                str(note.get("architecture", "")),
            )
            entry = packages_by_note.setdefault(
                key,
                {
                    "name": key[0],
                    "version": key[1],
                    "architecture": key[2],
                    "files": [],
                },
            )
            if rel not in entry["files"]:
                entry["files"].append(rel)

    resolved_ffmpeg: list[Path] = []
    unresolved_ffmpeg: list[str] = []
    ffmpeg_dependencies: list[dict[str, object]] = []
    if ffaudio_path.is_file():
        resolved = resolved_dependencies(stage, ffaudio_path)
        direct = set(linked_libraries)
        additional = sorted(
            name for name in resolved
            if name not in direct and is_ffmpeg_library(name)
        )
        dependencies = [(name, True) for name in linked_libraries]
        dependencies += [(name, False) for name in additional]
        for needed_name, is_direct in dependencies:
            resolved_path = resolved.get(needed_name)
            available = False
            if resolved_path is not None:
                try:
                    available = resolved_path.is_file()
                except OSError:
                    available = False
            if not available:
                unresolved_ffmpeg.append(needed_name)
                ffmpeg_dependencies.append({
                    "soname": needed_name,
                    "direct": is_direct,
                    "path": None if resolved_path is None else str(resolved_path),
                    "resolved": False,
                    "inspection": "unresolved" if resolved_path is None
                    else "unavailable",
                })
                errors.append(
                    f"FFmpeg dependency {needed_name} did not resolve to an "
                    "inspected library"
                )
                continue
            ffmpeg_dependencies.append({
                "soname": needed_name,
                "direct": is_direct,
                "path": str(resolved_path),
                "resolved": True,
                "inspection": "pending",
            })
            if resolved_path not in resolved_ffmpeg:
                resolved_ffmpeg.append(resolved_path)
            notes = package_notes(resolved_path)
            if notes:
                for note in notes:
                    key = (
                        str(note["name"]),
                        str(note["version"]),
                        str(note.get("architecture", "")),
                    )
                    entry = packages_by_note.setdefault(
                        key,
                        {
                            "name": key[0],
                            "version": key[1],
                            "architecture": key[2],
                            "files": [],
                        },
                    )
                    marker = f"resolved:{resolved_path.name}"
                    if marker not in entry["files"]:
                        entry["files"].append(marker)
                continue
            query = dpkg_package_for_path(resolved_path)
            if query:
                package_name, package_version = query
                key = (package_name, package_version, "amd64")
                entry = packages_by_note.setdefault(
                    key,
                    {
                        "name": key[0],
                        "version": key[1],
                        "architecture": key[2],
                        "files": [],
                    },
                )
                marker = f"resolved:{resolved_path.name}"
                if marker not in entry["files"]:
                    entry["files"].append(marker)
                continue
            try:
                is_staged = stage in resolved_path.parents
            except OSError:
                is_staged = False
            marker = (
                f"stage:{resolved_path.relative_to(stage)}"
                if is_staged
                else f"resolved:{resolved_path.name}"
            )
            # The FFmpeg runtime version string is filled in below.
            key = (needed_name, "", "amd64")
            entry = packages_by_note.setdefault(
                key,
                {
                    "name": key[0],
                    "version": key[1],
                    "architecture": key[2],
                    "files": [],
                    "_soname": needed_name,
                },
            )
            if marker not in entry["files"]:
                entry["files"].append(marker)

    ffmpeg_info = ffmpeg_runtime_info(resolved_ffmpeg) if resolved_ffmpeg else {
        "runtime_version": None,
        "build_config": None,
        "build_config_status": "missing",
        "enable_gpl": False,
        "nonfree": None,
        "libraries": [],
    }
    inspection_by_path = {
        str(item["path"]): str(item["status"])
        for item in ffmpeg_info.get("libraries", [])
    }
    for dependency in ffmpeg_dependencies:
        if dependency.get("resolved"):
            dependency["inspection"] = inspection_by_path.get(
                str(dependency.get("path")), "not-inspected"
            )
    if not resolved_ffmpeg:
        errors.append(
            "FFmpeg build configuration is unavailable because no required "
            "FFmpeg shared library was resolved and inspected"
        )
    elif ffmpeg_info["build_config_status"] != "ok":
        errors.append(
            "FFmpeg build configuration is "
            f"{ffmpeg_info['build_config_status']}; cannot verify that "
            "non-free components are disabled"
        )
    elif ffmpeg_info["nonfree"]:
        errors.append(
            "FFmpeg shared libraries were built with non-free components enabled"
        )
    if ffmpeg_info["runtime_version"]:
        for key, entry in list(packages_by_note.items()):
            if not entry.get("_soname") or entry.get("version"):
                continue
            soname = str(entry.pop("_soname"))
            package_name = soname.replace(".so.", "")
            new_key = (package_name, str(ffmpeg_info["runtime_version"]), "amd64")
            renamed = packages_by_note.pop(key)
            renamed["name"] = package_name
            renamed["version"] = str(ffmpeg_info["runtime_version"])
            renamed["version_source"] = "FFmpeg runtime version string"
            existing = packages_by_note.get(new_key)
            if existing:
                existing["files"] = sorted(
                    set(existing["files"]) | set(renamed["files"])
                )
            else:
                packages_by_note[new_key] = renamed
    for key, entry in list(packages_by_note.items()):
        if entry.get("_soname") and not entry.get("version"):
            packages_by_note.pop(key)
        entry.pop("_soname", None)

    packages: list[dict[str, object]] = []
    for key in sorted(packages_by_note):
        entry = packages_by_note[key]
        license_info = license_record(str(entry["name"]), copyright_root)
        entry["license"] = license_info["license"]
        entry["license_source"] = license_info["source"]
        entry["source_kind"] = license_info["source_kind"]
        if "gap" in license_info:
            entry["license_gap"] = license_info["gap"]
            errors.append(
                f"license gap for package {entry['name']}: {license_info['gap']}"
            )
        staged_files = [
            str(item) for item in entry["files"]
            if not str(item).startswith("resolved:")
        ]
        if staged_files and not staged_notice_available(
            stage, str(entry["name"])
        ):
            errors.append(
                "missing staged copyright notice for bundled package "
                f"{entry['name']}: "
                f"usr/share/doc/{entry['name']}/copyright"
            )
        entry["update_process"] = UPDATE_PROCESS[format_name]
        entry["source_obligation"] = (
            f"Corresponding source for Ubuntu/Debian package {entry['name']} "
            f"version {entry['version']} is available from the distribution "
            f"source archive; {license_info.get('source', '')}"
        )
        entry["files"] = sorted(entry["files"])
        packages.append(entry)

    codec_probe = probe_codecs(stage, ffaudio_path) if ffaudio_path.is_file() else {
        "status": "failed",
        "reason": "libffaudio.so is missing",
        "demuxers": {},
        "decoders": {},
        "missing": [],
    }
    if codec_probe["status"] == "failed":
        errors.append(f"codec availability probe failed: {codec_probe.get('reason')}")
    elif codec_probe["status"] == "unavailable" and not allow_unavailable_codec_probe:
        errors.append(
            f"codec availability probe unavailable: {codec_probe.get('reason')}"
        )
    if errors:
        status = "failed"
    elif codec_probe["status"] == "unavailable":
        status = "partial"
    else:
        status = "passed"

    metadata: dict[str, object] = {}
    artifact_record = None
    if artifact is not None:
        artifact_record = {
            "name": artifact.name,
            "size_bytes": artifact.stat().st_size,
            "sha256": sha256_file(artifact),
        }
        if artifact.suffix == ".deb" and shutil.which("dpkg-deb"):
            for field in ("Package", "Version", "Architecture", "Depends", "Recommends"):
                rc, out = run(["dpkg-deb", "-f", str(artifact), field])
                if rc == 0 and out.strip():
                    metadata[field.lower()] = out.strip()
        if artifact.suffix == ".snap":
            metadata["compressed_snap_size_bytes"] = artifact.stat().st_size

    report = {
        "schema": SCHEMA,
        "format": format_name,
        "version": version,
        "source_revision": revision or "unknown",
        "recorded_at": utcnow(),
        "installed_size_bytes": installed_size,
        "artifact": artifact_record,
        "compressed_snap_size_bytes": (
            artifact.stat().st_size
            if artifact is not None and artifact.suffix == ".snap"
            else None
        ),
        "package_metadata": metadata,
        "runtime_environment_absent": not runtime_env_found,
        "runtime_environment_found": runtime_env_found,
        "plugin_exports": plugin_exports,
        "plugin_details": plugin_details,
        "libraries": sorted(libraries, key=lambda item: str(item["path"])),
        "ffaudio": {
            "linked_ffmpeg": linked_ffmpeg,
            "linked_libraries": linked_libraries,
            "ffmpeg_dependencies": ffmpeg_dependencies,
            "unresolved_ffmpeg": unresolved_ffmpeg,
            "ffmpeg": ffmpeg_info,
            "codec_probe": codec_probe,
        },
        "packages": packages,
        "licenses": {
            "project": LICENSE_MAP["xmms-classic"],
            "third_party_ffaudio": LICENSE_MAP["audacious-plugins"],
            "ffmpeg": LICENSE_MAP["ffmpeg"],
        },
        "source_obligations": SOURCE_OBLIGATIONS,
        "update_process": UPDATE_PROCESS[format_name],
        "status": status,
        "errors": errors,
    }
    return report


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--format", required=True,
                        choices=["deb", "appimage", "snap", "native"])
    parser.add_argument("--stage", type=Path, help="staged package root")
    parser.add_argument("--artifact", type=Path, help="built package artifact")
    parser.add_argument("--report", type=Path, help="write JSON report")
    parser.add_argument("--version", default=None)
    parser.add_argument("--source-revision", default="")
    parser.add_argument("--copyright-root", type=Path, default=None)
    parser.add_argument("--allow-unavailable-codec-probe", action="store_true")
    parser.add_argument("--print", action="store_true",
                        help="print the JSON report to stdout")
    args = parser.parse_args(argv)

    if not args.stage and not args.artifact:
        parser.error("provide --stage or --artifact")
    version = args.version
    if version is None:
        version_file = ROOT / "VERSION"
        version = version_file.read_text(encoding="utf-8").strip() if version_file.is_file() else "unknown"
    work: tempfile.TemporaryDirectory[str] | None = None
    try:
        stage = args.stage
        artifact = args.artifact
        if stage is None:
            if artifact is None:
                parser.error("--artifact cannot be empty")
            if not artifact.is_file():
                raise AuditError(f"artifact not found: {artifact}")
            artifact = artifact.resolve()
            work = tempfile.TemporaryDirectory(prefix="xmms-package-audit-")
            stage = extract_artifact(artifact, Path(work.name))
        if artifact is not None and not artifact.is_file():
            raise AuditError(f"artifact not found: {artifact}")
        if artifact is not None:
            artifact = artifact.resolve()
        if stage is not None:
            stage = stage.resolve()
        copyright_root = (
            args.copyright_root.resolve()
            if args.copyright_root is not None
            else stage
        )
        report = audit(
            stage,
            args.format,
            artifact,
            version,
            args.source_revision,
            copyright_root,
            args.allow_unavailable_codec_probe,
        )
        text = json.dumps(report, indent=2, sort_keys=True) + "\n"
        if args.report:
            args.report.parent.mkdir(parents=True, exist_ok=True)
            args.report.write_text(text, encoding="utf-8")
        if args.print or not args.report:
            sys.stdout.write(text)
        if report["status"] != "passed":
            for error in report["errors"]:
                print(f"package-audit: {error}", file=sys.stderr)
            return 1
        return 0
    except AuditError as exc:
        print(f"package-audit: error: {exc}", file=sys.stderr)
        return 2
    finally:
        if work is not None:
            work.cleanup()


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
