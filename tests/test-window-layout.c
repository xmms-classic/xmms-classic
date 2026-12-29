/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 The XMMS Classic Authors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */

#include <glib.h>
#include <string.h>
#include "window_layout.h"

static void test_fit_shifts_groups_minimally(void)
{
	WindowRect workarea = { 0, 0, 1000, 800 };
	WindowRect rects[4] = {
		{ 900, 700, 275, 116 },
		{ 900, 816, 275, 116 },
		{ -50, 20, 200, 100 },
		{ 0, 0, 0, 0 },
	};
	gboolean present[4] = { TRUE, TRUE, TRUE, FALSE };

	window_layout_fit_workarea(rects, present, 4, rects, &workarea);
	g_assert_cmpint(rects[0].x, ==, 725);
	g_assert_cmpint(rects[0].y, ==, 568);
	g_assert_cmpint(rects[1].x, ==, 725);
	g_assert_cmpint(rects[1].y, ==, 684);
	g_assert_cmpint(rects[2].x, ==, 0);
	g_assert_cmpint(rects[2].y, ==, 20);
}

static void test_fit_oversized_keeps_upper_left(void)
{
	WindowRect workarea = { 0, 0, 1000, 1000 };
	WindowRect rects[1] = { { 20, 30, 1400, 900 } };
	gboolean present[1] = { TRUE };

	window_layout_fit_workarea(rects, present, 1, rects, &workarea);
	g_assert_cmpint(rects[0].x, ==, 20);
	g_assert_cmpint(rects[0].y, ==, 30);

	rects[0] = (WindowRect) { -80, -40, 1400, 900 };
	window_layout_fit_workarea(rects, present, 1, rects, &workarea);
	g_assert_cmpint(rects[0].x, ==, 0);
	g_assert_cmpint(rects[0].y, ==, 0);

	rects[0] = (WindowRect) { 1200, 1100, 1400, 1200 };
	window_layout_fit_workarea(rects, present, 1, rects, &workarea);
	g_assert_cmpint(rects[0].x, ==, 999);
	g_assert_cmpint(rects[0].y, ==, 999);
}

static void test_fit_uses_group_workarea(void)
{
	WindowRect workareas[4] = {
		{ 0, 0, 800, 600 },
		{ 0, 0, 800, 600 },
		{ 800, 0, 800, 600 },
		{ 0, 0, 800, 600 },
	};
	WindowRect rects[4] = {
		{ 100, 100, 275, 116 },
		{ 100, 216, 275, 116 },
		{ 900, 100, 300, 232 },
		{ 0, 0, 0, 0 },
	};
	gboolean present[4] = { TRUE, TRUE, TRUE, FALSE };

	window_layout_fit_workareas(rects, present, 4, rects, workareas);
	g_assert_cmpint(rects[0].x, ==, 100);
	g_assert_cmpint(rects[2].x, ==, 900);
	g_assert_cmpint(rects[2].y, ==, 100);
}

static void base_scale_one(WindowRect rects[4], gboolean present[4])
{
	rects[0] = (WindowRect) { 450, 100, 275, 116 };
	rects[1] = (WindowRect) { 450, 216, 275, 116 };
	rects[2] = (WindowRect) { 450, 332, 300, 232 };
	rects[3] = (WindowRect) { 0, 0, 0, 0 };
	present[0] = present[1] = present[2] = TRUE;
	present[3] = FALSE;
}

static void test_scale_fit_restores_original_on_return(void)
{
	WindowRect workarea = { 0, 0, 1000, 1000 };
	WindowRect old[4], shown2[4], back[4], sized[4];
	gboolean present[4], out_present[4];
	gint w2[4] = { 550, 550, 600, 0 };
	gint h2[4] = { 232, 232, 464, 0 };
	gint w1[4] = { 275, 275, 300, 0 };
	gint h1[4] = { 116, 116, 232, 0 };

	window_layout_reset();
	base_scale_one(old, present);
	window_layout_sync(1, old, present);
	window_layout_plan_scale(1, 2, old, present, w2, h2, &workarea,
				 shown2, out_present);
	g_assert_cmpint(shown2[0].x, ==, 400);
	g_assert_cmpint(shown2[0].y, ==, 72);
	g_assert_cmpint(shown2[1].y, ==, 304);
	g_assert_cmpint(shown2[2].y, ==, 536);
	g_assert_cmpint(shown2[2].width, ==, 600);
	g_assert_cmpint(shown2[2].height, ==, 464);
	window_layout_plan_scale(2, 1, shown2, out_present, w1, h1,
				 &workarea, back, out_present);
	g_assert_true(memcmp(back, old, sizeof (old)) == 0);
	window_layout_plan_scale(1, 2, back, out_present, w2, h2, &workarea,
				 sized, out_present);
	g_assert_true(memcmp(sized, shown2, sizeof (shown2)) == 0);
}

