"""Manual cover size match before a scale toggle (xmms-classic-tzkp.3.7).

Covers the former native manual-match scenario: dragging the cover grip to match the
232px skin height makes the round trip through the next scale return to the
matched cover geometry.

TAP paths: /scale/manual/match/main/top/cover/left,
/scale/manual/match/main/top/cover/right,
/scale/manual/match/eq/top/cover/left,
/scale/manual/match/eq/top/cover/right.
"""
import time

from scale_scenario import (
    CVR_BOX, Layout, expected_enlarged_default, expected_layout,
    layout_config, require_display, start_fixture, stop_fixture,
    toggle_scale, wait_boxes,
)
from x11_support import x_error_count


def drag_grip(fixture, cover, scale):
    gx = cover.x + cover.width - 7 * scale
    gy = cover.y + cover.height - 7 * scale
    x = fixture.x
    x.fake_pointer(gx, gy)
    x.fake_button(1, True)
    time.sleep(0.08)
    x.fake_pointer(gx, gy + 2 * scale)
    time.sleep(0.15)
    x.fake_button(1, False)


def run_combo(tmp_path, main_top, cover_right):
    require_display()
    for scale in (1, 2):
        target = scale + 1
        layout = Layout(
            scale, 80, 20, main_top, cover_right,
            True, True, True, False, False,
            275, 230, 0, 550,
        )
        matched = Layout(**{**layout.__dict__, "cover_h": 232})
        before = expected_layout(layout, scale)
        matched_boxes = expected_layout(matched, scale)
        target_boxes = expected_enlarged_default(target, True, False)
        runtime = tmp_path / ("scale-manual-%d" % scale)
        fixture = start_fixture(runtime, layout_config(layout), True)
        try:
            wait_boxes(fixture, before)
            drag_grip(fixture, before[CVR_BOX], scale)
            wait_boxes(fixture, matched_boxes)
            toggle_scale(fixture, target_boxes)
            toggle_scale(fixture, matched_boxes)
            fixture.x.sync()
            assert x_error_count() == 0, "unexpected X errors"
        finally:
            stop_fixture(fixture)


def test_main_top_cover_left(tmp_path):
    run_combo(tmp_path, True, False)


def test_main_top_cover_right(tmp_path):
    run_combo(tmp_path, True, True)


def test_eq_top_cover_left(tmp_path):
    run_combo(tmp_path, False, False)


def test_eq_top_cover_right(tmp_path):
    run_combo(tmp_path, False, True)
