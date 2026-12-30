/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef VIS_CHRISTMAS_PRESSURE_H
#define VIS_CHRISTMAS_PRESSURE_H

#include "vis-trace-check.h"
#include <X11/Xlib.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <string.h>
#include <unistd.h>

#define VIS_TEST_FRAME_TIMES_ENV "XMMS_SANTA_DJ_TEST_FRAME_TIMES"

static void vis_pressure_write(const gchar *path, gint64 callback_us,
			       gint64 interval_us)
{
	gchar *tmp = g_strconcat(path, ".tmp", NULL);
	gchar *contents = g_strdup_printf("%lld %lld\n",
					  (long long) callback_us,
					  (long long) interval_us);
	gboolean written = g_file_set_contents(tmp, contents, -1, NULL);

	g_assert_true(written);
	g_assert_cmpint(g_rename(tmp, path), ==, 0);
	g_free(contents);
	g_free(tmp);
}

static guint vis_pressure_count(const gchar *path, const gchar *stage,
				const gchar *detail)
{
	g_autofree gchar *text = NULL;
	g_autofree gchar *needle = detail ?
		g_strdup_printf("\"stage\":\"%s\",\"detail\":\"%s\"",
				stage, detail) :
		g_strdup_printf("\"stage\":\"%s\"", stage);
	const gchar *cursor;
	guint count = 0;
	gboolean read_ok;

	read_ok = g_file_get_contents(path, &text, NULL, NULL);
	g_assert_true(read_ok);
	cursor = text;
	while ((cursor = strstr(cursor, needle)) != NULL)
	{
		count++;
		cursor += strlen(needle);
	}
	return count;
}

static gboolean vis_pressure_wait(const gchar *path, const gchar *stage,
				  const gchar *detail, guint previous,
				  guint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		(gint64) timeout_ms * G_TIME_SPAN_MILLISECOND;

	while (g_get_monotonic_time() < deadline)
	{
		if (vis_pressure_count(path, stage, detail) > previous)
			return TRUE;
		g_usleep(10000);
	}
	return vis_pressure_count(path, stage, detail) > previous;
}

static gboolean vis_pressure_is_full(const gchar *path)
{
	g_autofree gchar *text = NULL;
	const gchar *needle = "\"stage\":\"vis.santa.quality\",\"detail\":\"";
	const gchar *cursor;
	const gchar *last = NULL;
	gboolean read_ok;

	read_ok = g_file_get_contents(path, &text, NULL, NULL);
	g_assert_true(read_ok);
	cursor = text;
	while ((cursor = strstr(cursor, needle)) != NULL)
	{
		last = cursor + strlen(needle);
		cursor = last;
	}
	return last && g_str_has_prefix(last, "full");
}

static void vis_pressure_wait_full(const gchar *path, guint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		(gint64) timeout_ms * G_TIME_SPAN_MILLISECOND;

	while (g_get_monotonic_time() < deadline)
	{
		if (vis_pressure_is_full(path))
			return;
		g_usleep(10000);
	}
	g_assert_true(vis_pressure_is_full(path));
}

static void vis_pressure_exercise(Display *display, Window window,
				  TestVisServer *server,
				  const gchar *trace_path,
				  const gchar *control_path,
				  gboolean model)
{
	guint full;
	guint reduced;
	guint deferred;
	guint uploads;
	guint titles;
	guint resizes;

	vis_pressure_write(control_path, 1000, 1000);
	vis_pressure_wait_full(trace_path, 5000);
	full = vis_pressure_count(trace_path, "vis.santa.quality", "full");
	reduced = vis_pressure_count(trace_path, "vis.santa.quality",
				     "reduced");
	deferred = vis_pressure_count(trace_path,
				       "vis.santa.title-deferred", NULL);
	uploads = vis_trace_count(trace_path, "vis.gl.ticker-upload");
	titles = vis_trace_count(trace_path, "vis.title-changed");
	resizes = vis_trace_count(trace_path, "vis.resize");

	vis_pressure_write(control_path, 1000, 40000);
	g_assert_true(vis_pressure_wait(trace_path, "vis.santa.quality",
					"reduced", reduced, 5000));
	if (model)
	{
		test_vis_server_set_stream_title(server, 7, "Pressure Song");
		g_assert_true(vis_trace_wait_increase(trace_path,
						     "vis.title-changed",
						     titles, 2000));
		g_assert_true(vis_pressure_wait(trace_path,
						"vis.santa.title-deferred",
						NULL, deferred, 2000));
		g_assert_cmpuint(vis_trace_count(trace_path,
						 "vis.gl.ticker-upload"),
				 ==, uploads);
	}
	XResizeWindow(display, window, 800, 600);
	XSync(display, False);
	g_assert_true(vis_trace_wait_increase(trace_path, "vis.resize",
					     resizes, 2000));
	if (model)
	{
		titles = vis_trace_count(trace_path, "vis.title-changed");
		test_vis_server_set_stream_title(server, 8, "Resize Song");
		g_assert_true(vis_trace_wait_increase(trace_path,
						     "vis.title-changed",
						     titles, 2000));
		g_assert_cmpuint(vis_trace_count(trace_path,
						 "vis.gl.ticker-upload"),
				 ==, uploads);
	}
	vis_pressure_write(control_path, 1000, 1000);
	g_assert_true(vis_pressure_wait(trace_path, "vis.santa.quality",
					"full", full, 5000));
	if (model)
		g_assert_true(vis_trace_wait_increase(trace_path,
						     "vis.gl.ticker-upload",
						     uploads, 3000));
}

#endif
