/*  XMMS - Cross-platform multimedia player
 *
 *  Live refresh of a plugin page: while the page is visible it reloads
 *  its backing list on a timer, repaints the rows, and keeps the current
 *  selection and scroll position. A hidden page issues no reloads.
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <gtk/gtk.h>
#include "test-prefplugin-poll-support.h"


FakePlugin fixtures[3] = {
	{ "Alpha", "a.so", FALSE },
	{ "Beta", "b.so", TRUE },
	{ "Gamma", "c.so", FALSE },
};

GList *fake_items;
gint reload_calls;
gint set_enabled_calls;
gint last_index;
gboolean last_enabled;
gint commit_calls;
gint current_index;

static gint fake_current(void)
{
	return current_index;
}

static gboolean fake_commit(gint index)
{
	commit_calls++;
	last_index = index;
	return TRUE;
}

void reset_fakes(void)
{
	gint i;

	g_list_free(fake_items);
	fake_items = NULL;
	for (i = 0; i < 3; i++)
	{
		fixtures[i].enabled = i == 1;
		fake_items = g_list_append(fake_items, &fixtures[i]);
	}
	reload_calls = 0;
	set_enabled_calls = 0;
	commit_calls = 0;
	last_index = -1;
	last_enabled = FALSE;
	current_index = 0;
}

GList *fake_list(void)
{
	return fake_items;
}

gchar *fake_description(gpointer plugin)
{
	FakePlugin *fake = plugin;

	return g_strdup_printf("%s   [%s]", fake->description, fake->filename);
}

gboolean fake_enabled(gint index)
{
	FakePlugin *fake = g_list_nth_data(fake_items, index);

	return fake != NULL && fake->enabled;
}

void fake_set_enabled(gint index, gboolean enabled)
{
	FakePlugin *fake = g_list_nth_data(fake_items, index);

	set_enabled_calls++;
	last_index = index;
	last_enabled = enabled;
	if (fake)
		fake->enabled = enabled;
}

/* Another control client changed the core's state between polls: the
 * next enumeration reports Alpha enabled and Beta disabled. */
void fake_reload(void)
{
	reload_calls++;
	fixtures[0].enabled = TRUE;
	fixtures[1].enabled = FALSE;
}

PrefPluginOps make_ops(void)
{
	PrefPluginOps ops = { 0 };

	ops.frame_title = "Wayland visualization plugins";
	ops.list_spacing = 10;
	ops.container = PREF_CONTAINER_LIST;
	ops.marker = PREF_MARK_NONE;
	ops.has_enable = TRUE;
	ops.list = fake_list;
	ops.description = fake_description;
	ops.enabled = fake_enabled;
	ops.set_enabled = fake_set_enabled;
	ops.reload = fake_reload;
	return ops;
}

GtkWidget *find_widget(GtkWidget *root, GType type)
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

const gchar *row_text(GtkWidget *list, gint index)
{
	GtkListBoxRow *row = gtk_list_box_get_row_at_index(GTK_LIST_BOX(list),
							   index);
	GtkWidget *label;

	g_assert_nonnull(row);
	label = find_widget(GTK_WIDGET(row), GTK_TYPE_LABEL);
	g_assert_nonnull(label);
	return gtk_label_get_text(GTK_LABEL(label));
}

GtkWidget *row_check(GtkWidget *list, gint index)
{
	GtkListBoxRow *row = gtk_list_box_get_row_at_index(GTK_LIST_BOX(list),
							   index);

	g_assert_nonnull(row);
	return find_widget(GTK_WIDGET(row), GTK_TYPE_CHECK_BUTTON);
}

void pump_iterations(guint count)
{
	guint i;

	for (i = 0; i < count; i++)
		g_main_context_iteration(NULL, FALSE);
}

void pump_until_reload(gint target, guint max)
{
	guint i;

	for (i = 0; i < max && reload_calls < target; i++)
		g_main_context_iteration(NULL, FALSE);
}

PrefPluginPage *visible_page(PrefPluginOps *ops, GtkWidget **list_out)
{
	PrefPluginPage *page = prefplugin_page_new(ops);
	GtkWidget *root = prefplugin_page_widget(page);

	*list_out = find_widget(root, GTK_TYPE_LIST_BOX);
	prefplugin_page_set_poll_interval(page, 0);
	prefplugin_page_set_visible(page, TRUE);
	return page;
}

