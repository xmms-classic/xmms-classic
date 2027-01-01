#!/usr/bin/env python3
"""Run extended nightly audio stress and sanitizer checks with bounded state."""

import argparse
import json
import os
import platform
import select
import shutil
import signal
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_SEED = "0x240"
DEFAULT_BUDGET_SECONDS = 2700
DEFAULT_PER_COMMAND_SECONDS = 900
DEFAULT_MAX_LOG_BYTES = 2 * 1024 * 1024
DEFAULT_MAX_OUTPUT_BYTES = 64 * 1024 * 1024
DEFAULT_ROUNDS = 3
TESTS = [
    "test-ffmpeg-probe",
    "test-ffmpeg-decoder",
    "test-audio-fixtures",
    "test-audio-tags",
    "test-ffaudio",
    "test-ffaudio-format-policy",
    "test-ffaudio-variations",
    "test-ffaudio-network",
    "test-audio-output",
    "test-ffaudio-playlist",
    "test-ffaudio-ownership",
    "test-audio-stress",
    "test-audio-sanitizer",
    "test-vorbis-comments",
    "test-vorbis-fileinfo-async",
]
PLUGIN_TARGETS = [
    "xmms-audio-tags",
    "ffaudio",
    "vorbis-comments-edit",
]
FIXTURE_RECIPE = (
    "tests/audio-fixture.h renders deterministic 44.1/48 kHz PCM "
    "(tone, silence, impulse) and encodes with the local ffmpeg CLI into "
    "WAV, native FLAC, MP3/MP2, Ogg Vorbis, M4A AAC/ALAC, ADTS AAC, AIFF, "
    "WavPack, AC-3 and E-AC-3; deterministic byte-level writers build "
    "MPEG Layer I and Musepack SV7/SV8. Generated edits add seeded trailing "
    "data, broken optional tags and damaged required structures via "
    "audio_fixture_fill_pattern(seed). No personal media, network hosts or "
    "published artifacts are used."
)
MESON_OPTIONS = [
    "-Dgtk-mcp=disabled",
    "-Dffaudio=enabled",
    "--buildtype=debug",
    "--wrap-mode=nodownload",
]

COVERAGE = {
    "allocation_and_partial_init": [
        "test-audio-sanitizer /audio-sanitizer/allocation-failures",
        "test-audio-stress /audio-stress/injected-io-and-partial-init",
        "test-ffmpeg-decoder",
        "ASan/LSan and UBSan builds with runtime cleanup",
    ],
    "lifecycle_seek_pause_drain_switch_unload_shutdown": [
        "test-audio-sanitizer /audio-sanitizer/repeated-lifecycle-*",
        "test-audio-output /audio-output/*/seek-during-drain "
        "/audio-output/*/prompt-cancellation /audio-output/*/output-failure",
        "test-ffaudio-playlist pause, switching, EOF and repeated stop",
        "test-ffaudio-ownership repeated plugin load, disable and unload",
        "test-ffaudio-network /ffaudio/network/plugin/unload-cleanup "
        "/ffaudio/network/plugin/pause-stalled-read-stop "
        "/ffaudio/network/plugin/radio-file-switch "
        "/ffaudio/network/plugin/radio-pause-seek-shutdown",
    ],
    "stop_targets": [
        "test-audio-output completed local stop state assertions",
        "test-ffaudio-network completed network stop and cleanup assertions",
    ],
    "gtk_thread_no_network": [
        "test-ffaudio-network /ffaudio/network/plugin/http-playback "
        "zero connections during selection and metadata",
        "test-ffaudio-network /ffaudio/network/plugin/startup-stop "
        "play_file returns before stalled headers",
        "test-ffaudio-network /ffaudio/network/local-only",
    ],
    "malformed_headers_and_tags": [
        "test-ffmpeg-probe",
        "test-audio-tags",
        "test-ffaudio /ffaudio/musepack/sv7-malformed "
        "/ffaudio/musepack/sv8-malformed",
        "test-ffaudio /ffaudio/aac/reject",
        "test-audio-stress /audio-stress/fixture-corruption",
        "test-vorbis-comments /vorbis-comments/probe-malformed-metadata "
        "/vorbis-comments/probe-logical-stream-serial "
        "/vorbis-comments/probe-large-sparse-and-cancel",
    ],
    "vorbis_editor_and_probe_cleanup": [
        "test-vorbis-comments /vorbis-comments/editor-open-failure-cleanup "
        "/vorbis-comments/roundtrip-unicode /vorbis-comments/preserve-audio",
        "test-vorbis-fileinfo-async /vorbis-fileinfo/async-dialog",
        "ASan/LSan open-failure and editor cleanup paths",
    ],
    "truncated_musepack_and_policy_formats": [
        "test-ffaudio /ffaudio/musepack/sv7-truncated "
        "/ffaudio/musepack/sv8-truncated",
        "test-ffaudio /ffaudio/policy/mpc/musepack7/seek "
        "/ffaudio/policy/mpc8/musepack8/seek",
        "test-ffaudio policy matrix for MP2, Layer I, MPEG in WAV, AIFF, "
        "WavPack, Musepack, AC-3 and E-AC-3",
    ],
    "late_corrupt_aac_mp4_tails": [
        "test-ffaudio /ffaudio/aac/damaged-required "
        "/ffaudio/aac/late-corrupt-adts",
        "test-ffaudio-variations",
        "test-audio-stress /audio-stress/fixture-corruption",
    ],
    "truncated_transport_responses": [
        "test-ffaudio-network /ffaudio/network/headers/disconnect "
        "/ffaudio/network/headers/partial-cancel",
        "test-audio-stress custom AVIO truncation and error injection",
    ],
    "send_eagain": [
        "test-audio-stress /audio-stress/send-eagain",
        "test-ffaudio-network loopback local server",
    ],
}


