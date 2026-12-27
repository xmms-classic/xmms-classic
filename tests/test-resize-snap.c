/* Unit tests for resize snapping geometry.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <glib.h>

#include "xmms/resize_snap.h"

static const ResizeSnapAxis cover_x = { 250, 250, 25 };
static const ResizeSnapAxis cover_y = { 230, 230, 29 };

static void test_edge_picks_nearest_within_distance(void)
{
	const ResizeSnapRect targets[] = {
		{ 100, 50, 200, 116 },
		{ 100, 166, 200, 116 },
		{ 0, 0, 1000, 800 }
	};

	g_assert_cmpint(resize_snap_edge(targets, G_N_ELEMENTS(targets),
					 RESIZE_SNAP_AXIS_WIDTH, 301, 10),
			==, 300);
	g_assert_cmpint(resize_snap_edge(targets, G_N_ELEMENTS(targets),
					 RESIZE_SNAP_AXIS_WIDTH, 294, 10),
			==, 300);
	g_assert_cmpint(resize_snap_edge(targets, G_N_ELEMENTS(targets),
					 RESIZE_SNAP_AXIS_WIDTH, 315, 10),
			==, -1);
	g_assert_cmpint(resize_snap_edge(targets, G_N_ELEMENTS(targets),
					 RESIZE_SNAP_AXIS_HEIGHT, 283, 10),
			==, 282);
	g_assert_cmpint(resize_snap_edge(targets, G_N_ELEMENTS(targets),
					 RESIZE_SNAP_AXIS_HEIGHT, 293, 10),
			==, -1);
	g_assert_cmpint(resize_snap_edge(targets, G_N_ELEMENTS(targets),
					 RESIZE_SNAP_AXIS_WIDTH, 1000, 10),
			==, 1000);
	g_assert_cmpint(resize_snap_edge(targets, G_N_ELEMENTS(targets),
					 RESIZE_SNAP_AXIS_WIDTH, 1000, 0),
			==, -1);
}

static void test_exact_alignment_beats_step_and_scales(void)
{
	const ResizeSnapRect targets[] = {
		{ 30, 30, 275, 116 },
		{ 30, 146, 275, 116 }
	};
	gint scale;

	for (scale = 1; scale <= 3; scale++)
	{
		ResizeSnapRect scaled[G_N_ELEMENTS(targets)] = {
			{ 30, 30, 275 * scale, 116 * scale },
			{ 30, 30 + 116 * scale, 275 * scale, 116 * scale }
		};
		gint near = 232 + 8 / scale;

		g_assert_cmpint(resize_snap_resolve_axis(
			scaled, G_N_ELEMENTS(scaled), TRUE, 10,
			RESIZE_SNAP_AXIS_HEIGHT, scale, 30,
			231, 230, &cover_y, TRUE), ==, 232);
		g_assert_cmpint(resize_snap_resolve_axis(
			scaled, G_N_ELEMENTS(scaled), TRUE, 10,
			RESIZE_SNAP_AXIS_HEIGHT, scale, 30,
			near, 230, &cover_y, TRUE), ==, 232);
	}
	g_assert_cmpint(resize_snap_resolve_axis(
		targets, G_N_ELEMENTS(targets), TRUE, 10,
		RESIZE_SNAP_AXIS_HEIGHT, 1, 30, 245, 230,
		&cover_y, TRUE), ==, 230);
}

static void test_untouched_axis_and_minimum_preserved(void)
{
	const ResizeSnapRect targets[] = {
		{ 30, 30, 275, 232 }
	};

	g_assert_cmpint(resize_snap_resolve_axis(
		targets, G_N_ELEMENTS(targets), TRUE, 10,
		RESIZE_SNAP_AXIS_WIDTH, 1, 30, 275, 275,
		&cover_x, TRUE), ==, 275);
	g_assert_cmpint(resize_snap_resolve_axis(
		NULL, 0, FALSE, 10, RESIZE_SNAP_AXIS_HEIGHT, 1, 30,
		232, 232, &cover_y, TRUE), ==, 232);
	g_assert_cmpint(resize_snap_resolve_axis(
		targets, G_N_ELEMENTS(targets), TRUE, 10,
		RESIZE_SNAP_AXIS_HEIGHT, 1, 30, 100, 230,
		&cover_y, TRUE), ==, 230);
	g_assert_cmpint(resize_snap_resolve_axis(
		targets, G_N_ELEMENTS(targets), TRUE, 10,
		RESIZE_SNAP_AXIS_WIDTH, 1, 30, 1, 275,
		&cover_x, TRUE), ==, 250);
}

static void test_disabled_and_smooth_fallback(void)
{
	const ResizeSnapRect targets[] = {
		{ 30, 30, 275, 232 }
	};

	g_assert_cmpint(resize_snap_resolve_axis(
		targets, G_N_ELEMENTS(targets), FALSE, 10,
		RESIZE_SNAP_AXIS_HEIGHT, 1, 30, 232, 230,
		&cover_y, TRUE), ==, 230);
	g_assert_cmpint(resize_snap_resolve_axis(
		NULL, 0, TRUE, 10,
		RESIZE_SNAP_AXIS_WIDTH, 1, 30, 299.4, 275,
		&cover_x, FALSE), ==, 299);
	g_assert_cmpint(resize_snap_resolve_axis(
		NULL, 0, TRUE, 10,
		RESIZE_SNAP_AXIS_WIDTH, 1, 30, 274.0, 300,
		&cover_x, TRUE), ==, 250);
}

static void test_playlist_grid_and_workarea(void)
{
	const ResizeSnapAxis playlist_y = { 116, 58, 29 };
	const ResizeSnapRect targets[] = {
		{ 0, 0, 1280, 1024 }
	};

	g_assert_cmpint(resize_snap_resolve_axis(
		targets, G_N_ELEMENTS(targets), TRUE, 10,
		RESIZE_SNAP_AXIS_HEIGHT, 1, 252, 767, 232,
		&playlist_y, TRUE), ==, 772);
	g_assert_cmpint(resize_snap_resolve_axis(
		targets, G_N_ELEMENTS(targets), FALSE, 10,
		RESIZE_SNAP_AXIS_HEIGHT, 1, 252, 767, 232,
		&playlist_y, TRUE), ==, 754);
	g_assert_cmpint(resize_snap_resolve_axis(
		targets, G_N_ELEMENTS(targets), TRUE, 10,
		RESIZE_SNAP_AXIS_WIDTH, 1, 20, 100, 300,
		&(ResizeSnapAxis) { 275, 275, 25 }, TRUE), ==, 275);
}

static void test_spanning_playlist_follows_taller_column(void)
{
	ResizeSnapRect stack_main = { 20, 20, 275, 116 };
	ResizeSnapRect stack_eq = { 20, 136, 275, 116 };
	ResizeSnapRect playlist = { 20, 252, 550, 232 };
	ResizeSnapRect others[] = {
		stack_main, stack_eq, playlist
	};
	ResizeSnapShift shifts[G_N_ELEMENTS(others)];
	ResizeSnapRect old_self = { 295, 20, 275, 232 };
	ResizeSnapRect new_self = { 295, 20, 275, 259 };

	resize_snap_shift_neighbors(&old_self, &new_self, others,
				    G_N_ELEMENTS(others), shifts);
	g_assert_cmpint(shifts[0].dx, ==, 0);
	g_assert_cmpint(shifts[0].dy, ==, 0);
	g_assert_cmpint(shifts[1].dx, ==, 0);
	g_assert_cmpint(shifts[1].dy, ==, 0);
	g_assert_cmpint(shifts[2].dx, ==, 0);
	g_assert_cmpint(shifts[2].dy, ==, 27);

	new_self.height = 232;
	old_self = new_self;
	new_self.height = 230;
	resize_snap_shift_neighbors(&old_self, &new_self, others,
				    G_N_ELEMENTS(others), shifts);
	g_assert_cmpint(shifts[2].dy, ==, 0);

	others[2].y = 279;
	old_self.height = 259;
	new_self.height = 230;
	resize_snap_shift_neighbors(&old_self, &new_self, others,
				    G_N_ELEMENTS(others), shifts);
	g_assert_cmpint(shifts[2].dy, ==, -27);

	others[2].y = 252;
	old_self.height = 230;
	new_self.height = 232;
	resize_snap_shift_neighbors(&old_self, &new_self, others,
				    G_N_ELEMENTS(others), shifts);
	g_assert_cmpint(shifts[2].dy, ==, 0);
}

static void test_spanning_playlist_with_cover_left(void)
{
	ResizeSnapRect cover_left = { 20, 20, 275, 232 };
	ResizeSnapRect stack_main = { 295, 20, 275, 116 };
	ResizeSnapRect stack_eq = { 295, 136, 275, 116 };
	ResizeSnapRect playlist = { 20, 252, 550, 232 };
	ResizeSnapRect others[] = { stack_main, stack_eq, playlist };
	ResizeSnapShift shifts[G_N_ELEMENTS(others)];
	ResizeSnapRect old_self = cover_left;
	ResizeSnapRect new_self = cover_left;

	new_self.height = 259;
	resize_snap_shift_neighbors(&old_self, &new_self, others,
				    G_N_ELEMENTS(others), shifts);
	g_assert_cmpint(shifts[0].dy, ==, 0);
	g_assert_cmpint(shifts[1].dy, ==, 0);
	g_assert_cmpint(shifts[2].dy, ==, 27);

	new_self.height = 230;
	old_self.height = 259;
	others[2].y = 279;
	resize_snap_shift_neighbors(&old_self, &new_self, others,
				    G_N_ELEMENTS(others), shifts);
	g_assert_cmpint(shifts[2].dy, ==, -27);
}

static void test_width_moves_right_neighbors_only(void)
{
	ResizeSnapRect neighbor = { 545, 20, 300, 232 };
	ResizeSnapRect unrelated = { 20, 600, 275, 116 };
	ResizeSnapRect others[] = { neighbor, unrelated };
	ResizeSnapShift shifts[G_N_ELEMENTS(others)];
	ResizeSnapRect old_self = { 295, 20, 250, 232 };
	ResizeSnapRect new_self = { 295, 20, 275, 232 };

	resize_snap_shift_neighbors(&old_self, &new_self, others,
				    G_N_ELEMENTS(others), shifts);
	g_assert_cmpint(shifts[0].dx, ==, 25);
	g_assert_cmpint(shifts[0].dy, ==, 0);
	g_assert_cmpint(shifts[1].dx, ==, 0);
	g_assert_cmpint(shifts[1].dy, ==, 0);

	others[0].x = 570;
	old_self.width = 275;
	new_self.width = 250;
	resize_snap_shift_neighbors(&old_self, &new_self, others,
				    G_N_ELEMENTS(others), shifts);
	g_assert_cmpint(shifts[0].dx, ==, 0);
	g_assert_cmpint(shifts[0].dy, ==, 0);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/resize-snap/edge-nearest-distance",
			test_edge_picks_nearest_within_distance);
	g_test_add_func("/resize-snap/exact-beats-step-scales",
			test_exact_alignment_beats_step_and_scales);
	g_test_add_func("/resize-snap/untouched-axis-minimum",
			test_untouched_axis_and_minimum_preserved);
	g_test_add_func("/resize-snap/disabled-smooth",
			test_disabled_and_smooth_fallback);
	g_test_add_func("/resize-snap/playlist-grid-workarea",
			test_playlist_grid_and_workarea);
	g_test_add_func("/resize-snap/spanning-playlist-taller",
			test_spanning_playlist_follows_taller_column);
	g_test_add_func("/resize-snap/spanning-playlist-cover-left",
			test_spanning_playlist_with_cover_left);
	g_test_add_func("/resize-snap/width-moves-right-neighbors",
			test_width_moves_right_neighbors_only);
	return g_test_run();
}
