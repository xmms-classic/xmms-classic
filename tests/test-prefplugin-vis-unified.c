/*  XMMS - Cross-platform multimedia player
 *
 *  Merged Visualizations page: both sources in one list, type column,
 *  single selection, shared actions and source-local enable routing.
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <gtk/gtk.h>
#include "prefplugin.h"
#include "prefs_vis.h"

static GtkWidget *find_widget(GtkWidget *root, GType type)
{
	GtkWidget *child;
	if (G_TYPE_CHECK_INSTANCE_TYPE(root, type))
		return root;
	for (child = gtk_widget_get_first_child(root); child;
	     child = gtk_widget_get_next_sibling(child))
	{
		GtkWidget *found = find_widget(child, type);
		if (found)
			return found;
	}
	return NULL;
}

static GtkWidget *find_button(GtkWidget *root, const char *label)
{
	GtkWidget *child;
	if (GTK_IS_BUTTON(root) && !GTK_IS_CHECK_BUTTON(root) &&
	    g_strcmp0(gtk_button_get_label(GTK_BUTTON(root)), label) == 0)
		return root;
	for (child = gtk_widget_get_first_child(root); child;
	     child = gtk_widget_get_next_sibling(child))
	{
		GtkWidget *found = find_button(child, label);
		if (found)
			return found;
	}
	return NULL;
}

static gint row_count(GtkWidget *list)
{
	GtkWidget *child;
	gint count = 0;
	for (child = gtk_widget_get_first_child(list); child;
	     child = gtk_widget_get_next_sibling(child))
		count++;
	return count;
}

static const gchar *row_text(GtkWidget *list, gint index)
{
	GtkListBoxRow *row = gtk_list_box_get_row_at_index(GTK_LIST_BOX(list),
							   index);
	GtkWidget *label;
	g_assert_nonnull(row);
	label = find_widget(GTK_WIDGET(row), GTK_TYPE_LABEL);
	g_assert_nonnull(label);
	return gtk_label_get_text(GTK_LABEL(label));
}

static GtkWidget *row_check(GtkWidget *list, gint index)
{
	GtkListBoxRow *row = gtk_list_box_get_row_at_index(GTK_LIST_BOX(list),
							   index);
	g_assert_nonnull(row);
	return find_widget(GTK_WIDGET(row), GTK_TYPE_CHECK_BUTTON);
}

typedef struct
{
	const gchar *description;
	gboolean can_configure;
	gboolean can_about;
	gboolean enabled;
}
SharedPlugin;

static SharedPlugin shared_vis[] = {
	{ "Classic A", TRUE, FALSE, FALSE },
	{ "Classic B", FALSE, TRUE, TRUE },
};

static SharedPlugin shared_client[] = {
	{ "Host A", FALSE, TRUE, FALSE },
	{ "Host B", TRUE, TRUE, TRUE },
};

static gint shared_calls;
static gint shared_last_kind;
static gint shared_last_index;
static gint shared_toggle_kind;
static gint shared_toggle_index;
static gboolean shared_toggle_enabled;

static GList *shared_vis_list(void)
{
	GList *list = g_list_append(NULL, &shared_vis[0]);
	return g_list_append(list, &shared_vis[1]);
}

static GList *shared_client_list(void)
{
	GList *list = g_list_append(NULL, &shared_client[0]);
	return g_list_append(list, &shared_client[1]);
}

static gchar *shared_description(gpointer plugin)
{
	return g_strdup(((SharedPlugin *) plugin)->description);
}

static gboolean shared_has_configure(gpointer plugin)
{
	return ((SharedPlugin *) plugin)->can_configure;
}

static gboolean shared_has_about(gpointer plugin)
{
	return ((SharedPlugin *) plugin)->can_about;
}

static gboolean shared_vis_enabled(gint index)
{
	if (index < 0 || index >= (gint) G_N_ELEMENTS(shared_vis))
		return FALSE;
	return shared_vis[index].enabled;
}

static gboolean shared_client_enabled(gint index)
{
	if (index < 0 || index >= (gint) G_N_ELEMENTS(shared_client))
		return FALSE;
	return shared_client[index].enabled;
}

static void shared_vis_set_enabled(gint index, gboolean enabled)
{
	shared_toggle_kind = 0;
	shared_toggle_index = index;
	shared_toggle_enabled = enabled;
	if (index >= 0 && index < (gint) G_N_ELEMENTS(shared_vis))
		shared_vis[index].enabled = enabled;
}

static void shared_client_set_enabled(gint index, gboolean enabled)
{
	shared_toggle_kind = 1;
	shared_toggle_index = index;
	shared_toggle_enabled = enabled;
	if (index >= 0 && index < (gint) G_N_ELEMENTS(shared_client))
		shared_client[index].enabled = enabled;
}

static void shared_configure(gint index)
{
	shared_calls++;
	shared_last_kind = 0;
	shared_last_index = index;
}

static void shared_about(gint index)
{
	shared_calls++;
	shared_last_kind = 1;
	shared_last_index = index;
}

static void shared_client_configure(gint index)
{
	shared_calls++;
	shared_last_kind = 2;
	shared_last_index = index;
}

static void shared_client_about(gint index)
{
	shared_calls++;
	shared_last_kind = 3;
	shared_last_index = index;
}

static PrefPluginOps shared_ops(GList *(*list)(void), gboolean client)
{
	PrefPluginOps ops = { 0 };
	ops.frame_title = "Visualization Plugins";
	ops.type_label = client ? "Vis host" : "Classic";
	ops.list_height = 60;
	ops.container = PREF_CONTAINER_LIST;
	ops.marker = PREF_MARK_NONE;
	ops.has_enable = TRUE;
	ops.external_actions = TRUE;
	ops.list = list;
	ops.description = shared_description;
	ops.has_configure = shared_has_configure;
	ops.has_about = shared_has_about;
	ops.configure = client ? shared_client_configure : shared_configure;
	ops.about = client ? shared_client_about : shared_about;
	ops.enabled = client ? shared_client_enabled : shared_vis_enabled;
	ops.set_enabled = client ? shared_client_set_enabled :
				   shared_vis_set_enabled;
	return ops;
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

static gint count_button(GtkWidget *root, const char *label)
{
	GPtrArray *buttons = g_ptr_array_new();
	guint i;
	gint count = 0;
	collect_widgets(root, GTK_TYPE_BUTTON, buttons);
	for (i = 0; i < buttons->len; i++)
	{
		GtkWidget *button = g_ptr_array_index(buttons, i);
		if (!GTK_IS_CHECK_BUTTON(button) &&
		    g_strcmp0(gtk_button_get_label(GTK_BUTTON(button)),
			      label) == 0)
			count++;
	}
	g_ptr_array_unref(buttons);
	return count;
}

static gboolean widget_has_ancestor(GtkWidget *widget, GtkWidget *ancestor)
{
	for (; widget; widget = gtk_widget_get_parent(widget))
		if (widget == ancestor)
			return TRUE;
	return FALSE;
}

static GtkWidget *find_label_text(GtkWidget *root, const gchar *text)
{
	GtkWidget *child;

	if (GTK_IS_LABEL(root) &&
	    g_strcmp0(gtk_label_get_text(GTK_LABEL(root)), text) == 0)
		return root;
	for (child = gtk_widget_get_first_child(root); child;
	     child = gtk_widget_get_next_sibling(child))
	{
		GtkWidget *found = find_label_text(child, text);

		if (found)
			return found;
	}
	return NULL;
}

static gboolean row_has_label(GtkWidget *list, gint index, const gchar *text)
{
	GtkListBoxRow *row = gtk_list_box_get_row_at_index(GTK_LIST_BOX(list),
							   index);

	g_assert_nonnull(row);
	return find_label_text(GTK_WIDGET(row), text) != NULL;
}

void test_visualizations_single_selection_and_shared_actions(void)
{
	PrefPluginOps vis_ops = shared_ops(shared_vis_list, FALSE);
	PrefPluginOps client_ops = shared_ops(shared_client_list, TRUE);
	PrefsVisPage *page = prefs_vis_page_new(&vis_ops, &client_ops);
	GtkWidget *root = prefs_vis_page_widget(page);
	GPtrArray *lists = g_ptr_array_new();
	GPtrArray *frames = g_ptr_array_new();
	GPtrArray *labels = g_ptr_array_new();
	GtkWidget *hint = NULL;
	GtkWidget *configure;
	GtkWidget *about;
	GtkWidget *list;
	guint i;
	collect_widgets(root, GTK_TYPE_LIST_BOX, lists);
	collect_widgets(root, GTK_TYPE_FRAME, frames);
	collect_widgets(root, GTK_TYPE_LABEL, labels);
	g_assert_cmpuint(lists->len, ==, 1);
	g_assert_cmpuint(frames->len, ==, 1);
	list = g_ptr_array_index(lists, 0);
	g_assert_cmpint(row_count(list), ==, 4);
	g_assert_cmpstr(row_text(list, 0), ==, "Classic A");
	g_assert_cmpstr(row_text(list, 1), ==, "Classic B");
	g_assert_cmpstr(row_text(list, 2), ==, "Host A");
	g_assert_cmpstr(row_text(list, 3), ==, "Host B");
	g_assert_true(row_has_label(list, 0, "Classic"));
	g_assert_true(row_has_label(list, 1, "Classic"));
	g_assert_true(row_has_label(list, 2, "Vis host"));
	g_assert_true(row_has_label(list, 3, "Vis host"));
	g_assert_nonnull(find_label_text(root, "Plugin"));
	g_assert_nonnull(find_label_text(root, "Type"));
	configure = find_button(root, "Configure");
	about = find_button(root, "About");
	g_assert_nonnull(configure);
	g_assert_nonnull(about);
	g_assert_cmpint(count_button(root, "Configure"), ==, 1);
	g_assert_cmpint(count_button(root, "About"), ==, 1);
	g_assert_true(widget_has_ancestor(configure, frames->pdata[0]));
	g_assert_true(widget_has_ancestor(about, frames->pdata[0]));
	for (i = 0; i < labels->len; i++)
	{
		GtkWidget *label = g_ptr_array_index(labels, i);
		if (g_strcmp0(gtk_label_get_text(GTK_LABEL(label)),
			      "Select a plugin to configure it or view details.") ==
		    0)
			hint = label;
	}
	g_assert_nonnull(hint);
	g_assert_true(gtk_widget_get_visible(hint));
	g_assert_false(gtk_widget_get_sensitive(configure));
	g_assert_false(gtk_widget_get_sensitive(about));
	gtk_list_box_select_row(GTK_LIST_BOX(list),
				gtk_list_box_get_row_at_index(
					GTK_LIST_BOX(list), 0));
	g_assert_true(gtk_widget_get_sensitive(configure));
	g_assert_false(gtk_widget_get_sensitive(about));
	g_assert_false(gtk_widget_get_visible(hint));
	gtk_list_box_select_row(GTK_LIST_BOX(list),
				gtk_list_box_get_row_at_index(
					GTK_LIST_BOX(list), 3));
	g_assert_true(gtk_widget_get_sensitive(configure));
	g_assert_true(gtk_widget_get_sensitive(about));
	g_signal_emit_by_name(configure, "clicked");
	g_assert_cmpint(shared_calls, ==, 1);
	g_assert_cmpint(shared_last_kind, ==, 2);
	g_assert_cmpint(shared_last_index, ==, 1);
	g_signal_emit_by_name(about, "clicked");
	g_assert_cmpint(shared_calls, ==, 2);
	g_assert_cmpint(shared_last_kind, ==, 3);
	g_assert_cmpint(shared_last_index, ==, 1);
	gtk_list_box_select_row(GTK_LIST_BOX(list),
				gtk_list_box_get_row_at_index(
					GTK_LIST_BOX(list), 2));
	g_assert_false(gtk_widget_get_sensitive(configure));
	g_assert_true(gtk_widget_get_sensitive(about));
	g_signal_emit_by_name(about, "clicked");
	g_assert_cmpint(shared_calls, ==, 3);
	g_assert_cmpint(shared_last_kind, ==, 3);
	g_assert_cmpint(shared_last_index, ==, 0);
	gtk_list_box_unselect_all(GTK_LIST_BOX(list));
	g_assert_false(gtk_widget_get_sensitive(configure));
	g_assert_false(gtk_widget_get_sensitive(about));
	g_assert_true(gtk_widget_get_visible(hint));
	gtk_list_box_select_row(GTK_LIST_BOX(list),
				gtk_list_box_get_row_at_index(
					GTK_LIST_BOX(list), 1));
	g_assert_false(gtk_widget_get_sensitive(configure));
	g_assert_true(gtk_widget_get_sensitive(about));
	g_signal_emit_by_name(about, "clicked");
	g_assert_cmpint(shared_calls, ==, 4);
	g_assert_cmpint(shared_last_kind, ==, 1);
	g_assert_cmpint(shared_last_index, ==, 1);
	g_assert_false(gtk_check_button_get_active(
		GTK_CHECK_BUTTON(row_check(list, 2))));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(row_check(list, 2)), TRUE);
	g_assert_cmpint(shared_toggle_kind, ==, 1);
	g_assert_cmpint(shared_toggle_index, ==, 0);
	g_assert_true(shared_toggle_enabled);
	g_assert_true(shared_client[0].enabled);
	g_assert_true(gtk_check_button_get_active(
		GTK_CHECK_BUTTON(row_check(list, 2))));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(row_check(list, 0)), TRUE);
	g_assert_cmpint(shared_toggle_kind, ==, 0);
	g_assert_cmpint(shared_toggle_index, ==, 0);
	g_assert_true(shared_vis[0].enabled);
	g_ptr_array_unref(labels);
	g_ptr_array_unref(frames);
	g_ptr_array_unref(lists);
}
