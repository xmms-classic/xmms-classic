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
void prefs_client_set_timeout_ms(PrefsClient *c, guint t) { (void)c; (void)t; }
guint prefs_client_get_timeout_ms(const PrefsClient *c) { (void)c; return 2000; }
gboolean prefs_client_register(PrefsClient *c, const gchar *id) { (void)c; (void)id; return FALSE; }
void prefs_client_register_async(PrefsClient *c, const gchar *id,
				 GCancellable *cancel,
				 PrefsClientRegisterFunc cb, gpointer data)
{ (void)c; (void)id; (void)cancel; cb(c, NULL, data); }
gboolean prefs_client_connected(const PrefsClient *c) { (void)c; return FALSE; }
gint prefs_client_hold_fd(const PrefsClient *c) { (void)c; return -1; }

void prefs_plugin_entry_free(gpointer data)
{
	PrefsPluginEntry *e = data;
	g_free(e ? e->identity : NULL);
	g_free(e ? e->description : NULL);
	g_free(e);
}

PrefsPluginEntry *prefs_plugin_entry_copy(const PrefsPluginEntry *entry)
{
	PrefsPluginEntry *copy = g_new0(PrefsPluginEntry, 1);

	copy->index = entry->index;
	copy->category = entry->category;
	copy->flags = entry->flags;
	copy->identity = g_strdup(entry->identity);
	copy->description = g_strdup(entry->description);
	return copy;
}

GPtrArray *prefs_client_list_plugins(PrefsClient *client, guint16 category)
{
	(void) client;
	(void) category;
	return NULL;
}

void prefs_client_list_plugins_batch_async(PrefsClient *client,
					   const guint16 *categories,
					   guint n_categories,
					   GCancellable *cancel,
					   PrefsClientListFunc callback,
					   gpointer data)
{
	GPtrArray *arr;
	guint i;

	(void) client;
	(void) cancel;
	arr = g_ptr_array_new_with_free_func(prefs_plugin_entry_free);
	for (i = 0; i < n_categories; i++)
	{
		PrefsPluginEntry *e = g_new0(PrefsPluginEntry, 1);

		reload_queries++;
		e->index = 0;
		e->category = categories[i];
		e->flags = plugins[0].enabled ?
			XMMS_CTRL_PLUGIN_ENABLED : 0;
		e->identity = g_strdup("libcoverviewerxp.so");
		e->description = g_strdup(
			"CoverViewerXP [libcoverviewerxp.so]");
		g_ptr_array_add(arr, e);
	}
	callback(NULL, arr, NULL, data);
	g_ptr_array_unref(arr);
}

void prefs_client_list_plugins_async(PrefsClient *client, guint16 category,
				     GCancellable *cancel,
				     PrefsClientListFunc callback,
				     gpointer data)
{
	GPtrArray *arr;
	PrefsPluginEntry *e;

	(void) client;
	(void) cancel;
	reload_queries++;
	arr = g_ptr_array_new_with_free_func(prefs_plugin_entry_free);
	e = g_new0(PrefsPluginEntry, 1);
	e->index = 0;
	e->category = category;
	e->flags = plugins[0].enabled ? XMMS_CTRL_PLUGIN_ENABLED : 0;
	e->identity = g_strdup("libcoverviewerxp.so");
	e->description = g_strdup("CoverViewerXP [libcoverviewerxp.so]");
	g_ptr_array_add(arr, e);
	callback(NULL, arr, NULL, data);
	g_ptr_array_unref(arr);
}

gboolean prefs_client_set_plugin_enabled(PrefsClient *c, guint16 cat,
					 guint16 idx, gboolean on)
{ (void)c; (void)cat; plugins[idx].enabled = on; return TRUE; }
void prefs_client_set_plugin_enabled_async(PrefsClient *c, guint16 cat,
					   guint16 idx, gboolean on,
					   GCancellable *cancel,
					   PrefsClientActionFunc cb,
					   gpointer data)
{ (void)c; (void)cat; (void)idx; (void)on; (void)cancel; cb(c, NULL, data); }
gboolean prefs_client_plugin_configure(PrefsClient *c, guint16 cat, guint16 idx)
{ (void)c; (void)cat; (void)idx; return TRUE; }
void prefs_client_plugin_configure_async(PrefsClient *c, guint16 cat,
					 guint16 idx, GCancellable *cancel,
					 PrefsClientActionFunc cb, gpointer data)
{ (void)c; (void)cat; (void)idx; (void)cancel; cb(c, NULL, data); }
gboolean prefs_client_plugin_about(PrefsClient *c, guint16 cat, guint16 idx)
{ (void)c; (void)cat; (void)idx; return TRUE; }
void prefs_client_plugin_about_async(PrefsClient *c, guint16 cat, guint16 idx,
				     GCancellable *cancel,
				     PrefsClientActionFunc cb, gpointer data)
{ (void)c; (void)cat; (void)idx; (void)cancel; cb(c, NULL, data); }
gboolean prefs_client_select_output(PrefsClient *c, guint16 idx)
{ (void)c; (void)idx; return TRUE; }
void prefs_client_select_output_async(PrefsClient *c, guint16 idx,
				      GCancellable *cancel,
				      PrefsClientActionFunc cb, gpointer data)
{ (void)c; (void)idx; (void)cancel; cb(c, NULL, data); }


