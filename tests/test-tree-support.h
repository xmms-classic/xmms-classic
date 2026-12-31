#ifndef XMMS_TEST_TREE_SUPPORT_H
#define XMMS_TEST_TREE_SUPPORT_H

#include <glib.h>
#include <glib/gstdio.h>
#include <sys/stat.h>

static void test_remove_tree(const gchar *path)
{
	GStatBuf statbuf;
	GDir *dir;
	const gchar *name;

	if (g_lstat(path, &statbuf) == 0 && S_ISLNK(statbuf.st_mode))
	{
		g_unlink(path);
		return;
	}
	dir = g_dir_open(path, 0, NULL);
	if (!dir)
	{
		g_unlink(path);
		return;
	}
	while ((name = g_dir_read_name(dir)) != NULL)
	{
		gchar *child = g_build_filename(path, name, NULL);

		test_remove_tree(child);
		g_free(child);
	}
	g_dir_close(dir);
	g_rmdir(path);
}

#endif