static void test_move_at_enlarged_replaces_original(void)
{
	WindowRect workarea = { 0, 0, 1000, 1000 };
	WindowRect old[4], shown2[4], moved[4], back[4];
	gboolean present[4], out_present[4];
	gint w2[4] = { 550, 550, 600, 0 };
	gint h2[4] = { 232, 232, 464, 0 };
	gint w1[4] = { 275, 275, 300, 0 };
	gint h1[4] = { 116, 116, 232, 0 };
	gint i;

	window_layout_reset();
	base_scale_one(old, present);
	window_layout_sync(1, old, present);
	window_layout_plan_scale(1, 2, old, present, w2, h2, &workarea,
				 shown2, out_present);
	for (i = 0; i < 4; i++)
	{
		moved[i] = shown2[i];
		if (out_present[i])
		{
			moved[i].x += 30;
			moved[i].y -= 20;
		}
	}
	window_layout_sync(2, moved, out_present);
	window_layout_plan_scale(2, 1, moved, out_present, w1, h1,
				 &workarea, back, out_present);
	g_assert_cmpint(back[0].x, ==, 430);
	g_assert_cmpint(back[0].y, ==, 52);
	g_assert_false(back[0].x == old[0].x && back[0].y == old[0].y);
}

static void test_resize_keeps_temporary_adjustment_temporary(void)
{
	WindowRect workarea = { 0, 0, 1000, 1000 };
	WindowRect old[4], shown2[4], resized[4], back[4];
	gboolean present[4], out_present[4];
	gint w2[4] = { 550, 550, 600, 0 };
	gint h2[4] = { 232, 232, 464, 0 };
	gint w1[4] = { 275, 275, 350, 0 };
	gint h1[4] = { 116, 116, 282, 0 };

	window_layout_reset();
	base_scale_one(old, present);
	window_layout_sync(1, old, present);
	window_layout_plan_scale(1, 2, old, present, w2, h2, &workarea,
				 shown2, out_present);
	memcpy(resized, shown2, sizeof (resized));
	resized[2].width = 700;
	resized[2].height = 564;
	window_layout_sync(2, resized, out_present);
	window_layout_plan_scale(2, 1, resized, out_present, w1, h1,
				 &workarea, back, out_present);
	g_assert_cmpint(back[0].x, ==, old[0].x);
	g_assert_cmpint(back[0].y, ==, old[0].y);
	g_assert_cmpint(back[1].y, ==, old[1].y);
	g_assert_cmpint(back[2].y, ==, old[2].y);
	g_assert_cmpint(back[2].width, ==, 350);
	g_assert_cmpint(back[2].height, ==, 282);
}

static void test_layout_persists_desired_and_shown(void)
{
	WindowRect workarea = { 0, 0, 1000, 1000 };
	WindowRect old[4], shown2[4], loaded[4] = { 0 }, back[4] = { 0 };
	gboolean present[4], out_present[4], loaded_present[4];
	gint w2[4] = { 550, 550, 600, 0 };
	gint h2[4] = { 232, 232, 464, 0 };
	gint w1[4] = { 275, 275, 300, 0 };
	gint h1[4] = { 116, 116, 232, 0 };
	ConfigFile *file;

	window_layout_reset();
	base_scale_one(old, present);
	window_layout_sync(1, old, present);
	window_layout_plan_scale(1, 2, old, present, w2, h2, &workarea,
				 shown2, out_present);
	file = xmms_cfg_new();
	window_layout_write_config(file);
	window_layout_reset();
	window_layout_read_config(file);
	g_assert_true(window_layout_load_shown(2, loaded, loaded_present));
	window_layout_apply_sizes(2, shown2, loaded_present);
	g_assert_true(window_layout_load_shown(2, loaded, loaded_present));
	g_assert_true(memcmp(loaded, shown2, sizeof (shown2)) == 0);
	g_assert_true(window_layout_load_shown(1, loaded, loaded_present));
	window_layout_apply_sizes(1, old, loaded_present);
	g_assert_true(window_layout_load_shown(1, loaded, loaded_present));
	g_assert_true(memcmp(loaded, old, sizeof (old)) == 0);
	window_layout_plan_scale(2, 1, shown2, out_present, w1, h1,
				 &workarea, back, out_present);
	g_assert_true(memcmp(back, old, sizeof (old)) == 0);
	xmms_cfg_free(file);
}

static void assert_slot(const WindowRect *got, gint x, gint y,
			gint w, gint h)
{
	g_assert_cmpint(got->x, ==, x);
	g_assert_cmpint(got->y, ==, y);
	g_assert_cmpint(got->width, ==, w);
	g_assert_cmpint(got->height, ==, h);
}

