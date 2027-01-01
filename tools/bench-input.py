#!/usr/bin/env python3
"""Repeatable decoder benchmark driver built around tests/input-harness.c.

This tool is intentionally outside the correctness test inventory. It builds a
small C helper that loads one input plugin module per fresh process, generates
deterministic fixtures with ffmpeg, records raw trials and writes a summary
with environment, median and tail statistics.
"""

import argparse
import base64
import datetime
import hashlib
import http.server
import json
import math
import os
import platform
import re
import shlex
import shutil
import socketserver
import statistics
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TIME = "/usr/bin/time"
TIME_FMT = "%e\t%U\t%S\t%M\t%P\t%x"
FFMPEG_SINE = "sine=frequency=997:sample_rate=44100:duration=30"

FIXTURES = {
    "wav": {
        "name": "bench.wav",
        "doc_sha256": "71383cb18fdc318cfb8f285e280462416fe829a55bebc4a17fcb8abd0c4aba1a",
        "expected_ms": 30000,
        "tolerance_ms": 0,
        "lossless": True,
    },
    "mp3": {
        "name": "bench.mp3",
        "doc_sha256": "952267983328c59f26ba413fae0034045e834df374f8b5b68465b4abc29aa983",
        "expected_ms": 30000,
        "tolerance_ms": 100,
        "lossless": False,
    },
    "m4a": {
        "name": "bench.m4a",
        "doc_sha256": "638f849722dcf286674119fb7984175674195ff7479cad3655bed98b15c3c9ea",
        "expected_ms": 30000,
        "tolerance_ms": 100,
        "lossless": False,
    },
    "ogg": {
        "name": "bench.ogg",
        "doc_sha256": "d82e6b15c7f6d72ba760e67cc2d9b5d52b22aeb932d5454df3a459e3abc9b5c8",
        "expected_ms": 30000,
        "tolerance_ms": 100,
        "lossless": False,
        "extra_args": ["-fflags", "+bitexact"],
        "doc_mismatch_exception": "Ogg Vorbis serial numbers are randomized by default; -fflags +bitexact pins the serial so the fixture hash is reproducible. The documented hash came from one unpinned run; audio payload is unchanged.",
    },
    "stereo": {
        "name": "bench-stereo.wav",
        "doc_sha256": "939442b3a9970a534088c33ea85421eba6b7d3473c84a1c29863220c61ce4517",
        "expected_ms": 5000,
        "tolerance_ms": 0,
        "lossless": True,
        "duration": 5,
        "stereo_left": True,
    },
}
MODULE_FIXTURES = {
    "wav": ["wav"],
    "mpg123": ["mp3"],
    "aac": ["m4a"],
    "vorbis": ["ogg"],
    "ffaudio": ["wav", "mp3", "m4a", "ogg"],
}
NETWORK_MODULES = {"mpg123", "vorbis", "ffaudio"}
EQ_MODULES = {"mpg123", "ffaudio"}
LEGACY_DB_PER_UNIT = 0.6020599913279624


def f32(value):
    import struct
    return struct.unpack("f", struct.pack("f", value))[0]


def clamp_db(value):
    return max(-12.0, min(12.0, value))


def effective_legacy_db(value):
    return f32(clamp_db(f32(value) * LEGACY_DB_PER_UNIT))


def effective_native_db(value):
    return f32(clamp_db(f32(value)))


_EQ_ROCK_DB = [8.0, 4.8, -5.6, -8.0, -3.2, 4.0, 8.8, 11.2, 11.2, 11.2]
EQ_CURVES = {
    "benchmark": {
        "description": "Historical benchmark ten-band curve in legacy XMMS units; effective dB uses 0.6020599913279624 dB per legacy unit",
        "legacy_preamp": 0.0,
        "legacy_bands": [6.0, 4.0, 2.0, 0.0, -2.0, -2.0, 0.0, 2.0, 4.0, 6.0],
        "db_preamp": 0.0,
        "db_bands": [effective_legacy_db(v) for v in
                     [6.0, 4.0, 2.0, 0.0, -2.0, -2.0, 0.0, 2.0, 4.0, 6.0]],
    },
    "rock": {
        "description": "Winamp Rock seed curve in native decibels; legacy values are the inverse conversion",
        "legacy_preamp": 0.0,
        "legacy_bands": [v / LEGACY_DB_PER_UNIT for v in _EQ_ROCK_DB],
        "db_preamp": 0.0,
        "db_bands": list(_EQ_ROCK_DB),
    },
    "endpoints": {
        "description": "Alternating +12 and -12 dB native endpoints; legacy +20/-20 saturates to the same clamped +/-12 dB range",
        "legacy_preamp": 0.0,
        "legacy_bands": [20.0, -20.0] * 5,
        "db_preamp": 0.0,
        "db_bands": [12.0, -12.0] * 5,
    },
    "flat": {
        "description": "Active equalizer with zero preamp and all ten bands at 0 dB",
        "legacy_preamp": 0.0,
        "legacy_bands": [0.0] * 10,
        "db_preamp": 0.0,
        "db_bands": [0.0] * 10,
    },
}


def curve_metadata(name, interface):
    curve = EQ_CURVES[name]
    if interface == "legacy":
        preamp = curve["legacy_preamp"]
        bands = curve["legacy_bands"]
        units = "legacy_units"
        effective_preamp = effective_legacy_db(preamp)
        effective_bands = [effective_legacy_db(v) for v in bands]
    else:
        preamp = curve["db_preamp"]
        bands = curve["db_bands"]
        units = "db"
        effective_preamp = effective_native_db(preamp)
        effective_bands = [effective_native_db(v) for v in bands]
    return {
        "curve": name,
        "description": curve["description"],
        "interface": interface,
        "units": units,
        "requested_preamp": preamp,
        "requested_bands": list(bands),
        "effective_preamp_db": effective_preamp,
        "effective_bands_db": effective_bands,
    }


def curve_definitions(names):
    return {
        name: {
            "description": EQ_CURVES[name]["description"],
            "legacy": curve_metadata(name, "legacy"),
            "native": curve_metadata(name, "native"),
        }
        for name in names
    }