class Budget:
    def __init__(self, seconds):
        self.start = time.monotonic()
        self.deadline = self.start + seconds
        self.seconds = seconds

    def remaining(self):
        return self.deadline - time.monotonic()

    def elapsed(self):
        return time.monotonic() - self.start


def parse_seed(raw):
    value = int(str(raw), 0)
    if value <= 0 or value > 0xFFFFFFFF:
        raise ValueError(f"seed out of range: {raw}")
    return value


def run_capture(argv, timeout=10):
    try:
        result = subprocess.run(
            argv,
            cwd=ROOT,
            text=True,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            timeout=timeout,
            check=False,
        )
        lines = result.stdout.strip().splitlines()
        return lines[0] if lines else "unavailable"
    except (OSError, subprocess.TimeoutExpired):
        return "unavailable"


def tool_versions():
    return {
        "ffmpeg": run_capture(["ffmpeg", "-version"]),
        "gcc": run_capture(["gcc", "--version"]),
        "meson": run_capture(["meson", "--version"]),
        "ninja": run_capture(["ninja", "--version"]),
        "python": sys.version.split()[0],
        "git": run_capture(["git", "rev-parse", "HEAD"]),
        "kernel": platform.release(),
    }


def derived_seeds(base_seed, rounds):
    seeds = []
    for index in range(rounds):
        seeds.append((base_seed ^ (0x9E3779B9 * index)) & 0xFFFFFFFF)
        if seeds[-1] == 0:
            seeds[-1] = base_seed
    return seeds


TERM_GRACE_SECONDS = 5.0
KILL_GRACE_SECONDS = 5.0
GROUP_POLL_INTERVAL_SECONDS = 0.05


def process_group_exists(pgid):
    try:
        os.killpg(pgid, 0)
    except ProcessLookupError:
        return False
    except PermissionError:
        return True
    return True


def wait_for_group_exit(proc, pgid, timeout):
    deadline = time.monotonic() + timeout
    while True:
        proc.poll()
        if not process_group_exists(pgid):
            return True
        remaining = deadline - time.monotonic()
        if remaining <= 0:
            return False
        time.sleep(min(GROUP_POLL_INTERVAL_SECONDS, remaining))


