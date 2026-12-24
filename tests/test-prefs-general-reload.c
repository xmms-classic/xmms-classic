/* General Plugins page reflects external enable changes while open.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * Licensed under the GPL v2 or later. See COPYING for details.
 */
#include <gtk/gtk.h>

#include "prefs_plugin.h"
#include "libxmms/ctrlproto.h"

typedef struct
{
	gboolean enabled;
} FakePlugin;

static FakePlugin plugins[1] = { { TRUE } };
static gint reload_queries;

PrefsClient *prefs_client_new(gint session) { (void)session; return NULL; }
void prefs_client_free(PrefsClient *client) { (void)client; }
gboolean prefs_client_register(PrefsClient *c, const gchar *id) { (void)c; (void)id; return FALSE; }
gboolean prefs_client_connected(const PrefsClient *c) { (void)c; return FALSE; }
gint prefs_client_hold_fd(const PrefsClient *c) { (void)c; return -1; }

void prefs_plugin_entry_free(gpointer data)
{
	PrefsPluginEntry *e = data;
	g_free(e ? e->description : NULL);
	g_free(e);
}

GPtrArray *prefs_client_list_plugins(PrefsClient *client, guint16 category)
{
	GPtrArray *arr;
	guint i;

	(void)client;
	if (category == XMMS_CTRL_PLUGIN_GENERAL)
		reload_queries++;
	arr = g_ptr_array_new_with_free_func(prefs_plugin_entry_free);
	for (i = 0; i < 1; i++)
	{
		PrefsPluginEntry *e = g_new0(PrefsPluginEntry, 1);
		e->index = i;
		e->category = category;
		e->flags = plugins[i].enabled ? XMMS_CTRL_PLUGIN_ENABLED : 0;
		e->description = g_strdup("CoverViewerXP [libcoverviewerxp.so]");
		g_ptr_array_add(arr, e);
	}
	return arr;
}

gboolean prefs_client_set_plugin_enabled(PrefsClient *c, guint16 cat,
					 guint16 idx, gboolean on)
{
	(void)c; (void)cat;
	plugins[idx].enabled = on;
	return TRUE;
}

gboolean prefs_client_plugin_configure(PrefsClient *c, guint16 cat, guint16 idx)
{ (void)c; (void)cat; (void)idx; return TRUE; }
gboolean prefs_client_plugin_about(PrefsClient *c, guint16 cat, guint16 idx)
{ (void)c; (void)cat; (void)idx; return TRUE; }
gboolean prefs_client_select_output(PrefsClient *c, guint16 idx)
{ (void)c; (void)idx; return TRUE; }

static GtkWidget *find_widget(GtkWidget *root, GType type)
{
	GtkWidget *child, *found;

	if (G_TYPE_CHECK_INSTANCE_TYPE(root, type))
		return root;
	for (child = gtk_widget_get_first_child(root); child;
	     child = gtk_widget_get_next_sibling(child))
	{
		found = find_widget(child, type);
		if (found)
			return found;
	}
	return NULL;
}

int main(void)
{
	PrefsClient *client = (PrefsClient *)plugins;
	const PrefPluginOps *ops;
	PrefPluginPage *page;
	GtkWidget *list, *check;
	guint64 deadline;

	gtk_init();
	g_assert_true(prefs_plugin_init(client));
	ops = prefs_plugin_ops(PREF_PLUGIN_GENERAL);
	g_assert_nonnull(ops->reload);

	page = prefplugin_page_new(ops);
	list = find_widget(prefplugin_page_widget(page), GTK_TYPE_LIST_BOX);
	g_assert_nonnull(list);
	check = find_widget(GTK_WIDGET(gtk_list_box_get_row_at_index(GTK_LIST_BOX(list), 0)),
			    GTK_TYPE_CHECK_BUTTON);
	g_assert_true(gtk_check_button_get_active(GTK_CHECK_BUTTON(check)));

	/* Close CoverViewerXP behind Preferences' back, like pressing X. */
	plugins[0].enabled = FALSE;
	prefplugin_page_set_poll_interval(page, 20);
	prefplugin_page_set_visible(page, TRUE);
	deadline = g_get_monotonic_time() + G_TIME_SPAN_SECOND * 3;
	while (gtk_check_button_get_active(GTK_CHECK_BUTTON(check)) &&
	       g_get_monotonic_time() < deadline)
	{
		g_main_context_iteration(NULL, FALSE);
		check = find_widget(GTK_WIDGET(gtk_list_box_get_row_at_index(GTK_LIST_BOX(list), 0)),
				    GTK_TYPE_CHECK_BUTTON);
	}
	prefplugin_page_set_visible(page, FALSE);
	g_assert_false(gtk_check_button_get_active(GTK_CHECK_BUTTON(check)));
	g_assert_true(reload_queries > 1);
	g_print("test-prefs-general-reload: OK\n");
	return 0;
}
