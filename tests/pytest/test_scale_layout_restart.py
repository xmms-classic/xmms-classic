"""Scale layout, restart and policy scenarios (xmms-classic-tzkp.3.7).

Covers the former native layout scenario and its fresh-profile and policy
parts over 2560x1440: scale toggles keep or restore baseline geometry across
quit and restart, fresh profiles save their chosen scale, sync gates cannot
resurrect stale enlargements, and explicit or legacy scale settings persist.

TAP paths: /scale/layout/restart/edge/group/shifts/and/restores,
/scale/layout/restart/oversized/group/allows/overflow,
/scale/layout/restart/detached/window/shifts/independently,
/scale/layout/restart/restart/enlarged/restores/baseline,
/scale/layout/restart/shaded/restart/restores/baseline,
/scale/layout/restart/move/enlarged/restores/baseline,
/scale/layout/restart/resize/enlarged/restores/size,
/scale/layout/restart/fresh/profile/restart/enlarge,
/scale/layout/restart/fresh/profile/autoscale/restart,
/scale/layout/restart/explicit/override/enlarge/restore,
/scale/layout/restart/legacy/opt/out/enlarge/restore,
/scale/layout/restart/triple/baseline/toggle/ignored.
"""
import os
import time
from pathlib import Path

from scale_scenario import (
    Box, CVR_BOX, EQ_BOX, Layout, MAIN_BOX, PL_BOX, assert_boxes,
    default_boxes, expected_enlarged_default,
    expected_layout, find_mapped_window, install_sync_gate, layout_config,
    measure_window, open_sync_gate_writer, quit_fixture, read_resource_manager,
    require_display, restart_fixture, send_scale_toggle_key, start_fixture,
    start_fresh_fixture, stop_fixture, sync_gate_payload, toggle_scale,
    wait_boxes, write_resource_manager, write_sync_gate,
)
from x11_support import x_error_count


def boxes_config(boxes, scale, cover, shaded_player):
    text = (
        "[xmms]\n"
        "save_window_positions=TRUE\n"
        "snap_windows=FALSE\n"
        "snap_distance=10\n"
        "eq_doublesize_linked=TRUE\n"
        "player_x=%d\nplayer_y=%d\n"
        "equalizer_x=%d\nequalizer_y=%d\n"
        "playlist_x=%d\nplaylist_y=%d\n"
        "playlist_width=%d\nplaylist_height=%d\n"
        "player_visible=TRUE\nplaylist_visible=TRUE\n"
        "equalizer_visible=TRUE\n"
        "player_shaded=%s\n"
        "skin_scale=%d.0\nskin_autoscale=FALSE\n"
        "skin_enlarge=FALSE\nwindow_scale=%d\n"
    ) % (
        boxes[MAIN_BOX].x, boxes[MAIN_BOX].y,
        boxes[EQ_BOX].x, boxes[EQ_BOX].y,
        boxes[PL_BOX].x, boxes[PL_BOX].y,
        boxes[PL_BOX].width // scale, boxes[PL_BOX].height // scale,
        "TRUE" if shaded_player else "FALSE", scale, scale,
    )
    if cover:
        text += (
            "enabled_gplugins=libcoverviewerxp.so\n"
            "[coverviewerxp]\n"
            "coverviewerxp_default_applied=TRUE\n"
            "auto_hide=FALSE\n"
            "window_x=%d\nwindow_y=%d\n"
            "window_width=%d\nwindow_height=%d\n"
        ) % (
            boxes[CVR_BOX].x, boxes[CVR_BOX].y,
            boxes[CVR_BOX].width // scale, boxes[CVR_BOX].height // scale,
        )
    return text


def layout_default_boxes(scale, cover):
    out = expected_enlarged_default(scale, True, False)
    if not cover:
        out[CVR_BOX] = Box()
    return out