def terminate_group(proc):
    pgid = proc.pid
    proc.poll()
    if process_group_exists(pgid):
        try:
            os.killpg(pgid, signal.SIGTERM)
        except ProcessLookupError:
            pass
    if not wait_for_group_exit(proc, pgid, TERM_GRACE_SECONDS):
        if process_group_exists(pgid):
            try:
                os.killpg(pgid, signal.SIGKILL)
            except ProcessLookupError:
                pass
        wait_for_group_exit(proc, pgid, KILL_GRACE_SECONDS)
    if proc.poll() is None:
        try:
            proc.wait(timeout=KILL_GRACE_SECONDS)
        except subprocess.TimeoutExpired:
            pass


def run_command(argv, env, log_path, max_log_bytes, timeout_seconds, active):
    log_path.parent.mkdir(parents=True, exist_ok=True)
    tail = bytearray()
    truncated = False
    phase_start = time.monotonic()
    proc = None
    timed_out = False
    try:
        proc = subprocess.Popen(
            argv,
            cwd=ROOT,
            env=env,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            start_new_session=True,
        )
        active.append(proc)
        assert proc.stdout is not None
        fd = proc.stdout.fileno()
        os.set_blocking(fd, False)
        while True:
            if time.monotonic() - phase_start >= timeout_seconds:
                timed_out = True
                terminate_group(proc)
                break
            ready, _, _ = select.select([fd], [], [], 0.2)
            if not ready:
                continue
            try:
                chunk = os.read(fd, 16384)
            except BlockingIOError:
                continue
            if not chunk:
                break
            tail.extend(chunk)
            if len(tail) > max_log_bytes:
                del tail[: len(tail) - max_log_bytes]
                truncated = True
        if not timed_out:
            try:
                proc.wait(timeout=max(1, timeout_seconds -
                                      (time.monotonic() - phase_start)))
            except subprocess.TimeoutExpired:
                timed_out = True
                terminate_group(proc)
    finally:
        if proc is not None:
            terminate_group(proc)
            if proc in active:
                active.remove(proc)
            if proc.stdout is not None:
                proc.stdout.close()
    elapsed = time.monotonic() - phase_start
    header = f"# command: {' '.join(argv)}\n# elapsed: {elapsed:.2f}s\n"
    if timed_out:
        header += f"# timeout: exceeded {timeout_seconds:.0f}s\n"
    if truncated:
        header += f"# note: log tail truncated to {max_log_bytes} bytes\n"
    log_path.write_bytes(header.encode("utf-8") + bytes(tail))
    if timed_out:
        return 124, elapsed
    result = proc.returncode if proc.returncode is not None else 1
    return result, elapsed


def write_manifest(out_dir, manifest):
    out_dir.mkdir(parents=True, exist_ok=True)
    path = out_dir / "manifest.json"
    path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    return path


def build_parser():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out-dir", default=str(ROOT / "nightly-stress" / "audio"))
    parser.add_argument("--seed", default=os.environ.get(
        "XMMS_AUDIO_STRESS_SEED", DEFAULT_SEED))
    parser.add_argument("--rounds", type=int, default=DEFAULT_ROUNDS)
    parser.add_argument("--budget-seconds", type=int,
                        default=DEFAULT_BUDGET_SECONDS)
    parser.add_argument("--per-command-seconds", type=int,
                        default=DEFAULT_PER_COMMAND_SECONDS)
    parser.add_argument("--max-log-bytes", type=int,
                        default=DEFAULT_MAX_LOG_BYTES)
    parser.add_argument("--max-output-bytes", type=int,
                        default=DEFAULT_MAX_OUTPUT_BYTES)
    parser.add_argument("--sanitizers", default="asan,ubsan")
    parser.add_argument("--print-plan", action="store_true")
    return parser