def utcnow():
    return datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def run_capture_rc(cmd, cwd=None, env=None):
    try:
        p = subprocess.run(cmd, cwd=cwd, env=env, text=True,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        return p.returncode, p.stdout.strip()
    except OSError:
        return 127, ""


def run_capture(cmd, cwd=None, env=None):
    return run_capture_rc(cmd, cwd=cwd, env=env)[1]


def first_line(cmd):
    out = run_capture(cmd)
    return out.splitlines()[0] if out else None


def decode_output(data):
    if data is None:
        return ""
    if isinstance(data, str):
        return data
    return data.decode("utf-8", errors="replace")


def run_checked(command, prefixes, label, cwd=None, env=None):
    proc = subprocess.run(
        command, cwd=cwd, env=env, stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT)
    if proc.returncode == 0:
        return proc
    command_text = shlex.join(
        redact_string(str(arg), prefixes) for arg in command)
    message = f"{label} failed (exit {proc.returncode}): {command_text}"
    output = decode_output(proc.stdout).strip()
    if output:
        message += "\n" + redact_string(output, prefixes)
    raise RuntimeError(message)


def git(*args):
    return run_capture(["git", "-C", str(ROOT), *args])


def package_versions():
    packages = [
        "libgtk-4-1", "libglib2.0-0t64", "libglib2.0-0", "libavformat62",
        "libavcodec62", "libavutil60", "libswresample6", "libavformat60",
        "libavcodec60", "libavutil58", "libswresample4", "ffmpeg",
        "libvorbisfile3", "libvorbis0a", "libogg0", "libasound2t64",
        "libmikmod3",
    ]
    result = {}
    for name in packages:
        rc, out = run_capture_rc(["dpkg-query", "-W", "-f=${Version}", name])
        if rc == 0 and out:
            result[name] = out
    pkgconfig = {}
    for name in ("gtk4", "glib-2.0", "libavformat", "libavcodec",
                 "libavutil", "libswresample", "vorbis", "vorbisfile", "ogg"):
        rc, version = run_capture_rc(["pkg-config", "--modversion", name])
        if rc == 0 and version:
            pkgconfig[name] = version
    return {"dpkg": result, "pkg_config": pkgconfig}


def build_flags():
    makefile = ROOT / "Makefile"
    if makefile.exists():
        text = makefile.read_text(errors="replace")
        flags = {}
        for name in ("CC", "CFLAGS", "CPPFLAGS", "LDFLAGS", "VERSION"):
            m = re.search(rf"^{name} = (.*)$", text, re.M)
            if m:
                flags[name] = m.group(1).strip()
        if flags:
            return flags
    for profile in ("audio-enabled", "debugoptimized", "debug", "default",
                    "release", "ci"):
        cc_path = ROOT / "build" / profile / "compile_commands.json"
        if not cc_path.exists():
            continue
        try:
            entries = json.loads(cc_path.read_text())
        except (OSError, json.JSONDecodeError):
            continue
        sample = next((e for e in entries
                       if e.get("file", "").endswith("Input/ffaudio/plugin.c")),
                      entries[0] if entries else None)
        if sample:
            return {
                "system": "meson",
                "profile": profile,
                "sample_file": sample.get("file"),
                "sample_command": sample.get("command"),
            }
    return {}


def collect_environment():
    model = run_capture(["sh", "-c",
                         "sed -n 's/^model name[[:space:]]*: //p' /proc/cpuinfo | head -1"])
    meminfo = run_capture(["sh", "-c",
                           "sed -n 's/^MemTotal:[[:space:]]*//p' /proc/meminfo"])
    driver_files = [
        ROOT / "tools" / "bench-input.py",
        ROOT / "tools" / "bench-input.c",
        ROOT / "tools" / "bench-input-report.c",
        ROOT / "tools" / "bench-input-report.h",
        ROOT / "tools" / "bench-input-eq.c",
        ROOT / "tools" / "bench-input-eq.h",
        ROOT / "tools" / "bench-input-stubs.c",
    ]
    driver_hash = hashlib.sha256()
    for path in driver_files:
        driver_hash.update(path.read_bytes())
    return {
        "recorded_at": utcnow(),
        "revision": git("rev-parse", "HEAD"),
        "revision_subject": git("log", "-1", "--pretty=%s"),
        "dirty": bool(git("status", "--porcelain")),
        "driver_sha256": driver_hash.hexdigest(),
        "hostname": platform.node(),
        "platform": platform.platform(),
        "kernel": platform.release(),
        "cpu_model": model,
        "logical_cpus": os.cpu_count(),
        "memory_total": meminfo,
        "load_average": [round(v, 2) for v in os.getloadavg()],
        "compiler": first_line([os.environ.get("CC", "cc"), "--version"]),
        "build_flags": build_flags(),
        "ffmpeg": first_line(["ffmpeg", "-version"]),
        "packages": package_versions(),
        "output_sink": "tests/input-harness virtual S16 sink: unpaced 64 KiB always-free; paced 64 KiB with real-time byte clock",
        "effects": "disabled by default; --processing eq repeats with plugin set_eq when available (mpg123 ten-band EQ)",
        "cache_state": "fixtures generated and warmed in page cache; fresh empty HOME/XDG dirs per process; kernel page cache not dropped",
        "cpu_pinning": "none",
        "process_metrics": "/usr/bin/time -f '%e\\t%U\\t%S\\t%M\\t%P\\t%x'",
    }


def ensure_fixtures(directory, force=False, allow_mismatch=False,
                    prefixes=None):
    directory = Path(directory).resolve()
    if prefixes is None:
        prefixes = redaction_prefixes(directory)
    directory.mkdir(parents=True, exist_ok=True)
    ref_dir = directory / "reference"
    ref_dir.mkdir(exist_ok=True)
    ffmpeg_version = first_line(["ffmpeg", "-version"])
    manifest = {}
    for key, spec in FIXTURES.items():
        path = directory / spec["name"]
        if spec.get("stereo_left"):
            sine = ("sine=frequency=997:sample_rate=44100:duration=" +
                    str(spec["duration"]))
            command = [
                "ffmpeg", "-nostdin", "-loglevel", "error", "-y",
                "-f", "lavfi", "-i", sine,
                "-filter_complex",
                "[0:a]pan=stereo|c0=c0|c1=0*c0[a]",
                "-map", "[a]", "-ac", "2", str(path),
            ]
            source_note = ("Generated locally with FFmpeg lavfi from " + sine +
                           " panned to a left-only stereo signal; "
                           "no third-party content")
        else:
            command = [
                "ffmpeg", "-nostdin", "-loglevel", "error", "-y",
                "-f", "lavfi", "-i", FFMPEG_SINE, "-ac", "2",
                *spec.get("extra_args", []), str(path),
            ]
            source_note = ("Generated locally with FFmpeg lavfi sine from " +
                           FFMPEG_SINE + "; no third-party content")
        if force or not path.exists():
            run_checked(command, prefixes, "ffmpeg fixture generation")
        digest = sha256_file(path)
        size = path.stat().st_size
        doc_match = digest == spec["doc_sha256"]
        if not doc_match and not spec.get("doc_mismatch_exception") and not allow_mismatch:
            raise RuntimeError(
                f"{path}: sha256 {digest} does not match documented "
                f"{spec['doc_sha256']} (use --allow-mismatch to proceed)")
        ref = ref_dir / (spec["name"] + ".s16le")
        ref_cmd = [
            "ffmpeg", "-nostdin", "-loglevel", "error", "-y", "-i", str(path),
            "-f", "s16le", "-acodec", "pcm_s16le", str(ref),
        ]
        if force or not ref.exists():
            run_checked(ref_cmd, prefixes, "ffmpeg reference decode")
        ref_size = ref.stat().st_size
        manifest[key] = {
            "key": key,
            "name": spec["name"],
            "path": str(path),
            "sha256": digest,
            "bytes": size,
            "documented_sha256": spec["doc_sha256"],
            "documented_hash_match": doc_match,
            "documented_hash_exception": spec.get("doc_mismatch_exception"),
            "license": source_note,
            "ffmpeg_command": command,
            "ffmpeg_version": ffmpeg_version,
            "reference_pcm": {
                "path": str(ref),
                "sha256": sha256_file(ref),
                "bytes": ref_size,
                "frames": ref_size // 4,
                "ffmpeg_command": ref_cmd,
            },
        }
    (directory / "fixtures.json").write_text(
        json.dumps(redact_value({
            "schema": "xmms-bench-fixtures-v1",
            "generated_at": utcnow(),
            "fixtures": manifest,
        }, prefixes), indent=2) + "\n")
    return manifest


def libxmms_dir():
    for name in ("audio-enabled", "debugoptimized", "debug", "default",
                 "release", "ci"):
        candidate = ROOT / "build" / name / "libxmms"
        if (candidate / "libxmms.so").exists():
            return candidate
    return ROOT / "build" / "debug" / "libxmms"


def build_helper(out_dir, prefixes=None):
    if prefixes is None:
        prefixes = redaction_prefixes(out_dir)
    build_dir = Path(out_dir) / "helper"
    build_dir.mkdir(parents=True, exist_ok=True)
    exe = build_dir / "bench-input"
    sources = [
        ROOT / "tools" / "bench-input.c",
        ROOT / "tools" / "bench-input-eq.c",
        ROOT / "tools" / "bench-input-report.c",
        ROOT / "tools" / "bench-input-stubs.c",
        ROOT / "tests" / "input-harness.c",
        ROOT / "tools" / "bench-input-eq.h",
        ROOT / "tools" / "bench-input-report.h",
        ROOT / "tools" / "bench-input-stubs.c",
        ROOT / "tests" / "input-harness.h",
    ]
    if exe.exists() and all(src.stat().st_mtime <= exe.stat().st_mtime for src in sources):
        return exe
    cflags = run_capture(["pkg-config", "--cflags", "gtk4"]).split()
    libs = run_capture(["pkg-config", "--libs", "gtk4"]).split()
    libxmms = libxmms_dir()
    cmd = [
        os.environ.get("CC", "cc"), "-O2", "-g", "-Wall", "-Wextra",
        f"-I{ROOT}", f"-I{ROOT / 'xmms'}", f"-I{ROOT / 'libxmms'}",
        f"-I{ROOT / 'tests'}", f"-I{ROOT / 'tools'}", *cflags,
        str(ROOT / "tools" / "bench-input.c"),
        str(ROOT / "tools" / "bench-input-eq.c"),
        str(ROOT / "tools" / "bench-input-report.c"),
        str(ROOT / "tools" / "bench-input-stubs.c"),
        str(ROOT / "tests" / "input-harness.c"),
        "-o", str(exe), f"-L{libxmms}", f"-Wl,-rpath,{libxmms}",
        "-rdynamic", "-Wl,--no-as-needed", "-lxmms", *libs,
        "-ldl", "-lm", "-lpthread",
    ]
    run_checked(cmd, prefixes, "helper build")
    return exe


def discover_modules(plugin_dirs, explicit):
    modules = {}
    for item in explicit or []:
        if "=" not in item:
            raise RuntimeError(f"--module expects NAME=PATH, got {item!r}")
        name, path = item.split("=", 1)
        modules[name] = str(Path(path).resolve())
    for directory in plugin_dirs or []:
        base = Path(directory).resolve()
        if not base.exists():
            raise RuntimeError(f"plugin directory not found: {base}")
        for path in sorted(base.glob("*.so")):
            name = path.name
            if name.startswith("lib"):
                name = name[3:]
            if name.endswith(".so"):
                name = name[:-3]
            modules.setdefault(name, str(path))
        for path in sorted(base.rglob("*.so")):
            name = path.name
            if name.startswith("lib"):
                name = name[3:]
            if name.endswith(".so"):
                name = name[:-3]
            modules.setdefault(name, str(path))
    if not modules:
        raise RuntimeError("no input modules found (use --module NAME=PATH or --plugin-dir DIR)")
    return modules


def package_info(path, cache):
    if path in cache:
        return cache[path]
    info = {"package": None, "package_version": None, "package_installed_kb": None}
    resolved = str(Path(path).resolve())
    rc, owner = run_capture_rc(["dpkg-query", "-S", resolved])
    pkg = None
    if rc == 0 and owner and ": " in owner:
        pkg = owner.splitlines()[0].split(": ", 1)[0]
    if pkg:
        info["package"] = pkg
        rc, out = run_capture_rc(["dpkg-query", "-W", "-f=${Version}\t${Installed-Size}", pkg])
        if rc == 0 and out and "\t" in out:
            version, size = out.split("\t", 1)
            info["package_version"] = version
            try:
                info["package_installed_kb"] = int(size)
            except ValueError:
                pass
    cache[path] = info
    return info


def footprint_for_files(paths, env, cache, tree=None, snap=None, base_paths=None):
    closure = {}
    modules = {}
    all_paths = list(paths) + list(base_paths or [])
    for raw in all_paths:
        path = Path(raw).resolve()
        if raw in paths:
            modules[str(path)] = {
                "sha256": sha256_file(path) if path.exists() else None,
                "bytes": path.stat().st_size if path.exists() else None,
            }
        out = run_capture(["ldd", str(path)], env=env)
        for line in out.splitlines():
            line = line.strip()
            m = re.match(r"^(\S+)\s+=>\s+(\S+)\s+\(", line)
            if m:
                name, resolved = m.group(1), m.group(2)
                if resolved in ("not", "not found"):
                    continue
            else:
                m = re.match(r"^(/\S+)\s+\(", line)
                if not m:
                    continue
                resolved = m.group(1)
                name = Path(resolved).name
            if resolved == "not found" or not Path(resolved).exists():
                continue
            real = str(Path(resolved).resolve())
            entry = closure.setdefault(real, {
                "names": set(),
                "path": real,
                "bytes": Path(real).stat().st_size if Path(real).exists() else 0,
            })
            entry["names"].add(name)
    entries = []
    packages = {}
    total_bytes = 0
    package_installed_kb = 0
    for real in sorted(closure):
        item = closure[real]
        pinfo = package_info(real, cache)
        entries.append({
            "names": sorted(item["names"]),
            "path": real,
            "bytes": item["bytes"],
            "package": pinfo["package"],
            "package_version": pinfo["package_version"],
            "package_installed_kb": pinfo["package_installed_kb"],
        })
        total_bytes += item["bytes"]
        pkg = pinfo["package"]
        if pkg and pkg not in packages:
            packages[pkg] = pinfo
            if pinfo["package_installed_kb"] is not None:
                package_installed_kb += pinfo["package_installed_kb"]
    result = {
        "modules": modules,
        "base_libraries": [str(Path(p).resolve()) for p in (base_paths or [])],
        "module_bytes": sum(v["bytes"] or 0 for v in modules.values()),
        "dependency_closure": entries,
        "dependency_count": len(entries),
        "dependency_file_bytes": total_bytes,
        "dependency_packages": {k: {"version": v["package_version"],
                                    "installed_kb": v["package_installed_kb"]}
                                for k, v in sorted(packages.items())},
        "dependency_package_installed_bytes": package_installed_kb * 1024,
    }
    if tree:
        root = Path(tree).resolve()
        files = [p for p in root.rglob("*") if p.is_file()]
        result["tree"] = {
            "path": str(root),
            "files": len(files),
            "bytes": sum(p.stat().st_size for p in files),
        }
    if snap:
        snap_path = Path(snap).resolve()
        result["snap"] = {
            "path": str(snap_path),
            "compressed_bytes": snap_path.stat().st_size if snap_path.exists() else None,
            "sha256": sha256_file(snap_path) if snap_path.exists() else None,
        }
    return result


class LoopbackServer:
    def __init__(self, fixture_path, delay_ms, stall_ms=30000):
        data = Path(fixture_path).read_bytes()
        ext = Path(fixture_path).suffix
        parent = self

        class Handler(http.server.BaseHTTPRequestHandler):
            protocol_version = "HTTP/1.1"

            def log_message(self, fmt, *args):
                pass

            def do_GET(self):
                if self.path.startswith("/stall"):
                    time.sleep(parent.stall_ms / 1000.0)
                    return
                if self.path.startswith("/delay"):
                    time.sleep(parent.delay_ms / 1000.0)
                    try:
                        self.send_response(200)
                        self.send_header("Content-Type", "application/octet-stream")
                        self.send_header("Content-Length", str(len(parent.data)))
                        self.send_header("Connection", "close")
                        self.end_headers()
                        self.wfile.write(parent.data)
                        self.wfile.flush()
                    except (BrokenPipeError, ConnectionResetError, OSError):
                        pass
                    return
                self.send_error(404)

        class Server(socketserver.ThreadingMixIn, http.server.HTTPServer):
            daemon_threads = True
            allow_reuse_address = True

        self.data = data
        self.ext = ext
        self.delay_ms = delay_ms
        self.stall_ms = stall_ms
        self.server = Server(("127.0.0.1", 0), Handler)
        self.port = self.server.server_address[1]
        self.thread = threading.Thread(target=self.server.serve_forever,
                                       kwargs={"poll_interval": 0.05}, daemon=True)

    def __enter__(self):
        self.thread.start()
        return self

    def __exit__(self, *exc):
        self.server.shutdown()
        self.server.server_close()
        self.thread.join(timeout=2)
        return False

    def url(self, kind, extra=""):
        name = "delay" if kind == "delay" else "stall"
        return f"http://127.0.0.1:{self.port}/{name}{extra}{self.ext}"


def run_one(helper, out_dir, trial_id, module_name, module_path, fixture_key,
            fixture, mode, processing, extra_args, url, env_base, prefixes=None,
            timeout=120):
    trial_dir = out_dir / "raw"
    log_dir = out_dir / "logs"
    trial_dir.mkdir(parents=True, exist_ok=True)
    log_dir.mkdir(parents=True, exist_ok=True)
    metrics_path = log_dir / f"{trial_id}.time"
    result_path = trial_dir / f"{trial_id}.result.json"
    log_path = log_dir / f"{trial_id}.log"
    target = url if url else fixture["path"]
    args = [
        TIME, "-f", TIME_FMT, "-o", str(metrics_path), "--",
        str(helper), "--module", module_path, "--file", target,
        "--mode", mode, "--json", str(result_path),
    ]
    if mode in ("unpaced", "seek"):
        args += ["--expected-rate", "44100", "--expected-channels", "2"]
    if mode == "unpaced":
        spec = FIXTURES[fixture_key]
        args += ["--expected-ms", str(spec["expected_ms"]),
                 "--duration-tolerance-ms", str(spec["tolerance_ms"]),
                 "--reference-pcm", fixture["reference_pcm"]["path"]]
        if (spec["lossless"] and processing == "none"
                and not extra_args.get("allow_pcm_mismatch")):
            args += ["--require-exact"]
    elif mode == "seek":
        spec = FIXTURES[fixture_key]
        args += ["--reference-pcm", fixture["reference_pcm"]["path"],
                 "--seek-sec", str(extra_args.get("seek_sec", 10))]
        if (spec["lossless"] and processing == "none"
                and not extra_args.get("allow_pcm_mismatch")):
            args += ["--require-exact"]
    elif mode == "paced":
        args += ["--paced-ms", str(extra_args.get("paced_ms", 2000))]
    elif mode == "network-startup":
        args += ["--timeout-ms", "5000"]
    elif mode == "network-stall":
        args += ["--stall-ms", str(extra_args.get("stall_ms", 250)),
                 "--timeout-ms", "1000"]
    if processing == "eq":
        eq_meta = extra_args["eq_meta"]
        args += [
            "--eq",
            "--eq-interface", eq_meta["interface"],
            "--eq-curve", eq_meta["curve"],
            "--eq-preamp", repr(eq_meta["requested_preamp"]),
            "--eq-bands", ",".join(repr(v) for v in
                                   eq_meta["requested_bands"]),
        ]
        if module_name == "ffaudio":
            args.append("--eq-before-play")
    if extra_args.get("write_pcm"):
        args += ["--write-pcm", extra_args["write_pcm"]]

    if prefixes is None:
        prefixes = redaction_prefixes(out_dir)
    home = Path(tempfile.mkdtemp(prefix="bench-home-", dir=out_dir / "homes"))
    env = dict(env_base)
    env.update({
        "HOME": str(home),
        "XDG_CONFIG_HOME": str(home / "config"),
        "XDG_CACHE_HOME": str(home / "cache"),
        "XDG_DATA_HOME": str(home / "data"),
        "LC_ALL": "C.UTF-8",
        "TZ": "UTC",
        "GTK_A11Y": "none",
        "MALLOC_PERTURB_": "0",
        "XMMS_BENCH_REDACT": redaction_env(prefixes),
    })
    started_at = utcnow()
    started = time.monotonic()
    try:
        try:
            proc = subprocess.run(args, env=env, stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT, timeout=timeout)
            rc = proc.returncode
            log_text = decode_output(proc.stdout)
        except subprocess.TimeoutExpired as exc:
            rc = 124
            log_text = decode_output(
                exc.stdout if exc.stdout is not None else exc.output)
        log_text = redact_string(log_text, prefixes)
        log_path.write_text(log_text)
        elapsed = time.monotonic() - started
        result = None
        if result_path.exists():
            try:
                result = json.loads(result_path.read_text())
            except json.JSONDecodeError:
                result = None
        time_fields = {}
        if metrics_path.exists():
            lines = metrics_path.read_text().strip().splitlines()
            fields = lines[-1].split("\t") if lines else []
            if len(fields) >= 6:
                wall, user, sys_, rss, pct, trc = fields[-6:]
                try:
                    time_fields = {
                        "wall_seconds": float(wall),
                        "user_seconds": float(user),
                        "system_seconds": float(sys_),
                        "cpu_seconds": round(float(user) + float(sys_), 3),
                        "max_rss_kb": int(rss),
                        "cpu_percent": int(pct.rstrip("%")) if pct.rstrip("%").isdigit() else None,
                        "exit_code": int(trc),
                    }
                except ValueError:
                    time_fields = {}
        raw = {
            "trial_id": trial_id,
            "started_at": started_at,
            "finished_at": utcnow(),
            "elapsed_seconds": round(elapsed, 4),
            "module": module_name,
            "module_path": module_path,
            "module_sha256": sha256_file(module_path),
            "fixture": fixture_key,
            "fixture_name": fixture["name"],
            "fixture_sha256": fixture["sha256"],
            "processing": processing,
            "mode": mode,
            "target": target,
            "command": args,
            "exit_code": rc,
            "gnu_time": time_fields,
            "result": result,
            "log_tail": log_path.read_text(errors="replace")[-2000:],
        }
        raw = redact_value(raw, prefixes)
        (trial_dir / f"{trial_id}.json").write_text(
            json.dumps(raw, indent=2) + "\n")
        return raw
    finally:
        shutil.rmtree(home, ignore_errors=True)
        try:
            result_path.unlink()
        except FileNotFoundError:
            pass


def stats(values):
    values = [v for v in values if isinstance(v, (int, float)) and math.isfinite(v)]
    if not values:
        return None
    ordered = sorted(values)
    n = len(ordered)
    p95 = ordered[max(0, min(n - 1, math.ceil(0.95 * n) - 1))]
    return {
        "n": n,
        "median": round(statistics.median(ordered), 4),
        "p95": round(p95, 4),
        "min": round(min(ordered), 4),
        "max": round(max(ordered), 4),
        "stdev": round(statistics.stdev(ordered), 4) if n > 1 else 0.0,
    }


def comparison_sides(sides, mode):
    trial_hashes = {
        label: list(hashes) for label, hashes in sorted(sides.items())
    }
    unique = {}
    variable = []
    missing = False
    for label, hashes in trial_hashes.items():
        values = sorted({h for h in hashes if h is not None})
        unique[label] = values
        if not values or any(h is None for h in hashes):
            missing = True
        if len(values) > 1:
            variable.append(label)
    all_hashes = {h for values in unique.values() for h in values}
    stable = not variable and not missing
    identical = stable and len(all_hashes) == 1
    if variable:
        status = "variable"
    elif missing:
        status = "incomplete"
    elif identical:
        status = "identical"
    else:
        status = "different"
    return {
        "mode": mode,
        "identical": identical,
        "stable": stable,
        "status": status,
        "variable": variable,
        "trials": {label: len(hashes)
                   for label, hashes in trial_hashes.items()},
        "sha256": unique,
        "trial_sha256": trial_hashes,
    }


def build_comparisons(measured):
    pcm_comparisons = []
    by_fixture = {}
    for trial in measured:
        if trial["mode"] == "unpaced" and trial["processing"] == "none":
            by_fixture.setdefault(trial["fixture"], {}).setdefault(
                trial["module"], []).append(
                    trial["result"].get("pcm_sha256"))
    for fixture, modules in sorted(by_fixture.items()):
        if len(modules) > 1:
            entry = {"fixture": fixture, "modules": sorted(modules)}
            entry.update(comparison_sides(modules, "unpaced"))
            pcm_comparisons.append(entry)
    eq_pcm_comparisons = []
    eq_by_fixture = {}
    eq_by_module = {}
    for trial in measured:
        if trial["processing"] != "eq":
            continue
        meta = trial.get("eq") or {}
        degree = trial["result"].get("pcm_sha256")
        key = (trial["fixture"], meta.get("curve"), meta.get("interface"),
               trial["mode"])
        eq_by_fixture.setdefault(key, {}).setdefault(
            trial["module"], []).append(degree)
        key = (trial["fixture"], meta.get("curve"), trial["module"],
               trial["mode"])
        eq_by_module.setdefault(key, {}).setdefault(
            meta.get("interface"), []).append(degree)
    for (fixture, curve, interface, mode), sides in sorted(
            eq_by_fixture.items()):
        if len(sides) > 1:
            entry = {
                "fixture": fixture, "curve": curve,
                "interface": interface, "mode": mode,
                "modules": sorted(sides),
            }
            entry.update(comparison_sides(sides, mode))
            eq_pcm_comparisons.append(entry)
    for (fixture, curve, module, mode), sides in sorted(
            eq_by_module.items()):
        if len(sides) > 1:
            entry = {
                "fixture": fixture, "curve": curve, "module": module,
                "mode": mode, "interfaces": sorted(sides),
            }
            entry.update(comparison_sides(sides, mode))
            eq_pcm_comparisons.append(entry)
    return pcm_comparisons, eq_pcm_comparisons


def redact_string(value, prefixes):
    for old, new in prefixes:
        value = value.replace(old, new)
    return value


def redact_value(value, prefixes):
    if isinstance(value, dict):
        return {redact_string(key, prefixes) if isinstance(key, str) else key:
                redact_value(item, prefixes)
                for key, item in value.items()}
    if isinstance(value, list):
        return [redact_value(item, prefixes) for item in value]
    if isinstance(value, str):
        return redact_string(value, prefixes)
    return value


def explicit_module_dirs(module_items):
    directories = []
    for item in module_items or []:
        if not isinstance(item, str) or "=" not in item:
            continue
        _, path = item.split("=", 1)
        if path:
            directories.append(Path(path).resolve().parent)
    return directories


def redaction_prefixes(out_dir, plugin_dirs=None, module_items=None,
                       fixtures_dir=None, tree=None, snap=None,
                       combined=None):
    candidates = [
        (str(ROOT), "<checkout>"),
        (str(Path.home()), "<home>"),
    ]
    if out_dir is not None:
        candidates.append((str(Path(out_dir).resolve()), "<out>"))
    for directory in plugin_dirs or []:
        if directory:
            candidates.append(
                (str(Path(directory).resolve()), "<plugin-dir>"))
    for directory in explicit_module_dirs(module_items):
        if directory != directory.parent:
            candidates.append((str(directory), "<plugin-dir>"))
    if fixtures_dir:
        directory = Path(fixtures_dir).resolve()
        if directory != directory.parent:
            candidates.append((str(directory), "<fixtures>"))
    for value, marker in ((tree, "<tree-dir>"), (snap, "<snap-dir>")):
        if value:
            parent = Path(value).resolve().parent
            if parent != parent.parent:
                candidates.append((str(parent), marker))
    if combined:
        parent = Path(combined).resolve().parent
        if parent != parent.parent:
            candidates.append((str(parent), "<out>"))
    prefixes = []
    seen = set()
    for old, new in sorted(candidates, key=lambda item: len(item[0]),
                           reverse=True):
        if old and old not in seen:
            seen.add(old)
            prefixes.append((old, new))
    return prefixes


def redaction_env(prefixes):
    lines = []
    for old, new in prefixes:
        old_b64 = base64.b64encode(old.encode()).decode("ascii")
        new_b64 = base64.b64encode(new.encode()).decode("ascii")
        lines.append(f"{old_b64}\t{new_b64}")
    return "\n".join(lines)


def summarize(trials, environment, fixtures, footprint, extra_notes=None, parameters=None):
    measured = [t for t in trials if t.get("measurement") == "measured"
                and t.get("exit_code") == 0 and t.get("result")
                and t["result"].get("ok")]
    groups = {}
    for trial in measured:
        r = trial["result"]
        eq_meta = trial.get("eq") or {}
        key = (trial["module"], trial["fixture"], trial["processing"],
               eq_meta.get("interface"), eq_meta.get("curve"), trial["mode"])
        groups.setdefault(key, []).append(trial)
    group_list = []
    metric_names = [
        "first_pcm_ms", "play_call_ms", "eof_ms", "stop_ms", "total_ms",
        "seek_call_ms", "seek_to_first_pcm_ms", "seek_position_ms",
        "frames", "pcm_peak", "pcm_rms", "left_peak", "right_peak",
        "left_rms", "right_rms", "pcm_bytes", "claim_ms",
        "reference_diff_bytes", "reference_max_sample_diff",
        "seek_reference_diff_samples", "seek_reference_max_sample_diff",
    ]
    for key in sorted(groups):
        module, fixture, processing, eq_interface, eq_curve, mode = key
        items = groups[key]
        st = {}
        for name in metric_names:
            values = [t["result"].get(name) for t in items]
            if any(v is not None for v in values):
                st[name] = stats([v for v in values if v is not None])
        for name in ("wall_seconds", "cpu_seconds", "user_seconds",
                     "system_seconds", "max_rss_kb", "cpu_percent"):
            values = [t.get("gnu_time", {}).get(name) for t in items]
            if any(v is not None for v in values):
                st[name] = stats([v for v in values if v is not None])
        derived = {}
        audio_seconds = []
        realtime = []
        paced_cpu_ratio = []
        for t in items:
            r = t["result"]
            rate = r.get("rate") or 0
            frames = r.get("frames") or 0
            if rate > 0 and frames > 0:
                audio_seconds.append(frames / rate)
            if mode == "unpaced" and rate > 0 and frames > 0 and r.get("eof_ms", 0) > 0:
                realtime.append((frames / rate) / (r["eof_ms"] / 1000.0))
            if mode == "paced":
                gt = t.get("gnu_time", {})
                wall = t.get("elapsed_seconds") or 0
                if wall > 0 and gt.get("cpu_seconds") is not None:
                    paced_cpu_ratio.append(gt["cpu_seconds"] / wall)
        if audio_seconds:
            derived["audio_seconds"] = stats(audio_seconds)
        if realtime:
            derived["decode_realtime_factor"] = stats(realtime)
        if paced_cpu_ratio:
            derived["cpu_to_wall_ratio"] = stats(paced_cpu_ratio)
        hashes = sorted({t["result"].get("pcm_sha256") for t in items
                         if t["result"].get("pcm_sha256")})
        entry = {
            "module": module,
            "module_path": items[0]["module_path"],
            "module_sha256": items[0]["module_sha256"],
            "fixture": fixture,
            "processing": processing,
            "eq_interface": eq_interface,
            "eq_curve": eq_curve,
            "eq": items[0].get("eq") if processing == "eq" else None,
            "eq_band_hz": next((t["result"].get("eq_band_hz") for t in items
                                if t["result"].get("eq_band_hz")), None),
            "mode": mode,
            "trials": len(items),
            "eq_applied": any(t["result"].get("eq_applied") for t in items),
            "description": items[0]["result"].get("description"),
            "stats": st,
            "derived": derived,
            "pcm_sha256": hashes,
            "reference_exact_all": all(t["result"].get("reference_exact", True)
                                       for t in items),
            "seek_reference_exact_all": all(
                t["result"].get("seek_reference_exact", True) for t in items),
            "format_ok_all": all(t["result"].get("format_ok") for t in items),
            "duration_ok_all": all(t["result"].get("duration_ok") for t in items),
        }
        group_list.append(entry)
    pcm_comparisons, eq_pcm_comparisons = build_comparisons(measured)
    checks = {}
    for entry in group_list:
        st = entry["stats"]
        if entry["mode"] == "paced":
            stop = st.get("stop_ms", {}).get("median")
            checks.setdefault("local_stop", []).append({
                "module": entry["module"], "fixture": entry["fixture"],
                "processing": entry["processing"],
                "median_stop_ms": stop,
                "provisional_target_ms": 250,
                "within_target": stop is not None and stop <= 250,
            })
        if entry["mode"] in ("network-startup", "network-stall"):
            stop = st.get("stop_ms", {}).get("median")
            play = st.get("play_call_ms", {}).get("median")
            checks.setdefault(entry["mode"], []).append({
                "module": entry["module"], "fixture": entry["fixture"],
                "processing": entry["processing"],
                "median_stop_ms": stop, "median_play_call_ms": play,
                "provisional_stop_target_ms": 1000,
                "provisional_play_thread_target_ms": 250,
                "within_stop_target": stop is not None and stop <= 1000,
                "within_play_thread_target": play is not None and play <= 250,
            })
    summary = {
        "schema": "xmms-bench-input-v2",
        "generated_at": utcnow(),
        "environment": environment,
        "fixtures": {k: {
            "name": v["name"], "sha256": v["sha256"], "bytes": v["bytes"],
            "documented_sha256": v["documented_sha256"],
            "documented_hash_match": v["documented_hash_match"],
            "documented_hash_exception": v.get("documented_hash_exception"),
            "license": v["license"],
            "reference_pcm": {k2: v2 for k2, v2 in v["reference_pcm"].items()
                              if k2 != "ffmpeg_command"},
        } for k, v in fixtures.items()},
        "footprint": footprint,
        "eq_curves": curve_definitions(
            (parameters or {}).get("eq_curves", ["benchmark"])),
        "groups": group_list,
        "pcm_comparisons": pcm_comparisons,
        "eq_pcm_comparisons": eq_pcm_comparisons,
        "budget_checks": {
            "provisional_targets_ms": {
                "local_stop": 250,
                "network_source_including_stalled": 1000,
                "play_file_thread_no_network_wait": 250,
            },
            "results": checks,
            "approval": "Provisional only. Retirement budgets require explicit human review against legacy variation.",
        },
        "parameters": parameters or {},
        "raw_trial_count": len(trials),
        "measured_trial_count": len(measured),
        "raw_trial_format": "JSON object per fresh process at raw/<trial_id>.json and combined trials[]: environment, command, GNU time fields, helper-result timings, PCM digest/validation",
        "notes": extra_notes or [],
    }
    return summary


def cmd_fixtures(args):
    manifest = ensure_fixtures(args.dir, force=args.force,
                              allow_mismatch=args.allow_mismatch)
    for key, entry in manifest.items():
        print(f"{key}: {entry['sha256']}  {entry['name']}"
              f"  documented={entry['documented_hash_match']}")
    return 0


def cmd_footprint(args):
    prefixes = redaction_prefixes(
        Path(args.out).resolve().parent if args.out else None,
        args.plugin_dir, args.module, tree=args.tree, snap=args.snap)
    env = dict(os.environ)
    libxmms = libxmms_dir()
    env["LD_LIBRARY_PATH"] = str(libxmms) + (
        ":" + env["LD_LIBRARY_PATH"] if env.get("LD_LIBRARY_PATH") else "")
    modules = discover_modules(args.plugin_dir, args.module)
    if args.modules:
        allowed = {v.strip() for v in args.modules.split(",") if v.strip()}
        modules = {k: v for k, v in modules.items() if k in allowed}
    if not modules:
        raise RuntimeError("no matching modules selected")
    cache = {}
    result = {
        "schema": "xmms-bench-footprint-v1",
        "generated_at": utcnow(),
        "environment": collect_environment(),
        "modules": {},
    }
    base = [str(libxmms_dir() / "libxmms.so")]
    base = [b for b in base if Path(b).resolve().exists()]
    for name, path in sorted(modules.items()):
        result["modules"][name] = footprint_for_files(
            [path], env, cache, tree=args.tree, snap=args.snap,
            base_paths=base)
    result = redact_value(result, prefixes)
    out = json.dumps(result, indent=2) + "\n"
    if args.out:
        Path(args.out).write_text(out)
    else:
        print(out, end="")
    return 0


def cmd_run(args):
    out_dir = Path(args.out).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)
    (out_dir / "homes").mkdir(exist_ok=True)
    prefixes = redaction_prefixes(
        out_dir, args.plugin_dir, args.module,
        fixtures_dir=args.fixtures, tree=getattr(args, "tree", None),
        snap=args.snap, combined=args.combined)
    fixtures = ensure_fixtures(args.fixtures, force=args.regenerate_fixtures,
                               allow_mismatch=args.allow_mismatch,
                               prefixes=prefixes)
    modules = discover_modules(args.plugin_dir, args.module)
    allowed = set(args.modules.split(",")) if args.modules else None
    if allowed:
        modules = {k: v for k, v in modules.items() if k in allowed}
    if not modules:
        raise RuntimeError("no matching modules selected")
    helper = build_helper(out_dir, prefixes=prefixes)
    environment = redact_value(collect_environment(), prefixes)
    env = dict(os.environ)
    for key in ("MAKEFLAGS", "MFLAGS", "CFLAGS", "CPPFLAGS", "LDFLAGS",
                "CC", "CXX", "XMMS_BUILD_JOBS", "XMMS_BUILD_PRIORITY"):
        env.pop(key, None)
    libxmms = libxmms_dir()
    env["LD_LIBRARY_PATH"] = str(libxmms) + (
        ":" + env["LD_LIBRARY_PATH"] if env.get("LD_LIBRARY_PATH") else "")

    modes = [m.strip() for m in args.modes.split(",") if m.strip()]
    processing_modes = (["none", "eq"] if args.processing == "both"
                        else [args.processing])
    eq_interfaces = [v.strip() for v in args.eq_interfaces.split(",")
                     if v.strip()]
    for interface in eq_interfaces:
        if interface not in ("legacy", "native"):
            raise RuntimeError(f"unknown EQ interface {interface}")
    eq_curves = [v.strip() for v in args.eq_curves.split(",") if v.strip()]
    for curve in eq_curves:
        if curve not in EQ_CURVES:
            raise RuntimeError(f"unknown EQ curve {curve}")
    extra = {
        "paced_ms": args.paced_ms,
        "seek_sec": args.seek_sec,
        "stall_ms": args.stall_ms,
        "allow_pcm_mismatch": args.allow_pcm_mismatch,
    }
    trials = []
    raw_index = 0

    def execute(module_name, module_path, fixture_key, fixture, mode,
                processing, measurement, rep, url=None, write_pcm=None,
                eq_meta=None):
        nonlocal raw_index
        raw_index += 1
        proc_label = processing
        if eq_meta:
            proc_label = f"eq-{eq_meta['interface']}-{eq_meta['curve']}"
        trial_id = (f"{raw_index:04d}-{module_name}-{fixture_key}-{mode}-"
                    f"{proc_label}-{measurement}-{rep}")
        args_extra = dict(extra)
        if write_pcm:
            args_extra["write_pcm"] = str(write_pcm)
        if eq_meta:
            args_extra["eq_meta"] = eq_meta
        raw = run_one(helper, out_dir, trial_id, module_name, module_path,
                      fixture_key, fixture, mode, processing, args_extra,
                      url, env, prefixes=prefixes, timeout=args.timeout)
        raw["measurement"] = measurement
        raw["rep"] = rep
        if eq_meta:
            raw["eq"] = dict(eq_meta)
            raw["eq"]["apply_timing"] = (
                "before_play" if module_name == "ffaudio" else "after_play")
            raw["eq"]["band_hz"] = (raw.get("result") or {}).get(
                "eq_band_hz")
        raw = redact_value(raw, prefixes)
        (out_dir / "raw" / f"{trial_id}.json").write_text(
            json.dumps(raw, indent=2) + "\n")
        trials.append(raw)
        r = raw.get("result") or {}
        if raw["exit_code"] != 0 or not r.get("ok"):
            raise RuntimeError(
                f"trial {trial_id} failed (exit {raw['exit_code']}): "
                f"{r.get('error') or raw.get('log_tail', '')[-500:]}")
        if measurement == "measured" and not r.get("claimed"):
            raise RuntimeError(f"trial {trial_id}: module did not claim fixture")
        if measurement == "measured" and mode in ("unpaced", "seek"):
            if not r.get("format_ok"):
                raise RuntimeError(f"trial {trial_id}: PCM format validation failed")
        if measurement == "measured" and mode == "unpaced":
            spec = FIXTURES[fixture_key]
            if not r.get("duration_ok"):
                raise RuntimeError(f"trial {trial_id}: PCM duration validation failed")
            if (spec["lossless"] and processing == "none"
                    and not r.get("reference_exact")
                    and not args.allow_pcm_mismatch):
                raise RuntimeError(
                    f"trial {trial_id}: lossless PCM reference mismatch")
        if measurement == "measured" and mode == "seek":
            if not r.get("seek_first_pcm_seen"):
                raise RuntimeError(f"trial {trial_id}: seek did not produce PCM")
            if r.get("seek_position_ms", -1) < r.get("seek_target_ms", 0):
                raise RuntimeError(f"trial {trial_id}: seek position before target")
            spec = FIXTURES[fixture_key]
            if (spec["lossless"] and processing == "none"
                    and not r.get("seek_reference_exact")
                    and not args.allow_pcm_mismatch):
                raise RuntimeError(
                    f"trial {trial_id}: lossless seek PCM mismatch")
        if measurement == "measured" and mode == "paced":
            rate = r.get("rate", 0)
            frames = r.get("frames", 0)
            want = rate * max(0, args.paced_ms - 500) / 1000.0
            if not r.get("format_ok") or frames < want:
                raise RuntimeError(
                    f"trial {trial_id}: paced PCM validation failed "
                    f"({frames} frames, expected at least {want:.0f})")
        return raw

    for module_name in sorted(modules):
        module_path = modules[module_name]
        fixture_keys = MODULE_FIXTURES.get(module_name, [])
        if args.fixtures_for:
            fixture_keys = [f.strip() for f in args.fixtures_for.split(",")]
        if not fixture_keys:
            print(f"skipping unknown module {module_name}", file=sys.stderr)
            continue
        for fixture_key in fixture_keys:
            if fixture_key not in fixtures:
                raise RuntimeError(f"unknown fixture {fixture_key}")
            fixture = fixtures[fixture_key]
            for processing in processing_modes:
                if processing == "eq" and module_name not in EQ_MODULES:
                    continue
                if processing == "eq":
                    variants = [
                        (interface, curve, curve_metadata(curve, interface))
                        for interface in eq_interfaces
                        for curve in eq_curves
                    ]
                else:
                    variants = [(None, None, None)]
                for eq_interface, eq_curve, eq_meta in variants:
                    for mode in modes:
                        if mode in ("network-startup", "network-stall"):
                            if module_name not in NETWORK_MODULES:
                                continue
                            if fixture_key not in ("mp3", "ogg"):
                                continue
                            with LoopbackServer(
                                    fixture["path"],
                                    args.network_delay_ms,
                                    stall_ms=max(30000,
                                                 args.timeout * 1000)) as server:
                                url = server.url(
                                    "delay" if mode == "network-startup"
                                    else "stall")
                                execute(module_name, module_path, fixture_key,
                                        fixture, mode, processing, "warmup",
                                        0, url, eq_meta=eq_meta)
                                for rep in range(1, args.network_reps + 1):
                                    execute(module_name, module_path,
                                            fixture_key, fixture, mode,
                                            processing, "measured", rep, url,
                                            eq_meta=eq_meta)
                            continue
                        reps = args.reps
                        if mode == "paced":
                            reps = args.paced_reps
                        elif mode == "seek":
                            reps = args.seek_reps
                        pcm_path = None
                        if (mode == "unpaced" and args.save_pcm
                                and processing == "none"):
                            pcm_dir = out_dir / "pcm"
                            pcm_dir.mkdir(exist_ok=True)
                            pcm_path = (pcm_dir /
                                        f"{module_name}-{fixture_key}.s16le")
                        if args.warmup:
                            execute(module_name, module_path, fixture_key,
                                    fixture, mode, processing, "warmup", 0,
                                    write_pcm=None, eq_meta=eq_meta)
                        for rep in range(1, reps + 1):
                            execute(module_name, module_path, fixture_key,
                                    fixture, mode, processing, "measured",
                                    rep, write_pcm=pcm_path if rep == 1
                                    else None, eq_meta=eq_meta)

    # Package footprint for the measured modules.
    cache = {}
    footprint = {}
    base = [str(libxmms_dir() / "libxmms.so")]
    base = [b for b in base if Path(b).resolve().exists()]
    for module_name, module_path in sorted(modules.items()):
        if module_name in allowed if allowed else True:
            footprint[module_name] = footprint_for_files(
                [module_path], env, cache, snap=args.snap, base_paths=base)

    parameters = {
        "modes": modes,
        "processing": processing_modes,
        "eq_interfaces": eq_interfaces,
        "eq_curves": eq_curves,
        "reps": args.reps,
        "paced_reps": args.paced_reps,
        "seek_reps": args.seek_reps,
        "network_reps": args.network_reps,
        "paced_ms": args.paced_ms,
        "seek_sec": args.seek_sec,
        "stall_ms": args.stall_ms,
        "network_fixed_delay_ms": args.network_delay_ms,
        "warmup": args.warmup,
        "save_pcm": args.save_pcm,
        "allow_pcm_mismatch": args.allow_pcm_mismatch,
    }
    environment["load_average_end"] = [round(v, 2) for v in os.getloadavg()]
    summary = redact_value(
        summarize(trials, environment, fixtures, footprint,
                  extra_notes=args.note, parameters=parameters), prefixes)
    (out_dir / "summary.json").write_text(json.dumps(summary, indent=2) + "\n")
    (out_dir / "environment.json").write_text(
        json.dumps(environment, indent=2) + "\n")
    combined = dict(summary)
    combined["trials"] = trials
    combined = redact_value(combined, prefixes)
    (out_dir / "combined.json").write_text(json.dumps(combined, indent=2) + "\n")
    if args.combined:
        Path(args.combined).write_text(json.dumps(combined, indent=2) + "\n")

    out_label = redact_string(str(out_dir), prefixes)
    print(f"wrote {len(trials)} trials ({len([t for t in trials if t.get('measurement') == 'measured'])}) to {out_label}")
    for entry in summary["groups"]:
        st = entry["stats"]
        first = st.get("first_pcm_ms", {}).get("median")
        cpu = st.get("cpu_seconds", {}).get("median")
        rss = st.get("max_rss_kb", {}).get("median")
        print(f"  {entry['module']:8s} {entry['fixture']:4s} "
              f"{entry['processing']:4s} {entry['mode']:15s} "
              f"n={entry['trials']} first_ms={first} cpu_s={cpu} rss_kb={rss}")
    return 0


