"""Shared CoverViewerXP resize snapping scenario bodies."""
from scale_scenario import (
    Box, CVR_BOX, EQ_BOX, MAIN_BOX, PL_BOX, WAIT_BOX_TIMEOUT_MS,
    require_display, snap_drag_cover_grip, snap_drag_to, snap_measure,
    snap_press, snap_release, snap_start, snap_stop, snap_wait_box,
)
from x11_support import x_error_count

WAIT_MS = WAIT_BOX_TIMEOUT_MS


def assert_no_x_errors(fixture):
    fixture.x.sync()
    assert x_error_count() == 0, "unexpected X errors"


def make_config(scale, stack_x, stack_y, eq_top, cv_x, cv_y,
                cv_w, cv_h, snap, playlist_visible, playlist_x,
                playlist_y, playlist_w, playlist_h):
    main_h = 116 * scale
    player_y = stack_y + main_h if eq_top else stack_y
    eq_y = stack_y if eq_top else stack_y + main_h
    return (
        "[xmms]\n"
        "enabled_gplugins=libcoverviewerxp.so\n"
        "player_visible=TRUE\n"
        "player_x=%d\nplayer_y=%d\n"
        "equalizer_visible=TRUE\n"
        "equalizer_x=%d\nequalizer_y=%d\n"
        "playlist_visible=%s\n"
        "playlist_x=%d\nplaylist_y=%d\n"
        "playlist_width=%d\nplaylist_height=%d\n"
        "skin_scale=%d.0\n"
        "skin_autoscale=FALSE\n"
        "skin_enlarge=FALSE\n"
        "window_scale=%d\n"
        "save_window_position=TRUE\n"
        "snap_windows=%s\n"
        "snap_distance=10\n"
        "[coverviewerxp]\n"
        "window_x=%d\nwindow_y=%d\n"
        "window_width=%d\nwindow_height=%d\n"
        "skinned=TRUE\nfullscreen=FALSE\n"
    ) % (
        stack_x, player_y, stack_x, eq_y,
        "TRUE" if playlist_visible else "FALSE",
        playlist_x, playlist_y, playlist_w, playlist_h,
        scale, scale, "TRUE" if snap else "FALSE",
        cv_x, cv_y, cv_w, cv_h,
    )


def wait_cover_initial(fixture, x0, y0, scale, skin_w, skin_h):
    expect = Box(x0, y0, skin_w * scale, skin_h * scale, True)
    snap_wait_box(fixture, fixture.wins[CVR_BOX], expect, WAIT_MS)


def run_stack_height_all_scales(tmp_path, limit):
    require_display()
    for scale in range(1, limit + 1):
        sx, sy = 20, 20
        cvx = sx + 275 * scale
        config = make_config(
            scale, sx, sy, False, cvx, sy, 250, 230, True, False,
            20, 20 + 232 * scale, 300, 232)
        fixture = snap_start(tmp_path / ("scale-%d" % scale), config, True)
        try:
            expect = Box(cvx, sy, 275 * scale, 232 * scale, True)
            wait_cover_initial(fixture, cvx, sy, scale, 250, 230)
            snap_drag_cover_grip(fixture, scale, 25, 1)
            snap_wait_box(fixture, fixture.wins[CVR_BOX], expect, WAIT_MS)
            assert fixture.x.attrs(fixture.wins[CVR_BOX]) is not None
            assert_no_x_errors(fixture)
        finally:
            snap_stop(fixture)


def run_both_orders_and_sides(tmp_path, limit):
    require_display()
    cases = [
        (False, False), (False, True), (True, False), (True, True),
    ]
    for scale in range(1, limit + 1):
        for index, (eq_top, cv_left) in enumerate(cases):
            sx = 20 + 275 * scale if cv_left else 20
            cvx = 20 if cv_left else 20 + 275 * scale
            sy = 20
            dx_skin = 24 if cv_left else 25
            config = make_config(
                scale, sx, sy, eq_top, cvx, sy, 250, 230, True, False,
                20, 20 + 232 * scale, 300, 232)
            fixture = snap_start(
                tmp_path / ("scale-%d-case-%d" % (scale, index)), config, True)
            try:
                expect = Box(cvx, sy, 275 * scale, 232 * scale, True)
                wait_cover_initial(fixture, cvx, sy, scale, 250, 230)
                snap_drag_cover_grip(fixture, scale, dx_skin, 1)
                snap_wait_box(fixture, fixture.wins[CVR_BOX], expect, WAIT_MS)
                assert_no_x_errors(fixture)
            finally:
                snap_stop(fixture)