static void test_hidden_page_does_not_poll(void)
{
	PrefPluginOps ops = make_ops();
	PrefPluginPage *page;
	GtkWidget *list;

	reset_fakes();
	page = visible_page(&ops, &list);
	prefplugin_page_set_visible(page, FALSE);
	pump_iterations(20);
	g_assert_cmpint(reload_calls, ==, 0);

	prefplugin_page_set_visible(page, TRUE);
	pump_until_reload(1, 20);
	g_assert_cmpint(reload_calls, >=, 1);

	prefplugin_page_set_visible(page, FALSE);
	reload_calls = 0;
	pump_iterations(20);
	g_assert_cmpint(reload_calls, ==, 0);
}

static void test_poll_reflects_external_changes(void)
{
	PrefPluginOps ops = make_ops();
	PrefPluginPage *page;
	GtkWidget *list;

	reset_fakes();
	page = visible_page(&ops, &list);
	gtk_list_box_select_row(GTK_LIST_BOX(list),
				gtk_list_box_get_row_at_index(
					GTK_LIST_BOX(list), 1));
	g_assert_true(gtk_check_button_get_active(
		GTK_CHECK_BUTTON(row_check(list, 1))));

	pump_until_reload(1, 20);
	g_assert_cmpint(reload_calls, >=, 1);
	g_assert_cmpint(prefplugin_page_selected(page), ==, 1);
	g_assert_false(gtk_check_button_get_active(
		GTK_CHECK_BUTTON(row_check(list, 1))));

	gtk_list_box_select_row(GTK_LIST_BOX(list),
				gtk_list_box_get_row_at_index(
					GTK_LIST_BOX(list), 0));
	g_assert_true(gtk_check_button_get_active(
		GTK_CHECK_BUTTON(row_check(list, 0))));
	prefplugin_page_set_visible(page, FALSE);
}

static void test_poll_preserves_selection_and_scroll(void)
{
	PrefPluginOps ops = make_ops();
	PrefPluginPage *page;
	GtkWidget *list;
	GtkWidget *scroller;
	GtkAdjustment *adjustment;

	reset_fakes();
	page = visible_page(&ops, &list);
	scroller = find_widget(prefplugin_page_widget(page),
			       GTK_TYPE_SCROLLED_WINDOW);
	adjustment = gtk_scrolled_window_get_vadjustment(
		GTK_SCROLLED_WINDOW(scroller));
	gtk_list_box_select_row(GTK_LIST_BOX(list),
				gtk_list_box_get_row_at_index(
					GTK_LIST_BOX(list), 2));
	gtk_adjustment_configure(adjustment, 42, 0, 100, 0, 10, 10);
	gtk_adjustment_set_value(adjustment, 42);

	pump_until_reload(1, 20);
	g_assert_cmpint(reload_calls, >=, 1);
	g_assert_cmpint(prefplugin_page_selected(page), ==, 2);
	g_assert_cmpfloat(gtk_adjustment_get_value(adjustment), ==, 42);
	g_assert_cmpstr(row_text(list, 2), ==, "Gamma   [c.so]");
	prefplugin_page_set_visible(page, FALSE);
}

static void test_toggle_works_while_polling(void)
{
	PrefPluginOps ops = make_ops();
	PrefPluginPage *page;
	GtkWidget *list;

	reset_fakes();
	page = visible_page(&ops, &list);
	pump_until_reload(1, 20);
	gtk_list_box_select_row(GTK_LIST_BOX(list),
				gtk_list_box_get_row_at_index(
					GTK_LIST_BOX(list), 0));

	gtk_check_button_set_active(
		GTK_CHECK_BUTTON(row_check(list, 0)), FALSE);
	g_assert_cmpint(set_enabled_calls, ==, 1);
	g_assert_cmpint(last_index, ==, 0);
	g_assert_false(last_enabled);

	reload_calls = 0;
	pump_until_reload(1, 20);
	g_assert_cmpint(set_enabled_calls, ==, 1);
	g_assert_cmpint(prefplugin_page_selected(page), ==, 0);
	prefplugin_page_set_visible(page, FALSE);
}

