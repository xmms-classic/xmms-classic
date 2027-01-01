#!/usr/bin/env python3
"""Measure steady-state player playback CPU, wakeups and trace counts.

Runs a fresh isolated player on a private Xvfb display and temporary
HOME/TMPDIR/XMMS_USER_DIR, plays locally generated MP3 fixtures through an
isolated measurement discard sink or an explicit ALSA null device, records
per-thread /proc CPU and context switches plus player trace stage counts, and
writes machine-readable JSON. Opt-in only: this tool is not a CI timing gate
and needs no perf privileges. Hardware-backed output plugins and ALSA devices
are rejected before any trial starts.
"""
import argparse
import hashlib
import json
import os
import platform
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_FIXTURE_DURATION = 30.0
TICK_HZ = os.sysconf("SC_CLK_TCK")
TRACE_STAGES = ("player.tick", "vis.draw", "vis.transform", "input.draw",
                "input.paint")

# Only built-in measurement sinks and the ALSA plugin with an explicit
# isolated null PCM are accepted; everything else could open live hardware.
MEASUREMENT_SINK_PLUGINS = {
    "libvis_sink.so": "real-time discard sink",
    "libcore_sink.so": "Output/core paced discard sink",
}
ISOLATED_ALSA_PLUGIN = "libALSA.so"
ISOLATED_ALSA_DEVICES = ("null",)

FIXTURES = {
    "short": {
        "name": "short.mp3",
        "metadata": {"artist": "Artist", "title": "Track"},
    },
    "long": {
        "name": "long.mp3",
        "metadata": {
            "artist": "Artist",
            "title": ("Long Track Title That Scrolls Smoothly Across The "
                      "Player Window Without Stopping"),
        },
    },
}

WORKLOADS = {
    "short-title": {
        "title": "short", "visualizer": "off", "equalizer": "off",
        "fixture": "short",
    },
    "long-title": {
        "title": "long", "visualizer": "off", "equalizer": "off",
        "fixture": "long",
    },
    "vis-analyzer": {
        "title": "short", "visualizer": "analyzer", "equalizer": "off",
        "fixture": "short",
    },
    "eq-flat": {
        "title": "short", "visualizer": "off", "equalizer": "flat",
        "fixture": "short",
    },
}

REMOTE_SCRIPT = r'''
import ctypes, sys, time
lib = ctypes.CDLL(sys.argv[1])
cmd = sys.argv[2]
if cmd == "play":
    lib.xmms_remote_playlist_clear.argtypes = [ctypes.c_int]
    lib.xmms_remote_playlist_add_url_string.argtypes = [
        ctypes.c_int, ctypes.c_char_p]
    lib.xmms_remote_play.argtypes = [ctypes.c_int]
    lib.xmms_remote_is_playing.argtypes = [ctypes.c_int]
    lib.xmms_remote_is_playing.restype = ctypes.c_int
    lib.xmms_remote_playlist_clear(0)
    lib.xmms_remote_playlist_add_url_string(0, sys.argv[3].encode())
    lib.xmms_remote_play(0)
    deadline = time.monotonic() + float(sys.argv[4] if len(sys.argv) > 4 else 15)
    while time.monotonic() < deadline:
        if lib.xmms_remote_is_playing(0):
            sys.exit(0)
        time.sleep(0.02)
    sys.exit(1)
elif cmd == "stop":
    lib.xmms_remote_stop.argtypes = [ctypes.c_int]
    lib.xmms_remote_stop(0)
elif cmd == "quit":
    lib.xmms_remote_quit.argtypes = [ctypes.c_int]
    lib.xmms_remote_quit(0)
'''


def utcnow():
    return time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())


def run_capture(argv):
    try:
        return subprocess.check_output(
            argv, text=True, stderr=subprocess.DEVNULL).strip()
    except (OSError, subprocess.CalledProcessError):
        return ""


def first_line(argv):
    out = run_capture(argv)
    return out.splitlines()[0] if out else ""


def git(*args):
    try:
        return subprocess.check_output(
            ["git", "-C", str(ROOT), *args], text=True,
            stderr=subprocess.DEVNULL).strip()
    except (OSError, subprocess.CalledProcessError):
        return ""


def sha256_file(path):
    digest = hashlib.sha256()
    with Path(path).open("rb") as handle:
        for block in iter(lambda: handle.read(65536), b""):
            digest.update(block)
    return digest.hexdigest()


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


def redaction_prefixes(out_dir=None, fixtures_dir=None, build=None,
                       combined=None, extra=()):
    candidates = [
        (str(ROOT), "<checkout>"),
        (str(Path.home()), "<home>"),
    ]
    for value, marker in ((build, "<build>"), (fixtures_dir, "<fixtures>"),
                          (out_dir, "<out>")):
        if value:
            candidates.append((str(Path(value).resolve()), marker))
    if combined:
        parent = Path(combined).resolve().parent
        if parent != parent.parent:
            candidates.append((str(parent), "<out>"))
    candidates.extend(extra)
    prefixes = []
    seen = set()
    for old, new in sorted(candidates, key=lambda item: len(item[0]),
                           reverse=True):
        if old and old not in seen:
            seen.add(old)
            prefixes.append((old, new))
    return prefixes