static void test_default_slots_match_first_run_geometry(void)
{
	WindowRect workarea = { 100, 50, 2000, 1400 };
	WindowRect r[4];
	gboolean all[4] = { TRUE, TRUE, TRUE, TRUE };

	window_layout_default_slots(1, &workarea, all, r);
	assert_slot(&r[WINDOW_LAYOUT_ROLE_PLAYER], 825, 518, 275, 116);
	assert_slot(&r[WINDOW_LAYOUT_ROLE_EQUALIZER], 825, 634, 275, 116);
	assert_slot(&r[WINDOW_LAYOUT_ROLE_PLAYLIST], 825, 750, 550, 232);
	assert_slot(&r[WINDOW_LAYOUT_ROLE_COVER], 1100, 518, 275, 232);

	window_layout_default_slots(2, &workarea, all, r);
	assert_slot(&r[WINDOW_LAYOUT_ROLE_PLAYER], 550, 286, 550, 232);
	assert_slot(&r[WINDOW_LAYOUT_ROLE_EQUALIZER], 550, 518, 550, 232);
	assert_slot(&r[WINDOW_LAYOUT_ROLE_PLAYLIST], 550, 750, 1100, 464);
	assert_slot(&r[WINDOW_LAYOUT_ROLE_COVER], 1100, 286, 550, 464);

	window_layout_default_slots(3, &workarea, all, r);
	assert_slot(&r[WINDOW_LAYOUT_ROLE_PLAYER], 275, 54, 825, 348);
	assert_slot(&r[WINDOW_LAYOUT_ROLE_EQUALIZER], 275, 402, 825, 348);
	assert_slot(&r[WINDOW_LAYOUT_ROLE_PLAYLIST], 275, 750, 1650, 696);
	assert_slot(&r[WINDOW_LAYOUT_ROLE_COVER], 1100, 54, 825, 696);
}

static void test_default_slots_clamp_small_workarea(void)
{
	WindowRect workarea = { 50, 30, 800, 600 };
	WindowRect r[4];
	gboolean all[4] = { TRUE, TRUE, TRUE, TRUE };

	window_layout_default_slots(2, &workarea, all, r);
	assert_slot(&r[WINDOW_LAYOUT_ROLE_PLAYER], 50, 30, 550, 232);
	assert_slot(&r[WINDOW_LAYOUT_ROLE_EQUALIZER], 50, 262, 550, 232);
	assert_slot(&r[WINDOW_LAYOUT_ROLE_PLAYLIST], 50, 494, 1100, 464);
	assert_slot(&r[WINDOW_LAYOUT_ROLE_COVER], 600, 30, 550, 464);
}

static void test_default_slots_keep_hidden_slot_open(void)
{
	WindowRect workarea = { 100, 50, 2000, 1400 };
	WindowRect r[4];
	gboolean visible[4] = { TRUE, FALSE, TRUE, TRUE };

	window_layout_default_slots(2, &workarea, visible, r);
	assert_slot(&r[WINDOW_LAYOUT_ROLE_PLAYER], 550, 286, 550, 232);
	assert_slot(&r[WINDOW_LAYOUT_ROLE_EQUALIZER], 550, 518, 550, 232);
	assert_slot(&r[WINDOW_LAYOUT_ROLE_PLAYLIST], 550, 750, 1100, 464);
	assert_slot(&r[WINDOW_LAYOUT_ROLE_COVER], 1100, 286, 550, 464);
}

static void test_forget_scale_drops_cached_target(void)
{
	WindowRect workarea = { 0, 0, 2000, 1400 };
	WindowRect old[4], shown[4];
	gboolean present[4], out_present[4];
	gint w2[4] = { 550, 550, 1100, 550 };
	gint h2[4] = { 232, 232, 464, 464 };

	window_layout_reset();
	base_scale_one(old, present);
	present[3] = TRUE;
	old[3] = (WindowRect) { 800, 100, 275, 232 };
	window_layout_sync(1, old, present);
	window_layout_plan_scale(1, 2, old, present, w2, h2, &workarea,
				 shown, out_present);
	g_assert_true(window_layout_state_valid(2));
	window_layout_forget_scale(2);
	g_assert_false(window_layout_state_valid(2));
	g_assert_false(window_layout_load_shown(2, shown, out_present));
	g_assert_true(window_layout_state_valid(1));
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/window-layout/fit-shifts-groups-minimally",
			test_fit_shifts_groups_minimally);
	g_test_add_func("/window-layout/fit-uses-group-workarea",
			test_fit_uses_group_workarea);
	g_test_add_func("/window-layout/fit-oversized-keeps-upper-left",
			test_fit_oversized_keeps_upper_left);
	g_test_add_func("/window-layout/scale-fit-restores-original",
			test_scale_fit_restores_original_on_return);
	g_test_add_func("/window-layout/move-at-enlarged-replaces-original",
			test_move_at_enlarged_replaces_original);
	g_test_add_func("/window-layout/resize-keeps-adjustment-temporary",
			test_resize_keeps_temporary_adjustment_temporary);
	g_test_add_func("/window-layout/persists-desired-and-shown",
			test_layout_persists_desired_and_shown);
	g_test_add_func("/window-layout/default-slots-first-run-geometry",
			test_default_slots_match_first_run_geometry);
	g_test_add_func("/window-layout/default-slots-clamp-small-workarea",
			test_default_slots_clamp_small_workarea);
	g_test_add_func("/window-layout/default-slots-keep-hidden-slot",
			test_default_slots_keep_hidden_slot_open);
	g_test_add_func("/window-layout/forget-scale-drops-cached-target",
			test_forget_scale_drops_cached_target);
	return g_test_run();
}
