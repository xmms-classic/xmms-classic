"""HiDPI startup sizing contract cases (xmms-classic-tzkp.3.7).

Covers the former native startup scenario: each case launches the real player on a
disposable profile and display with a chosen Xft.dpi resource or screen
geometry, waits for the main window to settle and compares its size and
placement with the startup scale rules. Private Xvfb servers cover the 4K,
QHD and 8K geometries; the Gdk scale cases also send a real XTest click to
the skin window and verify the equalizer appears.

TAP paths: /hidpi/startup/<case> for the cases below.
"""
import fcntl
import os
import select
import shutil
import subprocess
import time
from pathlib import Path

import pytest
from x11_support import Display

SINGLE = (275, 116)
DOUBLE = (550, 232)
TRIPLE = (825, 348)
FIRST_RUN_PLAYLIST_HEIGHT = 232

WAIT_ATTEMPTS = 500
WAIT_DELAY = 0.02


def classic_binary():
    path = os.environ.get("XMMS_CLASSIC_BIN")
    if not path or not Path(path).is_file():
        pytest.fail("XMMS_CLASSIC_BIN is not set; registration must pass "
                    "the built xmms-classic path")
    return path


def write_config(home, extra):
    content = ("[xmms]\nplaylist_visible=FALSE\n"
               "equalizer_visible=FALSE\n" + (extra or ""))
    content += ("[coverviewerxp]\n"
                "coverviewerxp_default_applied=TRUE\n")
    directory = Path(home) / ".xmms"
    directory.mkdir(parents=True, exist_ok=True)
    (directory / "config").write_text(content)


def player_env(home, display_name, gdk_scale=None):
    env = dict(os.environ)
    for name in ("XMMS_USER_DIR", "XMMS_CONFIG", "XMMS_SOCKET_ABSTRACT",
                 "XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME",
                 "XDG_STATE_HOME", "LD_PRELOAD"):
        env.pop(name, None)
    env.update({
        "HOME": str(home),
        "TMPDIR": str(home),
        "GDK_BACKEND": "x11",
        "DISPLAY": display_name,
        "XMMS_TEST_ISOLATION": "1",
        "GSK_RENDERER": "cairo",
        "GTK_USE_PORTAL": "0",
        "GDK_DEBUG": "no-portals",
    })
    if gdk_scale is not None:
        env["GDK_SCALE"] = str(gdk_scale)
    else:
        env.pop("GDK_SCALE", None)
    return env


def spawn_player(home, display_name, gdk_scale=None):
    return subprocess.Popen(
        [classic_binary()], env=player_env(home, display_name, gdk_scale),
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
        stdin=subprocess.DEVNULL, start_new_session=True,
    )


def terminate_child(process):
    if process is None or process.poll() is not None:
        return
    process.terminate()
    deadline = time.monotonic() + 10.0
    while process.poll() is None and time.monotonic() < deadline:
        time.sleep(0.02)
    if process.poll() is None:
        process.kill()
        process.wait(timeout=10)


def expected_startup_scale(display, dpi):
    coefficient = min(display.width() / 2560.0, display.height() / 1440.0)
    if dpi:
        coefficient = max(coefficient, float(dpi) / 96.0)
    return max(1, min(3, int(coefficient + 0.5)))


def launch_and_measure(display_name, create_config, config_extra, dpi,
                       gdk_scale=None, keep_open=False):
    runtime = Path(os.environ.get("TMPDIR") or "/tmp") / (
        "xmms-hidpi-%d-%d" % (os.getpid(), time.monotonic_ns())
    )
    runtime.mkdir(mode=0o700)
    if create_config:
        write_config(runtime, config_extra)
    display = Display(display_name)
    try:
        backup = display.read_resource_manager()
        if dpi:
            display.write_resource_manager("Xft.dpi: %s\n" % dpi)
        else:
            display.write_resource_manager(None)
        child = spawn_player(runtime, display.name, gdk_scale)
        main_window = display.wait_window("XMMS", WAIT_ATTEMPTS, WAIT_DELAY)
        width = height = 0
        if main_window is not None:
            width, height = display.stabilize_size(main_window)
        config_contents = None
        if not create_config:
            config_path = runtime / ".xmms" / "config"
            config_contents = config_path.read_text()
        display.write_resource_manager(backup)
        if keep_open:
            return {
                "width": width, "height": height,
                "config": config_contents, "child": child,
                "display": display, "main": main_window,
                "runtime": runtime,
            }
        terminate_child(child)
        return {"width": width, "height": height,
                "config": config_contents, "errors": display.errors}
    finally:
        if not keep_open:
            display.close()
            shutil.rmtree(runtime, ignore_errors=True)


def finish_launch(record):
    terminate_child(record["child"])
    errors = record["display"].errors
    record["display"].close()
    shutil.rmtree(record["runtime"], ignore_errors=True)
    return errors