def summarize_samples(values):
    ordered = sorted(float(value) for value in values)
    count = len(ordered)
    if not count:
        return {"median": None, "min": None, "max": None, "stdev": None,
                "samples": []}
    mean = sum(ordered) / count
    variance = sum((value - mean) ** 2 for value in ordered) / count
    middle = ordered[count // 2] if count % 2 else (
        ordered[count // 2 - 1] + ordered[count // 2]) / 2.0
    return {
        "median": middle,
        "min": ordered[0],
        "max": ordered[-1],
        "stdev": variance ** 0.5,
        "samples": ordered,
    }


def validate_audio_path(output_plugin, alsa_device):
    plugin_name = Path(output_plugin).name
    if (alsa_device is not None and
            alsa_device not in ISOLATED_ALSA_DEVICES):
        raise ValueError(
            "alsa device %r is outside the isolated set (%s); refusing a "
            "hardware-backed or default device" % (
                alsa_device, ", ".join(ISOLATED_ALSA_DEVICES)))
    if plugin_name in MEASUREMENT_SINK_PLUGINS:
        return plugin_name
    if plugin_name == ISOLATED_ALSA_PLUGIN:
        if alsa_device is None:
            raise ValueError(
                "output plugin %s requires an explicit isolated ALSA device "
                "(%s); refusing the hardware-backed default" % (
                    plugin_name, ", ".join(ISOLATED_ALSA_DEVICES)))
        return plugin_name
    raise ValueError(
        "output plugin %r is outside the isolated measurement sinks (%s) "
        "and %s" % (
            plugin_name, ", ".join(sorted(MEASUREMENT_SINK_PLUGINS)),
            ISOLATED_ALSA_PLUGIN))


def output_description(plugin_name, alsa_device):
    if plugin_name in MEASUREMENT_SINK_PLUGINS:
        description = "output plugin %s (%s) copied to the private profile" % (
            plugin_name, MEASUREMENT_SINK_PLUGINS[plugin_name])
        if alsa_device is not None:
            description += (
                "; isolated ALSA setting pcm_device=%s is unused by the sink" %
                alsa_device)
        return description + "; no physical audio device"
    return (
        "output plugin %s copied to the private profile with private config "
        "pcm_device=%s (isolated ALSA null discard); no physical audio device "
        "and no system ALSA configuration modified" % (
            plugin_name, alsa_device))


def render_player_config(build, workload, output_plugin=None,
                         alsa_device=None):
    vis_type = 0 if workload["visualizer"] == "analyzer" else 2
    eq_active = "TRUE" if workload["equalizer"] == "flat" else "FALSE"
    if output_plugin is None:
        output_plugin = Path(build) / "tools/libvis_sink.so"
    validate_audio_path(output_plugin, alsa_device)
    lines = [
        "[xmms]",
        "output_plugin=%s" % output_plugin,
        "player_visible=TRUE",
        "playlist_visible=TRUE",
        "equalizer_visible=TRUE",
        "player_x=30",
        "player_y=30",
        "playlist_x=30",
        "playlist_y=262",
        "equalizer_x=30",
        "equalizer_y=146",
        "skin_autoscale=FALSE",
        "skin_scale=1.0",
        "window_scale=1",
        "repeat=TRUE",
        "shuffle=FALSE",
        "autoscroll_songname=TRUE",
        "smooth_title_scroll=TRUE",
        "vis_type=%d" % vis_type,
        "analyzer_mode=0",
        "analyzer_type=1",
        "analyzer_peaks=TRUE",
        "scope_mode=0",
        "vu_mode=1",
        "vis_refresh_rate=0",
        "analyzer_falloff=3",
        "peaks_falloff=1",
        "equalizer_active=%s" % eq_active,
        "equalizer_autoload=FALSE",
        "equalizer_preamp=0.0",
        "equalizer_gain_format=db-v1",
    ]
    for band in range(10):
        lines.append("equalizer_band%d=0.0" % band)
    if alsa_device is not None:
        lines += [
            "[ALSA]",
            "pcm_device=%s" % alsa_device,
            "mixer_device=PCM",
            "mixer_card=0",
            "buffer_time=500",
            "period_time=50",
            "thread_buffer_time=3000",
            "soft_volume=TRUE",
            "volume_left=100",
            "volume_right=100",
            "debug=FALSE",
        ]
    lines += [
        "[coverviewerxp]", "coverviewerxp_default_applied=TRUE", "",
    ]
    return "\n".join(lines)


def ensure_fixtures(directory, duration=DEFAULT_FIXTURE_DURATION, force=False,
                    prefixes=None):
    directory = Path(directory).resolve()
    if prefixes is None:
        prefixes = redaction_prefixes(fixtures_dir=directory)
    directory.mkdir(parents=True, exist_ok=True)
    manifest_path = directory / "fixtures.json"
    previous = {}
    if manifest_path.exists():
        try:
            previous = json.loads(manifest_path.read_text()).get("fixtures", {})
        except (OSError, json.JSONDecodeError):
            previous = {}
    ffmpeg_version = first_line(["ffmpeg", "-version"])
    manifest = {}
    for key, spec in FIXTURES.items():
        path = directory / spec["name"]
        old = previous.get(key) or {}
        stale = (old.get("duration_seconds") != duration or
                 old.get("metadata") != spec["metadata"])
        if force or not path.exists() or stale:
            sine = ("sine=frequency=440:sample_rate=44100:duration=" +
                    ("%g" % duration))
            command = [
                "ffmpeg", "-nostdin", "-loglevel", "error", "-y",
                "-f", "lavfi", "-i", sine, "-ac", "2",
                "-codec:a", "libmp3lame", "-b:a", "128k",
                "-metadata", "artist=" + spec["metadata"]["artist"],
                "-metadata", "title=" + spec["metadata"]["title"],
                str(path),
            ]
            subprocess.run(command, check=True)
        manifest[key] = {
            "key": key,
            "name": spec["name"],
            "path": str(path),
            "sha256": sha256_file(path),
            "bytes": path.stat().st_size,
            "duration_seconds": duration,
            "metadata": spec["metadata"],
            "ffmpeg_version": ffmpeg_version,
            "ffmpeg_command": redact_value(
                ["ffmpeg", "-nostdin", "-loglevel", "error", "-y", "-f",
                 "lavfi", "-i", "sine=frequency=440:sample_rate=44100:"
                 "duration=%g" % duration, "-ac", "2", "-codec:a",
                 "libmp3lame", "-b:a", "128k", "-metadata",
                 "artist=" + spec["metadata"]["artist"], "-metadata",
                 "title=" + spec["metadata"]["title"], str(path)],
                prefixes),
            "license": "Generated locally with FFmpeg lavfi sine; no "
                       "third-party content",
        }
    if force or not manifest_path.exists() or previous != manifest:
        manifest_path.write_text(json.dumps(redact_value({
            "schema": "xmms-playback-fixtures-v1",
            "generated_at": utcnow(),
            "fixtures": manifest,
        }, prefixes), indent=2) + "\n")
    return manifest


def parse_stat_line(text):
    head, _, rest = text.partition(") ")
    name = head.partition(" (")[2]
    fields = rest.split()
    return {
        "name": name,
        "utime": int(fields[11]),
        "stime": int(fields[12]),
    }


def read_thread_snapshot(pid, proc_root=Path("/proc")):
    result = {}
    task_dir = Path(proc_root) / str(pid) / "task"
    try:
        entries = list(task_dir.iterdir())
    except OSError:
        return result
    for entry in entries:
        tid = entry.name
        if not tid.isdigit():
            continue
        try:
            stat = parse_stat_line((entry / "stat").read_text())
            status = (entry / "status").read_text()
        except (OSError, IndexError, ValueError):
            continue
        info = {
            "name": stat["name"],
            "utime": stat["utime"],
            "stime": stat["stime"],
            "runtime_ns": 0,
            "voluntary_ctxt_switches": 0,
            "nonvoluntary_ctxt_switches": 0,
        }
        try:
            info["runtime_ns"] = int(
                (entry / "schedstat").read_text().split()[0])
        except (OSError, IndexError, ValueError):
            pass
        for line in status.splitlines():
            if line.startswith("Name:"):
                info["name"] = line.partition(":")[2].strip()
            elif line.startswith("voluntary_ctxt_switches:"):
                info["voluntary_ctxt_switches"] = int(
                    line.partition(":")[2].strip())
            elif line.startswith("nonvoluntary_ctxt_switches:"):
                info["nonvoluntary_ctxt_switches"] = int(
                    line.partition(":")[2].strip())
        result[int(tid)] = info
    return result


def thread_deltas(before, after, ticks_hz=TICK_HZ, pid=None):
    zero = {
        "name": "exited", "utime": 0, "stime": 0, "runtime_ns": 0,
        "voluntary_ctxt_switches": 0, "nonvoluntary_ctxt_switches": 0,
    }
    threads = []
    totals = {
        "user_seconds": 0.0, "system_seconds": 0.0, "cpu_seconds": 0.0,
        "runtime_seconds": 0.0,
        "voluntary_ctxt_switches": 0, "nonvoluntary_ctxt_switches": 0,
    }
    for tid in sorted(set(before) | set(after)):
        start = before.get(tid)
        end = after.get(tid)
        base = start if start is not None else zero
        final = end if end is not None else (start if start else zero)
        user = max(0, final["utime"] - base["utime"]) / float(ticks_hz)
        system = max(0, final["stime"] - base["stime"]) / float(ticks_hz)
        runtime = max(
            0, final.get("runtime_ns", 0) -
            base.get("runtime_ns", 0)) / 1e9
        voluntary = max(
            0, final["voluntary_ctxt_switches"] -
            base["voluntary_ctxt_switches"])
        nonvoluntary = max(
            0, final["nonvoluntary_ctxt_switches"] -
            base["nonvoluntary_ctxt_switches"])
        record = {
            "tid": tid,
            "name": final["name"],
            "present_at_start": start is not None,
            "present_at_end": end is not None,
            "user_seconds": user,
            "system_seconds": system,
            "cpu_seconds": user + system,
            "runtime_seconds": runtime,
            "voluntary_ctxt_switches": voluntary,
            "nonvoluntary_ctxt_switches": nonvoluntary,
        }
        if pid is not None:
            record["pid"] = pid
            record["is_main_thread"] = tid == pid
        threads.append(record)
        totals["user_seconds"] += user
        totals["system_seconds"] += system
        totals["cpu_seconds"] += user + system
        totals["runtime_seconds"] += runtime
        totals["voluntary_ctxt_switches"] += voluntary
        totals["nonvoluntary_ctxt_switches"] += nonvoluntary
    totals["thread_count"] = len(threads)
    totals["threads_started"] = sum(
        1 for item in threads if not item["present_at_start"])
    totals["threads_exited"] = sum(
        1 for item in threads if not item["present_at_end"])
    return {"threads": threads, "totals": totals}


def count_trace_stages(path, offset=0, end=None):
    try:
        data = Path(path).read_bytes()
    except OSError:
        data = b""
    if end is not None:
        data = data[:end]
    exact = {}
    total = 0
    for line in data[offset:].decode("utf-8", "replace").splitlines():
        try:
            row = json.loads(line)
        except json.JSONDecodeError:
            continue
        stage = row.get("stage")
        if not isinstance(stage, str):
            continue
        exact[stage] = exact.get(stage, 0) + 1
        total += 1
    counts = {}
    for name in TRACE_STAGES:
        if name == "player.tick":
            value = exact.get("player.tick.begin",
                              exact.get("player.tick", 0))
        else:
            value = exact.get(name, 0)
        counts[name] = value
    return {
        "counts": counts,
        "exact": dict(sorted(exact.items())),
        "total": total,
    }


def process_rss_kib(pid, proc_root=Path("/proc")):
    try:
        status = (Path(proc_root) / str(pid) / "status").read_text()
    except OSError:
        return None
    info = {}
    for line in status.splitlines():
        if line.startswith("VmRSS:"):
            info["rss_kib"] = int(line.split()[1])
        elif line.startswith("VmHWM:"):
            info["hwm_kib"] = int(line.split()[1])
    return info


def build_environment(build, args, prefixes):
    output_plugin = getattr(args, "output_plugin", None)
    plugin_name = Path(output_plugin).name if output_plugin else \
        "libvis_sink.so"
    alsa_device = getattr(args, "alsa_device", None)
    validate_audio_path(plugin_name, alsa_device)
    output_desc = output_description(plugin_name, alsa_device)
    sample_file = None
    sample_command = None
    compile_commands = Path(build) / "compile_commands.json"
    if compile_commands.exists():
        try:
            entries = json.loads(compile_commands.read_text())
            sample = entries[0] if entries else None
            if sample:
                sample_file = sample.get("file")
                sample_command = sample.get("command")
        except (OSError, json.JSONDecodeError):
            pass
    profile = None
    try:
        rel = Path(build).resolve().relative_to(ROOT / "build")
        profile = rel.parts[0]
    except (OSError, ValueError):
        pass
    model = run_capture(["sh", "-c",
                         "sed -n 's/^model name[[:space:]]*: //p' "
                         "/proc/cpuinfo | head -1"])
    meminfo = run_capture(["sh", "-c",
                           "sed -n 's/^MemTotal:[[:space:]]*//p' /proc/meminfo"])
    return redact_value({
        "recorded_at": utcnow(),
        "revision": git("rev-parse", "HEAD"),
        "revision_subject": git("log", "-1", "--pretty=%s"),
        "dirty": bool(git("status", "--porcelain")),
        "driver_sha256": sha256_file(Path(__file__).resolve()),
        "hostname": platform.node(),
        "platform": platform.platform(),
        "kernel": platform.release(),
        "cpu_model": model,
        "logical_cpus": os.cpu_count(),
        "memory_total": meminfo,
        "load_average_start": [round(v, 2) for v in os.getloadavg()],
        "compiler": first_line([os.environ.get("CC", "cc"), "--version"]),
        "ffmpeg": first_line(["ffmpeg", "-version"]),
        "xvfb": first_line(["Xvfb", "-version"]),
        "tick_resolution_hz": TICK_HZ,
        "build": {
            "path": str(Path(build).resolve()),
            "profile": profile,
            "sample_file": sample_file,
            "sample_command": sample_command,
        },
        "isolation": {
            "private_home": True,
            "private_tmpdir": True,
            "private_xmms_user_dir": True,
            "private_xdg_dirs": True,
            "private_control_socket": "$TMPDIR/xmms_<user>.0",
            "private_xvfb_display": True,
            "output": output_desc,
            "cpu_trials_trace_enabled": False,
            "trace_trials_trace_enabled": True,
            "cpu_pinning": "none",
        },
        "measurement": (
            "CPU trials run with XMMS_TRACE unset; per-thread "
            "/proc/<pid>/task/<tid> stat utime/stime ticks, schedstat "
            "runtime nanoseconds and status context switches are sampled "
            "before, during and after the playback window. Separate trace "
            "trials enable XMMS_TRACE and count stage lines written inside "
            "their playback window."),
    }, prefixes)


def start_xvfb(geometry):
    read_fd, write_fd = os.pipe()
    proc = subprocess.Popen(
        ["Xvfb", "-noreset", "-displayfd", str(write_fd), "-screen", "0",
         geometry, "-nolisten", "tcp"],
        pass_fds=(write_fd,), stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL)
    os.close(write_fd)
    number = b""
    try:
        deadline = time.monotonic() + 10.0
        while b"\n" not in number and time.monotonic() < deadline:
            chunk = os.read(read_fd, 64)
            if not chunk:
                break
            number += chunk
    finally:
        os.close(read_fd)
    text = number.decode("ascii", "replace").strip()
    if not text.isdigit():
        proc.terminate()
        proc.wait(timeout=3)
        raise RuntimeError("cannot start private Xvfb")
    return proc, ":" + text


def stop_process(proc, timeout=5.0):
    if proc is None or proc.poll() is not None:
        return
    proc.terminate()
    try:
        proc.wait(timeout=timeout)
    except subprocess.TimeoutExpired:
        proc.kill()
        proc.wait()


def remote_call(lib_path, env, *args, timeout=10.0):
    return subprocess.run(
        [sys.executable, "-c", REMOTE_SCRIPT, str(lib_path), *args],
        env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
        timeout=timeout).returncode == 0


def wait_for_socket(tmp, proc, timeout):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if proc.poll() is not None:
            raise RuntimeError("player exited before control socket appeared")
        for path in tmp.glob("xmms_*"):
            try:
                mode = path.stat().st_mode
            except OSError:
                continue
            if path.is_socket():
                return
        time.sleep(0.02)
    raise RuntimeError("timed out waiting for private control socket")


def run_trial(build, fixtures, workload_name, definition, fixture,
              duration, geometry, timeout, trial_id, kind, rep, keep_temp,
              base_prefixes, trace_enabled, output_plugin, plugin_name,
              alsa_device):
    root = Path(tempfile.mkdtemp(prefix="xmms-playback-", dir="/tmp"))
    os.chmod(root, 0o700)
    home = root / "home"
    tmp = root / "tmp"
    user = home / ".xmms"
    for directory in (home, tmp, user, home / "config", home / "cache",
                      home / "share", home / "runtime", home / "state"):
        directory.mkdir(parents=True, exist_ok=True)
        os.chmod(directory, 0o700)
    (user / "Plugins").mkdir(mode=0o700)
    sink = user / "Plugins" / plugin_name
    shutil.copy2(output_plugin, sink)
    config_text = render_player_config(build, definition, str(sink),
                                       alsa_device)
    (user / "config").write_text(config_text)
    trace = root / "trace.jsonl"
    trace.touch(mode=0o600)
    log = root / "player.log"
    xvfb = None
    player = None
    log_handle = log.open("wb")
    prefixes = redaction_prefixes(extra=[(str(root), "<tmp>")]) + base_prefixes
    prefixes = sorted(prefixes, key=lambda item: len(item[0]), reverse=True)
    try:
        xvfb, display = start_xvfb(geometry)
        env = {
            "PATH": os.environ.get("PATH", "/usr/bin:/bin"),
            "HOME": str(home),
            "TMPDIR": str(tmp),
            "XDG_RUNTIME_DIR": str(home / "runtime"),
            "XDG_CONFIG_HOME": str(home / "config"),
            "XDG_CACHE_HOME": str(home / "cache"),
            "XDG_DATA_HOME": str(home / "share"),
            "XDG_STATE_HOME": str(home / "state"),
            "XMMS_USER_DIR": str(user),
            "XMMS_TEST_ISOLATION": "1",
            "GTK_A11Y": "none",
            "GDK_BACKEND": "x11",
            "GSK_RENDERER": "cairo",
            "LIBGL_ALWAYS_SOFTWARE": "1",
            "GSETTINGS_BACKEND": "memory",
            "DISPLAY": display,
        }
        if trace_enabled:
            env.update({
                "XMMS_TRACE": "1",
                "XMMS_TRACE_FILE": str(trace),
                "XMMS_TRACE_CORRELATION": "%s-%s" % (
                    workload_name, trial_id),
            })
        player = subprocess.Popen(
            [str(Path(build) / "xmms/xmms-classic")], env=env,
            cwd=str(root), stdout=log_handle, stderr=subprocess.STDOUT,
            stdin=subprocess.DEVNULL)
        ctl_env = {
            "PATH": env["PATH"], "HOME": env["HOME"], "TMPDIR": env["TMPDIR"],
            "XDG_RUNTIME_DIR": env["XDG_RUNTIME_DIR"],
            "XMMS_TEST_ISOLATION": "1",
        }
        wait_for_socket(tmp, player, timeout)
        lib_path = Path(build) / "libxmms/libxmms.so"
        deadline = time.monotonic() + timeout
        playing = False
        while time.monotonic() < deadline:
            if remote_call(lib_path, ctl_env, "play", str(fixture["path"]),
                           str(max(1.0, deadline - time.monotonic()))):
                playing = True
                break
            if player.poll() is not None:
                break
            time.sleep(0.1)
        if not playing:
            raise RuntimeError("playback did not start")
        time.sleep(0.25)

        baseline = read_thread_snapshot(player.pid)
        latest = dict(baseline)
        trace_offset = trace.stat().st_size
        started = time.monotonic()
        while True:
            now = time.monotonic()
            remaining = duration - (now - started)
            if remaining <= 0:
                break
            time.sleep(min(0.2, remaining))
            for tid, info in read_thread_snapshot(player.pid).items():
                latest[tid] = info
        ended = time.monotonic()
        for tid, info in read_thread_snapshot(player.pid).items():
            latest[tid] = info
        trace_end = trace.stat().st_size
        trace_result = (count_trace_stages(trace, trace_offset, trace_end)
                        if trace_enabled else None)
        deltas = thread_deltas(baseline, latest, TICK_HZ, pid=player.pid)
        wall = max(ended - started, 1e-9)
        for item in deltas["threads"]:
            item["cpu_fraction_of_wall"] = item["cpu_seconds"] / wall
            item["runtime_fraction_of_wall"] = (
                item["runtime_seconds"] / wall)
        deltas["totals"]["cpu_fraction_of_wall"] = (
            deltas["totals"]["cpu_seconds"] / wall)
        deltas["totals"]["runtime_fraction_of_wall"] = (
            deltas["totals"]["runtime_seconds"] / wall)
        rss = process_rss_kib(player.pid) or {}
        remote_call(lib_path, ctl_env, "stop", timeout=5.0)
        remote_call(lib_path, ctl_env, "quit", timeout=5.0)
        try:
            player.wait(timeout=5.0)
        except subprocess.TimeoutExpired:
            stop_process(player)
        log_handle.flush()
        sink_report = None
        try:
            for line in log.read_text(errors="replace").splitlines():
                if line.startswith("sink writes="):
                    sink_report = line
        except OSError:
            pass
        result = {
            "trial_id": trial_id,
            "workload": workload_name,
            "kind": kind,
            "rep": rep,
            "measured_at": utcnow(),
            "duration_seconds": duration,
            "wall_seconds": wall,
            "pid": player.pid,
            "fixture": fixture["name"],
            "fixture_sha256": fixture["sha256"],
            "config_sha256": hashlib.sha256(
                config_text.encode()).hexdigest(),
            "threads": deltas["threads"],
            "totals": deltas["totals"],
            "trace_enabled": trace_enabled,
            "trace": trace_result,
            "sink_report": sink_report,
            "rss": rss,
            "player_exit_code": player.returncode,
        }
        return redact_value(result, prefixes)
    except Exception:
        log_handle.flush()
        tail = ""
        try:
            tail = log.read_text(errors="replace")[-2000:]
        except OSError:
            pass
        if tail:
            sys.stderr.write("measure-playback: player log tail:\n%s\n" % tail)
        raise
    finally:
        stop_process(player)
        stop_process(xvfb)
        log_handle.close()
        if keep_temp:
            sys.stderr.write("measure-playback: kept temp root %s\n" % root)
        else:
            shutil.rmtree(root, ignore_errors=True)


def main_thread_tid(trial):
    threads = trial["threads"]
    for item in threads:
        if item.get("is_main_thread") is True:
            return item["tid"]
    pid = trial.get("pid")
    if pid is not None:
        return pid
    return min((item["tid"] for item in threads), default=None)


def thread_summary(trials):
    main_names = set()
    for trial in trials:
        main_tid = main_thread_tid(trial)
        for item in trial["threads"]:
            if item["tid"] == main_tid:
                main_names.add(item["name"])
    grouped = {}
    for trial in trials:
        main_tid = main_thread_tid(trial)
        for item in trial["threads"]:
            name = item["name"]
            is_main = item["tid"] == main_tid
            if is_main:
                key = name + " (main)"
            elif name in main_names:
                key = name + " (non-main)"
            else:
                key = name
            entry = grouped.setdefault(key, {
                "name": name,
                "is_main_thread": is_main,
                "present": {},
            })
            rows = entry["present"].setdefault(
                id(trial), (trial, []))[1]
            rows.append(item)
    result = {}
    for key in sorted(grouped):
        entry = grouped[key]
        present = list(entry["present"].values())
        summary = {
            "name": entry["name"],
            "is_main_thread": entry["is_main_thread"],
            "present_runs": len(present),
        }
        for field in ("user_seconds", "system_seconds", "cpu_seconds",
                      "runtime_seconds", "voluntary_ctxt_switches",
                      "nonvoluntary_ctxt_switches"):
            summary[field] = summarize_samples(
                sum(row[field] for row in rows) for _, rows in present)
        result[key] = summary
    return result


def summarize_workload(trials, trace_trials, definition, trace_duration):
    measured = [trial for trial in trials if trial["kind"] == "measured"]
    traced = [trial for trial in trace_trials
              if trial.get("trace") is not None]
    metrics = {}
    for name, getter in (
        ("wall_seconds", lambda t: t["wall_seconds"]),
        ("cpu_seconds", lambda t: t["totals"]["cpu_seconds"]),
        ("user_seconds", lambda t: t["totals"]["user_seconds"]),
        ("system_seconds", lambda t: t["totals"]["system_seconds"]),
        ("runtime_seconds", lambda t: t["totals"]["runtime_seconds"]),
        ("cpu_fraction_of_wall",
         lambda t: t["totals"]["cpu_fraction_of_wall"]),
        ("runtime_fraction_of_wall",
         lambda t: t["totals"]["runtime_fraction_of_wall"]),
        ("voluntary_ctxt_switches",
         lambda t: t["totals"]["voluntary_ctxt_switches"]),
        ("nonvoluntary_ctxt_switches",
         lambda t: t["totals"]["nonvoluntary_ctxt_switches"]),
    ):
        metrics[name] = summarize_samples(getter(trial) for trial in measured)
    trace = {}
    trace_rate = {}
    for name in TRACE_STAGES:
        trace[name] = summarize_samples(
            trial["trace"]["counts"][name] for trial in traced)
        trace_rate[name] = summarize_samples(
            trial["trace"]["counts"][name] / max(trial["wall_seconds"], 1e-9)
            for trial in traced)
    return {
        "definition": definition,
        "measured_runs": len(measured),
        "trace_duration_seconds": trace_duration,
        "metrics": metrics,
        "trace_counts": trace,
        "trace_counts_per_second": trace_rate,
        "trace_total": summarize_samples(
            trial["trace"]["total"] for trial in traced),
        "threads": thread_summary(measured),
        "runs": measured,
        "trace_runs": traced,
    }


def list_workloads(as_json):
    payload = {
        "workloads": WORKLOADS,
        "fixtures": {key: {"name": value["name"],
                           "metadata": value["metadata"]}
                     for key, value in FIXTURES.items()},
        "axes": {
            "title": ["short", "long"],
            "visualizer": ["off", "analyzer"],
            "equalizer": ["off", "flat"],
        },
    }
    if as_json:
        print(json.dumps(payload, indent=2))
        return
    for name, definition in WORKLOADS.items():
        print("%-12s title=%-5s visualizer=%-8s equalizer=%-4s fixture=%s" % (
            name, definition["title"], definition["visualizer"],
            definition["equalizer"], definition["fixture"]))


def cmd_fixtures(args):
    manifest = ensure_fixtures(args.dir, duration=args.duration,
                               force=args.force)
    for key, entry in manifest.items():
        print("%s %s %s bytes sha256=%s" % (
            key, entry["name"], entry["bytes"], entry["sha256"]))


def resolve_build(args):
    if args.build:
        build = Path(args.build).resolve()
    else:
        build = (ROOT / "build" / args.profile).resolve()
    required = [
        build / "xmms/xmms-classic",
        build / "libxmms/libxmms.so",
        build / "tools/libvis_sink.so",
    ]
    missing = [str(path) for path in required if not path.exists()]
    if missing:
        raise RuntimeError(
            "build %s is missing required artifacts: %s (build the profile "
            "first)" % (build, ", ".join(missing)))
    return build


def write_json(path, value):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(value, indent=2) + "\n")


def cmd_run(args):
    validate_audio_path(
        args.output_plugin or "libvis_sink.so", args.alsa_device)
    build = resolve_build(args)
    output_plugin = (Path(args.output_plugin).resolve()
                     if args.output_plugin else
                     build / "tools/libvis_sink.so")
    if not output_plugin.exists():
        raise RuntimeError("output plugin is missing: %s" % output_plugin)
    plugin_name = validate_audio_path(output_plugin, args.alsa_device)
    fixtures_dir = Path(args.fixtures) if args.fixtures else (
        ROOT / "build/playback-measure/fixtures")
    fixtures_dir = fixtures_dir.resolve()
    out_dir = Path(args.out) if args.out else (
        ROOT / "build/playback-measure/current")
    out_dir = out_dir.resolve()
    out_dir.mkdir(parents=True, exist_ok=True)
    selected = [name.strip() for name in args.workloads.split(",")
                if name.strip()]
    unknown = [name for name in selected if name not in WORKLOADS]
    if unknown:
        raise SystemExit("unknown workload(s): %s" % ", ".join(unknown))
    if (args.duration <= 0 or args.reps <= 0 or args.warmup < 0 or
            args.trace_duration <= 0 or args.trace_reps <= 0):
        raise SystemExit(
            "duration, reps, trace-duration and trace-reps must be positive; "
            "warmup >= 0")
    prefixes = redaction_prefixes(
        out_dir=out_dir, fixtures_dir=fixtures_dir, build=build,
        combined=args.combined)
    fixtures = ensure_fixtures(fixtures_dir, duration=args.fixture_duration,
                               prefixes=redaction_prefixes(
                                   fixtures_dir=fixtures_dir))
    environment = build_environment(build, args, prefixes)
    trials_by_workload = {name: [] for name in selected}
    trace_by_workload = {name: [] for name in selected}
    trial_index = 0
    for workload_name in selected:
        definition = WORKLOADS[workload_name]
        fixture = fixtures[definition["fixture"]]
        fixture_path = fixtures_dir / fixture["name"]
        fixture = dict(fixture, path=str(fixture_path))
        for warm in range(args.warmup):
            trial_id = "%04d-%s-warmup-%d" % (
                trial_index, workload_name, warm + 1)
            trial_index += 1
            trial = run_trial(
                build, fixtures, workload_name, definition, fixture,
                args.duration, args.geometry, args.timeout, trial_id,
                "warmup", warm + 1, args.keep_temp, prefixes, False,
                output_plugin, plugin_name, args.alsa_device)
            write_json(out_dir / "raw" / (trial_id + ".json"), trial)
        for rep in range(args.reps):
            trial_id = "%04d-%s-rep-%d" % (
                trial_index, workload_name, rep + 1)
            trial_index += 1
            trial = run_trial(
                build, fixtures, workload_name, definition, fixture,
                args.duration, args.geometry, args.timeout, trial_id,
                "measured", rep + 1, args.keep_temp, prefixes, False,
                output_plugin, plugin_name, args.alsa_device)
            write_json(out_dir / "raw" / (trial_id + ".json"), trial)
            trials_by_workload[workload_name].append(trial)
        for rep in range(args.trace_reps):
            trial_id = "%04d-%s-trace-%d" % (
                trial_index, workload_name, rep + 1)
            trial_index += 1
            trial = run_trial(
                build, fixtures, workload_name, definition, fixture,
                args.trace_duration, args.geometry, args.timeout, trial_id,
                "trace", rep + 1, args.keep_temp, prefixes, True,
                output_plugin, plugin_name, args.alsa_device)
            write_json(out_dir / "raw" / (trial_id + ".json"), trial)
            trace_by_workload[workload_name].append(trial)
        print("measure-playback: %s complete (%d measured, %d trace runs)" % (
            workload_name, len(trials_by_workload[workload_name]),
            len(trace_by_workload[workload_name])), flush=True)
    workload_results = []
    for workload_name in selected:
        summary = summarize_workload(
            trials_by_workload[workload_name],
            trace_by_workload[workload_name],
            WORKLOADS[workload_name], args.trace_duration)
        summary["name"] = workload_name
        summary["fixture"] = WORKLOADS[workload_name]["fixture"]
        summary["config"] = render_player_config(
            build, WORKLOADS[workload_name],
            "<private>/Plugins/%s" % plugin_name, args.alsa_device)
        workload_results.append(summary)
    environment["load_average_end"] = [round(v, 2) for v in os.getloadavg()]
    combined = {
        "schema": "xmms-playback-measure-v1",
        "generated_at": utcnow(),
        "environment": environment,
        "parameters": {
            "duration_seconds": args.duration,
            "reps": args.reps,
            "warmup": args.warmup,
            "trace_duration_seconds": args.trace_duration,
            "trace_reps": args.trace_reps,
            "cpu_trials_trace_enabled": False,
            "trace_trials_trace_enabled": True,
            "workloads": selected,
            "geometry": args.geometry,
            "fixture_duration_seconds": args.fixture_duration,
            "build": str(build),
            "sample_interval_seconds": 0.2,
            "output_plugin": plugin_name,
            "alsa_device": args.alsa_device,
        },
        "fixtures": fixtures,
        "workloads": workload_results,
        "raw_trial_format": (
            "One JSON file per trial under raw/: per-thread /proc CPU and "
            "context-switch deltas, totals, trace stage counts on trace "
            "trials, RSS and fixture/config metadata."),
    }
    combined = redact_value(combined, prefixes)
    write_json(out_dir / "summary.json", combined)
    if args.combined:
        write_json(Path(args.combined), combined)
    print("measure-playback: wrote %s" % redact_string(
        str(out_dir / "summary.json"), prefixes))


def build_parser():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = parser.add_subparsers(dest="command", required=True)
    fixtures = sub.add_parser("fixtures", help="generate local MP3 fixtures")
    fixtures.add_argument("--dir", required=True)
    fixtures.add_argument("--duration", type=float,
                          default=DEFAULT_FIXTURE_DURATION)
    fixtures.add_argument("--force", action="store_true")
    fixtures.set_defaults(func=cmd_fixtures)
    workloads = sub.add_parser("workloads", help="list named workloads")
    workloads.add_argument("--json", action="store_true")
    workloads.set_defaults(func=lambda args: list_workloads(args.json))
    run = sub.add_parser("run", help="run isolated playback measurements")
    run.add_argument("--profile", default="debugoptimized",
                     help="build/<profile> to measure (default debugoptimized)")
    run.add_argument("--build", help="explicit build directory path")
    run.add_argument(
        "--output-plugin",
        help="isolated output plugin to copy into the private profile: "
             "libvis_sink.so (default), libcore_sink.so, or libALSA.so "
             "with --alsa-device null")
    run.add_argument(
        "--alsa-device",
        help="isolated ALSA pcm_device (only null); required with libALSA.so")
    run.add_argument("--fixtures", help="fixture directory")
    run.add_argument("--out", default="build/playback-measure/current",
                     help="output directory for raw trials and summary.json")
    run.add_argument("--combined", help="also write summary JSON to this path")
    run.add_argument("--workloads",
                     default=",".join(WORKLOADS.keys()),
                     help="comma-separated workload names")
    run.add_argument("--duration", type=float, default=10.0,
                     help="playback measurement window in seconds")
    run.add_argument("--reps", type=int, default=3,
                     help="measured repetitions per workload")
    run.add_argument("--warmup", type=int, default=1,
                     help="discarded warm-up runs per workload")
    run.add_argument("--trace-duration", type=float, default=2.0,
                     help="trace-enabled count-window duration in seconds")
    run.add_argument("--trace-reps", type=int, default=1,
                     help="trace-enabled runs per workload")
    run.add_argument("--fixture-duration", type=float,
                     default=DEFAULT_FIXTURE_DURATION)
    run.add_argument("--geometry", default="1440x900x24",
                     help="private Xvfb screen geometry")
    run.add_argument("--timeout", type=float, default=20.0,
                     help="startup timeout in seconds")
    run.add_argument("--keep-temp", action="store_true",
                     help="keep private trial directories for debugging")
    run.set_defaults(func=cmd_run)
    return parser


def main(argv=None):
    parser = build_parser()
    args = parser.parse_args(argv)
    try:
        args.func(args)
    except Exception as exc:
        prefixes = redaction_prefixes(
            out_dir=getattr(args, "out", None),
            fixtures_dir=getattr(args, "fixtures", None),
            build=getattr(args, "build", None),
            combined=getattr(args, "combined", None))
        print("measure-playback: %s" % redact_string(str(exc), prefixes),
              file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
