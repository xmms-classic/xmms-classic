/*  XMMS - Cross-platform multimedia player
 *
 *  The player core's vis host plugin registry: scanning the vis client
 *  plugin directories, accepting exactly the modules the shared vis
 *  client library accepts, and listing the rest of the set even when a
 *  module is invalid.
 *
 *  GLib caches the home directory on first use, so main() installs one
 *  scratch HOME before any GLib call; the tests then share it and run
 *  in registration order.
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <glib.h>
#include <glib/gstdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../xmms/vis_host_plugins.h"

#ifndef SCAN_BUILD_DIR
#define SCAN_BUILD_DIR "vis-scan-plugins"
#endif

#ifndef SCAN_FIXTURE
#define SCAN_FIXTURE SCAN_BUILD_DIR "/home/.libs/libhome.so"
#endif

static gchar *scratch_home;

static VisHostPluginEntry *entry_with_description(GList *list,
						  const gchar *description)
{
	GList *node;

	for (node = list; node; node = node->next)
	{
		VisHostPluginEntry *entry = node->data;

		if (strcmp(entry->description, description) == 0)
			return entry;
	}
	return NULL;
}

static VisHostPluginEntry *entry_with_basename(GList *list,
					       const gchar *basename)
{
	GList *node;

	for (node = list; node; node = node->next)
	{
		VisHostPluginEntry *entry = node->data;
		const gchar *slash = strrchr(entry->path, '/');

		if (slash && strcmp(slash + 1, basename) == 0)
			return entry;
	}
	return NULL;
}

/* Runs first: the scratch home has no VisClient directory yet. */
static void test_scans_the_build_tree_sorted_and_skips_invalid(void)
{
	GList *plugins;
	VisHostPluginEntry *first;
	VisHostPluginEntry *second;
	VisHostPluginEntry *entry;

	vis_host_plugins_scan();
	plugins = vis_host_plugins_list();

	g_assert_cmpuint(g_list_length(plugins), ==, 2);
	first = g_list_nth_data(plugins, 0);
	second = g_list_nth_data(plugins, 1);
	g_assert_cmpstr(first->description, ==, "Alpha fixture visualizer");
	g_assert_cmpstr(second->description, ==, "Zulu fixture visualizer");
	g_assert_true(first->configurable);
	g_assert_true(first->aboutable);
	g_assert_true(second->configurable);
	g_assert_true(second->aboutable);

	/* Invalid descriptor, missing symbol, and a non-module file are
	 * skipped without stopping the scan. */
	g_assert_null(entry_with_description(plugins,
					     "Broken fixture visualizer"));
	entry = entry_with_basename(plugins, "libalpha.so");
	g_assert_nonnull(entry);
	g_assert_nonnull(strstr(entry->path, "vis/plugins/alpha/.libs/libalpha.so"));
	entry = entry_with_basename(plugins, "libzulu.so");
	g_assert_nonnull(entry);
	g_assert_nonnull(strstr(entry->path, "vis/plugins/zulu/.libs/libzulu.so"));
}

/* Runs second: installs a module into ~/.xmms/Plugins/VisClient and
 * expects it listed alongside the build-tree modules. */
static void test_scans_the_user_plugin_directory(void)
{
	gchar *dir = g_build_filename(scratch_home, ".xmms", "Plugins",
				      "VisClient", NULL);
	gchar *path;
	gint link_result;
	GList *plugins;
	VisHostPluginEntry *entry;

	g_mkdir_with_parents(dir, 0700);
	path = g_build_filename(dir, "libhome.so", NULL);
	/* dlopen follows symlinks; the module itself rides in the
	 * build-tree fixtures. */
	link_result = symlink(SCAN_FIXTURE, path);
	g_assert_cmpint(link_result, ==, 0);
	g_free(path);

	vis_host_plugins_scan();
	plugins = vis_host_plugins_list();
	g_assert_cmpuint(g_list_length(plugins), ==, 3);
	entry = entry_with_description(plugins, "Home fixture visualizer");
	g_assert_nonnull(entry);
	g_assert_nonnull(strstr(entry->path,
				"/.xmms/Plugins/VisClient/libhome.so"));

	g_free(dir);
}

int main(int argc, char **argv)
{
	scratch_home = g_dir_make_tmp("xmms-vis-scan-XXXXXX", NULL);
	g_assert_nonnull(scratch_home);
	g_setenv("HOME", scratch_home, TRUE);

	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/vis-host-plugins/build-tree",
			test_scans_the_build_tree_sorted_and_skips_invalid);
	g_test_add_func("/vis-host-plugins/user-directory",
			test_scans_the_user_plugin_directory);
	if (g_test_run() == 0)
	{
		gchar *link = g_build_filename(scratch_home, ".xmms",
					       "Plugins", "VisClient",
					       "libhome.so", NULL);
		gchar *dir = g_build_filename(scratch_home, ".xmms",
					      "Plugins", "VisClient", NULL);
		gchar *parent = g_build_filename(scratch_home, ".xmms",
						 "Plugins", NULL);
		gchar *grandparent = g_build_filename(scratch_home, ".xmms",
						      NULL);

		g_unlink(link);
		g_rmdir(dir);
		g_rmdir(parent);
		g_rmdir(grandparent);
		g_rmdir(scratch_home);
		g_free(link);
		g_free(dir);
		g_free(parent);
		g_free(grandparent);
	}
	g_free(scratch_home);
	return 0;
}
