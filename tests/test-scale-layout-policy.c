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
#include <glib/gstdio.h>
#include <unistd.h>

#include "test-scale-seams-support.h"
#include "test-sync-gate-support.h"
#include "test-spawn-common.h"

static gchar *policy_config(const Box boxes[4], gint boxes_scale,
			    const gchar *scale_lines, gboolean cover)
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
		"%s",
		boxes[MAIN_BOX].x, boxes[MAIN_BOX].y,
		boxes[EQ_BOX].x, boxes[EQ_BOX].y,
		boxes[PL_BOX].x, boxes[PL_BOX].y,
		boxes[PL_BOX].width / boxes_scale,
		boxes[PL_BOX].height / boxes_scale,
		scale_lines);
	if (cover)
		g_string_append_printf(s,
			"enabled_gplugins=libcoverviewerxp.so\n"
			"[coverviewerxp]\n"
			"coverviewerxp_default_applied=TRUE\n"
			"auto_hide=FALSE\n"
			"window_x=%d\nwindow_y=%d\n"
			"window_width=%d\nwindow_height=%d\n",
			boxes[CVR_BOX].x, boxes[CVR_BOX].y,
			boxes[CVR_BOX].width / boxes_scale,
			boxes[CVR_BOX].height / boxes_scale);
	return g_string_free(s, FALSE);
}