def run_independent_axes(tmp_path, limit):
    require_display()
    for scale in range(1, limit + 1):
        sx, sy = 20, 20
        cvx = sx + 275 * scale
        config = make_config(
            scale, sx, sy, False, cvx, sy, 275, 232, True, False,
            20, 252 * scale, 300, 232)
        fixture = snap_start(tmp_path / ("scale-%d" % scale), config, True)
        try:
            width_only = Box(cvx, sy, 300 * scale, 232 * scale, True)
            height_only = Box(cvx, sy, 300 * scale, 259 * scale, True)
            wait_cover_initial(fixture, cvx, sy, scale, 275, 232)
            snap_drag_cover_grip(fixture, scale, 25, 0)
            snap_wait_box(fixture, fixture.wins[CVR_BOX], width_only, WAIT_MS)
            snap_drag_cover_grip(fixture, scale, 0, 30)
            snap_wait_box(fixture, fixture.wins[CVR_BOX], height_only, WAIT_MS)
            assert_no_x_errors(fixture)
        finally:
            snap_stop(fixture)


def run_disabled(tmp_path):
    require_display()
    config = make_config(
        1, 20, 20, False, 295, 20, 250, 230, False, False,
        20, 252, 300, 232)
    fixture = snap_start(tmp_path, config, True)
    try:
        expect = Box(295, 20, 275, 230, True)
        wait_cover_initial(fixture, 295, 20, 1, 250, 230)
        snap_drag_cover_grip(fixture, 1, 25, 2)
        snap_wait_box(fixture, fixture.wins[CVR_BOX], expect, WAIT_MS)
        assert_no_x_errors(fixture)
    finally:
        snap_stop(fixture)


def run_beyond_distance_and_minimum(tmp_path):
    require_display()
    config = make_config(
        1, 20, 20, False, 295, 20, 250, 230, True, False,
        20, 252, 300, 232)
    fixture = snap_start(tmp_path, config, True)
    try:
        near = Box(295, 20, 250, 232, True)
        beyond = Box(295, 20, 275, 230, True)
        minimum = Box(295, 20, 250, 230, True)
        wait_cover_initial(fixture, 295, 20, 1, 250, 230)
        box = snap_measure(fixture, fixture.wins[CVR_BOX])
        gx = box.x + box.width - 7
        gy = box.y + box.height - 7
        snap_press(fixture.x, gx, gy)
        snap_drag_to(fixture.x, gx, gy + 1)
        snap_wait_box(fixture, fixture.wins[CVR_BOX], near, WAIT_MS)
        snap_drag_to(fixture.x, gx + 25, gy + 15)
        snap_wait_box(fixture, fixture.wins[CVR_BOX], beyond, WAIT_MS)
        snap_drag_to(fixture.x, gx - 200, gy - 200)
        snap_wait_box(fixture, fixture.wins[CVR_BOX], minimum, WAIT_MS)
        snap_release(fixture.x)
        assert_no_x_errors(fixture)
    finally:
        snap_stop(fixture)


def run_workarea_boundaries(tmp_path):
    require_display()
    config = make_config(
        1, 20, 20, False, 1600, 1300, 250, 230, True, False,
        20, 252, 300, 232)
    fixture = snap_start(tmp_path, config, True)
    try:
        expect = Box(1600, 1300, 320, 300, True)
        wait_cover_initial(fixture, 1600, 1300, 1, 250, 230)
        snap_drag_cover_grip(fixture, 1, 66, 66)
        snap_wait_box(fixture, fixture.wins[CVR_BOX], expect, WAIT_MS)
        assert_no_x_errors(fixture)
    finally:
        snap_stop(fixture)


