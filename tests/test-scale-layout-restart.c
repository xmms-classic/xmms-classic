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
#include "ui-case-set.h"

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

static void default_boxes(gint scale, gboolean cover, Box out[4])
{
	expected_enlarged_default(scale, TRUE, FALSE, out);
	if (!cover)
		out[CVR_BOX] = (Box) { 0, 0, 0, 0, FALSE };
}

static gchar *read_config_value(const gchar *runtime_dir,
				const gchar *section, const gchar *key)
{
	gchar *path = g_build_filename(runtime_dir, ".xmms", "config", NULL);
	gchar *text = NULL, **lines = NULL, *result = NULL;
	gchar *prefix;
	gboolean in_section = FALSE;
	guint i;

	{
		gboolean read_ok = g_file_get_contents(path, &text, NULL, NULL);

		g_assert_true(read_ok);
	}
	g_free(path);
	prefix = g_strdup_printf("%s=", key);
	lines = g_strsplit(text, "\n", -1);
	for (i = 0; lines[i]; i++)
	{
		gchar *line = g_strstrip(lines[i]);

		if (*line == '[')
		{
			in_section = g_strcmp0(line, section) == 0;
			continue;
		}
		if (in_section && g_str_has_prefix(line, prefix))
		{
			result = g_strdup(line + strlen(prefix));
			break;
		}
	}
	g_strfreev(lines);
	g_free(prefix);
	g_free(text);
	return result;
}

static void assert_config_int(Fixture *f, const gchar *section,
			      const gchar *key, gint expected)
{
	gchar *value = read_config_value(f->runtime_dir, section, key);
	gchar *end = NULL;
	glong got;

	g_assert_nonnull(value);
	got = g_ascii_strtoll(value, &end, 10);
	g_assert_true(end && *end == '\0');
	g_assert_cmpint(got, ==, expected);
	g_free(value);
}

static void assert_config_true(Fixture *f, const gchar *section,
			       const gchar *key)
{
	gchar *value = read_config_value(f->runtime_dir, section, key);

	g_assert_cmpstr(value, ==, "TRUE");
	g_free(value);
}

static void wait_main_wh(Fixture *f, gint w, gint h)
{
	Box box;
	gint i;

	for (i = 0; i < 250; i++)
	{
		measure_window(f->display, f->wins[MAIN_BOX], &box);
		if (box.width == w && box.height == h && box.viewable)
			return;
		g_usleep(20000);
	}
	measure_window(f->display, f->wins[MAIN_BOX], &box);
	g_assert_cmpint(box.width, ==, w);
	g_assert_cmpint(box.height, ==, h);
}

static void test_edge_group_shifts_and_restores(void)
{
	Box old_boxes[4] = {
		{ 2250, 900, 275, 116, TRUE },
		{ 2250, 1016, 275, 116, TRUE },
		{ 0, 0, 0, 0, FALSE },
		{ 2250, 1132, 300, 232, TRUE },
	};
	Box new_boxes[4];
	gchar *config = boxes_config(old_boxes, 1, FALSE, FALSE);
	Fixture f;

	default_boxes(2, FALSE, new_boxes);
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
	Box new_boxes[4];
	gchar *config = boxes_config(old_boxes, 1, FALSE, FALSE);
	Fixture f;

	default_boxes(2, FALSE, new_boxes);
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
	Box new_boxes[4];
	gchar *config = boxes_config(old_boxes, 1, FALSE, FALSE);
	Fixture f;

	default_boxes(2, FALSE, new_boxes);
	start_fixture(&f, config, FALSE);
	g_free(config);
	wait_boxes(&f, old_boxes);
	toggle_scale(&f, new_boxes);
	toggle_scale(&f, old_boxes);
	stop_fixture(&f);
}