static gchar *read_config_value(const Fixture *f, const gchar *key)
{
	gchar *path = g_build_filename(f->runtime_dir, ".xmms", "config", NULL);
	gchar *text = NULL, **lines = NULL, *result = NULL;
	gchar *prefix = g_strdup_printf("%s=", key);
	gboolean in_xmms = FALSE;
	guint i;

	if (!g_file_get_contents(path, &text, NULL, NULL))
	{
		g_free(prefix);
		g_free(path);
		return NULL;
	}
	g_free(path);
	lines = g_strsplit(text, "\n", -1);
	for (i = 0; lines[i]; i++)
	{
		gchar *line = g_strstrip(lines[i]);

		if (*line == '[')
		{
			in_xmms = g_strcmp0(line, "[xmms]") == 0;
			continue;
		}
		if (in_xmms && g_str_has_prefix(line, prefix))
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

static void assert_saved_string(const Fixture *f, const gchar *key,
				const gchar *expected)
{
	gchar *value = read_config_value(f, key);

	g_assert_cmpstr(value, ==, expected);
	g_free(value);
}

static void test_explicit_override_enlarge_and_restore(void)
{
	Layout l = { 2, 300, 200, TRUE, TRUE, TRUE, TRUE, TRUE, FALSE,
		     FALSE, 300, 232, 0, 575 };
	Box old_boxes[4], enlarged[4];
	gchar *config, *fifo1, *fifo2, *stale;
	gint writer1, writer2;
	Fixture f;

	expected_layout(&l, 2, old_boxes);
	expected_enlarged_default(3, TRUE, FALSE, enlarged);
	config = policy_config(old_boxes, 2,
		"skin_scale=1.5\nskin_autoscale=TRUE\n"
		"skin_enlarge=FALSE\nwindow_scale=2\n", TRUE);
	start_fixture(&f, config, TRUE);
	g_free(config);
	wait_boxes(&f, old_boxes);
	install_sync_gate(&f, "gate1", &fifo1);
	writer1 = open_sync_gate_writer(fifo1);
	g_assert_cmpint(writer1, >=, 0);
	toggle_scale(&f, enlarged);
	toggle_scale(&f, old_boxes);
	install_sync_gate(&f, "gate2", &fifo2);
	stale = sync_gate_payload(TRUE);
	write_sync_gate(writer1, stale);
	close(writer1);
	g_free(stale);
	writer2 = open_sync_gate_writer(fifo2);
	g_assert_cmpint(writer2, >=, 0);
	{
		gchar *sync_path = g_build_filename(f.runtime_dir, ".xmms",
						    "config.sync", NULL);

		g_remove(sync_path);
		g_free(sync_path);
	}
	close(writer2);
	g_free(fifo1);
	g_free(fifo2);
	quit_fixture(&f);
	assert_saved_string(&f, "skin_scale", "1.5");
	assert_saved_string(&f, "skin_autoscale", "TRUE");
	assert_saved_string(&f, "skin_enlarge", "FALSE");
	assert_saved_string(&f, "window_scale", "2");
	restart_fixture(&f, TRUE);
	wait_boxes(&f, old_boxes);
	assert_saved_string(&f, "skin_scale", "1.5");
	assert_saved_string(&f, "skin_autoscale", "TRUE");
	assert_saved_string(&f, "skin_enlarge", "FALSE");
	assert_saved_string(&f, "window_scale", "2");
	stop_fixture(&f);
}

static void test_legacy_opt_out_baseline_and_restore(void)
{
	Layout l = { 2, 300, 200, TRUE, TRUE, TRUE, TRUE, TRUE, FALSE,
		     FALSE, 300, 232, 0, 575 };
	Box old_boxes[4], enlarged[4];
	gchar *config;
	Fixture f;

	expected_layout(&l, 2, old_boxes);
	expected_enlarged_default(3, TRUE, FALSE, enlarged);
	config = policy_config(old_boxes, 2,
		"skin_scale=0\nskin_autoscale=FALSE\ndoublesize=TRUE\n"
		"skin_enlarge=FALSE\nwindow_scale=2\n", TRUE);
	start_fixture(&f, config, TRUE);
	g_free(config);
	wait_boxes(&f, old_boxes);
	toggle_scale(&f, enlarged);
	toggle_scale(&f, old_boxes);
	quit_fixture(&f);
	assert_saved_string(&f, "skin_scale", "0");
	assert_saved_string(&f, "skin_autoscale", "FALSE");
	assert_saved_string(&f, "doublesize", "TRUE");
	assert_saved_string(&f, "skin_enlarge", "FALSE");
	assert_saved_string(&f, "window_scale", "2");
	restart_fixture(&f, TRUE);
	wait_boxes(&f, old_boxes);
	stop_fixture(&f);
}

static void test_triple_baseline_toggle_is_ignored(void)
{
	Layout l = { 3, 450, 20, TRUE, TRUE, TRUE, TRUE, TRUE, FALSE,
		     FALSE, 300, 232, 0, 575 };
	Box boxes[4];
	gchar *config;
	Fixture f;

	expected_layout(&l, 3, boxes);
	config = policy_config(boxes, 3,
		"skin_scale=3.0\nskin_autoscale=FALSE\n"
		"skin_enlarge=FALSE\nwindow_scale=3\n", TRUE);
	start_fixture(&f, config, TRUE);
	g_free(config);
	wait_boxes(&f, boxes);
	send_scale_toggle_key(&f);
	g_usleep(250000);
	assert_boxes(&f, boxes);
	quit_fixture(&f);
	assert_saved_string(&f, "skin_scale", "3");
	assert_saved_string(&f, "doublesize", "TRUE");
	assert_saved_string(&f, "skin_enlarge", "FALSE");
	assert_saved_string(&f, "window_scale", "3");
	stop_fixture(&f);
}

void register_scale_layout_policy_representative_tests(void);
void register_scale_layout_policy_representative_tests(void)
{
	g_test_add_func("/scale-layout/explicit-override-enlarge-restore",
			test_explicit_override_enlarge_and_restore);
}

void register_scale_layout_policy_tests(void);
void register_scale_layout_policy_tests(void)
{
	register_scale_layout_policy_representative_tests();
	g_test_add_func("/scale-layout/legacy-opt-out-enlarge-restore",
			test_legacy_opt_out_baseline_and_restore);
	g_test_add_func("/scale-layout/triple-baseline-toggle-ignored",
			test_triple_baseline_toggle_is_ignored);
}
