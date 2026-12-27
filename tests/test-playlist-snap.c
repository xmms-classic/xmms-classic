/* Xvfb XTest regression tests for playlist editor grip resize snapping.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <X11/Xlib.h>
#include <glib.h>

#include "resize-snap-fixture.h"
#include "test-spawn-common.h"

#define WAIT_MS 3000

static gchar *make_config(gboolean snap, gint playlist_w, gint playlist_h)
{
	return g_strdup_printf(
		"[xmms]\n"
		"player_visible=TRUE\nplayer_x=20\nplayer_y=20\n"
		"equalizer_visible=TRUE\n"
		"equalizer_x=20\nequalizer_y=136\n"
		"playlist_visible=TRUE\n"
		"playlist_x=20\nplaylist_y=252\n"
		"playlist_width=%d\nplaylist_height=%d\n"
		"skin_scale=1.0\nskin_autoscale=FALSE\nskin_enlarge=FALSE\n"
		"window_scale=1\nsave_window_position=TRUE\n"
		"snap_windows=%s\nsnap_distance=10\n",
		playlist_w, playlist_h, snap ? "TRUE" : "FALSE");
}

static void playlist_grip_point(Display *display, Window window,
				gint *gx, gint *gy)
{
	TestWindowBox box;

	snap_fixture_measure(display, window, &box);
	*gx = box.x + box.width - 12;
	*gy = box.y + box.height - 12;
}

static void drag_playlist_grip(SnapFixture *f, gint dx, gint dy)
{
	gint gx, gy;

	playlist_grip_point(f->display, f->playlist_win, &gx, &gy);
	snap_fixture_press(f->display, gx, gy);
	snap_fixture_drag_to(f->display, gx + dx, gy + dy);
	snap_fixture_release(f->display);
}

static void test_playlist_snaps_both_axes_to_workarea(void)
{
	gchar *config = make_config(TRUE, 300, 232);
	SnapFixture f;
	TestWindowBox width_snap = { 20, 252, 1260, 232 };
	TestWindowBox height_snap = { 20, 252, 1260, 772 };

	snap_fixture_start(&f, config, FALSE);
	snap_fixture_wait_box(f.display, f.playlist_win,
			      &(TestWindowBox) { 20, 252, 300, 232 },
			      WAIT_MS);
	drag_playlist_grip(&f, 955, 0);
	snap_fixture_wait_box(f.display, f.playlist_win, &width_snap,
			      WAIT_MS);
	drag_playlist_grip(&f, 0, 535);
	snap_fixture_wait_box(f.display, f.playlist_win, &height_snap,
			      WAIT_MS);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	snap_fixture_stop(&f);
	g_free(config);
}

static void test_playlist_snap_disabled(void)
{
	gchar *config = make_config(FALSE, 300, 232);
	SnapFixture f;
	TestWindowBox expect = { 20, 252, 1250, 232 };

	snap_fixture_start(&f, config, FALSE);
	snap_fixture_wait_box(f.display, f.playlist_win,
			      &(TestWindowBox) { 20, 252, 300, 232 },
			      WAIT_MS);
	drag_playlist_grip(&f, 955, 0);
	snap_fixture_wait_box(f.display, f.playlist_win, &expect, WAIT_MS);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	snap_fixture_stop(&f);
	g_free(config);
}

static void test_playlist_drag_beyond_snap_and_minimum(void)
{
	gchar *config = make_config(TRUE, 300, 232);
	SnapFixture f;
	TestWindowBox snapped = { 20, 252, 1260, 232 };
	TestWindowBox stepped = { 20, 252, 1225, 232 };
	TestWindowBox minimum = { 20, 252, 275, 116 };
	gint gx, gy;

	snap_fixture_start(&f, config, FALSE);
	snap_fixture_wait_box(f.display, f.playlist_win,
			      &(TestWindowBox) { 20, 252, 300, 232 },
			      WAIT_MS);
	playlist_grip_point(f.display, f.playlist_win, &gx, &gy);
	snap_fixture_press(f.display, gx, gy);
	snap_fixture_drag_to(f.display, gx + 955, gy);
	snap_fixture_wait_box(f.display, f.playlist_win, &snapped, WAIT_MS);
	snap_fixture_drag_to(f.display, gx + 940, gy);
	snap_fixture_wait_box(f.display, f.playlist_win, &stepped, WAIT_MS);
	snap_fixture_drag_to(f.display, gx - 200, gy - 200);
	snap_fixture_wait_box(f.display, f.playlist_win, &minimum, WAIT_MS);
	snap_fixture_release(f.display);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	snap_fixture_stop(&f);
	g_free(config);
}

static void test_playlist_move_preserves_size(void)
{
	gchar *config = make_config(TRUE, 300, 232);
	SnapFixture f;
	TestWindowBox box, moved = { 60, 282, 300, 232 };

	snap_fixture_start(&f, config, FALSE);
	snap_fixture_wait_box(f.display, f.playlist_win,
			      &(TestWindowBox) { 20, 252, 300, 232 },
			      WAIT_MS);
	snap_fixture_measure(f.display, f.playlist_win, &box);
	snap_fixture_press(f.display, box.x + 60, box.y + 6);
	snap_fixture_drag_to(f.display, box.x + 100, box.y + 36);
	snap_fixture_release(f.display);
	snap_fixture_wait_box(f.display, f.playlist_win, &moved, WAIT_MS);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	snap_fixture_stop(&f);
	g_free(config);
}

static gchar *make_neighbor_config(void)
{
	return g_strdup_printf(
		"[xmms]\n"
		"player_visible=TRUE\nplayer_x=20\nplayer_y=20\n"
		"equalizer_visible=TRUE\n"
		"equalizer_x=320\nequalizer_y=252\n"
		"playlist_visible=TRUE\n"
		"playlist_x=20\nplaylist_y=252\n"
		"playlist_width=300\nplaylist_height=232\n"
		"skin_scale=1.0\nskin_autoscale=FALSE\nskin_enlarge=FALSE\n"
		"window_scale=1\nsave_window_position=TRUE\n"
		"snap_windows=TRUE\nsnap_distance=10\n");
}

static void test_playlist_width_moves_right_neighbor(void)
{
	gchar *config = make_neighbor_config();
	SnapFixture f;
	TestWindowBox main_box = { 20, 20, 275, 116 };
	TestWindowBox exact = { 20, 252, 300, 232 };
	TestWindowBox resized = { 20, 252, 325, 232 };
	TestWindowBox eq_before = { 320, 252, 275, 116 };
	TestWindowBox eq_after = { 345, 252, 275, 116 };

	snap_fixture_start(&f, config, FALSE);
	snap_fixture_wait_box(f.display, f.playlist_win, &exact, WAIT_MS);
	snap_fixture_wait_box(f.display, f.eq_win, &eq_before, WAIT_MS);
	drag_playlist_grip(&f, 25, 0);
	snap_fixture_wait_box(f.display, f.playlist_win, &resized, WAIT_MS);
	snap_fixture_wait_box(f.display, f.eq_win, &eq_after, WAIT_MS);
	snap_fixture_wait_box(f.display, f.main_win, &main_box, WAIT_MS);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	snap_fixture_stop(&f);
	g_free(config);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/playlist-snap/workarea-axes-independent",
			test_playlist_snaps_both_axes_to_workarea);
	g_test_add_func("/playlist-snap/disabled",
			test_playlist_snap_disabled);
	g_test_add_func("/playlist-snap/beyond-distance-and-min",
			test_playlist_drag_beyond_snap_and_minimum);
	g_test_add_func("/playlist-snap/move-preserves-size",
			test_playlist_move_preserves_size);
	g_test_add_func("/playlist-snap/width-moves-right-neighbor",
			test_playlist_width_moves_right_neighbor);
	return g_test_run();
}
