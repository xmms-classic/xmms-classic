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
#include "test-scale-seams-support.h"
#include "test-spawn-common.h"

static gchar *boxes_config(const Box b[4], gint scale, gboolean cover,
			   gboolean shaded_player)
{
	GString *s = g_string_new(NULL);

	g_string_append_printf(s,
		"[xmms]\n"
		"save_window_positions=TRUE\n"
		"snap_windows=FALSE\n"
		"snap_distance=10\n"
		"eq_doublesize_linked=TRUE\n"
		"player_x=%d\nplayer_y=%d\n"
		"equalizer_x=%d\nequalizer_y=%d\n"
		"playlist_x=%d\nplaylist_y=%d\n"
		"playlist_width=%d\nplaylist_height=%d\n"
		"player_visible=TRUE\nplaylist_visible=TRUE\n"
		"equalizer_visible=TRUE\n"
		"player_shaded=%s\n"
		"skin_scale=%d.0\nskin_autoscale=FALSE\n"
		"skin_enlarge=FALSE\nwindow_scale=%d\n",
		b[MAIN_BOX].x, b[MAIN_BOX].y,
		b[EQ_BOX].x, b[EQ_BOX].y,
		b[PL_BOX].x, b[PL_BOX].y,
		b[PL_BOX].width / scale, b[PL_BOX].height / scale,
		shaded_player ? "TRUE" : "FALSE", scale, scale);
	if (cover)
		g_string_append_printf(s,
			"enabled_gplugins=libcoverviewerxp.so\n"
			"[coverviewerxp]\n"
			"coverviewerxp_default_applied=TRUE\n"
			"auto_hide=FALSE\n"
			"window_x=%d\nwindow_y=%d\n"
			"window_width=%d\nwindow_height=%d\n",
			b[CVR_BOX].x, b[CVR_BOX].y,
			b[CVR_BOX].width / scale,
			b[CVR_BOX].height / scale);
	return g_string_free(s, FALSE);
}

static void test_edge_group_shifts_and_restores(void)
{
	Box old_boxes[4] = {
		{ 2250, 900, 275, 116, TRUE },
		{ 2250, 1016, 275, 116, TRUE },
		{ 0, 0, 0, 0, FALSE },
		{ 2250, 1132, 300, 232, TRUE },
	};
	Box new_boxes[4] = {
		{ 1960, 512, 550, 232, TRUE },
		{ 1960, 744, 550, 232, TRUE },
		{ 0, 0, 0, 0, FALSE },
		{ 1960, 976, 600, 464, TRUE },
	};
	gchar *config = boxes_config(old_boxes, 1, FALSE, FALSE);
	Fixture f;

	start_fixture(&f, config, FALSE);
	g_free(config);
	wait_boxes(&f, old_boxes);
	toggle_scale(&f, new_boxes);
	toggle_scale(&f, old_boxes);
	stop_fixture(&f);
}

static void test_oversized_group_allows_overflow(void)
{
	Box old_boxes[4] = {
		{ 100, 100, 275, 116, TRUE },
		{ 100, 216, 275, 116, TRUE },
		{ 0, 0, 0, 0, FALSE },
		{ 100, 332, 275, 550, TRUE },
	};
	Box new_boxes[4] = {
		{ 100, 100, 550, 232, TRUE },
		{ 100, 332, 550, 232, TRUE },
		{ 0, 0, 0, 0, FALSE },
		{ 100, 564, 550, 1100, TRUE },
	};
	gchar *config = boxes_config(old_boxes, 1, FALSE, FALSE);
	Fixture f;

	start_fixture(&f, config, FALSE);
	g_free(config);
	wait_boxes(&f, old_boxes);
	toggle_scale(&f, new_boxes);
	toggle_scale(&f, old_boxes);
	stop_fixture(&f);
}