def assert_measured(config_extra, dpi, width, height):
    result = launch_and_measure(
        os.environ["DISPLAY"], True, config_extra, dpi
    )
    assert result["errors"] == 0, "unexpected X error %d" % result["errors"]
    assert (result["width"], result["height"]) == (width, height), (
        "window size %sx%s != %sx%s" % (
            result["width"], result["height"], width, height
        )
    )


def test_dpi_192_starts_doublesize():
    assert_measured(None, "192", *DOUBLE)


def test_dpi_96_matches_scale_rule():
    with Display() as display:
        expected = expected_startup_scale(display, "96")
    assert_measured(None, "96", expected * SINGLE[0], expected * SINGLE[1])


def test_dpi_unset_matches_scale_rule():
    with Display() as display:
        expected = expected_startup_scale(display, None)
    assert_measured(None, None, expected * SINGLE[0], expected * SINGLE[1])


def test_autoscale_opt_out_starts_single_size():
    assert_measured("skin_autoscale=FALSE\n", "192", *SINGLE)


def test_skin_scale_override_pins_single_size():
    assert_measured("skin_scale=1.0\n", "192", *SINGLE)


def test_skin_scale_override_forces_doublesize():
    assert_measured("skin_scale=1.5\n", None, *DOUBLE)


def test_skin_scale_override_triple_size():
    assert_measured("skin_scale=3.0\n", None, *TRIPLE)


def start_private_xvfb(geometry):
    """Start a throwaway Xvfb like test_start_xvfb, or return None."""
    if not shutil.which("Xvfb"):
        return None
    lock_path = "/tmp/xmms-classic-xvfb-%d.lock" % os.getuid()
    lock = open(lock_path, "a+")
    fcntl.flock(lock, fcntl.LOCK_EX)
    try:
        for _attempt in range(3):
            read_fd, write_fd = os.pipe()
            try:
                process = subprocess.Popen(
                    ["Xvfb", "-noreset", "-displayfd", str(write_fd),
                     "-screen", "0", geometry, "-nolisten", "tcp"],
                    pass_fds=(write_fd,), stdout=subprocess.DEVNULL,
                    stderr=subprocess.DEVNULL, stdin=subprocess.DEVNULL,
                    start_new_session=True,
                )
            except OSError:
                os.close(read_fd)
                os.close(write_fd)
                return None
            os.close(write_fd)
            data = b""
            deadline = time.monotonic() + 10.0
            while time.monotonic() < deadline:
                ready, _, _ = select.select([read_fd], [], [], 0.2)
                if not ready:
                    if process.poll() is not None:
                        break
                    continue
                chunk = os.read(read_fd, 1)
                if not chunk or chunk == b"\n":
                    break
                data += chunk
            os.close(read_fd)
            if not data.isdigit():
                terminate_child(process)
                continue
            display_name = ":" + data.decode()
            probe_until = time.monotonic() + 5.0
            ready = False
            while time.monotonic() < probe_until:
                try:
                    with Display(display_name):
                        ready = True
                    break
                except RuntimeError:
                    time.sleep(0.01)
            if ready:
                return process, display_name
            terminate_child(process)
        return None
    finally:
        fcntl.flock(lock, fcntl.LOCK_UN)
        lock.close()


def run_on_private_screen(geometry):
    started = start_private_xvfb(geometry)
    if started is None:
        pytest.skip("Xvfb is not available")
    process, display_name = started
    try:
        result = launch_and_measure(
            display_name, True, None, None
        )
        assert result["errors"] == 0, "unexpected X error %d" % (
            result["errors"]
        )
        return result["width"], result["height"]
    finally:
        terminate_child(process)


def test_resolution_4k_starts_doublesize():
    width, height = run_on_private_screen("3840x2160x24")
    assert (width, height) == DOUBLE


def test_resolution_qhd_starts_single_size():
    width, height = run_on_private_screen("2560x1440x24")
    assert (width, height) == SINGLE


def test_resolution_8k_starts_triple_size():
    width, height = run_on_private_screen("7680x4320x24")
    assert (width, height) == TRIPLE


def test_skin_scale_override_wins_over_persisted_doublesize():
    assert_measured("skin_scale=1.0\ndoublesize=TRUE\n", None, *SINGLE)


def test_autoscale_clears_persisted_doublesize():
    assert_measured("doublesize=TRUE\n", "96", *SINGLE)
    assert_measured("doublesize=TRUE\n", "192", *DOUBLE)


def test_legacy_opt_out_doublesize_is_baseline():
    assert_measured("skin_autoscale=FALSE\ndoublesize=TRUE\n", "192",
                    *DOUBLE)


def test_skin_enlarge_adds_one_step():
    assert_measured("skin_scale=1.0\nskin_enlarge=TRUE\n", None, *DOUBLE)
    assert_measured("skin_scale=1.5\nskin_enlarge=TRUE\n", None, *TRIPLE)
    assert_measured("skin_enlarge=TRUE\n", "192", *TRIPLE)


def test_skin_enlarge_caps_at_triple_size():
    assert_measured("skin_scale=3.0\nskin_enlarge=TRUE\n", None, *TRIPLE)