def read_config_value(runtime_dir, section, key):
    path = Path(runtime_dir) / ".xmms" / "config"
    try:
        text = path.read_text()
    except OSError:
        return None
    in_section = False
    prefix = key + "="
    for raw in text.split("\n"):
        line = raw.strip()
        if line.startswith("["):
            in_section = line == section
            continue
        if in_section and line.startswith(prefix):
            return line[len(prefix):]
    return None


def assert_config_int(runtime_dir, section, key, expected):
    value = read_config_value(runtime_dir, section, key)
    assert value is not None, "missing %s %s" % (section, key)
    assert int(value) == expected, "%s %s=%r expected %d" % (
        section, key, value, expected)


def assert_config_true(runtime_dir, section, key):
    assert read_config_value(runtime_dir, section, key) == "TRUE"


def wait_main_wh(fixture, width, height):
    box = Box()
    for _ in range(250):
        box = measure_window(fixture, fixture.wins[MAIN_BOX])
        if box.width == width and box.height == height and box.viewable:
            return
        time.sleep(0.02)
    box = measure_window(fixture, fixture.wins[MAIN_BOX])
    assert box.width == width and box.height == height, (
        "main window %dx%d expected %dx%d" % (
            box.width, box.height, width, height))


def drag_pointer(fixture, box, dx, dy):
    x = fixture.x
    x.fake_pointer(box.x + 60, box.y + 7)
    time.sleep(0.12)
    x.fake_button(1, True)
    time.sleep(0.12)
    x.fake_pointer(box.x + 60 + dx, box.y + 7 + dy)
    time.sleep(0.15)
    x.fake_button(1, False)


def test_edge_group_shifts_and_restores(tmp_path):
    require_display()
    old = [
        Box(2250, 900, 275, 116, True),
        Box(2250, 1016, 275, 116, True),
        Box(),
        Box(2250, 1132, 300, 232, True),
    ]
    new = layout_default_boxes(2, False)
    fixture = start_fixture(tmp_path, boxes_config(old, 1, False, False), False)
    try:
        wait_boxes(fixture, old)
        toggle_scale(fixture, new)
        toggle_scale(fixture, old)
        fixture.x.sync()
        assert x_error_count() == 0
    finally:
        stop_fixture(fixture)


def test_oversized_group_allows_overflow(tmp_path):
    require_display()
    old = [
        Box(100, 100, 275, 116, True),
        Box(100, 216, 275, 116, True),
        Box(),
        Box(100, 332, 275, 550, True),
    ]
    new = layout_default_boxes(2, False)
    fixture = start_fixture(tmp_path, boxes_config(old, 1, False, False), False)
    try:
        wait_boxes(fixture, old)
        toggle_scale(fixture, new)
        toggle_scale(fixture, old)
    finally:
        stop_fixture(fixture)


def test_detached_window_shifts_independently(tmp_path):
    require_display()
    old = [
        Box(100, 100, 275, 116, True),
        Box(100, 216, 275, 116, True),
        Box(),
        Box(2200, 1000, 300, 232, True),
    ]
    new = layout_default_boxes(2, False)
    fixture = start_fixture(tmp_path, boxes_config(old, 1, False, False), False)
    try:
        wait_boxes(fixture, old)
        toggle_scale(fixture, new)
        toggle_scale(fixture, old)
    finally:
        stop_fixture(fixture)


