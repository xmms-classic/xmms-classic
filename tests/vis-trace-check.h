#ifndef VIS_TRACE_CHECK_H
#define VIS_TRACE_CHECK_H

#include <glib/gstdio.h>
#include <string.h>

static gchar *vis_test_make_dir(const gchar *name)
{
	const gchar *base = g_getenv("TMPDIR");
	gchar *path;

	if (!base || !*base)
		base = "/tmp";
	path = g_build_filename(base, name, NULL);
	g_assert_nonnull(g_mkdtemp(path));
	return path;
}

static gchar *vis_trace_setup(const gchar *dir, gboolean enabled)
{
	gchar *path = g_build_filename(dir, "vis.jsonl", NULL);

	g_unlink(path);
	g_setenv("XMMS_TRACE_FILE", path, TRUE);
	g_setenv("XMMS_TRACE_CORRELATION", "fixture", TRUE);
	g_setenv("XMMS_TRACE", enabled ? "1" : "0", TRUE);
	return path;
}

static guint vis_trace_count(const gchar *path, const gchar *stage)
{
	g_autofree gchar *text = NULL;
	const gchar *cursor;
	guint count = 0;
	gboolean read_ok;

	read_ok = g_file_get_contents(path, &text, NULL, NULL);
	g_assert_true(read_ok);
	cursor = text;
	while ((cursor = strstr(cursor, stage)) != NULL)
	{
		count++;
		cursor += strlen(stage);
	}
	return count;
}

static gboolean vis_trace_wait_increase(const gchar *path,
					const gchar *stage,
					guint previous, guint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		(gint64) timeout_ms * G_TIME_SPAN_MILLISECOND;

	while (g_get_monotonic_time() < deadline)
	{
		if (vis_trace_count(path, stage) > previous)
			return TRUE;
		g_usleep(10000);
	}
	return vis_trace_count(path, stage) > previous;
}

static void vis_trace_check(const gchar *path, const gchar *first,
			    const gchar *second)
{
	g_autofree gchar *text = NULL;
	const gchar *match;

	gboolean read_ok = g_file_get_contents(path, &text, NULL, NULL);
	g_assert_true(read_ok);
	match = strstr(text, first);
	g_assert_nonnull(match);
	g_assert_nonnull(strstr(match + strlen(first), second));
	g_assert_null(strstr(text, "Northern Lights"));
	g_auto(GStrv) lines = g_strsplit(text, "\n", -1);
	for (guint i = 0; lines[i] && *lines[i]; i++)
		g_assert_nonnull(strstr(lines[i], "\"corr\":\"fixture\""));
}
#endif
