"""CoverViewerXP and playlist resize snapping (xmms-classic-tzkp.3.7).

Covers the former native snap scenario in the full 1-3 scale matrix over
1920x1600: grip resize snaps the cover to the stack height, both orders,
independent axes, snap distance, workarea bounds, playlist movement and
spanning playlist geometry.

TAP paths: /coverviewerxp/snap/stack/height/all/scales,
/coverviewerxp/snap/both/orders/and/sides,
/coverviewerxp/snap/independent/axes,
/coverviewerxp/snap/disabled,
/coverviewerxp/snap/beyond/distance/and/min,
/coverviewerxp/snap/workarea/boundaries,
/coverviewerxp/snap/move/preserves/size,
/coverviewerxp/snap/drag/across/playlist,
/coverviewerxp/snap/resize/past/detached/playlist,
/coverviewerxp/snap/playlist/spans/both/columns,
/coverviewerxp/snap/resize/moves/spanning/playlist,
/coverviewerxp/snap/width/moves/right/neighbor.
"""
import coverviewerxp_snap as snap

LIMIT = 3


def test_stack_height_all_scales(tmp_path):
    snap.run_stack_height_all_scales(tmp_path, LIMIT)


def test_both_orders_and_sides(tmp_path):
    snap.run_both_orders_and_sides(tmp_path, LIMIT)


def test_independent_axes(tmp_path):
    snap.run_independent_axes(tmp_path, LIMIT)


def test_disabled(tmp_path):
    snap.run_disabled(tmp_path)


def test_beyond_distance_and_min(tmp_path):
    snap.run_beyond_distance_and_minimum(tmp_path)


def test_workarea_boundaries(tmp_path):
    snap.run_workarea_boundaries(tmp_path)


def test_move_preserves_size(tmp_path):
    snap.run_move_preserves_size(tmp_path)


def test_drag_across_playlist(tmp_path):
    snap.run_drag_across_playlist(tmp_path, LIMIT)


def test_resize_past_detached_playlist(tmp_path):
    snap.run_resize_past_detached_playlist(tmp_path)


def test_playlist_spans_both_columns(tmp_path):
    snap.run_playlist_spans_both_columns(tmp_path, LIMIT)


def test_resize_moves_spanning_playlist(tmp_path):
    snap.run_resize_moves_spanning_playlist(tmp_path, LIMIT)


def test_width_moves_right_neighbor(tmp_path):
    snap.run_width_moves_right_neighbor(tmp_path, LIMIT)