def run_move_preserves_size(tmp_path):
    require_display()
    config = make_config(
        1, 20, 20, False, 800, 600, 275, 232, True, False,
        20, 252, 300, 232)
    fixture = snap_start(tmp_path, config, True)
    try:
        moved = Box(850, 640, 275, 232, True)
        wait_cover_initial(fixture, 800, 600, 1, 275, 232)
        box = snap_measure(fixture, fixture.wins[CVR_BOX])
        snap_press(fixture.x, box.x + 100, box.y + 5)
        snap_drag_to(fixture.x, box.x + 150, box.y + 45)
        snap_release(fixture.x)
        snap_wait_box(fixture, fixture.wins[CVR_BOX], moved, WAIT_MS)
        assert_no_x_errors(fixture)
    finally:
        snap_stop(fixture)


def run_drag_across_playlist(tmp_path, limit):
    require_display()
    offsets = [
        (45, -60), (45, -6), (37, -6), (35, 3),
        (30, 12), (20, 5), (0, 0), (45, -60), (3, 4),
    ]
    for scale in range(1, limit + 1):
        cx = 100 + 275 * scale
        cy = 120
        py = cy + 232 * scale
        config = make_config(
            scale, 100, cy, False, cx, cy, 275, 232, True, True,
            100, py, 550, 232)
        fixture = snap_start(tmp_path / ("scale-%d" % scale), config, True)
        try:
            playlist = Box(100, py, 550 * scale, 232 * scale, True)
            wait_cover_initial(fixture, cx, cy, scale, 275, 232)
            snap_press(fixture.x, cx + 100 * scale, cy + 6 * scale)
            for dx, dy in offsets:
                snap_drag_to(
                    fixture.x, cx + 100 * scale + dx, cy + 6 * scale + dy)
                wait_cover_initial(
                    fixture,
                    cx + (0 if abs(dx) < 10 else dx),
                    cy + (0 if abs(dy) < 10 else dy),
                    scale, 275, 232)
                snap_wait_box(
                    fixture, fixture.wins[PL_BOX], playlist, WAIT_MS)
            snap_release(fixture.x)
            wait_cover_initial(fixture, cx, cy, scale, 275, 232)
            snap_wait_box(fixture, fixture.wins[PL_BOX], playlist, WAIT_MS)
            assert_no_x_errors(fixture)
        finally:
            snap_stop(fixture)


def run_resize_past_detached_playlist(tmp_path):
    require_display()
    config = make_config(
        1, 20, 120, False, 295, 80, 275, 232, True, True,
        20, 352, 550, 232)
    fixture = snap_start(tmp_path, config, True)
    try:
        playlist = Box(20, 352, 550, 232, True)
        wait_cover_initial(fixture, 295, 80, 1, 275, 232)
        snap_press(fixture.x, 563, 305)
        snap_drag_to(fixture.x, 563, 345)
        wait_cover_initial(fixture, 295, 80, 1, 275, 272)
        snap_drag_to(fixture.x, 563, 370)
        wait_cover_initial(fixture, 295, 80, 1, 275, 288)
        snap_wait_box(fixture, fixture.wins[PL_BOX], playlist, WAIT_MS)
        snap_release(fixture.x)
        snap_wait_box(fixture, fixture.wins[PL_BOX], playlist, WAIT_MS)
        assert_no_x_errors(fixture)
    finally:
        snap_stop(fixture)


