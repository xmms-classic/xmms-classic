"""Representative CoverViewerXP grip resize cases (xmms-classic-tzkp.3.7).

Ports the representative registration of tests/test-coverviewerxp-resize.c:
both cases with 16 stepped motions over 1920x1200.

TAP paths: /coverviewerxp/resize/representative/live/stepped/drag/no/throttle/warnings,
/coverviewerxp/resize/representative/outside/release/stops/resize.
"""
import coverviewerxp_resize as resize


def test_live_stepped_drag_no_throttle_warnings(tmp_path):
    resize.run_live_stepped(tmp_path, True)


def test_outside_release_stops_resize(tmp_path):
    resize.run_outside_release(tmp_path)