def test_restart_enlarged_restores_baseline(tmp_path):
    require_display()
    layout = Layout(
        1, 300, 200, True, True, True, True, True, False, False,
        300, 232, 0, 575)
    old = expected_layout(layout, 1)
    def_boxes = layout_default_boxes(2, True)
    fixture = start_fixture(tmp_path, layout_config(layout), True)
    try:
        wait_boxes(fixture, old)
        toggle_scale(fixture, def_boxes)
        quit_fixture(fixture)
        assert_config_int(fixture.runtime_dir, "[xmms]", "player_x", old[MAIN_BOX].x)
        assert_config_int(fixture.runtime_dir, "[xmms]", "player_y", old[MAIN_BOX].y)
        assert_config_int(fixture.runtime_dir, "[xmms]", "equalizer_x", old[EQ_BOX].x)
        assert_config_int(fixture.runtime_dir, "[xmms]", "playlist_x", old[PL_BOX].x)
        assert_config_int(fixture.runtime_dir, "[xmms]", "playlist_y", old[PL_BOX].y)
        assert_config_int(fixture.runtime_dir, "[xmms]", "playlist_width", 575)
        assert_config_int(fixture.runtime_dir, "[xmms]", "window_scale", 1)
        assert_config_true(fixture.runtime_dir, "[xmms]", "skin_enlarge")
        assert_config_int(fixture.runtime_dir, "[coverviewerxp]", "window_x",
                          old[CVR_BOX].x)
        assert_config_int(fixture.runtime_dir, "[coverviewerxp]", "window_y",
                          old[CVR_BOX].y)
        assert_config_int(fixture.runtime_dir, "[coverviewerxp]", "window_width", 300)
        assert_config_int(fixture.runtime_dir, "[coverviewerxp]", "window_height", 232)
        restart_fixture(fixture, True)
        wait_main_wh(fixture, 550, 232)
        send_scale_toggle_key(fixture)
        wait_main_wh(fixture, 275, 116)
        toggle_scale(fixture, def_boxes)
    finally:
        stop_fixture(fixture)


def test_shaded_restart_restores_baseline(tmp_path):
    require_display()
    old = [
        Box(40, 1000, 275, 14, True),
        Box(40, 1014, 275, 116, True),
        Box(),
        Box(40, 1130, 300, 232, True),
    ]
    new = layout_default_boxes(2, False)
    new[MAIN_BOX] = Box(**{**new[MAIN_BOX].__dict__, "height": 28})
    fixture = start_fixture(tmp_path, boxes_config(old, 1, False, True), False)
    try:
        wait_boxes(fixture, old)
        toggle_scale(fixture, new)
        quit_fixture(fixture)
        assert_config_int(fixture.runtime_dir, "[xmms]", "player_x", 40)
        assert_config_int(fixture.runtime_dir, "[xmms]", "player_y", 1000)
        assert_config_int(fixture.runtime_dir, "[xmms]", "playlist_width", 300)
        assert_config_int(fixture.runtime_dir, "[xmms]", "window_scale", 1)
        restart_fixture(fixture, False)
        wait_main_wh(fixture, 550, 28)
        send_scale_toggle_key(fixture)
        wait_main_wh(fixture, 275, 14)
    finally:
        stop_fixture(fixture)


def test_move_enlarged_restores_baseline(tmp_path):
    require_display()
    old = [
        Box(100, 100, 275, 116, True),
        Box(100, 216, 275, 116, True),
        Box(),
        Box(100, 332, 300, 232, True),
    ]
    enlarged = layout_default_boxes(2, False)
    moved = [
        Box(box.x + 100, box.y + 50, box.width, box.height, box.viewable)
        if box.viewable else box
        for box in enlarged
    ]
    fixture = start_fixture(tmp_path, boxes_config(old, 1, False, False), False)
    try:
        wait_boxes(fixture, old)
        toggle_scale(fixture, enlarged)
        drag_pointer(fixture, enlarged[MAIN_BOX], 100, 50)
        wait_boxes(fixture, moved)
        toggle_scale(fixture, old)
    finally:
        stop_fixture(fixture)


