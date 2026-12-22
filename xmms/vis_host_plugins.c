/*  XMMS - Cross-platform multimedia player
 *
 *  Registry of installed vis host plugins. The core dlopens each vis
 *  client module found in the plugin directories, reads its descriptor
 *  through the shared vis client library, and lists the accepted ones
 *  for the control protocol. The descriptors' strings are copied out
 *  and the modules are closed again: nothing from them ever runs in
 *  the core, because the vis client host owns the module lifecycle
 *  (ADR 0007).
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "vis_host_plugins.h"

#include <gmodule.h>
#include <string.h>

#include "libxmms/visclient.h"
#include "libxmms/xmms_paths.h"

static GList *entries;

static gint entry_compare(gconstpointer a, gconstpointer b)
{
	const VisHostPluginEntry *ap = a, *bp = b;

	return strcasecmp(ap->description, bp->description);
}

static void entry_free(gpointer data)
{
	VisHostPluginEntry *entry = data;

	g_free(entry->path);
	g_free(entry->description);
	g_free(entry);
}

static gboolean path_basename_seen(const gchar *path)
{
	const gchar *base = strrchr(path, '/');
	GList *node;

	base = base ? base + 1 : path;
	for (node = entries; node; node = node->next)
	{
		VisHostPluginEntry *entry = node->data;
		const gchar *entry_base = strrchr(entry->path, '/');

		entry_base = entry_base ? entry_base + 1 : entry->path;
		if (!strcmp(base, entry_base))
			return TRUE;
	}
	return FALSE;
}

static void add_module(const gchar *path)
{
	GModule *module = NULL;
	GError *error = NULL;
	const XmmsVisClient *info;
	VisHostPluginEntry *entry;

	if (path_basename_seen(path))
		return;
	info = xmms_vis_client_module_open(path, &module, &error);
	if (!info)
	{
		/* One bad module must not stop the scan. */
		g_error_free(error);
		return;
	}
	entry = g_new0(VisHostPluginEntry, 1);
	entry->path = g_strdup(path);
	entry->description = g_strdup(info->description);
	entry->configurable = xmms_vis_client_has_configure(info);
	entry->aboutable = xmms_vis_client_has_about(info);
	g_module_close(module);
	entries = g_list_insert_sorted(entries, entry, entry_compare);
}

static void scan_dir(const gchar *dirname)
{
	GDir *dir = g_dir_open(dirname, 0, NULL);
	const gchar *name;

	if (!dir)
		return;
	while ((name = g_dir_read_name(dir)))
	{
		gchar *path;

		if (!strcmp(name, ".") || !strcmp(name, ".."))
			continue;
		path = g_build_filename(dirname, name, NULL);
		add_module(path);
		g_free(path);
	}
	g_dir_close(dir);
}

#if defined(BUILD_PLUGIN_DIR) && !defined(XMMS_PORTABLE)
/* The build tree lays vis host plugins out as
 * vis/plugins/<plugin>/.libs, mirroring how pluginenum.c scans the rest
 * of the tree. */
static void scan_build_tree(void)
{
	GDir *dir = g_dir_open(BUILD_PLUGIN_DIR "/vis/plugins", 0, NULL);
	const gchar *name;

	if (!dir)
		return;
	while ((name = g_dir_read_name(dir)))
	{
		gchar *libs;

		if (!strcmp(name, ".") || !strcmp(name, ".."))
			continue;
		libs = g_build_filename(BUILD_PLUGIN_DIR, "vis", "plugins",
					name, ".libs", NULL);
		scan_dir(libs);
		g_free(libs);
	}
	g_dir_close(dir);
}
#endif

void vis_host_plugins_scan(void)
{
	const gchar *plugin_dir = XMMS_PLUGIN_DIR;
	gchar *vis_dir;

	g_list_free_full(entries, entry_free);
	entries = NULL;

#ifndef DISABLE_USER_PLUGIN_DIR
	{
		gchar *dir = xmms_user_path("Plugins/VisClient");

		scan_dir(dir);
		g_free(dir);
	}
#endif
#ifndef XMMS_PORTABLE
#ifdef DEV_PLUGIN_DIR
	{
		gchar *dir = g_build_filename(XMMS_DEV_PLUGIN_DIR, "VisClient",
					      NULL);

		scan_dir(dir);
		g_free(dir);
	}
#endif
#ifdef BUILD_PLUGIN_DIR
	/* Same gate as pluginenum.c: the build tree only counts when the
	 * install prefix does not. */
	if (!g_file_test(plugin_dir, G_FILE_TEST_IS_DIR))
		scan_build_tree();
#endif
#endif
	vis_dir = g_build_filename(plugin_dir, "VisClient", NULL);
	scan_dir(vis_dir);
	g_free(vis_dir);
}

GList *vis_host_plugins_list(void)
{
	return entries;
}
