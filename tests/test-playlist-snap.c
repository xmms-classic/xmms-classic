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

static gchar *make_config_scale(gint scale, gboolean snap,
				gint playlist_w, gint playlist_h)
{
	return g_strdup_printf(
		"[xmms]\n"
		"player_visible=TRUE\nplayer_x=20\nplayer_y=20\n"
		"equalizer_visible=TRUE\n"
		"equalizer_x=20\nequalizer_y=%d\n"
		"playlist_visible=TRUE\n"
		"playlist_x=20\nplaylist_y=%d\n"
		"playlist_width=%d\nplaylist_height=%d\n"
		"skin_scale=%d.0\nskin_autoscale=FALSE\nskin_enlarge=FALSE\n"
		"window_scale=%d\nsave_window_position=TRUE\n"
		"snap_windows=%s\nsnap_distance=10\n",
		20 + 116 * scale, 20 + 232 * scale,
		playlist_w, playlist_h, scale, scale,
		snap ? "TRUE" : "FALSE");
}

static gchar *make_config(gboolean snap, gint playlist_w, gint playlist_h)
{
	return make_config_scale(1, snap, playlist_w, playlist_h);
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
	gint scale;

	for (scale = 1; scale <= 3; scale++)
	{
		gchar *config = make_config_scale(scale, TRUE, 300, 232);
		SnapFixture f;
		gint screen_w, screen_h, pl_y, pl_w, pl_h;
		TestWindowBox initial, width_snap, height_snap;

		snap_fixture_start(&f, config, FALSE);
		screen_w = DisplayWidth(f.display, DefaultScreen(f.display));
		screen_h = DisplayHeight(f.display, DefaultScreen(f.display));
		pl_y = 20 + 232 * scale;
		pl_w = 300 * scale;
		pl_h = 232 * scale;
		initial = (TestWindowBox) { 20, pl_y, pl_w, pl_h };
		{
			gint max_w = ((screen_w - 20 + scale / 2) /
				      scale) * scale;
			gint max_h = ((screen_h - pl_y + scale / 2) /
				      scale) * scale;

			width_snap = (TestWindowBox) { 20, pl_y, max_w,
						       pl_h };
			height_snap = (TestWindowBox) { 20, pl_y, max_w,
							max_h };
		}
		snap_fixture_wait_box(f.display, f.playlist_win, &initial,
				      WAIT_MS);
		drag_playlist_grip(&f, screen_w - 20 - pl_w + 2, 0);
		snap_fixture_wait_box(f.display, f.playlist_win,
				      &width_snap, WAIT_MS);
		drag_playlist_grip(&f, 0, screen_h - pl_y - pl_h + 2);
		snap_fixture_wait_box(f.display, f.playlist_win,
				      &height_snap, WAIT_MS);
		g_assert_cmpint(test_unexpected_x_error, ==, 0);
		snap_fixture_stop(&f);
		g_free(config);
	}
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
	gint screen_w, snap_w, almost, raw_beyond, stepped_w;
	TestWindowBox snapped, stepped = { 20, 252, 0, 232 };
	TestWindowBox minimum = { 20, 252, 275, 116 };
	gint gx, gy;

	snap_fixture_start(&f, config, FALSE);
	screen_w = DisplayWidth(f.display, DefaultScreen(f.display));
	snap_w = screen_w - 20;
	almost = snap_w - 300 - 5;
	raw_beyond = snap_w - 15;
	stepped_w = 275 + ((raw_beyond - 275) / 25) * 25;
	snapped = (TestWindowBox) { 20, 252, snap_w, 232 };
	stepped.width = stepped_w;
	snap_fixture_wait_box(f.display, f.playlist_win,
			      &(TestWindowBox) { 20, 252, 300, 232 },
			      WAIT_MS);
	playlist_grip_point(f.display, f.playlist_win, &gx, &gy);
	snap_fixture_press(f.display, gx, gy);
	snap_fixture_drag_to(f.display, gx + almost, gy);
	snap_fixture_wait_box(f.display, f.playlist_win, &snapped, WAIT_MS);
	snap_fixture_drag_to(f.display, gx + almost - 15, gy);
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

static gchar *make_neighbor_config_scale(gint scale)
{
	return g_strdup_printf(
		"[xmms]\n"
		"player_visible=TRUE\nplayer_x=20\nplayer_y=20\n"
		"equalizer_visible=TRUE\n"
		"equalizer_x=%d\nequalizer_y=%d\n"
		"playlist_visible=TRUE\n"
		"playlist_x=20\nplaylist_y=%d\n"
		"playlist_width=300\nplaylist_height=232\n"
		"skin_scale=%d.0\nskin_autoscale=FALSE\nskin_enlarge=FALSE\n"
		"window_scale=%d\nsave_window_position=TRUE\n"
		"snap_windows=TRUE\nsnap_distance=10\n",
		20 + 300 * scale, 20 + 232 * scale,
		20 + 232 * scale, scale, scale);
}

static void test_playlist_width_moves_right_neighbor(void)
{
	gint scale;

	for (scale = 1; scale <= 3; scale++)
	{
		gchar *config = make_neighbor_config_scale(scale);
		SnapFixture f;
		gint pl_y = 20 + 232 * scale;
		TestWindowBox main_box = { 20, 20, 275 * scale,
					   116 * scale };
		TestWindowBox exact = { 20, pl_y, 300 * scale,
					232 * scale };
		TestWindowBox resized = { 20, pl_y, 325 * scale,
					  232 * scale };
		TestWindowBox eq_before = { 20 + 300 * scale, pl_y,
					    275 * scale, 116 * scale };
		TestWindowBox eq_after = { 20 + 325 * scale, pl_y,
					   275 * scale, 116 * scale };

		snap_fixture_start(&f, config, FALSE);
		snap_fixture_wait_box(f.display, f.playlist_win, &exact,
				      WAIT_MS);
		snap_fixture_wait_box(f.display, f.eq_win, &eq_before,
				      WAIT_MS);
		drag_playlist_grip(&f, 25 * scale, 0);
		snap_fixture_wait_box(f.display, f.playlist_win, &resized,
				      WAIT_MS);
		snap_fixture_wait_box(f.display, f.eq_win, &eq_after,
				      WAIT_MS);
		snap_fixture_wait_box(f.display, f.main_win, &main_box,
				      WAIT_MS);
		g_assert_cmpint(test_unexpected_x_error, ==, 0);
		snap_fixture_stop(&f);
		g_free(config);
	}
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