def add_common(parser):
    parser.add_argument("--plugin-dir", action="append", default=[],
                        help="directory containing input plugin .so modules")
    parser.add_argument("--module", action="append", default=[],
                        help="explicit module as NAME=PATH (repeatable)")


def build_parser():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = parser.add_subparsers(dest="command", required=True)

    fixtures = sub.add_parser("fixtures", help="generate deterministic fixtures")
    fixtures.add_argument("--dir", required=True)
    fixtures.add_argument("--force", action="store_true")
    fixtures.add_argument("--allow-mismatch", action="store_true")
    fixtures.set_defaults(func=cmd_fixtures)

    footprint = sub.add_parser("footprint", help="measure module dependency closure and package bytes")
    add_common(footprint)
    footprint.add_argument("--modules",
                           help="comma-separated module names to keep")
    footprint.add_argument("--out")
    footprint.add_argument("--tree", help="staged package tree to measure")
    footprint.add_argument("--snap", help="compressed Snap artifact to measure")
    footprint.set_defaults(func=cmd_footprint)

    run = sub.add_parser("run", help="run benchmark trials and write raw results + summary")
    add_common(run)
    run.add_argument("--fixtures", required=True, help="fixture directory")
    run.add_argument("--out", required=True, help="output directory for raw trials and summary")
    run.add_argument("--combined", help="also write combined summary+trials JSON here")
    run.add_argument("--modules", help="comma-separated module names to keep")
    run.add_argument("--fixtures-for", help="override fixture keys for selected modules")
    run.add_argument("--modes", default="unpaced,paced,seek")
    run.add_argument("--processing", choices=["none", "eq", "both"], default="none")
    run.add_argument("--eq-interfaces", default="legacy",
                     help="comma-separated EQ paths: legacy,native")
    run.add_argument("--eq-curves", default="benchmark",
                     help="comma-separated named EQ curves: " +
                     ",".join(EQ_CURVES))
    run.add_argument("--reps", type=int, default=7)
    run.add_argument("--paced-reps", type=int, default=3)
    run.add_argument("--seek-reps", type=int, default=5)
    run.add_argument("--network-reps", type=int, default=5)
    run.add_argument("--paced-ms", type=int, default=2000)
    run.add_argument("--seek-sec", type=int, default=10)
    run.add_argument("--stall-ms", type=int, default=250)
    run.add_argument("--network-delay-ms", type=int, default=300)
    run.add_argument("--no-warmup", dest="warmup", action="store_false", default=True)
    run.add_argument("--save-pcm", action="store_true")
    run.add_argument("--regenerate-fixtures", action="store_true")
    run.add_argument("--allow-mismatch", action="store_true")
    run.add_argument("--allow-pcm-mismatch", action="store_true",
                     help="record reference mismatches without failing")
    run.add_argument("--snap", help="compressed Snap artifact to measure")
    run.add_argument("--timeout", type=int, default=120)
    run.add_argument("--note", action="append", default=[])
    run.set_defaults(func=cmd_run)
    return parser


def main():
    parser = build_parser()
    args = parser.parse_args()
    try:
        return args.func(args)
    except Exception as exc:
        out_arg = getattr(args, "out", None)
        out_dir = None
        command = getattr(args, "command", None)
        if out_arg is not None:
            out_path = Path(out_arg).resolve()
            out_dir = out_path.parent if command == "footprint" else out_path
        elif command == "fixtures" and getattr(args, "dir", None):
            out_dir = Path(args.dir).resolve()
        prefixes = redaction_prefixes(
            out_dir, getattr(args, "plugin_dir", None),
            getattr(args, "module", None),
            fixtures_dir=getattr(args, "fixtures", None),
            tree=getattr(args, "tree", None),
            snap=getattr(args, "snap", None),
            combined=getattr(args, "combined", None))
        print(f"bench-input: {redact_string(str(exc), prefixes)}",
              file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