def main():
    args = build_parser().parse_args()
    try:
        seed = parse_seed(args.seed)
    except (ValueError, TypeError) as exc:
        print(f"audio-stress: invalid seed: {exc}", file=sys.stderr)
        return 2
    if args.rounds < 1 or args.budget_seconds < 1 or \
            args.per_command_seconds < 1 or args.max_log_bytes < 1024 or \
            args.max_output_bytes < args.max_log_bytes:
        print("audio-stress: invalid bounds", file=sys.stderr)
        return 2
    sanitizers = [item.strip() for item in args.sanitizers.split(",")
                  if item.strip()]
    if not sanitizers or any(item not in ("asan", "ubsan")
                             for item in sanitizers):
        print("audio-stress: sanitizers must be asan and/or ubsan",
              file=sys.stderr)
        return 2
    out_dir = Path(args.out_dir)
    if not out_dir.is_absolute():
        out_dir = ROOT / out_dir
    out_dir = out_dir.resolve()
    seeds = derived_seeds(seed, args.rounds)
    rerun = (
        f"python3 tools/nightly-audio-stress.py --out-dir {args.out_dir} "
        f"--seed 0x{seed:x} --rounds {args.rounds} "
        f"--sanitizers {','.join(sanitizers)}"
    )
    manifest = {
        "schema": 1,
        "ticket": "xmms-classic-tqz.22",
        "base_ticket": "xmms-classic-tqz.34",
        "seed": f"0x{seed:x}",
        "seeds": [f"0x{item:x}" for item in seeds],
        "fixture_recipe": FIXTURE_RECIPE,
        "local_repro": rerun,
        "tool_versions": tool_versions(),
        "environment": {
            "platform": platform.platform(),
            "root": str(ROOT),
            "sanitizers": sanitizers,
            "meson_options": MESON_OPTIONS,
            "test_matrix": TESTS,
            "plugin_targets": PLUGIN_TARGETS,
        },
        "coverage": COVERAGE,
        "limits": {
            "budget_seconds": args.budget_seconds,
            "per_command_seconds": args.per_command_seconds,
            "max_log_bytes": args.max_log_bytes,
            "max_output_bytes": args.max_output_bytes,
            "cleanup": (
                "sanitizer build trees and private TMPDIR live outside the "
                "uploaded artifact directory and are removed on exit or "
                "signal; child process groups terminated on timeout and "
                "failure; logs are tail-capped"
            ),
        },
        "phases": [],
        "result": "planned",
    }
    if args.print_plan:
        print(json.dumps(manifest, indent=2))
        return 0

    out_dir.mkdir(parents=True, exist_ok=True)
    logs_dir = out_dir / "logs"
    logs_dir.mkdir(parents=True, exist_ok=True)
    write_manifest(out_dir, manifest)
    budget = Budget(args.budget_seconds)
    active = []
    temp_root = Path(tempfile.mkdtemp(prefix="xmms-audio-stress-")).resolve()
    try:
        temp_root.relative_to(out_dir)
    except ValueError:
        pass
    else:
        shutil.rmtree(temp_root, ignore_errors=True)
        temp_root = Path(tempfile.mkdtemp(
            prefix="xmms-audio-stress-", dir="/tmp")).resolve()
    tmp_dir = temp_root / "tmp"
    tmp_dir.mkdir(mode=0o700)
    env = os.environ.copy()
    env.update({
        "LC_ALL": "C.UTF-8",
        "TMPDIR": str(tmp_dir),
        "XMMS_AUDIO_STRESS_SEED": f"0x{seed:x}",
        "MALLOC_PERTURB_": "0",
    })
    failures = 0

    def stop_on_signal(signum, frame):
        for handled in (signal.SIGTERM, signal.SIGHUP):
            signal.signal(handled, signal.SIG_IGN)
        raise SystemExit(128 + signum)

    previous_handlers = {
        signum: signal.signal(signum, stop_on_signal)
        for signum in (signal.SIGTERM, signal.SIGHUP)
    }
    try:
        def record(name, argv, seed_value, extra_env=None):
            nonlocal failures
            remaining = budget.remaining()
            if remaining <= 1:
                elapsed = 0.0
                result = 124
                log_path = logs_dir / f"{name}.log"
                log_path.write_text(
                    "# skipped: overall runtime budget exhausted\n",
                    encoding="utf-8")
            else:
                timeout = max(1, min(args.per_command_seconds, remaining))
                run_env = env.copy()
                run_env["XMMS_AUDIO_STRESS_SEED"] = f"0x{seed_value:x}"
                if extra_env:
                    run_env.update(extra_env)
                log_path = logs_dir / f"{name}.log"
                result, elapsed = run_command(
                    argv, run_env, log_path, args.max_log_bytes, timeout,
                    active)
            manifest["phases"].append({
                "name": name,
                "command": argv,
                "seed": f"0x{seed_value:x}",
                "log": str(log_path.relative_to(out_dir)),
                "exit": result,
                "elapsed_seconds": round(elapsed, 3),
            })
            state = "passed" if result == 0 else "failed"
            print(f"audio-stress: {name} {state} ({elapsed:.1f}s)",
                  flush=True)
            if result != 0:
                failures += 1
            write_manifest(out_dir, manifest)
            return result == 0

        for sanitizer in sanitizers:
            build_dir = temp_root / f"build-{sanitizer}"
            setup_argv = [
                "meson", "setup", str(build_dir), str(ROOT),
                f"-Db_sanitize={'address' if sanitizer == 'asan' else 'undefined'}",
            ] + MESON_OPTIONS
            if not record(f"{sanitizer}-setup", setup_argv, seed):
                continue
            if not record(
                f"{sanitizer}-build",
                ["meson", "compile", "-C", str(build_dir)] + TESTS
                + PLUGIN_TARGETS,
                seed,
            ):
                continue
            if sanitizer == "asan":
                sanitizer_env = {
                    "ASAN_OPTIONS": (
                        "abort_on_error=1:detect_leaks=1:"
                        f"suppressions={ROOT / 'tools' / 'asan-suppressions.txt'}"
                    ),
                    "LSAN_OPTIONS": (
                        f"suppressions={ROOT / 'tools' / 'lsan-suppressions.txt'}:"
                        "report_objects=0"
                    ),
                }
            else:
                sanitizer_env = {
                    "UBSAN_OPTIONS": (
                        "halt_on_error=1:print_stacktrace=1:"
                        f"suppressions={ROOT / 'tools' / 'ubsan-suppressions.txt'}"
                    ),
                }
            if not record(
                f"{sanitizer}-matrix",
                ["meson", "test", "-C", str(build_dir), "--no-rebuild",
                 "--print-errorlogs"] + TESTS,
                seed,
                sanitizer_env,
            ):
                continue
            for index, item in enumerate(seeds[1:], start=1):
                record(
                    f"{sanitizer}-seed-{index}",
                    ["meson", "test", "-C", str(build_dir), "--no-rebuild",
                     "--print-errorlogs", "test-audio-stress"],
                    item,
                    sanitizer_env,
                )
        manifest["elapsed_seconds"] = round(budget.elapsed(), 3)
        manifest["result"] = "passed" if failures == 0 else "failed"
        write_manifest(out_dir, manifest)
        total_bytes = sum(
            path.stat().st_size for path in out_dir.rglob("*")
            if path.is_file()
        )
        if total_bytes > args.max_output_bytes:
            print("audio-stress: output exceeded max-output-bytes",
                  file=sys.stderr)
            failures += 1
            manifest["result"] = "failed"
            manifest["output_bytes"] = total_bytes
            write_manifest(out_dir, manifest)
        else:
            manifest["output_bytes"] = total_bytes
            write_manifest(out_dir, manifest)
        print(
            f"audio-stress: {manifest['result']} in "
            f"{manifest['elapsed_seconds']:.1f}s; seed=0x{seed:x}; "
            f"logs={out_dir}",
            flush=True,
        )
        return 0 if failures == 0 else 1
    finally:
        for proc in list(active):
            terminate_group(proc)
        active.clear()
        shutil.rmtree(temp_root, ignore_errors=True)
        for signum, handler in previous_handlers.items():
            signal.signal(signum, handler)


if __name__ == "__main__":
    sys.exit(main())
