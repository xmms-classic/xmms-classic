"""Representative CoverViewerXP resize snapping cases (xmms-classic-tzkp.3.7).

Covers the representative registration of the retired native snap scenario:
eight cases at scale 1 over 1920x1600.

TAP paths: /coverviewerxp/snap/representative/stack/height/all/scales,
/coverviewerxp/snap/representative/both/orders/and/sides,
/coverviewerxp/snap/representative/independent/axes,
/coverviewerxp/snap/representative/move/preserves/size,
/coverviewerxp/snap/representative/resize/past/detached/playlist,
/coverviewerxp/snap/representative/playlist/spans/both/columns,
/coverviewerxp/snap/representative/resize/moves/spanning/playlist,
/coverviewerxp/snap/representative/width/moves/right/neighbor.
"""
import coverviewerxp_snap as snap

LIMIT = 1


def test_stack_height_all_scales(tmp_path):
    snap.run_stack_height_all_scales(tmp_path, LIMIT)


def test_both_orders_and_sides(tmp_path):
    snap.run_both_orders_and_sides(tmp_path, LIMIT)


def test_independent_axes(tmp_path):
    snap.run_independent_axes(tmp_path, LIMIT)


def test_move_preserves_size(tmp_path):
    snap.run_move_preserves_size(tmp_path)


def test_resize_past_detached_playlist(tmp_path):
    snap.run_resize_past_detached_playlist(tmp_path)


def test_playlist_spans_both_columns(tmp_path):
    snap.run_playlist_spans_both_columns(tmp_path, LIMIT)


def test_resize_moves_spanning_playlist(tmp_path):
    snap.run_resize_moves_spanning_playlist(tmp_path, LIMIT)


def test_width_moves_right_neighbor(tmp_path):
    snap.run_width_moves_right_neighbor(tmp_path, LIMIT)