def fresh_boxes_match(boxes):
    b = boxes
    return (
        b[0]["width"] == DOUBLE[0] and b[0]["height"] == DOUBLE[1]
        and b[1]["width"] == DOUBLE[0] and b[1]["height"] == DOUBLE[1]
        and b[1]["x"] == b[0]["x"]
        and b[1]["y"] == b[0]["y"] + b[0]["height"]
        and b[3]["x"] == b[0]["x"]
        and b[3]["y"] == b[1]["y"] + b[1]["height"]
        and b[3]["width"] == 2 * DOUBLE[0]
        and b[3]["height"] == 2 * FIRST_RUN_PLAYLIST_HEIGHT
        and b[2]["x"] == b[0]["x"] + b[0]["width"]
        and b[2]["y"] == b[0]["y"]
        and b[2]["width"] == DOUBLE[0]
        and b[2]["height"] == 2 * DOUBLE[1]
        and b[2]["y"] + b[2]["height"] == b[3]["y"]
        and b[2]["x"] + b[2]["width"] == b[3]["x"] + b[3]["width"]
    )


def wait_for_fresh_default_layout(display, windows):
    for _attempt in range(300):
        boxes = [display.measure_box(window) for window in windows]
        if all(box is not None for box in boxes) and fresh_boxes_match(boxes):
            stable, final = display.wait_stable_boxes(
                windows, stable_needed=10, attempts=200, delay=0.02
            )
            if stable:
                return final
        time.sleep(0.02)
    return None


def test_first_run_starts_double_size():
    record = launch_and_measure(
        os.environ["DISPLAY"], False, None, None, keep_open=True
    )
    try:
        assert record["display"].errors == 0
        assert (record["width"], record["height"]) == DOUBLE
        contents = record["config"]
        assert contents is not None
        assert "doublesize=FALSE" in contents
        assert "skin_autoscale=TRUE" in contents
        assert "skin_enlarge=TRUE" in contents
        scale_line = contents[contents.index("skin_scale="):]
        seeded_scale = float(scale_line.split("=", 1)[1].splitlines()[0])
        assert seeded_scale == 0.0
        display = record["display"]
        windows = [
            record["main"],
            display.wait_window("XMMS Equalizer", WAIT_ATTEMPTS, WAIT_DELAY),
            display.wait_window("CoverViewerXP", WAIT_ATTEMPTS, WAIT_DELAY),
            display.wait_window("XMMS Playlist", WAIT_ATTEMPTS, WAIT_DELAY),
        ]
        assert all(windows), "first-run windows appear"
        boxes = wait_for_fresh_default_layout(display, windows)
        assert boxes is not None, "fresh default window layout settles"
        screen_w, screen_h = display.width(), display.height()
        group_w, group_h = 2 * DOUBLE[0], 4 * DOUBLE[1]
        expect_x = max(0, (screen_w - group_w) // 2)
        expect_y = max(0, (screen_h - group_h) // 2)
        assert boxes[0]["x"] == expect_x, (
            "window group x=%d expected %d" % (boxes[0]["x"], expect_x)
        )
        assert boxes[0]["y"] == expect_y, (
            "window group y=%d expected %d" % (boxes[0]["y"], expect_y)
        )
    finally:
        errors = finish_launch(record)
    assert errors == 0, "unexpected X error %d" % errors


def test_gdk_scale_keeps_documented_device_size():
    first = launch_and_measure(
        os.environ["DISPLAY"], True, "skin_scale=1.5\n", None, gdk_scale=2
    )
    assert first["errors"] == 0
    assert (first["width"], first["height"]) == DOUBLE
    second = launch_and_measure(
        os.environ["DISPLAY"], True, "skin_scale=2.5\n", None, gdk_scale=2
    )
    assert second["errors"] == 0
    assert (second["width"], second["height"]) == (824, 348)


def test_gdk_scale_click_reaches_skin_widgets():
    record = launch_and_measure(
        os.environ["DISPLAY"], True, "skin_scale=1.5\n", None,
        gdk_scale=2, keep_open=True,
    )
    try:
        display = record["display"]
        assert display.errors == 0
        assert (record["width"], record["height"]) == DOUBLE
        assert display.find_window("XMMS Equalizer") is None, (
            "equalizer starts hidden"
        )
        box = display.measure_box(record["main"])
        assert box is not None
        layout_scale = box["width"] // SINGLE[0]
        x = box["x"] + 230 * layout_scale
        y = box["y"] + 63 * layout_scale
        assert x >= 0 and y >= 0
        assert x < display.width() and y < display.height()
        display.motion(x, y)
        display.button(1, True)
        display.button(1, False)
        display.flush()
        assert display.wait_window("XMMS Equalizer", WAIT_ATTEMPTS,
                                   WAIT_DELAY), (
            "fake click opens the equalizer"
        )
    finally:
        errors = finish_launch(record)
    assert errors == 0, "unexpected X error %d" % errors