static void test_detached_window_shifts_independently(void)
{
	Box old_boxes[4] = {
		{ 100, 100, 275, 116, TRUE },
		{ 100, 216, 275, 116, TRUE },
		{ 0, 0, 0, 0, FALSE },
		{ 2200, 1000, 300, 232, TRUE },
	};
	Box new_boxes[4] = {
		{ 100, 100, 550, 232, TRUE },
		{ 100, 332, 550, 232, TRUE },
		{ 0, 0, 0, 0, FALSE },
		{ 1960, 976, 600, 464, TRUE },
	};
	gchar *config = boxes_config(old_boxes, 1, FALSE, FALSE);
	Fixture f;

	start_fixture(&f, config, FALSE);
	g_free(config);
	wait_boxes(&f, old_boxes);
	toggle_scale(&f, new_boxes);
	toggle_scale(&f, old_boxes);
	stop_fixture(&f);
}

static void test_restart_while_enlarged_restores_baseline(void)
{
	Layout l = { 1, 2000, 950, TRUE, TRUE, TRUE, TRUE, TRUE, FALSE,
		     FALSE, 275, 232, 0 };
	Box old_boxes[4], new_boxes[4];
	Fixture f;

	start_fixture(&f, layout_config(&l), TRUE);
	expected_layout(&l, 1, old_boxes);
	expected_layout(&l, 2, new_boxes);
	new_boxes[MAIN_BOX].x -= 540;
	new_boxes[MAIN_BOX].y -= 438;
	new_boxes[EQ_BOX].x -= 540;
	new_boxes[EQ_BOX].y -= 438;
	new_boxes[PL_BOX].x -= 540;
	new_boxes[PL_BOX].y -= 438;
	new_boxes[CVR_BOX].x -= 540;
	new_boxes[CVR_BOX].y -= 438;
	wait_boxes(&f, old_boxes);
	toggle_scale(&f, new_boxes);
	quit_fixture(&f);
	restart_fixture(&f, TRUE);
	wait_boxes(&f, new_boxes);
	toggle_scale(&f, old_boxes);
	stop_fixture(&f);
}

static void test_shaded_restart_restores_baseline(void)
{
	Box old_boxes[4] = {
		{ 40, 1000, 275, 14, TRUE },
		{ 40, 1014, 275, 116, TRUE },
		{ 0, 0, 0, 0, FALSE },
		{ 40, 1130, 300, 232, TRUE },
	};
	Box new_boxes[4] = {
		{ 40, 716, 550, 28, TRUE },
		{ 40, 744, 550, 232, TRUE },
		{ 0, 0, 0, 0, FALSE },
		{ 40, 976, 600, 464, TRUE },
	};
	gchar *config = boxes_config(old_boxes, 1, FALSE, TRUE);
	Fixture f;

	start_fixture(&f, config, FALSE);
	g_free(config);
	wait_boxes(&f, old_boxes);
	toggle_scale(&f, new_boxes);
	quit_fixture(&f);
	restart_fixture(&f, FALSE);
	wait_boxes(&f, new_boxes);
	toggle_scale(&f, old_boxes);
	stop_fixture(&f);
}

static void drag_pointer(Fixture *f, const Box *box, gint dx, gint dy)
{
	test_fake_pointer(f->display, box->x + 60, box->y + 7);
	g_usleep(120000);
	test_fake_button(f->display, 1, TRUE);
	g_usleep(120000);
	test_fake_pointer(f->display, box->x + 60 + dx, box->y + 7 + dy);
	g_usleep(150000);
	test_fake_button(f->display, 1, FALSE);
}

