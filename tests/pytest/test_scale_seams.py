"""Scale seam and stale-sync regression scenarios (xmms-classic-tzkp.3.7).

Covers the former native seams scenario over 2560x1440: scale round trips across
window arrangements, hidden windows rejoining the current scale, shaded and
unlinked windows, matched cover sizes, 100 toggles without drift, and the
FIFO-gated stale config.sync snapshot regression.

TAP paths: /scale/seams/main/top/cover/right/1x/2x,
/scale/seams/eq/top/cover/left/2x/3x,
/scale/seams/main/top/cover/left/1x/2x,
/scale/seams/eq/top/cover/right/2x/3x,
/scale/seams/detached/cover/5px/gap/independent,
/scale/seams/hidden/core/windows/rejoin/current/scale,
/scale/seams/hidden/cover/without/track/rejoins,
/scale/seams/shaded/window/survives/scale,
/scale/seams/unlinked/equalizer/displayed/contacts,
/scale/seams/matched/cover/size/roundtrips,
/scale/seams/hundred/toggles/without/drift,
/scale/seams/stale/sync/snapshot/keeps/toggle.
"""
from scale_scenario import (
    Box, CVR_BOX, EQ_BOX, Layout, MAIN_BOX, PL_BOX, click_main_button,
    default_boxes, expected_layout, install_sync_gate, layout_config,
    open_sync_gate_writer, require_display, run_control_helper,
    shaded_config, start_fixture, stop_fixture, sync_gate_payload,
    toggle_scale, unlinked_config, wait_boxes, write_sync_gate,
    write_track_with_cover,
)
from x11_support import x_error_count


def run_roundtrip(tmp_path, layout, new_scale):
    require_display()
    fixture = start_fixture(tmp_path, layout_config(layout), layout.cover_enabled)
    try:
        old_boxes = expected_layout(layout, layout.scale)
        new_boxes = default_boxes(
            new_scale, layout.eq_linked, layout.cover_enabled)
        wait_boxes(fixture, old_boxes)
        toggle_scale(fixture, new_boxes)
        fixture.x.sync()
        assert x_error_count() == 0, "unexpected X errors"
        toggle_scale(fixture, old_boxes)
        fixture.x.sync()
        assert x_error_count() == 0, "unexpected X errors"
    finally:
        stop_fixture(fixture)


def test_main_top_cover_right_1x_2x(tmp_path):
    run_roundtrip(tmp_path, Layout(
        1, 40, 40, True, True, False, True, True, False, False,
        275, 232, 0), 2)


def test_eq_top_cover_left_2x_3x(tmp_path):
    run_roundtrip(tmp_path, Layout(
        2, 60, 40, False, False, True, True, True, False, False,
        275, 232, 0), 3)


def test_main_top_cover_left_1x_2x(tmp_path):
    run_roundtrip(tmp_path, Layout(
        1, 70, 45, True, False, True, True, True, False, False,
        275, 232, 0), 2)


def test_eq_top_cover_right_2x_3x(tmp_path):
    run_roundtrip(tmp_path, Layout(
        2, 80, 40, False, True, True, True, True, False, False,
        275, 232, 0), 3)


def test_detached_cover_5px_gap_independent(tmp_path):
    run_roundtrip(tmp_path, Layout(
        1, 40, 40, True, True, True, True, True, False, False,
        275, 232, 5, 275), 2)


def test_hidden_core_windows_rejoin_current_scale(tmp_path):
    require_display()
    layout = Layout(
        1, 40, 40, True, True, True, True, True, False, False,
        275, 232, 0)
    fixture = start_fixture(tmp_path, layout_config(layout), True)
    try:
        old_boxes = expected_layout(layout, 1)
        def_boxes = default_boxes(2, True, True)
        wait_boxes(fixture, old_boxes)
        click_main_button(fixture, old_boxes[MAIN_BOX], 230, 64)
        click_main_button(fixture, old_boxes[MAIN_BOX], 253, 64)
        hidden1 = list(old_boxes)
        hidden1[EQ_BOX] = Box(**{**hidden1[EQ_BOX].__dict__, "viewable": False})
        hidden1[PL_BOX] = Box(**{**hidden1[PL_BOX].__dict__, "viewable": False})
        wait_boxes(fixture, hidden1)
        hidden2 = list(def_boxes)
        hidden2[EQ_BOX] = Box(**{**hidden2[EQ_BOX].__dict__, "viewable": False})
        hidden2[PL_BOX] = Box(**{**hidden2[PL_BOX].__dict__, "viewable": False})
        toggle_scale(fixture, hidden2)
        click_main_button(fixture, def_boxes[MAIN_BOX], 230, 64)
        click_main_button(fixture, def_boxes[MAIN_BOX], 253, 64)
        wait_boxes(fixture, def_boxes)
        toggle_scale(fixture, old_boxes)
        fixture.x.sync()
        assert x_error_count() == 0, "unexpected X errors"
    finally:
        stop_fixture(fixture)


