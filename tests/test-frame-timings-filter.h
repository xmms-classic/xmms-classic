#ifndef TEST_FRAME_TIMINGS_FILTER_H
#define TEST_FRAME_TIMINGS_FILTER_H

#include <glib.h>
#include <string.h>

/* g_test_init makes this cosmetic GTK 4.23+ Gdk warning fatal; demote only it. */

static GLogWriterOutput test_frame_timings_writer(GLogLevelFlags log_level,
						  const GLogField *fields,
						  gsize n_fields,
						  gpointer user_data)
{
	gsize i;

	for (i = 0; i < n_fields; i++)
	{
		if (g_strcmp0(fields[i].key, "MESSAGE") != 0)
			continue;
		if (fields[i].length < 0 && fields[i].value &&
		    strstr(fields[i].value,
			   "gdk_frame_timings_submitted()"))
			return g_log_writer_standard_streams(log_level,
							     fields, n_fields,
							     user_data);
	}

	return g_log_writer_default(log_level, fields, n_fields, user_data);
}

static void test_ignore_frame_timings_warning(void)
{
	g_log_set_writer_func(test_frame_timings_writer, NULL, NULL);
}

#endif
