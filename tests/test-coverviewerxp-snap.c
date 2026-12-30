/* Xvfb XTest regression tests for CoverViewerXP and playlist resize snapping.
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
#include "ui-case-set.h"

#define WAIT_MS 3000

static gchar *make_config(gint scale, gint stack_x, gint stack_y,
			  gboolean eq_top, gint cv_x, gint cv_y,
			  gint cv_w, gint cv_h, gboolean snap,
			  gboolean playlist_visible, gint playlist_x,
			  gint playlist_y, gint playlist_w,
			  gint playlist_h)
{
	gint main_h = 116 * scale;
	gint player_y = eq_top ? stack_y + main_h : stack_y;
	gint eq_y = eq_top ? stack_y : stack_y + main_h;

	return g_strdup_printf(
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
		"skinned=TRUE\nfullscreen=FALSE\n",
		stack_x, player_y, stack_x, eq_y,
		playlist_visible ? "TRUE" : "FALSE",
		playlist_x, playlist_y, playlist_w, playlist_h,
		scale, scale, snap ? "TRUE" : "FALSE",
		cv_x, cv_y, cv_w, cv_h);
}

static void wait_cover_initial(SnapFixture *f, gint x, gint y, gint scale,
			       gint skin_w, gint skin_h)
{
	TestWindowBox expect = { x, y, skin_w * scale, skin_h * scale };

	snap_fixture_wait_box(f->display, f->cvr_win, &expect, WAIT_MS);
}

static void drag_cover_grip(SnapFixture *f, gint scale, gint dx_skin,
			    gint dy_skin)
{
	TestWindowBox box;
	gint gx, gy;

	snap_fixture_measure(f->display, f->cvr_win, &box);
	gx = box.x + box.width - 7 * scale;
	gy = box.y + box.height - 7 * scale;
	snap_fixture_press(f->display, gx, gy);
	snap_fixture_drag_to(f->display, gx + dx_skin * scale,
			     gy + dy_skin * scale);
	snap_fixture_release(f->display);
}

static void test_cover_reaches_stack_height_all_scales(void)
{
	gint scale;

	for (scale = 1; scale <= ui_case_scale_limit(); scale++)
	{
		gint sx = 20, sy = 20, cvx = sx + 275 * scale;
		gchar *config = make_config(scale, sx, sy, FALSE, cvx, sy,
					    250, 230, TRUE, FALSE, 20,
					    20 + 232 * scale, 300, 232);
		SnapFixture f;
		TestWindowBox expect = { cvx, sy, 275 * scale, 232 * scale };

		snap_fixture_start(&f, config, TRUE);
		wait_cover_initial(&f, cvx, sy, scale, 250, 230);
		drag_cover_grip(&f, scale, 25, 1);
		snap_fixture_wait_box(f.display, f.cvr_win, &expect, WAIT_MS);
		g_assert_cmpint(test_unexpected_x_error, ==, 0);
		snap_fixture_stop(&f);
		g_free(config);
	}
}

static void test_cover_snaps_both_orders_and_sides(void)
{
	const struct { gboolean eq_top, cv_left; } cases[] = {
		{ FALSE, FALSE }, { FALSE, TRUE },
		{ TRUE, FALSE }, { TRUE, TRUE }
	};
	guint i;
	gint scale;

	for (scale = 1; scale <= ui_case_scale_limit(); scale++)
	{
		for (i = 0; i < G_N_ELEMENTS(cases); i++)
		{
			gint sx = cases[i].cv_left ? 20 + 275 * scale : 20;
			gint cvx = cases[i].cv_left ? 20 :
				20 + 275 * scale;
			gint sy = 20;
			gint dx_skin = cases[i].cv_left ? 24 : 25;
			gchar *config = make_config(scale, sx, sy,
						    cases[i].eq_top,
						    cvx, sy, 250, 230,
						    TRUE, FALSE, 20,
						    20 + 232 * scale,
						    300, 232);
			SnapFixture f;
			TestWindowBox expect = { cvx, sy, 275 * scale,
						 232 * scale };

			snap_fixture_start(&f, config, TRUE);
			wait_cover_initial(&f, cvx, sy, scale, 250, 230);
			drag_cover_grip(&f, scale, dx_skin, 1);
			snap_fixture_wait_box(f.display, f.cvr_win, &expect,
					      WAIT_MS);
			g_assert_cmpint(test_unexpected_x_error, ==, 0);
			snap_fixture_stop(&f);
			g_free(config);
		}
	}
}

static void test_cover_axes_are_independent(void)
{
	gint scale;

	for (scale = 1; scale <= ui_case_scale_limit(); scale++)
	{
		gint sx = 20, sy = 20, cvx = sx + 275 * scale;
		gchar *config = make_config(scale, sx, sy, FALSE, cvx, sy,
					    275, 232, TRUE, FALSE, 20,
					    252 * scale, 300, 232);
		SnapFixture f;
		TestWindowBox width_only = { cvx, sy, 300 * scale,
					     232 * scale };
		TestWindowBox height_only = { cvx, sy, 300 * scale,
					      259 * scale };

		snap_fixture_start(&f, config, TRUE);
		wait_cover_initial(&f, cvx, sy, scale, 275, 232);
		drag_cover_grip(&f, scale, 25, 0);
		snap_fixture_wait_box(f.display, f.cvr_win, &width_only,
				      WAIT_MS);
		drag_cover_grip(&f, scale, 0, 30);
		snap_fixture_wait_box(f.display, f.cvr_win, &height_only,
				      WAIT_MS);
		g_assert_cmpint(test_unexpected_x_error, ==, 0);
		snap_fixture_stop(&f);
		g_free(config);
	}
}

static void test_cover_snap_disabled(void)
{
	gchar *config = make_config(1, 20, 20, FALSE, 295, 20,
				    250, 230, FALSE, FALSE, 20, 252, 300, 232);
	SnapFixture f;
	TestWindowBox expect = { 295, 20, 275, 230 };

	snap_fixture_start(&f, config, TRUE);
	wait_cover_initial(&f, 295, 20, 1, 250, 230);
	drag_cover_grip(&f, 1, 25, 2);
	snap_fixture_wait_box(f.display, f.cvr_win, &expect, WAIT_MS);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	snap_fixture_stop(&f);
	g_free(config);
}

static void test_cover_snap_beyond_distance_and_minimum(void)
{
	gchar *config = make_config(1, 20, 20, FALSE, 295, 20,
				    250, 230, TRUE, FALSE, 20, 252, 300, 232);
	SnapFixture f;
	TestWindowBox box, near = { 295, 20, 250, 232 };
	TestWindowBox beyond = { 295, 20, 275, 230 };
	TestWindowBox minimum = { 295, 20, 250, 230 };
	gint gx, gy;

	snap_fixture_start(&f, config, TRUE);
	wait_cover_initial(&f, 295, 20, 1, 250, 230);
	snap_fixture_measure(f.display, f.cvr_win, &box);
	gx = box.x + box.width - 7;
	gy = box.y + box.height - 7;
	snap_fixture_press(f.display, gx, gy);
	snap_fixture_drag_to(f.display, gx, gy + 1);
	snap_fixture_wait_box(f.display, f.cvr_win, &near, WAIT_MS);
	snap_fixture_drag_to(f.display, gx + 25, gy + 15);
	snap_fixture_wait_box(f.display, f.cvr_win, &beyond, WAIT_MS);
	snap_fixture_drag_to(f.display, gx - 200, gy - 200);
	snap_fixture_wait_box(f.display, f.cvr_win, &minimum, WAIT_MS);
	snap_fixture_release(f.display);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	snap_fixture_stop(&f);
	g_free(config);
}

static void test_cover_snaps_to_workarea_boundaries(void)
{
	gchar *config = make_config(1, 20, 20, FALSE, 1600, 1300,
				    250, 230, TRUE, FALSE, 20, 252, 300, 232);
	SnapFixture f;
	TestWindowBox expect = { 1600, 1300, 320, 300 };

	snap_fixture_start(&f, config, TRUE);
	wait_cover_initial(&f, 1600, 1300, 1, 250, 230);
	drag_cover_grip(&f, 1, 66, 66);
	snap_fixture_wait_box(f.display, f.cvr_win, &expect, WAIT_MS);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	snap_fixture_stop(&f);
	g_free(config);
}

static void test_cover_move_preserves_size(void)
{
	gchar *config = make_config(1, 20, 20, FALSE, 800, 600,
				    275, 232, TRUE, FALSE, 20, 252, 300, 232);
	SnapFixture f;
	TestWindowBox box, moved = { 850, 640, 275, 232 };

	snap_fixture_start(&f, config, TRUE);
	wait_cover_initial(&f, 800, 600, 1, 275, 232);
	snap_fixture_measure(f.display, f.cvr_win, &box);
	snap_fixture_press(f.display, box.x + 100, box.y + 5);
	snap_fixture_drag_to(f.display, box.x + 150, box.y + 45);
	snap_fixture_release(f.display);
	snap_fixture_wait_box(f.display, f.cvr_win, &moved, WAIT_MS);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	snap_fixture_stop(&f);
	g_free(config);
}

static void test_cover_drag_across_playlist(void)
{
	const gint offsets[][2] = {
		{ 45, -60 }, { 45, -6 }, { 37, -6 }, { 35, 3 },
		{ 30, 12 }, { 20, 5 }, { 0, 0 }, { 45, -60 }, { 3, 4 }
	};
	gint scale;

	for (scale = 1; scale <= ui_case_scale_limit(); scale++)
	{
		gint cx = 100 + 275 * scale, cy = 120;
		gint py = cy + 232 * scale;
		gchar *config = make_config(scale, 100, cy, FALSE, cx, cy,
					    275, 232, TRUE, TRUE, 100, py, 550, 232);
		TestWindowBox playlist = { 100, py, 550 * scale, 232 * scale };
		SnapFixture f;
		guint i;

		snap_fixture_start(&f, config, TRUE);
		wait_cover_initial(&f, cx, cy, scale, 275, 232);
		snap_fixture_press(f.display, cx + 100 * scale, cy + 6 * scale);
		for (i = 0; i < G_N_ELEMENTS(offsets); i++)
		{
			gint dx = offsets[i][0], dy = offsets[i][1];

			snap_fixture_drag_to(f.display, cx + 100 * scale + dx,
					     cy + 6 * scale + dy);
			wait_cover_initial(&f, cx + (ABS(dx) < 10 ? 0 : dx),
					   cy + (ABS(dy) < 10 ? 0 : dy), scale, 275, 232);
			snap_fixture_wait_box(f.display, f.playlist_win,
					      &playlist, WAIT_MS);
		}
		snap_fixture_release(f.display);
		wait_cover_initial(&f, cx, cy, scale, 275, 232);
		snap_fixture_wait_box(f.display, f.playlist_win, &playlist, WAIT_MS);
		g_assert_cmpint(test_unexpected_x_error, ==, 0);
		snap_fixture_stop(&f);
		g_free(config);
	}
}

static void test_cover_resize_past_detached_playlist(void)
{
	gchar *config = make_config(1, 20, 120, FALSE, 295, 80,
				    275, 232, TRUE, TRUE, 20, 352, 550, 232);
	TestWindowBox playlist = { 20, 352, 550, 232 };
	SnapFixture f;

	snap_fixture_start(&f, config, TRUE);
	wait_cover_initial(&f, 295, 80, 1, 275, 232);
	snap_fixture_press(f.display, 563, 305);
	snap_fixture_drag_to(f.display, 563, 345);
	wait_cover_initial(&f, 295, 80, 1, 275, 272);
	snap_fixture_drag_to(f.display, 563, 370);
	wait_cover_initial(&f, 295, 80, 1, 275, 288);
	snap_fixture_wait_box(f.display, f.playlist_win, &playlist, WAIT_MS);
	snap_fixture_release(f.display);
	snap_fixture_wait_box(f.display, f.playlist_win, &playlist, WAIT_MS);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	snap_fixture_stop(&f);
	g_free(config);
}

static void test_cover_resize_moves_spanning_playlist(void)
{
	const struct { gboolean eq_top, cv_left; } cases[] = {
		{ FALSE, FALSE }, { FALSE, TRUE },
		{ TRUE, FALSE }, { TRUE, TRUE }
	};
	guint i;
	gint scale;

	for (scale = 1; scale <= ui_case_scale_limit(); scale++)
	{
		for (i = 0; i < G_N_ELEMENTS(cases); i++)
		{
			gint sx = cases[i].cv_left ?
				20 + 275 * scale : 20;
			gint cvx = cases[i].cv_left ? 20 :
				20 + 275 * scale;
			gint sy = 20;
			gint pl_y = sy + 232 * scale;
			gchar *config = make_config(scale, sx, sy,
						    cases[i].eq_top, cvx,
						    sy, 275, 232, TRUE, TRUE,
						    20, pl_y, 550, 232);
			SnapFixture f;
			TestWindowBox main_box, eq_box;
			TestWindowBox grew = { cvx, sy, 275 * scale,
					       259 * scale };
			TestWindowBox shrunk = { cvx, sy, 275 * scale,
						 230 * scale };
			TestWindowBox matched = { cvx, sy, 275 * scale,
						  232 * scale };
			TestWindowBox pl_under_stack = { 20, pl_y,
							 550 * scale,
							 232 * scale };
			TestWindowBox pl_under_cover = {
				20, sy + 259 * scale, 550 * scale,
				232 * scale
			};

			snap_fixture_start(&f, config, TRUE);
			snap_fixture_measure(f.display, f.main_win,
					     &main_box);
			snap_fixture_measure(f.display, f.eq_win,
					     &eq_box);
			snap_fixture_wait_box(f.display, f.playlist_win,
					      &pl_under_stack, WAIT_MS);
			drag_cover_grip(&f, scale, 0, 27);
			snap_fixture_wait_box(f.display, f.cvr_win, &grew,
					      WAIT_MS);
			snap_fixture_wait_box(f.display, f.playlist_win,
					      &pl_under_cover, WAIT_MS);
			snap_fixture_wait_box(f.display, f.main_win,
					      &main_box, WAIT_MS);
			snap_fixture_wait_box(f.display, f.eq_win, &eq_box,
					      WAIT_MS);
			drag_cover_grip(&f, scale, 0, -50);
			snap_fixture_wait_box(f.display, f.cvr_win,
					      &shrunk, WAIT_MS);
			snap_fixture_wait_box(f.display, f.playlist_win,
					      &pl_under_stack, WAIT_MS);
			drag_cover_grip(&f, scale, 0, 2);
			snap_fixture_wait_box(f.display, f.cvr_win,
					      &matched, WAIT_MS);
			snap_fixture_wait_box(f.display, f.playlist_win,
					      &pl_under_stack, WAIT_MS);
			g_assert_cmpint(test_unexpected_x_error, ==, 0);
			snap_fixture_stop(&f);
			g_free(config);
		}
	}
}

static void test_cover_width_moves_right_neighbor(void)
{
	gint scale;

	for (scale = 1; scale <= ui_case_scale_limit(); scale++)
	{
		gint cvx = 20 + 275 * scale;
		gint plx = cvx + 250 * scale;
		gchar *config = make_config(scale, 20, 20, FALSE, cvx, 20,
					    250, 232, TRUE, TRUE, plx, 20,
					    300, 232);
		SnapFixture f;
		TestWindowBox wide = { cvx, 20, 275 * scale, 232 * scale };
		TestWindowBox narrow = { cvx, 20, 250 * scale,
					 232 * scale };
		TestWindowBox neighbor = { plx, 20, 300 * scale,
					   232 * scale };
		TestWindowBox neighbor_pushed = { cvx + 275 * scale, 20,
						  300 * scale, 232 * scale };

		snap_fixture_start(&f, config, TRUE);
		snap_fixture_wait_box(f.display, f.playlist_win,
				      &neighbor, WAIT_MS);
		drag_cover_grip(&f, scale, 25, 0);
		snap_fixture_wait_box(f.display, f.cvr_win, &wide, WAIT_MS);
		snap_fixture_wait_box(f.display, f.playlist_win,
				      &neighbor_pushed, WAIT_MS);
		drag_cover_grip(&f, scale, -25, 0);
		snap_fixture_wait_box(f.display, f.cvr_win, &narrow,
				      WAIT_MS);
		snap_fixture_wait_box(f.display, f.playlist_win,
				      &neighbor_pushed, WAIT_MS);
		g_assert_cmpint(test_unexpected_x_error, ==, 0);
		snap_fixture_stop(&f);
		g_free(config);
	}
}

static void test_playlist_width_spans_both_columns(void)
{
	gint scale;

	for (scale = 1; scale <= ui_case_scale_limit(); scale++)
	{
		gint sx = 20, sy = 20, cvx = sx + 275 * scale;
		gint pl_y = sy + 232 * scale;
		gchar *config = make_config(scale, sx, sy, FALSE, cvx, sy,
					    275, 232, TRUE, TRUE, sx, pl_y,
					    300, 232);
		SnapFixture f;
		TestWindowBox box, expect = { sx, pl_y, 550 * scale,
					     232 * scale };
		gint gx, gy;

		snap_fixture_start(&f, config, TRUE);
		snap_fixture_wait_box(f.display, f.playlist_win,
				      &(TestWindowBox) { sx, pl_y, 300 * scale,
							 232 * scale },
				      WAIT_MS);
		snap_fixture_measure(f.display, f.playlist_win, &box);
		gx = box.x + box.width - 12 * scale;
		gy = box.y + box.height - 12 * scale;
		snap_fixture_press(f.display, gx, gy);
		snap_fixture_drag_to(f.display, gx + 248 * scale, gy);
		snap_fixture_release(f.display);
		snap_fixture_wait_box(f.display, f.playlist_win, &expect,
				      WAIT_MS);
		g_assert_cmpint(test_unexpected_x_error, ==, 0);
		snap_fixture_stop(&f);
		g_free(config);
	}
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_message("ui-case-set=%s scale-limit=%d", ui_case_set_name(),
		       ui_case_scale_limit());
	g_test_add_func("/coverviewerxp-snap/stack-height-all-scales",
			test_cover_reaches_stack_height_all_scales);
	g_test_add_func("/coverviewerxp-snap/both-orders-and-sides",
			test_cover_snaps_both_orders_and_sides);
	g_test_add_func("/coverviewerxp-snap/independent-axes",
			test_cover_axes_are_independent);
	if (!ui_case_set_representative())
	{
		g_test_add_func("/coverviewerxp-snap/disabled",
				test_cover_snap_disabled);
		g_test_add_func("/coverviewerxp-snap/beyond-distance-and-min",
				test_cover_snap_beyond_distance_and_minimum);
		g_test_add_func("/coverviewerxp-snap/workarea-boundaries",
				test_cover_snaps_to_workarea_boundaries);
	}
	g_test_add_func("/coverviewerxp-snap/move-preserves-size",
			test_cover_move_preserves_size);
	if (!ui_case_set_representative())
		g_test_add_func("/coverviewerxp-snap/drag-across-playlist",
				test_cover_drag_across_playlist);
	g_test_add_func("/coverviewerxp-snap/resize-past-detached-playlist",
			test_cover_resize_past_detached_playlist);
	g_test_add_func("/coverviewerxp-snap/playlist-spans-both-columns",
			test_playlist_width_spans_both_columns);
	g_test_add_func("/coverviewerxp-snap/resize-moves-spanning-playlist",
			test_cover_resize_moves_spanning_playlist);
	g_test_add_func("/coverviewerxp-snap/width-moves-right-neighbor",
			test_cover_width_moves_right_neighbor);
	return g_test_run();
}
