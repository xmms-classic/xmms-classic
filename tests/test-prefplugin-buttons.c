/*  XMMS - Cross-platform multimedia player
 *
 *  Configure and About are gated one callback at a time: a page that
 *  offers only one still gets that button, and a page with neither
 *  (the vis host plugin section) gets none. The tests assert the
 *  widgets the page renders.
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <gtk/gtk.h>
#include "prefplugin.h"

static void fake_configure(gint index)
{
	(void) index;
}

static void fake_about(gint index)
{
	(void) index;
}

static GList *no_items(void)
{
	return NULL;
}

static PrefPluginOps make_ops(gboolean configure, gboolean about)
{
	PrefPluginOps ops = { 0 };

	ops.frame_title = "Test Plugins";
	ops.container = PREF_CONTAINER_LIST;
	ops.list = no_items;
	ops.configure = configure ? fake_configure : NULL;
	ops.about = about ? fake_about : NULL;
	return ops;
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

static void test_configure_only_keeps_configure(void)
{
	PrefPluginOps ops = make_ops(TRUE, FALSE);
	PrefPluginPage *page = prefplugin_page_new(&ops);
	GtkWidget *root = prefplugin_page_widget(page);

	g_assert_nonnull(find_button(root, "Configure"));
	g_assert_null(find_button(root, "About"));
}

static void test_about_only_keeps_about(void)
{
	PrefPluginOps ops = make_ops(FALSE, TRUE);
	PrefPluginPage *page = prefplugin_page_new(&ops);
	GtkWidget *root = prefplugin_page_widget(page);

	g_assert_null(find_button(root, "Configure"));
	g_assert_nonnull(find_button(root, "About"));
}

static void test_no_callbacks_no_buttons(void)
{
	PrefPluginOps ops = make_ops(FALSE, FALSE);
	PrefPluginPage *page = prefplugin_page_new(&ops);
	GtkWidget *root = prefplugin_page_widget(page);

	g_assert_null(find_button(root, "Configure"));
	g_assert_null(find_button(root, "About"));
}

int main(void)
{
	gtk_init();

	test_configure_only_keeps_configure();
	test_about_only_keeps_about();
	test_no_callbacks_no_buttons();

	g_print("test-prefplugin-buttons: OK\n");
	return 0;
}
