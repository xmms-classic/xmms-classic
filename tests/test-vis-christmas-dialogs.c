/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <gtk/gtk.h>
#include <glib.h>
#include <glib/gstdio.h>

#include "libxmms/visclient.h"

#ifndef VIS_CHRISTMAS_TREE_MODULE
#define VIS_CHRISTMAS_TREE_MODULE \
	"../plugins/VisClient/libchristmas_santa_dj_vis.so"
#endif

static GtkWidget *toplevel_titled(const gchar *title)
{
	GList *windows = gtk_window_list_toplevels();
	GtkWidget *found = NULL;
	GList *node;

	for (node = windows; node; node = node->next)
	{
		GtkWindow *window = node->data;

		if (g_strcmp0(gtk_window_get_title(window), title) == 0)
		{
			found = GTK_WIDGET(window);
			break;
		}
	}
	g_list_free(windows);
	return found;
}

static void collect_widgets(GtkWidget *root, GType type, GPtrArray *out)
{
	GtkWidget *child;

	if (G_TYPE_CHECK_INSTANCE_TYPE(root, type))
		g_ptr_array_add(out, root);
	for (child = gtk_widget_get_first_child(root); child;
	     child = gtk_widget_get_next_sibling(child))
		collect_widgets(child, type, out);
}

static gboolean tree_has_label(GtkWidget *root, const gchar *text)
{
	GPtrArray *labels = g_ptr_array_new();
	gboolean found = FALSE;
	guint i;

	collect_widgets(root, GTK_TYPE_LABEL, labels);
	for (i = 0; i < labels->len; i++)
	{
		GtkWidget *label = g_ptr_array_index(labels, i);

		if (g_strcmp0(gtk_label_get_text(GTK_LABEL(label)), text) == 0)
			found = TRUE;
	}
	g_ptr_array_unref(labels);
	return found;
}

static void test_dialogs(void)
{
	GError *error = NULL;
	GModule *module = NULL;
	const XmmsVisClient *info = xmms_vis_client_module_open(
		VIS_CHRISTMAS_TREE_MODULE, &module, &error);
	GtkWidget *window;
	GPtrArray *checks = g_ptr_array_new();
	gboolean initialized;

	g_assert_no_error(error);
	g_assert_nonnull(info);
	initialized = gtk_init_check();
	g_assert_true(initialized);
	g_assert_true(xmms_vis_client_show_about(info));
	window = toplevel_titled("About Santa DJ Visualization");
	g_assert_nonnull(window);
	g_assert_true(tree_has_label(window, "Santa DJ Visualization"));
	g_assert_true(tree_has_label(window, "Tuomo Tuunanen"));
	g_assert_true(tree_has_label(window, "Created in December 2026"));
	g_assert_true(tree_has_label(window, "Keyboard shortcuts"));
	g_assert_true(tree_has_label(window,
				     "F11 or Alt+Enter: Toggle fullscreen"));
	g_assert_true(tree_has_label(window, "Escape: Leave fullscreen"));
	gtk_window_destroy(GTK_WINDOW(window));

	for (guint i = 0; i < 3; i++)
	{
		GtkCheckButton *pipe;
		GtkCheckButton *strobe;
		GtkCheckButton *keep_awake;

		g_assert_true(xmms_vis_client_show_configure(info));
		window = toplevel_titled("Santa DJ Visualization Configuration");
		g_assert_nonnull(window);
		g_assert_true(tree_has_label(window, "Scene"));
		g_assert_true(tree_has_label(window, "Fullscreen"));
		g_assert_true(tree_has_label(window, "Santa tobacco pipe"));
		g_assert_true(tree_has_label(window, "Keep screen awake"));
		g_assert_true(tree_has_label(
			window, "Empty drinks accumulating over time"));
		collect_widgets(window, GTK_TYPE_CHECK_BUTTON, checks);
		g_assert_cmpuint(checks->len, ==, 4);
		pipe = g_ptr_array_index(checks, 0);
		strobe = g_ptr_array_index(checks, 1);
		keep_awake = g_ptr_array_index(checks, 3);
		g_assert_true(gtk_widget_get_sensitive(GTK_WIDGET(pipe)));
		g_assert_cmpint(gtk_check_button_get_active(pipe), ==, i != 1);
		g_assert_cmpint(gtk_check_button_get_active(strobe), ==, i != 2);
		g_assert_cmpint(gtk_check_button_get_active(keep_awake),
				==, i != 1);
		g_assert_false(gtk_widget_get_sensitive(
			g_ptr_array_index(checks, 2)));
		gtk_check_button_set_active(pipe, i != 0);
		gtk_check_button_set_active(strobe, i != 1);
		gtk_check_button_set_active(keep_awake, i != 0);
		g_ptr_array_set_size(checks, 0);
		gtk_window_destroy(GTK_WINDOW(window));
	}
	g_ptr_array_unref(checks);
	g_module_close(module);
}

static void write_setting(const gchar *path, const gchar *contents)
{
	gboolean saved = g_file_set_contents(path, contents, -1, NULL);

	g_assert_true(saved);
}