def test_resize_enlarged_restores_size(tmp_path):
    require_display()
    old = [
        Box(100, 100, 275, 116, True),
        Box(100, 216, 275, 116, True),
        Box(),
        Box(100, 332, 300, 232, True),
    ]
    enlarged = layout_default_boxes(2, False)
    fixture = start_fixture(tmp_path, boxes_config(old, 1, False, False), False)
    try:
        wait_boxes(fixture, old)
        toggle_scale(fixture, enlarged)
        box = measure_window(fixture, fixture.wins[PL_BOX])
        x = fixture.x
        x.fake_pointer(box.x + box.width - 12, box.y + box.height - 12)
        time.sleep(0.08)
        x.fake_button(1, True)
        time.sleep(0.08)
        x.fake_pointer(box.x + box.width - 12 - 100, box.y + box.height - 12)
        time.sleep(0.15)
        x.fake_button(1, False)
        for _ in range(100):
            box = measure_window(fixture, fixture.wins[PL_BOX])
            if box.width != enlarged[PL_BOX].width:
                break
            time.sleep(0.02)
        assert box.width != enlarged[PL_BOX].width
        toggle_scale(fixture, old)
    finally:
        stop_fixture(fixture)


def read_xmms_config(runtime_dir, key):
    path = Path(runtime_dir) / ".xmms" / "config"
    try:
        text = path.read_text()
    except OSError:
        return None
    in_xmms = False
    prefix = key + "="
    for raw in text.split("\n"):
        line = raw.strip()
        if line.startswith("["):
            in_xmms = line == "[xmms]"
            continue
        if in_xmms and line.startswith(prefix):
            return line[len(prefix):]
    return None


def wait_config_value(runtime_dir, key):
    for _ in range(400):
        value = read_xmms_config(runtime_dir, key)
        if value is not None:
            return value
        time.sleep(0.02)
    raise AssertionError("config value %s never appeared" % key)


def assert_saved_int(runtime_dir, key, expected):
    value = read_xmms_config(runtime_dir, key)
    assert value is not None, "missing config key %s" % key
    assert int(value) == expected, "%s=%r expected %d" % (key, value, expected)


def assert_saved_bool(runtime_dir, key, expected):
    value = read_xmms_config(runtime_dir, key)
    assert value == ("TRUE" if expected else "FALSE"), (
        "%s=%r expected %s" % (key, value, "TRUE" if expected else "FALSE"))


def assert_no_conflict(fixture):
    assert not find_mapped_window(fixture.x, "Configuration conflict")
    if fixture.log_path.exists():
        log = fixture.log_path.read_text(errors="replace")
        assert "Shared setting conflict" not in log


def wait_main_size(fixture, width, height):
    box = Box()
    for _ in range(250):
        box = measure_window(fixture, fixture.wins[MAIN_BOX])
        if box.width == width and box.height == height and box.viewable:
            return
        time.sleep(0.02)
    box = measure_window(fixture, fixture.wins[MAIN_BOX])
    assert box.width == width and box.height == height, (
        "main window %dx%d expected %dx%d" % (
            box.width, box.height, width, height))


def wait_fresh_layout(fixture):
    wait_config_value(fixture.runtime_dir, "window_scale")
    boxes = [
        measure_window(fixture, fixture.wins[index]) for index in range(4)
    ]
    assert_no_conflict(fixture)
    return boxes[MAIN_BOX]


def test_fresh_profile_restart_enlarge(tmp_path):
    require_display()
    fixture = start_fresh_fixture(tmp_path, True)
    try:
        main_box = wait_fresh_layout(fixture)
        boxes = [
            measure_window(fixture, fixture.wins[index]) for index in range(4)
        ]
        assert_saved_bool(fixture.runtime_dir, "doublesize", False)
        assert_saved_bool(fixture.runtime_dir, "skin_enlarge", True)
        assert_saved_int(fixture.runtime_dir, "window_scale", 2)
        quit_fixture(fixture)
        assert_saved_int(fixture.runtime_dir, "player_x", main_box.x)
        assert_saved_int(fixture.runtime_dir, "player_y", main_box.y)
        restart_fixture(fixture, True)
        wait_boxes(fixture, boxes)
        assert_no_conflict(fixture)
        send_scale_toggle_key(fixture)
        wait_main_size(fixture, 275, 116)
        quit_fixture(fixture)
        assert_saved_bool(fixture.runtime_dir, "doublesize", False)
        assert_saved_bool(fixture.runtime_dir, "skin_enlarge", False)
        assert_saved_int(fixture.runtime_dir, "window_scale", 1)
        restart_fixture(fixture, True)
        wait_main_size(fixture, 275, 116)
        assert_no_conflict(fixture)
    finally:
        stop_fixture(fixture)


