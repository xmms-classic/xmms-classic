/*  XMMS - Cross-platform multimedia player
 *
 *  A visualization plugin page with one source: rows and widgets with
 *  fake ops. The page renders, lists rows in the order reported, hides
 *  Configure and About when the ops leave them out, and toggles enable
 *  state through the checkbox alone.
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <gtk/gtk.h>
#include "prefplugin.h"
#include "prefs_vis.h"

typedef struct
{
	const gchar *description;
	const gchar *filename;
	gboolean enabled;
}
FakePlugin;

static FakePlugin fixtures[3] = {
	{ "Alpha", "a.so", FALSE },
	{ "Beta", "b.so", TRUE },
	{ "Gamma", "c.so", FALSE },
};

static GList *fake_items;
static gint set_enabled_calls;
static gint last_index;
static gboolean last_enabled;

static void reset_fakes(void)
{
	gint i;
	g_list_free(fake_items);
	fake_items = NULL;
	for (i = 0; i < 3; i++)
	{
		fixtures[i].enabled = i == 1;
		fake_items = g_list_append(fake_items, &fixtures[i]);
	}
	set_enabled_calls = 0;
	last_index = -1;
	last_enabled = FALSE;
}

static GList *fake_list(void)
{
	return fake_items;
}

static gchar *fake_description(gpointer plugin)
{
	FakePlugin *fake = plugin;
	return g_strdup_printf("%s   [%s]", fake->description, fake->filename);
}

static gboolean fake_enabled(gint index)
{
	FakePlugin *fake = g_list_nth_data(fake_items, index);
	return fake != NULL && fake->enabled;
}

static void fake_set_enabled(gint index, gboolean enabled)
{
	FakePlugin *fake = g_list_nth_data(fake_items, index);
	set_enabled_calls++;
	last_index = index;
	last_enabled = enabled;
	if (fake)
		fake->enabled = enabled;
}

/* The vis host plugin section has no configure or about callbacks at
 * all: the ops leave those fields NULL, and the page must then run
 * without the buttons. */
static PrefPluginOps make_vis_client_ops(void)
{
	PrefPluginOps ops = { 0 };
	ops.frame_title = "Visualization Plugins";
	ops.list_spacing = 10;
	ops.container = PREF_CONTAINER_LIST;
	ops.marker = PREF_MARK_NONE;
	ops.has_enable = TRUE;
	ops.list = fake_list;
	ops.description = fake_description;
	ops.enabled = fake_enabled;
	ops.set_enabled = fake_set_enabled;
	return ops;
}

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

static void test_hides_configure_and_about(void)
{
	PrefPluginOps ops = make_vis_client_ops();
	PrefPluginPage *page;
	GtkWidget *root;
	reset_fakes();
	page = prefplugin_page_new(&ops);
	root = prefplugin_page_widget(page);
	g_assert_nonnull(find_widget(root, GTK_TYPE_LIST_BOX));
	g_assert_nonnull(find_widget(root, GTK_TYPE_CHECK_BUTTON));
	g_assert_null(find_button(root, "Configure"));
	g_assert_null(find_button(root, "About"));
}

static void test_rows_are_checkbox_only(void)
{
	PrefPluginOps ops = make_vis_client_ops();
	PrefPluginPage *page;
	GtkWidget *root;
	GtkWidget *list;
	reset_fakes();
	page = prefplugin_page_new(&ops);
	root = prefplugin_page_widget(page);
	list = find_widget(root, GTK_TYPE_LIST_BOX);
	g_assert_cmpint(row_count(list), ==, 3);
	g_assert_cmpstr(row_text(list, 1), ==, "Beta   [b.so]");
	g_assert_true(gtk_check_button_get_active(
		GTK_CHECK_BUTTON(row_check(list, 1))));
	gtk_list_box_select_row(GTK_LIST_BOX(list),
				gtk_list_box_get_row_at_index(
					GTK_LIST_BOX(list), 1));
	g_assert_true(gtk_check_button_get_active(
		GTK_CHECK_BUTTON(row_check(list, 1))));
	g_assert_cmpstr(row_text(list, 1), ==, "Beta   [b.so]");
}

static void test_renders_when_empty(void)
{
	PrefPluginOps ops = make_vis_client_ops();
	PrefPluginPage *page;
	GtkWidget *root;
	GtkWidget *list;
	reset_fakes();
	g_list_free(fake_items);
	fake_items = NULL;
	page = prefplugin_page_new(&ops);
	root = prefplugin_page_widget(page);
	list = find_widget(root, GTK_TYPE_LIST_BOX);
	g_assert_nonnull(root);
	g_assert_nonnull(list);
	g_assert_cmpint(row_count(list), ==, 0);
	g_assert_null(find_widget(root, GTK_TYPE_CHECK_BUTTON));
}

static void test_toggle_is_immediate(void)
{
	PrefPluginOps ops = make_vis_client_ops();
	PrefPluginPage *page;
	GtkWidget *root;
	GtkWidget *list;
	reset_fakes();
	page = prefplugin_page_new(&ops);
	root = prefplugin_page_widget(page);
	list = find_widget(root, GTK_TYPE_LIST_BOX);
	prefplugin_page_refresh(page);
	gtk_list_box_select_row(GTK_LIST_BOX(list),
				gtk_list_box_get_row_at_index(
					GTK_LIST_BOX(list), 0));
	gtk_check_button_set_active(
		GTK_CHECK_BUTTON(row_check(list, 0)), TRUE);
	g_assert_cmpint(set_enabled_calls, ==, 1);
	g_assert_cmpint(last_index, ==, 0);
	g_assert_true(last_enabled);
	g_assert_cmpstr(row_text(list, 0), ==, "Alpha   [a.so]");
	prefplugin_page_refresh(page);
	g_assert_cmpint(set_enabled_calls, ==, 1);
	g_assert_cmpint(prefplugin_page_selected(page), ==, 0);
	g_assert_true(gtk_check_button_get_active(
		GTK_CHECK_BUTTON(row_check(list, 0))));
}

static void test_sends_no_configure_or_about(void)
{
	PrefPluginOps ops = make_vis_client_ops();
	PrefPluginPage *page;
	GtkWidget *list;
	GtkListBoxRow *row;
	reset_fakes();
	page = prefplugin_page_new(&ops);
	list = find_widget(prefplugin_page_widget(page), GTK_TYPE_LIST_BOX);
	prefplugin_page_refresh(page);
	gtk_list_box_select_row(GTK_LIST_BOX(list),
				gtk_list_box_get_row_at_index(
					GTK_LIST_BOX(list), 0));
	row = gtk_list_box_get_row_at_index(GTK_LIST_BOX(list), 0);
	/* Double-clicking a row is the one path that could still send
	 * configure; the page must stay inert. */
	g_signal_emit_by_name(list, "row-activated", row);
	g_assert_cmpint(last_index, ==, -1);
}

void test_visualizations_single_selection_and_shared_actions(void);

int main(void)
{
	gtk_init();
	test_hides_configure_and_about();
	test_rows_are_checkbox_only();
	test_renders_when_empty();
	test_toggle_is_immediate();
	test_sends_no_configure_or_about();
	test_visualizations_single_selection_and_shared_actions();
	g_print("test-prefplugin-vis-client: OK\n");
	return 0;
}
