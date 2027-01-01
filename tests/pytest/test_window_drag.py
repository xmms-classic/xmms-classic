"""Detached playlist drag scenarios (ports test-window-drag.c)."""
import pytest

from window_support import (
    check_no_x_errors, covered_drag, drag_config, fast_drag,
    open_display, slow_drag, spawn_drag_player, wait_drag_settled,
    check_continuous_drag,
)
from x11_support import Xvfb, xvfb_available


def check_playlist_track(display, playlist, scale):
    image = display.wait_for_stable_frame(playlist)
    try:
        width, height = display.image_size(image)
        assert height == 120 * scale
        for y in range(78 * scale, 82 * scale):
            for x in range(width - 19 * scale, width):
                assert display.image_pixel(image, x, y) == display.image_pixel(
                    image, x, y - 29 * scale
                )
    finally:
        display.destroy_image(image)


def test_detached_playlist_scales(tmp_path):
    if not xvfb_available():
        pytest.skip("Xvfb is not available")
    server = Xvfb("1280x1024x24")
    server.start()
    try:
        for scale in (1, 2, 3):
            root = tmp_path / ("drag-%d" % scale)
            player = spawn_drag_player(
                root, drag_config(scale, cover_only=False), server.display)
            display = open_display(server.display)
            try:
                playlist = display.wait_for_window("XMMS Playlist", 200, 0.02)
                assert playlist, "playlist window did not appear"
                start = wait_drag_settled(display, playlist)
                check_playlist_track(display, playlist, scale)
                slow = slow_drag(display, playlist, start, 40, 30)
                fast = fast_drag(display, playlist, slow, -40, -30)
                assert fast == start
                if scale == 1:
                    check_continuous_drag(display, playlist, start)
                covered_drag(display, playlist, start, 40, 30)
                check_no_x_errors()
                player.terminate()
            finally:
                if player.alive():
                    player.terminate()
                display.close()
    finally:
        server.stop()
