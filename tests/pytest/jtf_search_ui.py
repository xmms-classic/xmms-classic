"""Shared scenario for the Jump-to-file search UI cases."""
import os
import subprocess
import time
from pathlib import Path

import pytest

from x11_support import (
    X11, classic_binary, profile_client, reset_x_errors, spawn,
    terminate_process, write_config, x_error_count,
)

JTF_START_ATTEMPTS = 3000
JTF_WAIT_ATTEMPTS = 1000
JTF_WAIT_DELAY = 0.02
JTF_TARGET_POSITION = 102

JTF_CONFIG = (
    "[xmms]\n"
    "player_x=20\n"
    "player_y=20\n"
    "playlist_x=20\n"
    "playlist_y=252\n"
    "playlist_width=300\n"
    "playlist_height=232\n"
    "playlist_visible=TRUE\n"
    "equalizer_visible=FALSE\n"
    "skin_autoscale=FALSE\n"
    "sort_jump_to_file=TRUE\n"
    "no_playlist_advance=TRUE\n"
)


def write_generated_playlist(runtime, entries):
    directory = Path(runtime) / ".xmms"
    directory.mkdir(parents=True, exist_ok=True)
    fixed = {
        100: "xmms-wheel-needle-z.mp3",
        101: "xmms-wheel-needle-a.mp3",
        102: "xmms-wheel-needle-m.mp3",
        103: "xmms-wheel-neon.mp3",
        104: "xmms-wheel-neep.mp3",
        105: "xmms-wheel-needful.mp3",
        106: "xmms-wheel-needlf.mp3",
    }
    lines = []
    for index in range(entries):
        name = fixed.get(index)
        if name is None:
            name = "xmms-wheel-entry-%05d.mp3" % index
        lines.append("%s\n" % (Path(runtime) / name))
    (directory / "xmms.m3u").write_text("".join(lines))


def client_query(runtime, *args):
    env = dict(os.environ)
    env["HOME"] = str(runtime)
    env["TMPDIR"] = str(runtime)
    env.pop("XMMS_USER_DIR", None)
    return subprocess.run(
        [profile_client()] + list(args),
        capture_output=True, text=True, env=env, timeout=30, check=False,
    )


def remote_query_int(runtime, command):
    result = client_query(runtime, command)
    assert result.returncode == 0, "%s failed: %s" % (command, result.stderr)
    return int(result.stdout.strip() or "-1")


def remote_add(runtime, path):
    result = client_query(runtime, "playlist-add", str(path))
    assert result.returncode == 0, "playlist-add failed: %s" % result.stderr


def trace_has(path, needle):
    try:
        return needle.encode() in Path(path).read_bytes()
    except OSError:
        return False


def wait_for_trace(path, needle, attempts=JTF_WAIT_ATTEMPTS, delay=JTF_WAIT_DELAY):
    for _ in range(attempts):
        if trace_has(path, needle):
            return True
        time.sleep(delay)
    return trace_has(path, needle)


def count_trace_stage(path, offset, stage):
    try:
        raw = Path(path).read_bytes()
    except OSError:
        return 0
    text = raw[offset:] if offset <= len(raw) else raw
    chunk = text.decode("utf-8", "replace")
    lines = chunk.split("\n")[:-1] if chunk.endswith("\n") else chunk.split("\n")
    return sum(1 for line in lines if stage in line)


def spawn_player(display, runtime, trace_path, log_path):
    env = dict(os.environ)
    env.pop("XMMS_USER_DIR", None)
    env.update({
        "HOME": str(runtime),
        "TMPDIR": str(runtime),
        "GDK_BACKEND": "x11",
        "DISPLAY": display,
        "XMMS_TRACE": "1",
        "XMMS_TRACE_FILE": str(trace_path),
        "XMMS_TRACE_CORRELATION": "jtf",
    })
    return spawn([classic_binary()], runtime, log_path, env)


def run_search(tmp_path, entries):
    display = os.environ.get("DISPLAY")
    if not display:
        pytest.fail("DISPLAY is not set; the registration must run under Xvfb")
    reset_x_errors()
    runtime = Path(tmp_path)
    write_config(runtime, JTF_CONFIG)
    write_generated_playlist(runtime, entries)
    trace_path = runtime / "trace.jsonl"
    log_path = runtime / "xmms.log"
    player = None
    x = None
    try:
        player = spawn_player(display, runtime, trace_path, log_path)
        x = X11(display)
        main_window = x.wait_for_window(
            "XMMS", attempts=JTF_START_ATTEMPTS, delay=JTF_WAIT_DELAY
        )
        assert main_window, "main window never appeared"
        playlist_window = x.wait_for_window(
            "XMMS Playlist", attempts=JTF_START_ATTEMPTS, delay=JTF_WAIT_DELAY
        )
        assert playlist_window, "playlist window never appeared"

        length = -1
        for _ in range(JTF_WAIT_ATTEMPTS):
            length = remote_query_int(runtime, "playlist-length")
            if length == entries:
                break
            time.sleep(JTF_WAIT_DELAY)
        assert length == entries, "playlist length %d != %d" % (length, entries)

        x.send_key_quick(main_window, "j")
        jump_window = x.wait_for_window(
            "Jump to file", attempts=JTF_WAIT_ATTEMPTS, delay=JTF_WAIT_DELAY
        )
        assert jump_window, "jump window never appeared"
        time.sleep(0.15)
        trace_offset = trace_path.stat().st_size if trace_path.exists() else 0
        for key in ("n", "e", "e", "d", "l", "e"):
            x.send_key_quick(jump_window, key)
            time.sleep(0.015)
        assert wait_for_trace(
            trace_path, '"stage":"jtf.results","detail":"count=3"'
        ), "trace did not report 3 results"
        input_count = count_trace_stage(
            trace_path, trace_offset, '"stage":"jtf.input.end"'
        )
        assert input_count >= 6, "input.end count %d" % input_count
        search_count = count_trace_stage(
            trace_path, trace_offset, '"stage":"jtf.search"'
        )
        assert search_count > 0, "no jtf.search trace stage"

        added = runtime / "added.m3u"
        added.write_text("".join(
            "%s\n" % (runtime / ("xmms-wheel-needle-q%u.mp3" % index))
            for index in range(1, 6)
        ))
        remote_add(runtime, added)
        assert wait_for_trace(
            trace_path, '"stage":"jtf.results","detail":"count=8"'
        ), "trace did not report 8 results"

        x.send_key_quick(jump_window, "Down")
        time.sleep(0.05)
        x.send_key_quick(jump_window, "Return")
        assert x.wait_for_window_gone(
            "Jump to file", attempts=JTF_WAIT_ATTEMPTS, delay=JTF_WAIT_DELAY
        ), "jump window stayed open"
        position = -1
        for _ in range(JTF_WAIT_ATTEMPTS):
            position = remote_query_int(runtime, "playlist-pos")
            if position == JTF_TARGET_POSITION:
                break
            time.sleep(JTF_WAIT_DELAY)
        assert position == JTF_TARGET_POSITION, (
            "playlist position %d != %d" % (position, JTF_TARGET_POSITION)
        )
        x.sync()
        assert x_error_count() == 0, "unexpected X errors"
    finally:
        if player is not None:
            terminate_process(player)
        if x is not None:
            x.close()