def test_fresh_profile_autoscale_restart(tmp_path):
    require_display()
    from x11_support import X11
    display = X11()
    backup = read_resource_manager(display)
    write_resource_manager(display, "Xft.dpi: 192\n")
    display.close()
    fixture = None
    try:
        fixture = start_fresh_fixture(tmp_path, True)
        wait_fresh_layout(fixture)
        boxes = [
            measure_window(fixture, fixture.wins[index]) for index in range(4)
        ]
        assert boxes[MAIN_BOX].width == 825
        assert boxes[MAIN_BOX].height == 348
        assert_saved_bool(fixture.runtime_dir, "doublesize", True)
        assert_saved_bool(fixture.runtime_dir, "skin_enlarge", True)
        assert_saved_int(fixture.runtime_dir, "window_scale", 3)
        quit_fixture(fixture)
        restart_fixture(fixture, True)
        wait_boxes(fixture, boxes)
        assert_no_conflict(fixture)
        stop_fixture(fixture)
        fixture = None
    finally:
        stop_fixture(fixture)
        display = X11()
        write_resource_manager(display, backup)
        display.close()


def policy_config(boxes, boxes_scale, scale_lines, cover):
    text = (
        "[xmms]\n"
        "save_window_positions=TRUE\n"
        "snap_windows=FALSE\n"
        "snap_distance=10\n"
        "eq_doublesize_linked=TRUE\n"
        "player_x=%d\nplayer_y=%d\n"
        "equalizer_x=%d\nequalizer_y=%d\n"
        "playlist_x=%d\nplaylist_y=%d\n"
        "playlist_width=%d\nplaylist_height=%d\n"
        "player_visible=TRUE\nplaylist_visible=TRUE\n"
        "equalizer_visible=TRUE\n"
        "%s"
    ) % (
        boxes[MAIN_BOX].x, boxes[MAIN_BOX].y,
        boxes[EQ_BOX].x, boxes[EQ_BOX].y,
        boxes[PL_BOX].x, boxes[PL_BOX].y,
        boxes[PL_BOX].width // boxes_scale, boxes[PL_BOX].height // boxes_scale,
        scale_lines,
    )
    if cover:
        text += (
            "enabled_gplugins=libcoverviewerxp.so\n"
            "[coverviewerxp]\n"
            "coverviewerxp_default_applied=TRUE\n"
            "auto_hide=FALSE\n"
            "window_x=%d\nwindow_y=%d\n"
            "window_width=%d\nwindow_height=%d\n"
        ) % (
            boxes[CVR_BOX].x, boxes[CVR_BOX].y,
            boxes[CVR_BOX].width // boxes_scale,
            boxes[CVR_BOX].height // boxes_scale,
        )
    return text


def assert_saved_string(runtime_dir, key, expected):
    value = read_xmms_config(runtime_dir, key)
    assert value == expected, "%s=%r expected %r" % (key, value, expected)


