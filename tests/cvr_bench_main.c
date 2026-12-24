/* Standalone main for the Meson CoverViewerXP resize benchmark.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include "cvr_resize_bench.h"

#include <glib.h>
#include <glib/gstdio.h>

static void remove_tree(const gchar *path)
{
	GDir *dir = g_dir_open(path, 0, NULL);
	const gchar *name;

	if (dir)
	{
		while ((name = g_dir_read_name(dir)))
		{
			gchar *child = g_build_filename(path, name, NULL);

			if (g_file_test(child, G_FILE_TEST_IS_DIR))
				remove_tree(child);
			else
				g_remove(child);
			g_free(child);
		}
		g_dir_close(dir);
	}
	g_rmdir(path);
}

int main(int argc, char **argv)
{
	gchar *dir = g_dir_make_tmp("cvr-bench-XXXXXX", NULL);
	gdouble ms = 0.0;

	(void) argc;
	(void) argv;
	g_assert_nonnull(dir);
	g_setenv("XMMS_USER_DIR", dir, TRUE);
	cvr_bench_run_resize_sequence(96, 3000, &ms);
	g_print("cvr-resize-bench: steps=96 cover=3000x3000 elapsed_ms=%.3f\n", ms);
	remove_tree(dir);
	g_free(dir);
	return 0;
}
