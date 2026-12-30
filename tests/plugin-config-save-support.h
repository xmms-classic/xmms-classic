/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef XMMS_TEST_PLUGIN_CONFIG_SAVE_SUPPORT_H
#define XMMS_TEST_PLUGIN_CONFIG_SAVE_SUPPORT_H

#include <glib.h>
#include <glib/gstdio.h>
#include <gmodule.h>
#include <gtk/gtk.h>

#include "libxmms/configfile.h"

static gchar *plugin_save_dir;
static gchar *plugin_save_config;

static void plugin_save_env_init(void)
{
	plugin_save_dir = g_dir_make_tmp("xmms-plugin-config-XXXXXX", NULL);
	g_assert_nonnull(plugin_save_dir);
	plugin_save_config = g_build_filename(plugin_save_dir, "config", NULL);
	g_setenv("XMMS_USER_DIR", plugin_save_dir, TRUE);
}

static void plugin_save_env_cleanup(void)
{
	gchar *sync = g_strconcat(plugin_save_config, ".sync", NULL);

	g_unlink(plugin_save_config);
	g_unlink(sync);
	g_rmdir(plugin_save_dir);
	g_free(sync);
	g_free(plugin_save_config);
	g_free(plugin_save_dir);
}

static void plugin_config_reset(const gchar *text)
{
	gchar *sync = g_strconcat(plugin_save_config, ".sync", NULL);

	gboolean written;

	g_unlink(plugin_save_config);
	g_unlink(sync);
	g_free(sync);
	written = g_file_set_contents(plugin_save_config, text, -1, NULL);
	g_assert_true(written);
	g_assert_cmpint(g_chmod(plugin_save_config, 0600), ==, 0);
}

static gchar *plugin_config_contents(void)
{
	gchar *contents = NULL;
	gboolean read_ok;

	read_ok = g_file_get_contents(plugin_save_config, &contents, NULL,
				      NULL);
	g_assert_true(read_ok);
	return contents;
}

static void plugin_config_assert_contents(const gchar *expected)
{
	gchar *contents = plugin_config_contents();

	g_assert_cmpstr(contents, ==, expected);
	g_free(contents);
}

static void plugin_config_assert_string(const gchar *section,
					const gchar *key,
					const gchar *expected)
{
	ConfigFile *cfg = xmms_cfg_open_file(plugin_save_config);
	gchar *value = NULL;

	g_assert_nonnull(cfg);
	g_assert_true(xmms_cfg_read_string(cfg, (gchar *) section,
					   (gchar *) key, &value));
	g_assert_cmpstr(value, ==, expected);
	g_free(value);
	xmms_cfg_free(cfg);
}

static void plugin_config_assert_missing(const gchar *section,
					 const gchar *key)
{
	ConfigFile *cfg = xmms_cfg_open_file(plugin_save_config);
	gchar *value = NULL;

	g_assert_nonnull(cfg);
	g_assert_false(xmms_cfg_read_string(cfg, (gchar *) section,
					    (gchar *) key, &value));
	g_assert_null(value);
	xmms_cfg_free(cfg);
}

static void plugin_config_interleave(const gchar *output_plugin)
{
	XmmsCfgChange changes[] = {
		{ "xmms", "outputplugin", output_plugin },
		{ "unrelated", "changed", "by-other-writer" },
		{ "plugin", "keep", "new" },
	};

	g_assert_true(xmms_cfg_apply_default_changes(
		changes, G_N_ELEMENTS(changes)));
}

static void plugin_config_assert_interleaved(const gchar *output_plugin)
{
	plugin_config_assert_string("xmms", "outputplugin", output_plugin);
	plugin_config_assert_string("unrelated", "changed", "by-other-writer");
	plugin_config_assert_string("plugin", "keep", "new");
	plugin_config_assert_string("unknown", "keep", "value");
}

static void plugin_test_pump(void)
{
	while (g_main_context_iteration(NULL, FALSE))
		;
}

static GtkWidget *plugin_find_named(GtkWidget *root, const gchar *name)
{
	GtkWidget *child;

	if (g_strcmp0(gtk_widget_get_name(root), name) == 0)
		return root;
	if (GTK_IS_NOTEBOOK(root))
	{
		gint pages = gtk_notebook_get_n_pages(GTK_NOTEBOOK(root));

		for (gint i = 0; i < pages; i++)
		{
			GtkWidget *page = gtk_notebook_get_nth_page(
				GTK_NOTEBOOK(root), i);
			GtkWidget *found = page ?
				plugin_find_named(page, name) : NULL;

			if (found)
				return found;
		}
	}
	for (child = gtk_widget_get_first_child(root); child;
	     child = gtk_widget_get_next_sibling(child))
	{
		GtkWidget *found = plugin_find_named(child, name);

		if (found)
			return found;
	}
	return NULL;
}

static GtkWidget *plugin_find_window(const gchar *name)
{
	GList *windows = gtk_window_list_toplevels();
	GtkWidget *window = NULL;

	for (GList *node = windows; node; node = node->next)
		if (g_strcmp0(gtk_widget_get_name(GTK_WIDGET(node->data)),
			      name) == 0)
		{
			window = GTK_WIDGET(node->data);
			break;
		}
	g_list_free(windows);
	return window;
}

static GtkWidget *plugin_find_title(const gchar *title)
{
	GList *windows = gtk_window_list_toplevels();
	GtkWidget *window = NULL;

	for (GList *node = windows; node; node = node->next)
		if (g_strcmp0(gtk_window_get_title(GTK_WINDOW(node->data)),
			      title) == 0)
		{
			window = GTK_WIDGET(node->data);
			break;
		}
	g_list_free(windows);
	return window;
}

static GtkWidget *plugin_required(GtkWidget *window, const gchar *name)
{
	GtkWidget *widget = plugin_find_named(window, name);

	g_assert_nonnull(widget);
	return widget;
}

static void plugin_click(GtkWidget *window, const gchar *name)
{
	g_signal_emit_by_name(plugin_required(window, name), "clicked");
	plugin_test_pump();
}

static GModule *plugin_open(const gchar *path, const gchar *symbol,
			    gpointer *info)
{
	GModule *module = g_module_open(path, G_MODULE_BIND_LAZY);

	g_assert_nonnull(module);
	g_assert_true(g_module_symbol(module, symbol, info));
	return module;
}

static void plugin_close(GModule *module)
{
	g_assert_true(g_module_close(module));
}

#endif