def test_explicit_override_enlarge_restore(tmp_path):
    require_display()
    layout = Layout(
        2, 300, 200, True, True, True, True, True, False, False,
        300, 232, 0, 575)
    old = expected_layout(layout, 2)
    enlarged = expected_enlarged_default(3, True, False)
    config = policy_config(
        old, 2,
        "skin_scale=1.5\nskin_autoscale=TRUE\n"
        "skin_enlarge=FALSE\nwindow_scale=2\n", True)
    fixture = start_fixture(tmp_path, config, True)
    try:
        wait_boxes(fixture, old)
        fifo1 = install_sync_gate(fixture, "gate1")
        writer1 = open_sync_gate_writer(fifo1)
        assert writer1 >= 0
        toggle_scale(fixture, enlarged)
        toggle_scale(fixture, old)
        fifo2 = install_sync_gate(fixture, "gate2")
        stale = sync_gate_payload(True)
        write_sync_gate(writer1, stale)
        os.close(writer1)
        writer2 = open_sync_gate_writer(fifo2)
        assert writer2 >= 0
        sync_path = fixture.runtime_dir / ".xmms" / "config.sync"
        if sync_path.exists() or sync_path.is_symlink():
            sync_path.unlink()
        os.close(writer2)
        quit_fixture(fixture)
        assert_saved_string(fixture.runtime_dir, "skin_scale", "1.5")
        assert_saved_string(fixture.runtime_dir, "skin_autoscale", "TRUE")
        assert_saved_string(fixture.runtime_dir, "skin_enlarge", "FALSE")
        assert_saved_string(fixture.runtime_dir, "window_scale", "2")
        restart_fixture(fixture, True)
        wait_boxes(fixture, old)
        assert_saved_string(fixture.runtime_dir, "skin_scale", "1.5")
        assert_saved_string(fixture.runtime_dir, "skin_autoscale", "TRUE")
        assert_saved_string(fixture.runtime_dir, "skin_enlarge", "FALSE")
        assert_saved_string(fixture.runtime_dir, "window_scale", "2")
    finally:
        stop_fixture(fixture)


def test_legacy_opt_out_enlarge_restore(tmp_path):
    require_display()
    layout = Layout(
        2, 300, 200, True, True, True, True, True, False, False,
        300, 232, 0, 575)
    old = expected_layout(layout, 2)
    enlarged = expected_enlarged_default(3, True, False)
    config = policy_config(
        old, 2,
        "skin_scale=0\nskin_autoscale=FALSE\ndoublesize=TRUE\n"
        "skin_enlarge=FALSE\nwindow_scale=2\n", True)
    fixture = start_fixture(tmp_path, config, True)
    try:
        wait_boxes(fixture, old)
        toggle_scale(fixture, enlarged)
        toggle_scale(fixture, old)
        quit_fixture(fixture)
        assert_saved_string(fixture.runtime_dir, "skin_scale", "0")
        assert_saved_string(fixture.runtime_dir, "skin_autoscale", "FALSE")
        assert_saved_string(fixture.runtime_dir, "doublesize", "TRUE")
        assert_saved_string(fixture.runtime_dir, "skin_enlarge", "FALSE")
        assert_saved_string(fixture.runtime_dir, "window_scale", "2")
        restart_fixture(fixture, True)
        wait_boxes(fixture, old)
    finally:
        stop_fixture(fixture)


def test_triple_baseline_toggle_ignored(tmp_path):
    require_display()
    layout = Layout(
        3, 450, 20, True, True, True, True, True, False, False,
        300, 232, 0, 575)
    boxes = expected_layout(layout, 3)
    config = policy_config(
        boxes, 3,
        "skin_scale=3.0\nskin_autoscale=FALSE\n"
        "skin_enlarge=FALSE\nwindow_scale=3\n", True)
    fixture = start_fixture(tmp_path, config, True)
    try:
        wait_boxes(fixture, boxes)
        send_scale_toggle_key(fixture)
        time.sleep(0.25)
        assert_boxes(fixture, boxes)
        quit_fixture(fixture)
        assert_saved_string(fixture.runtime_dir, "skin_scale", "3")
        assert_saved_string(fixture.runtime_dir, "doublesize", "TRUE")
        assert_saved_string(fixture.runtime_dir, "skin_enlarge", "FALSE")
        assert_saved_string(fixture.runtime_dir, "window_scale", "3")
    finally:
        stop_fixture(fixture)
