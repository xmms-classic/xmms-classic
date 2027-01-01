"""CoverViewerXP grip resize regression scenarios (xmms-classic-tzkp.3.7).

Covers the former native resize scenario over 1920x1200: stepped grip drags
apply live without throttling warnings and leave the saved size and trace
contract intact, and releasing outside stops resize until the next grip
press.

TAP paths: /coverviewerxp/resize/live/stepped/drag/no/throttle/warnings,
/coverviewerxp/resize/outside/release/stops/resize.
"""
import coverviewerxp_resize as resize


def test_live_stepped_drag_no_throttle_warnings(tmp_path):
    resize.run_live_stepped(tmp_path, False)


def test_outside_release_stops_resize(tmp_path):
    resize.run_outside_release(tmp_path)