static GtkWidget *open_configure(const XmmsVisClient *info, GPtrArray *checks)
{
	GtkWidget *window;

	g_assert_true(xmms_vis_client_show_configure(info));
	window = toplevel_titled("Santa DJ Visualization Configuration");
	g_assert_nonnull(window);
	g_ptr_array_set_size(checks, 0);
	collect_widgets(window, GTK_TYPE_CHECK_BUTTON, checks);
	g_assert_cmpuint(checks->len, ==, 4);
	return window;
}

static gboolean dialogs_match(GPtrArray *checks, gboolean pipe_enabled,
			      gboolean strobe_enabled,
			      gboolean keep_awake_enabled)
{
	return gtk_check_button_get_active(g_ptr_array_index(checks, 0)) ==
		       pipe_enabled &&
	       gtk_check_button_get_active(g_ptr_array_index(checks, 1)) ==
		       strobe_enabled &&
	       gtk_check_button_get_active(g_ptr_array_index(checks, 3)) ==
		       keep_awake_enabled;
}

static gboolean wait_for_dialog_state(const XmmsVisClient *info,
				      gboolean pipe_enabled,
				      gboolean strobe_enabled,
				      gboolean keep_awake_enabled)
{
	GPtrArray *checks = g_ptr_array_new();
	gboolean matched = FALSE;

	for (guint attempt = 0; attempt < 300 && !matched; attempt++)
	{
		GtkWidget *window;

		while (g_main_context_iteration(NULL, FALSE))
			;
		window = open_configure(info, checks);
		matched = dialogs_match(checks, pipe_enabled,
					strobe_enabled, keep_awake_enabled);
		gtk_window_destroy(GTK_WINDOW(window));
		if (!matched)
			g_usleep(5000);
	}
	g_ptr_array_unref(checks);
	return matched;
}

static void test_cached_settings(void)
{
	GError *error = NULL;
	GModule *module = NULL;
	const XmmsVisClient *info;
	gchar *config_dir = g_build_filename(g_get_user_config_dir(),
					     "xmms-classic", NULL);
	gchar *pipe_path = g_build_filename(config_dir, "santa-dj-pipe",
					    NULL);
	gchar *strobe_path = g_build_filename(config_dir, "santa-dj-strobe",
					      NULL);
	gchar *keep_awake_path = g_build_filename(
		config_dir, "santa-dj-keep-awake", NULL);

	g_unlink(pipe_path);
	g_unlink(strobe_path);
	g_unlink(keep_awake_path);
	g_rmdir(config_dir);
	info = xmms_vis_client_module_open(VIS_CHRISTMAS_TREE_MODULE,
					   &module, &error);
	g_assert_no_error(error);
	g_assert_nonnull(info);
	g_assert_true(wait_for_dialog_state(info, TRUE, TRUE, TRUE));
	g_assert_cmpint(g_mkdir_with_parents(config_dir, 0700), ==, 0);
	write_setting(pipe_path, "disabled\n");
	write_setting(strobe_path, "disabled\n");
	write_setting(keep_awake_path, "disabled\n");
	g_assert_true(wait_for_dialog_state(info, FALSE, FALSE, FALSE));
	g_unlink(keep_awake_path);
	g_assert_true(wait_for_dialog_state(info, FALSE, FALSE, TRUE));
	write_setting(pipe_path, "enabled\n");
	g_assert_true(wait_for_dialog_state(info, TRUE, FALSE, TRUE));
	g_unlink(pipe_path);
	g_unlink(strobe_path);
	g_unlink(keep_awake_path);
	g_rmdir(config_dir);
	g_free(keep_awake_path);
	g_free(strobe_path);
	g_free(pipe_path);
	g_free(config_dir);
	g_module_close(module);
}

int main(int argc, char **argv)
{
	gchar *config_root = g_dir_make_tmp("xmms-vis-dialogs-XXXXXX", NULL);
	gchar *config_dir;
	gchar *pipe_path;
	g_autofree gchar *strobe_path = NULL;
	gchar *keep_awake_path;
	gint result;

	g_assert_nonnull(config_root);
	g_setenv("XDG_CONFIG_HOME", config_root, TRUE);
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/vischristmastree/dialogs", test_dialogs);
	g_test_add_func("/vischristmastree/cached-settings",
			test_cached_settings);
	result = g_test_run();
	config_dir = g_build_filename(config_root, "xmms-classic", NULL);
	pipe_path = g_build_filename(config_dir, "santa-dj-pipe", NULL);
	strobe_path = g_build_filename(config_dir, "santa-dj-strobe", NULL);
	keep_awake_path = g_build_filename(config_dir,
					   "santa-dj-keep-awake", NULL);
	g_unlink(pipe_path);
	g_unlink(strobe_path);
	g_unlink(keep_awake_path);
	g_rmdir(config_dir);
	g_free(keep_awake_path);
	g_free(pipe_path);
	g_free(config_dir);
	g_rmdir(config_root);
	g_free(config_root);
	return result;
}
