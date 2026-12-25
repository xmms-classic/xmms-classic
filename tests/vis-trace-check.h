#ifndef VIS_TRACE_CHECK_H
#define VIS_TRACE_CHECK_H

#include <glib/gstdio.h>
#include <string.h>

static gchar *vis_trace_setup(const gchar *dir, gboolean enabled)
{
	gchar *path = g_build_filename(dir, "vis.jsonl", NULL);

	g_unlink(path);
	g_setenv("XMMS_TRACE_FILE", path, TRUE);
	g_setenv("XMMS_TRACE_CORRELATION", "fixture", TRUE);
	g_setenv("XMMS_TRACE", enabled ? "1" : "0", TRUE);
	return path;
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