static void test_notification_refresh_preserves_state(void)
{
	PrefPluginOps ops = make_ops();
	PrefPluginPage *page;
	GtkWidget *list;
	GtkWidget *scroller;
	GtkAdjustment *adjustment;

	reset_fakes();
	page = prefplugin_page_new(&ops);
	list = find_widget(prefplugin_page_widget(page), GTK_TYPE_LIST_BOX);
	scroller = find_widget(prefplugin_page_widget(page),
			       GTK_TYPE_SCROLLED_WINDOW);
	adjustment = gtk_scrolled_window_get_vadjustment(
		GTK_SCROLLED_WINDOW(scroller));
	prefplugin_page_set_poll_interval(page, 0);
	prefplugin_page_set_poll_enabled(page, FALSE);
	prefplugin_page_set_visible(page, TRUE);
	pump_iterations(20);
	g_assert_cmpint(reload_calls, ==, 0);

	gtk_list_box_select_row(GTK_LIST_BOX(list),
				gtk_list_box_get_row_at_index(
					GTK_LIST_BOX(list), 1));
	gtk_adjustment_configure(adjustment, 42, 0, 100, 0, 10, 10);
	gtk_adjustment_set_value(adjustment, 42);
	fixtures[0].enabled = TRUE;
	fixtures[1].enabled = FALSE;
	prefplugin_page_refresh(page);
	g_assert_true(gtk_check_button_get_active(
		GTK_CHECK_BUTTON(row_check(list, 0))));
	g_assert_false(gtk_check_button_get_active(
		GTK_CHECK_BUTTON(row_check(list, 1))));
	g_assert_cmpint(prefplugin_page_selected(page), ==, 1);
	g_assert_cmpfloat(gtk_adjustment_get_value(adjustment), ==, 42);
	pump_iterations(20);
	g_assert_cmpint(reload_calls, ==, 0);

	prefplugin_page_set_poll_enabled(page, TRUE);
	pump_until_reload(1, 20);
	g_assert_cmpint(reload_calls, >=, 1);
	prefplugin_page_set_visible(page, FALSE);
}

static void test_notification_preserves_pending_dropdown(void)
{
	PrefPluginOps ops = make_ops();
	PrefPluginPage *page;
	GtkWidget *drop;

	reset_fakes();
	ops.container = PREF_CONTAINER_DROPDOWN;
	ops.deferred_commit = TRUE;
	ops.current = fake_current;
	ops.commit = fake_commit;
	page = prefplugin_page_new(&ops);
	drop = find_widget(prefplugin_page_widget(page),
			   GTK_TYPE_DROP_DOWN);
	g_assert_cmpint(prefplugin_page_selected(page), ==, 0);
	gtk_drop_down_set_selected(GTK_DROP_DOWN(drop), 2);
	g_assert_cmpint(prefplugin_page_selected(page), ==, 2);
	prefplugin_page_set_poll_interval(page, 0);
	prefplugin_page_set_poll_enabled(page, FALSE);
	prefplugin_page_set_visible(page, TRUE);

	fixtures[0].enabled = TRUE;
	prefplugin_page_refresh(page);
	g_assert_cmpint(prefplugin_page_selected(page), ==, 2);
	g_assert_true(prefplugin_page_commit(page));
	g_assert_cmpint(commit_calls, ==, 1);
	g_assert_cmpint(last_index, ==, 2);
	prefplugin_page_set_visible(page, FALSE);
}

int main(int argc, char **argv)
{
	gtk_init();
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/prefplugin-poll/notification-refresh",
			test_notification_refresh_preserves_state);
	g_test_add_func("/prefplugin-poll/notification-dropdown",
			test_notification_preserves_pending_dropdown);
	g_test_add_func("/prefplugin-poll/hidden-page",
			test_hidden_page_does_not_poll);
	g_test_add_func("/prefplugin-poll/external-changes",
			test_poll_reflects_external_changes);
	g_test_add_func("/prefplugin-poll/preserves-selection",
			test_poll_preserves_selection_and_scroll);
	g_test_add_func("/prefplugin-poll/toggle",
			test_toggle_works_while_polling);
	g_test_add_func("/prefplugin-poll/async-bounded-refresh",
			test_async_poll_bounded_and_refresh);
	g_test_add_func("/prefplugin-poll/async-late-reply-destroy",
			test_async_poll_late_reply_after_destroy);
	g_test_add_func("/prefplugin-poll/async-actions-failure",
			test_async_actions_and_failure);
	g_test_add_func("/prefplugin-poll/async-commit-state",
			test_async_commit_state);
	g_test_add_func("/prefplugin-poll/async-teardown-context",
			test_async_teardown_and_context);
	return g_test_run();
}