gboolean prefs_client_set_plugin_enabled_by_identity(
	PrefsClient *c, guint16 cat, const gchar *id, gboolean on)
{ (void)c; (void)cat; (void)id; (void)on; return TRUE; }
void prefs_client_set_plugin_enabled_by_identity_async(
	PrefsClient *c, guint16 cat, const gchar *id, gboolean on,
	GCancellable *cancel, PrefsClientActionFunc cb, gpointer data)
{ (void)c; (void)cat; (void)id; (void)on; (void)cancel; cb(c, NULL, data); }
gboolean prefs_client_plugin_configure_by_identity(
	PrefsClient *c, guint16 cat, const gchar *id)
{ (void)c; (void)cat; (void)id; return TRUE; }
void prefs_client_plugin_configure_by_identity_async(
	PrefsClient *c, guint16 cat, const gchar *id,
	GCancellable *cancel, PrefsClientActionFunc cb, gpointer data)
{ (void)c; (void)cat; (void)id; (void)cancel; cb(c, NULL, data); }
gboolean prefs_client_plugin_about_by_identity(
	PrefsClient *c, guint16 cat, const gchar *id)
{ (void)c; (void)cat; (void)id; return TRUE; }
void prefs_client_plugin_about_by_identity_async(
	PrefsClient *c, guint16 cat, const gchar *id,
	GCancellable *cancel, PrefsClientActionFunc cb, gpointer data)
{ (void)c; (void)cat; (void)id; (void)cancel; cb(c, NULL, data); }
gboolean prefs_client_select_output_by_identity(
	PrefsClient *c, const gchar *id)
{ (void)c; (void)id; return TRUE; }
void prefs_client_select_output_by_identity_async(
	PrefsClient *c, const gchar *id, GCancellable *cancel,
	PrefsClientActionFunc cb, gpointer data)
{ (void)c; (void)id; (void)cancel; cb(c, NULL, data); }

GtkWidget *xmms_show_message(gchar *title, gchar *text, gchar *button_text,
			     gboolean modal, GCallback button_action,
			     gpointer action_data)
{
	(void) title; (void) text; (void) button_text; (void) modal;
	(void) button_action; (void) action_data;
	return NULL;
}

static void init_done(gboolean ok, const GError *error, gpointer data)
{
	(void) error;
	*((gboolean *) data) = ok;
}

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
	{
		gboolean loaded = FALSE;

		prefs_plugin_init_async(client, NULL, init_done, &loaded);
		while (!loaded)
			g_main_context_iteration(NULL, TRUE);
		g_assert_true(loaded);
	}
	ops = prefs_plugin_ops(PREF_PLUGIN_GENERAL);
	g_assert_nonnull(ops->reload_async);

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

	{
		XmmsCtrlPluginStateItem item = {
			XMMS_CTRL_PLUGIN_GENERAL, 0, "libcoverviewerxp.so"
		};
		GPtrArray *items = g_ptr_array_new();
		XmmsCtrlPluginStateSnapshot state = { 1, items };
		gint queries;

		plugins[0].enabled = TRUE;
		{
			gboolean loaded = FALSE;

			prefs_plugin_init_async(client, NULL, init_done,
						&loaded);
			while (!loaded)
				g_main_context_iteration(NULL, TRUE);
		}
		queries = reload_queries;
		prefplugin_page_refresh(page);
		check = find_widget(GTK_WIDGET(
			gtk_list_box_get_row_at_index(GTK_LIST_BOX(list), 0)),
			GTK_TYPE_CHECK_BUTTON);
		g_assert_true(gtk_check_button_get_active(
			GTK_CHECK_BUTTON(check)));
		prefplugin_page_set_poll_enabled(page, FALSE);
		prefplugin_page_set_poll_interval(page, 20);
		prefplugin_page_set_visible(page, TRUE);
		g_ptr_array_add(items, &item);
		g_assert_true(prefs_plugin_apply_state(&state));
		prefplugin_page_refresh(page);
		check = find_widget(GTK_WIDGET(
			gtk_list_box_get_row_at_index(GTK_LIST_BOX(list), 0)),
			GTK_TYPE_CHECK_BUTTON);
		g_assert_false(gtk_check_button_get_active(
			GTK_CHECK_BUTTON(check)));
		deadline = g_get_monotonic_time() + 50 * G_TIME_SPAN_MILLISECOND;
		while (g_get_monotonic_time() < deadline)
			g_main_context_iteration(NULL, FALSE);
		g_assert_cmpint(reload_queries, ==, queries);

		item.flags = XMMS_CTRL_PLUGIN_ENABLED;
		g_assert_true(prefs_plugin_apply_state(&state));
		prefplugin_page_refresh(page);
		check = find_widget(GTK_WIDGET(
			gtk_list_box_get_row_at_index(GTK_LIST_BOX(list), 0)),
			GTK_TYPE_CHECK_BUTTON);
		g_assert_true(gtk_check_button_get_active(
			GTK_CHECK_BUTTON(check)));

		plugins[0].enabled = FALSE;
		prefplugin_page_set_poll_enabled(page, TRUE);
		deadline = g_get_monotonic_time() + G_TIME_SPAN_SECOND * 3;
		while (reload_queries == queries &&
		       g_get_monotonic_time() < deadline)
			g_main_context_iteration(NULL, FALSE);
		prefplugin_page_set_visible(page, FALSE);
		g_assert_true(reload_queries > queries);
		g_ptr_array_free(items, TRUE);
	}
	g_print("test-prefs-general-reload: OK\n");
	return 0;
}
