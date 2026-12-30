/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 The XMMS Classic Authors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <glib.h>
#include <glib/gstdio.h>
#include <string.h>

#include "test-scale-seams-support.h"
#include "test-spawn-common.h"
#include "ui-case-set.h"

static gchar *read_config_value(const gchar *runtime_dir,
				const gchar *key)
{
	gchar *path = g_build_filename(runtime_dir, ".xmms", "config", NULL);
	gchar *text = NULL;
	gchar **lines;
	gchar *result = NULL;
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

static gchar *wait_config_value(const gchar *runtime_dir, const gchar *key)
{
	gchar *value = NULL;
	gint i;

	for (i = 0; i < 400; i++)
	{
		value = read_config_value(runtime_dir, key);
		if (value)
			return value;
		g_usleep(20000);
	}
	g_assert_nonnull(value);
	return value;
}

static void assert_saved_int(const gchar *runtime_dir, const gchar *key,
			     gint expected)
{
	gchar *value = read_config_value(runtime_dir, key);
	gchar *end = NULL;
	glong got;

	g_assert_nonnull(value);
	got = g_ascii_strtoll(value, &end, 10);
	g_assert_true(end && *end == '\0');
	g_assert_cmpint(got, ==, expected);
	g_free(value);
}

static void assert_saved_bool(const gchar *runtime_dir, const gchar *key,
			      gboolean expected)
{
	gchar *value = read_config_value(runtime_dir, key);

	g_assert_cmpstr(value, ==, expected ? "TRUE" : "FALSE");
	g_free(value);
}

static void assert_no_conflict(Fixture *f)
{
	g_assert_cmpuint(test_find_mapped_window(
		f->display, DefaultRootWindow(f->display),
		"Configuration conflict"), ==, None);
	if (f->log_path)
	{
		gchar *log = NULL;

		if (g_file_get_contents(f->log_path, &log, NULL, NULL))
		{
			g_assert_null(strstr(log, "Shared setting conflict"));
			g_free(log);
		}
	}
}

static void wait_main_size(Fixture *f, gint width, gint height)
{
	Box box;
	gint i;

	for (i = 0; i < 250; i++)
	{
		measure_window(f->display, f->wins[MAIN_BOX], &box);
		if (box.width == width && box.height == height &&
		    box.viewable)
			return;
		g_usleep(20000);
	}
	measure_window(f->display, f->wins[MAIN_BOX], &box);
	g_assert_cmpint(box.width, ==, width);
	g_assert_cmpint(box.height, ==, height);
}

static Box wait_fresh_layout(Fixture *f)
{
	Box boxes[4];
	gchar *value;
	gint i;

	value = wait_config_value(f->runtime_dir, "window_scale");
	g_free(value);
	for (i = 0; i < 4; i++)
		measure_window(f->display, f->wins[i], &boxes[i]);
	assert_no_conflict(f);
	return boxes[MAIN_BOX];
}

static void test_fresh_profile_restart_and_enlarge(void)
{
	Fixture f;
	Box main_box;
	Box boxes[4];

	start_fresh_fixture(&f, TRUE);
	main_box = wait_fresh_layout(&f);
	measure_window(f.display, f.wins[MAIN_BOX], &boxes[MAIN_BOX]);
	measure_window(f.display, f.wins[EQ_BOX], &boxes[EQ_BOX]);
	measure_window(f.display, f.wins[CVR_BOX], &boxes[CVR_BOX]);
	measure_window(f.display, f.wins[PL_BOX], &boxes[PL_BOX]);
	assert_saved_bool(f.runtime_dir, "doublesize", FALSE);
	assert_saved_bool(f.runtime_dir, "skin_enlarge", TRUE);
	assert_saved_int(f.runtime_dir, "window_scale", 2);
	quit_fixture(&f);
	assert_saved_int(f.runtime_dir, "player_x", main_box.x);
	assert_saved_int(f.runtime_dir, "player_y", main_box.y);

	restart_fixture(&f, TRUE);
	wait_boxes(&f, boxes);
	assert_no_conflict(&f);
	send_scale_toggle_key(&f);
	wait_main_size(&f, 275, 116);
	quit_fixture(&f);
	assert_saved_bool(f.runtime_dir, "doublesize", FALSE);
	assert_saved_bool(f.runtime_dir, "skin_enlarge", FALSE);
	assert_saved_int(f.runtime_dir, "window_scale", 1);

	restart_fixture(&f, TRUE);
	wait_main_size(&f, 275, 116);
	assert_no_conflict(&f);
	stop_fixture(&f);
}

static void test_fresh_profile_autoscale_restart(void)
{
	Display *display;
	gchar *backup;
	Fixture f;
	Box boxes[4];

	display = XOpenDisplay(NULL);
	g_assert_nonnull(display);
	backup = test_read_resource_manager(display);
	test_write_resource_manager(display, "Xft.dpi: 192\n");
	XCloseDisplay(display);

	start_fresh_fixture(&f, TRUE);
	wait_fresh_layout(&f);
	measure_window(f.display, f.wins[MAIN_BOX], &boxes[MAIN_BOX]);
	measure_window(f.display, f.wins[EQ_BOX], &boxes[EQ_BOX]);
	measure_window(f.display, f.wins[CVR_BOX], &boxes[CVR_BOX]);
	measure_window(f.display, f.wins[PL_BOX], &boxes[PL_BOX]);
	g_assert_cmpint(boxes[MAIN_BOX].width, ==, 825);
	g_assert_cmpint(boxes[MAIN_BOX].height, ==, 348);
	assert_saved_bool(f.runtime_dir, "doublesize", TRUE);
	assert_saved_bool(f.runtime_dir, "skin_enlarge", TRUE);
	assert_saved_int(f.runtime_dir, "window_scale", 3);
	quit_fixture(&f);

	restart_fixture(&f, TRUE);
	wait_boxes(&f, boxes);
	assert_no_conflict(&f);
	stop_fixture(&f);

	display = XOpenDisplay(NULL);
	g_assert_nonnull(display);
	test_write_resource_manager(display, backup);
	XCloseDisplay(display);
	g_free(backup);
}

void register_scale_layout_fresh_tests(void)
{
	g_test_add_func("/scale-layout/fresh-profile-restart-enlarge",
			test_fresh_profile_restart_and_enlarge);
	if (!ui_case_set_representative())
		g_test_add_func("/scale-layout/fresh-profile-autoscale-restart",
				test_fresh_profile_autoscale_restart);
}