def test_hidden_cover_without_track_rejoins(tmp_path):
    require_display()
    layout = Layout(
        1, 40, 40, True, True, True, True, True, True, False,
        275, 232, 0)
    fixture = start_fixture(tmp_path, layout_config(layout), False)
    try:
        old_boxes = expected_layout(layout, 1)
        def_boxes = default_boxes(2, True, True)
        hidden = list(old_boxes)
        hidden[CVR_BOX] = Box()
        wait_boxes(fixture, hidden)
        hidden = list(def_boxes)
        hidden[CVR_BOX] = Box()
        toggle_scale(fixture, hidden)
        wav = write_track_with_cover(fixture)
        run_control_helper(fixture, wav)
        wait_boxes(fixture, def_boxes)
        toggle_scale(fixture, old_boxes)
        fixture.x.sync()
        assert x_error_count() == 0, "unexpected X errors"
    finally:
        stop_fixture(fixture)


def test_shaded_window_survives_scale(tmp_path):
    require_display()
    fixture = start_fixture(tmp_path, shaded_config(), False)
    try:
        at1 = [
            Box(40, 40, 275, 14, True),
            Box(40, 54, 275, 116, True),
            Box(),
            Box(40, 170, 300, 232, True),
        ]
        wait_boxes(fixture, at1)
        at2 = default_boxes(2, True, False)
        at2[MAIN_BOX] = Box(**{**at2[MAIN_BOX].__dict__, "height": 28})
        unshaded2 = list(at2)
        unshaded2[MAIN_BOX] = Box(
            **{**unshaded2[MAIN_BOX].__dict__, "height": 232})
        back1 = list(at1)
        back1[MAIN_BOX] = Box(**{**back1[MAIN_BOX].__dict__, "height": 116})
        toggle_scale(fixture, at2)
        click_main_button(fixture, at2[MAIN_BOX], 258, 7)
        wait_boxes(fixture, unshaded2)
        toggle_scale(fixture, back1)
        fixture.x.sync()
        assert x_error_count() == 0, "unexpected X errors"
    finally:
        stop_fixture(fixture)


def test_unlinked_equalizer_displayed_contacts(tmp_path):
    require_display()
    fixture = start_fixture(tmp_path, unlinked_config(), False)
    try:
        old_boxes = [
            Box(40, 40, 275, 116, True),
            Box(40, 156, 275, 116, True),
            Box(),
            Box(40, 272, 300, 232, True),
        ]
        new_boxes = default_boxes(2, False, False)
        wait_boxes(fixture, old_boxes)
        toggle_scale(fixture, new_boxes)
        toggle_scale(fixture, old_boxes)
        fixture.x.sync()
        assert x_error_count() == 0, "unexpected X errors"
    finally:
        stop_fixture(fixture)


def test_matched_cover_size_roundtrips(tmp_path):
    run_roundtrip(tmp_path, Layout(
        1, 40, 40, True, True, True, True, True, False, False,
        300, 232, 0), 2)


def test_hundred_toggles_without_drift(tmp_path):
    require_display()
    layout = Layout(
        1, 40, 40, True, True, True, True, True, False, False,
        275, 232, 0)
    fixture = start_fixture(tmp_path, layout_config(layout), True)
    try:
        old_boxes = expected_layout(layout, 1)
        new_boxes = default_boxes(2, True, True)
        wait_boxes(fixture, old_boxes)
        for index in range(100):
            toggle_scale(fixture, new_boxes if index % 2 == 0 else old_boxes)
        from scale_scenario import assert_boxes
        assert_boxes(fixture, old_boxes)
        fixture.x.sync()
        assert x_error_count() == 0, "unexpected X errors"
    finally:
        stop_fixture(fixture)


def test_stale_sync_snapshot_keeps_toggle(tmp_path):
    require_display()
    layout = Layout(
        1, 40, 40, True, True, True, True, True, False, False,
        275, 232, 0)
    fixture = start_fixture(tmp_path, layout_config(layout), True)
    try:
        old_boxes = expected_layout(layout, 1)
        new_boxes = default_boxes(2, True, True)
        wait_boxes(fixture, old_boxes)
        fifo1 = install_sync_gate(fixture, "gate1")
        writer1 = open_sync_gate_writer(fifo1)
        assert writer1 >= 0
        fifo2 = install_sync_gate(fixture, "gate2")
        stale = sync_gate_payload(True)
        write_sync_gate(writer1, stale)
        import os
        os.close(writer1)
        writer2 = open_sync_gate_writer(fifo2)
        assert writer2 >= 0
        toggle_scale(fixture, new_boxes)
        os.close(writer2)
        fixture.x.sync()
        assert x_error_count() == 0, "unexpected X errors"
    finally:
        stop_fixture(fixture)