static void test_move_while_enlarged_replaces_original(void)
{
	Box old_boxes[4] = {
		{ 100, 100, 275, 116, TRUE },
		{ 100, 216, 275, 116, TRUE },
		{ 0, 0, 0, 0, FALSE },
		{ 100, 332, 300, 232, TRUE },
	};
	Box enlarged[4] = {
		{ 100, 100, 550, 232, TRUE },
		{ 100, 332, 550, 232, TRUE },
		{ 0, 0, 0, 0, FALSE },
		{ 100, 564, 600, 464, TRUE },
	};
	Box moved[4] = {
		{ 200, 150, 550, 232, TRUE },
		{ 200, 382, 550, 232, TRUE },
		{ 0, 0, 0, 0, FALSE },
		{ 200, 614, 600, 464, TRUE },
	};
	Box baseline[4] = {
		{ 200, 150, 275, 116, TRUE },
		{ 200, 266, 275, 116, TRUE },
		{ 0, 0, 0, 0, FALSE },
		{ 200, 382, 300, 232, TRUE },
	};
	gchar *config = boxes_config(old_boxes, 1, FALSE, FALSE);
	Fixture f;

	start_fixture(&f, config, FALSE);
	g_free(config);
	wait_boxes(&f, old_boxes);
	toggle_scale(&f, enlarged);
	drag_pointer(&f, &enlarged[MAIN_BOX], 100, 50);
	wait_boxes(&f, moved);
	quit_fixture(&f);
	restart_fixture(&f, FALSE);
	wait_boxes(&f, moved);
	toggle_scale(&f, baseline);
	stop_fixture(&f);
}

static void test_resize_while_enlarged_keeps_adjustment_temporary(void)
{
	Box old_boxes[4] = {
		{ 100, 100, 275, 116, TRUE },
		{ 100, 216, 275, 116, TRUE },
		{ 0, 0, 0, 0, FALSE },
		{ 2200, 1000, 300, 232, TRUE },
	};
	Box enlarged[4] = {
		{ 100, 100, 550, 232, TRUE },
		{ 100, 332, 550, 232, TRUE },
		{ 0, 0, 0, 0, FALSE },
		{ 1960, 976, 600, 464, TRUE },
	};
	Box resized[4] = {
		{ 100, 100, 550, 232, TRUE },
		{ 100, 332, 550, 232, TRUE },
		{ 0, 0, 0, 0, FALSE },
		{ 1960, 976, 550, 464, TRUE },
	};
	Box baseline[4] = {
		{ 100, 100, 275, 116, TRUE },
		{ 100, 216, 275, 116, TRUE },
		{ 0, 0, 0, 0, FALSE },
		{ 2200, 1000, 275, 232, TRUE },
	};
	gchar *config = boxes_config(old_boxes, 1, FALSE, FALSE);
	Fixture f;
	Box box;

	start_fixture(&f, config, FALSE);
	g_free(config);
	wait_boxes(&f, old_boxes);
	toggle_scale(&f, enlarged);
	measure_window(f.display, f.wins[PL_BOX], &box);
	test_fake_pointer(f.display, box.x + box.width - 12,
			  box.y + box.height - 12);
	g_usleep(80000);
	test_fake_button(f.display, 1, TRUE);
	g_usleep(80000);
	test_fake_pointer(f.display, box.x + box.width - 12 - 50,
			  box.y + box.height - 12);
	g_usleep(150000);
	test_fake_button(f.display, 1, FALSE);
	wait_boxes(&f, resized);
	quit_fixture(&f);
	restart_fixture(&f, FALSE);
	wait_boxes(&f, resized);
	toggle_scale(&f, baseline);
	stop_fixture(&f);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_unsetenv("XMMS_SOCKET_ABSTRACT");
	g_unsetenv("WAYLAND_DISPLAY");
	g_unsetenv("XMMS_USER_DIR");
	g_test_add_func("/scale-layout/edge-group-shifts-and-restores",
			test_edge_group_shifts_and_restores);
	g_test_add_func("/scale-layout/oversized-group-allows-overflow",
			test_oversized_group_allows_overflow);
	g_test_add_func("/scale-layout/detached-window-shifts-independently",
			test_detached_window_shifts_independently);
	g_test_add_func("/scale-layout/restart-enlarged-restores-baseline",
			test_restart_while_enlarged_restores_baseline);
	g_test_add_func("/scale-layout/shaded-restart-restores-baseline",
			test_shaded_restart_restores_baseline);
	g_test_add_func("/scale-layout/move-enlarged-replaces-original",
			test_move_while_enlarged_replaces_original);
	g_test_add_func("/scale-layout/resize-enlarged-keeps-adjustment",
			test_resize_while_enlarged_keeps_adjustment_temporary);
	return g_test_run();
}