def run_resize_moves_spanning_playlist(tmp_path, limit):
    require_display()
    cases = [
        (False, False), (False, True), (True, False), (True, True),
    ]
    for scale in range(1, limit + 1):
        for index, (eq_top, cv_left) in enumerate(cases):
            sx = 20 + 275 * scale if cv_left else 20
            cvx = 20 if cv_left else 20 + 275 * scale
            sy = 20
            pl_y = sy + 232 * scale
            config = make_config(
                scale, sx, sy, eq_top, cvx, sy, 275, 232, True, True,
                20, pl_y, 550, 232)
            fixture = snap_start(
                tmp_path / ("scale-%d-case-%d" % (scale, index)), config, True)
            try:
                wait_cover_initial(fixture, cvx, sy, scale, 275, 232)
                grew = Box(cvx, sy, 275 * scale, 259 * scale, True)
                shrunk = Box(cvx, sy, 275 * scale, 230 * scale, True)
                matched = Box(cvx, sy, 275 * scale, 232 * scale, True)
                pl_under_stack = Box(
                    20, pl_y, 550 * scale, 232 * scale, True)
                pl_under_cover = Box(
                    20, sy + 259 * scale, 550 * scale, 232 * scale, True)
                snap_wait_box(
                    fixture, fixture.wins[PL_BOX], pl_under_stack, WAIT_MS)
                main_box = snap_measure(fixture, fixture.wins[MAIN_BOX])
                eq_box = snap_measure(fixture, fixture.wins[EQ_BOX])
                snap_drag_cover_grip(fixture, scale, 0, 27)
                snap_wait_box(fixture, fixture.wins[CVR_BOX], grew, WAIT_MS)
                snap_wait_box(
                    fixture, fixture.wins[PL_BOX], pl_under_cover, WAIT_MS)
                snap_wait_box(
                    fixture, fixture.wins[MAIN_BOX], main_box, WAIT_MS)
                snap_wait_box(fixture, fixture.wins[EQ_BOX], eq_box, WAIT_MS)
                snap_drag_cover_grip(fixture, scale, 0, -50)
                snap_wait_box(fixture, fixture.wins[CVR_BOX], shrunk, WAIT_MS)
                snap_wait_box(
                    fixture, fixture.wins[PL_BOX], pl_under_stack, WAIT_MS)
                snap_drag_cover_grip(fixture, scale, 0, 2)
                snap_wait_box(
                    fixture, fixture.wins[CVR_BOX], matched, WAIT_MS)
                snap_wait_box(
                    fixture, fixture.wins[PL_BOX], pl_under_stack, WAIT_MS)
                assert_no_x_errors(fixture)
            finally:
                snap_stop(fixture)


def run_width_moves_right_neighbor(tmp_path, limit):
    require_display()
    for scale in range(1, limit + 1):
        cvx = 20 + 275 * scale
        plx = cvx + 250 * scale
        config = make_config(
            scale, 20, 20, False, cvx, 20, 250, 232, True, True,
            plx, 20, 300, 232)
        fixture = snap_start(tmp_path / ("scale-%d" % scale), config, True)
        try:
            wide = Box(cvx, 20, 275 * scale, 232 * scale, True)
            narrow = Box(cvx, 20, 250 * scale, 232 * scale, True)
            neighbor = Box(plx, 20, 300 * scale, 232 * scale, True)
            neighbor_pushed = Box(
                cvx + 275 * scale, 20, 300 * scale, 232 * scale, True)
            snap_wait_box(
                fixture, fixture.wins[PL_BOX], neighbor, WAIT_MS)
            snap_drag_cover_grip(fixture, scale, 25, 0)
            snap_wait_box(fixture, fixture.wins[CVR_BOX], wide, WAIT_MS)
            snap_wait_box(
                fixture, fixture.wins[PL_BOX], neighbor_pushed, WAIT_MS)
            snap_drag_cover_grip(fixture, scale, -25, 0)
            snap_wait_box(fixture, fixture.wins[CVR_BOX], narrow, WAIT_MS)
            snap_wait_box(
                fixture, fixture.wins[PL_BOX], neighbor_pushed, WAIT_MS)
            assert_no_x_errors(fixture)
        finally:
            snap_stop(fixture)


def run_playlist_spans_both_columns(tmp_path, limit):
    require_display()
    for scale in range(1, limit + 1):
        sx, sy = 20, 20
        cvx = sx + 275 * scale
        pl_y = sy + 232 * scale
        config = make_config(
            scale, sx, sy, False, cvx, sy, 275, 232, True, True,
            sx, pl_y, 300, 232)
        fixture = snap_start(tmp_path / ("scale-%d" % scale), config, True)
        try:
            expect = Box(sx, pl_y, 550 * scale, 232 * scale, True)
            initial = Box(sx, pl_y, 300 * scale, 232 * scale, True)
            snap_wait_box(fixture, fixture.wins[PL_BOX], initial, WAIT_MS)
            box = snap_measure(fixture, fixture.wins[PL_BOX])
            gx = box.x + box.width - 12 * scale
            gy = box.y + box.height - 12 * scale
            snap_press(fixture.x, gx, gy)
            snap_drag_to(fixture.x, gx + 248 * scale, gy)
            snap_release(fixture.x)
            snap_wait_box(fixture, fixture.wins[PL_BOX], expect, WAIT_MS)
            assert_no_x_errors(fixture)
        finally:
            snap_stop(fixture)