static void test_restart_while_enlarged_restores_baseline(void)
{
	Layout l = { 1, 300, 200, TRUE, TRUE, TRUE, TRUE, TRUE, FALSE,
		     FALSE, 300, 232, 0, 575 };
	Box old_boxes[4], def_boxes[4];
	Fixture f;

	expected_layout(&l, 1, old_boxes);
	default_boxes(2, TRUE, def_boxes);
	start_fixture(&f, layout_config(&l), TRUE);
	wait_boxes(&f, old_boxes);
	toggle_scale(&f, def_boxes);
	quit_fixture(&f);

	assert_config_int(&f, "[xmms]", "player_x", old_boxes[MAIN_BOX].x);
	assert_config_int(&f, "[xmms]", "player_y", old_boxes[MAIN_BOX].y);
	assert_config_int(&f, "[xmms]", "equalizer_x", old_boxes[EQ_BOX].x);
	assert_config_int(&f, "[xmms]", "playlist_x", old_boxes[PL_BOX].x);
	assert_config_int(&f, "[xmms]", "playlist_y", old_boxes[PL_BOX].y);
	assert_config_int(&f, "[xmms]", "playlist_width", 575);
	assert_config_int(&f, "[xmms]", "window_scale", 1);
	assert_config_true(&f, "[xmms]", "skin_enlarge");
	assert_config_int(&f, "[coverviewerxp]", "window_x",
			  old_boxes[CVR_BOX].x);
	assert_config_int(&f, "[coverviewerxp]", "window_y",
			  old_boxes[CVR_BOX].y);
	assert_config_int(&f, "[coverviewerxp]", "window_width", 300);
	assert_config_int(&f, "[coverviewerxp]", "window_height", 232);

	restart_fixture(&f, TRUE);
	wait_main_wh(&f, 550, 232);
	send_scale_toggle_key(&f);
	wait_main_wh(&f, 275, 116);
	toggle_scale(&f, def_boxes);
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
	Box new_boxes[4];
	gchar *config = boxes_config(old_boxes, 1, FALSE, TRUE);
	Fixture f;

	default_boxes(2, FALSE, new_boxes);
	new_boxes[MAIN_BOX].height = 28;
	start_fixture(&f, config, FALSE);
	g_free(config);
	wait_boxes(&f, old_boxes);
	toggle_scale(&f, new_boxes);
	quit_fixture(&f);
	assert_config_int(&f, "[xmms]", "player_x", 40);
	assert_config_int(&f, "[xmms]", "player_y", 1000);
	assert_config_int(&f, "[xmms]", "playlist_width", 300);
	assert_config_int(&f, "[xmms]", "window_scale", 1);

	restart_fixture(&f, FALSE);
	wait_main_wh(&f, 550, 28);
	send_scale_toggle_key(&f);
	wait_main_wh(&f, 275, 14);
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

static void test_move_while_enlarged_restores_baseline(void)
{
	Box old_boxes[4] = {
		{ 100, 100, 275, 116, TRUE },
		{ 100, 216, 275, 116, TRUE },
		{ 0, 0, 0, 0, FALSE },
		{ 100, 332, 300, 232, TRUE },
	};
	Box enlarged[4], moved[4];
	gchar *config = boxes_config(old_boxes, 1, FALSE, FALSE);
	Fixture f;
	gint i;

	default_boxes(2, FALSE, enlarged);
	memcpy(moved, enlarged, sizeof (moved));
	for (i = 0; i < 4; i++)
		if (moved[i].viewable)
		{
			moved[i].x += 100;
			moved[i].y += 50;
		}
	start_fixture(&f, config, FALSE);
	g_free(config);
	wait_boxes(&f, old_boxes);
	toggle_scale(&f, enlarged);
	drag_pointer(&f, &enlarged[MAIN_BOX], 100, 50);
	wait_boxes(&f, moved);
	toggle_scale(&f, old_boxes);
	stop_fixture(&f);
}

static void test_resize_while_enlarged_restores_baseline_size(void)
{
	Box old_boxes[4] = {
		{ 100, 100, 275, 116, TRUE },
		{ 100, 216, 275, 116, TRUE },
		{ 0, 0, 0, 0, FALSE },
		{ 100, 332, 300, 232, TRUE },
	};
	Box enlarged[4];
	gchar *config = boxes_config(old_boxes, 1, FALSE, FALSE);
	Fixture f;
	Box box;
	gint i;

	default_boxes(2, FALSE, enlarged);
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
	test_fake_pointer(f.display, box.x + box.width - 12 - 100,
			  box.y + box.height - 12);
	g_usleep(150000);
	test_fake_button(f.display, 1, FALSE);
	for (i = 0; i < 100; i++)
	{
		measure_window(f.display, f.wins[PL_BOX], &box);
		if (box.width != enlarged[PL_BOX].width)
			break;
		g_usleep(20000);
	}
	g_assert_cmpint(box.width, !=, enlarged[PL_BOX].width);
	toggle_scale(&f, old_boxes);
	stop_fixture(&f);
}

void register_scale_layout_fresh_tests(void);
void register_scale_layout_policy_representative_tests(void);
void register_scale_layout_policy_tests(void);

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_unsetenv("XMMS_SOCKET_ABSTRACT");
	g_unsetenv("WAYLAND_DISPLAY");
	g_unsetenv("XMMS_USER_DIR");
	g_test_message("ui-case-set=%s", ui_case_set_name());
	g_test_add_func("/scale-layout/edge-group-shifts-and-restores",
			test_edge_group_shifts_and_restores);
	if (!ui_case_set_representative())
	{
		g_test_add_func("/scale-layout/oversized-group-allows-overflow",
				test_oversized_group_allows_overflow);
		g_test_add_func("/scale-layout/detached-window-shifts-independently",
				test_detached_window_shifts_independently);
	}
	g_test_add_func("/scale-layout/restart-enlarged-restores-baseline",
			test_restart_while_enlarged_restores_baseline);
	if (!ui_case_set_representative())
		g_test_add_func("/scale-layout/shaded-restart-restores-baseline",
				test_shaded_restart_restores_baseline);
	g_test_add_func("/scale-layout/move-enlarged-restores-baseline",
			test_move_while_enlarged_restores_baseline);
	if (!ui_case_set_representative())
		g_test_add_func("/scale-layout/resize-enlarged-restores-size",
				test_resize_while_enlarged_restores_baseline_size);
	register_scale_layout_fresh_tests();
	if (ui_case_set_representative())
		register_scale_layout_policy_representative_tests();
	else
		register_scale_layout_policy_tests();
	return g_test_run();
}
