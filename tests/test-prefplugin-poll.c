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
#include "prefplugin.h"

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
static gint reload_calls;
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
	reload_calls = 0;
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

/* Another control client changed the core's state between polls: the
 * next enumeration reports Alpha enabled and Beta disabled. */
static void fake_reload(void)
{
	reload_calls++;
	fixtures[0].enabled = TRUE;
	fixtures[1].enabled = FALSE;
}

typedef struct
{
	PrefPluginAsyncDone done;
	gpointer data;
	GCancellable *cancel;
	gint index;
	gboolean enabled;
} PendingRequest;

static GList *pending_reloads;
static GList *pending_actions;
static GList *pending_commits;
static gint async_reload_starts;
static gint async_enable_starts;
static gint async_configure_starts;
static gint async_commit_starts;
static gint error_calls;
static gchar *last_error;
static gint current_index;

static void reset_async_fakes(void)
{
	GList *node;

	for (node = pending_reloads; node; node = node->next)
	{
		PendingRequest *req = node->data;

		g_clear_object(&req->cancel);
		g_free(req);
	}
	g_list_free(pending_reloads);
	pending_reloads = NULL;
	for (node = pending_actions; node; node = node->next)
	{
		PendingRequest *req = node->data;

		g_clear_object(&req->cancel);
		g_free(req);
	}
	g_list_free(pending_actions);
	pending_actions = NULL;
	for (node = pending_commits; node; node = node->next)
	{
		PendingRequest *req = node->data;

		g_clear_object(&req->cancel);
		g_free(req);
	}
	g_list_free(pending_commits);
	pending_commits = NULL;
	async_reload_starts = 0;
	async_enable_starts = 0;
	async_configure_starts = 0;
	async_commit_starts = 0;
	error_calls = 0;
	g_free(last_error);
	last_error = NULL;
}

static PendingRequest *add_pending(GList **list,
				   PrefPluginAsyncDone done, gpointer data,
				   GCancellable *cancel, gint index,
				   gboolean enabled)
{
	PendingRequest *req = g_new0(PendingRequest, 1);

	req->done = done;
	req->data = data;
	req->cancel = cancel ? g_object_ref(cancel) : NULL;
	req->index = index;
	req->enabled = enabled;
	*list = g_list_append(*list, req);
	return req;
}

static void fake_reload_async(PrefPluginAsyncDone done, gpointer data,
			      GCancellable *cancel)
{
	async_reload_starts++;
	add_pending(&pending_reloads, done, data, cancel, -1, FALSE);
}

static void fake_set_enabled_async(gint index, gboolean enabled,
				   PrefPluginAsyncDone done, gpointer data,
				   GCancellable *cancel)
{
	async_enable_starts++;
	add_pending(&pending_actions, done, data, cancel, index, enabled);
}

static void fake_configure_async(gint index, PrefPluginAsyncDone done,
				 gpointer data, GCancellable *cancel)
{
	(void) index;
	async_configure_starts++;
	add_pending(&pending_actions, done, data, cancel, index, FALSE);
}

static void fake_commit_async(gint index, PrefPluginAsyncDone done,
			      gpointer data, GCancellable *cancel)
{
	async_commit_starts++;
	add_pending(&pending_commits, done, data, cancel, index, TRUE);
}

static void fake_error(const gchar *message)
{
	error_calls++;
	g_free(last_error);
	last_error = g_strdup(message);
}

static void complete_reload(gboolean ok)
{
	PendingRequest *req = pending_reloads->data;

	if (ok)
		fake_reload();
	pending_reloads = g_list_remove(pending_reloads, req);
	req->done(ok, ok ? NULL : "reload failed", req->data);
	g_clear_object(&req->cancel);
	g_free(req);
}

static void complete_action(gboolean ok)
{
	PendingRequest *req = pending_actions->data;
	FakePlugin *fake = fake_items ? g_list_nth_data(fake_items, req->index) :
					NULL;

	if (ok && fake && async_configure_starts == 0)
		fake->enabled = req->enabled;
	pending_actions = g_list_remove(pending_actions, req);
	req->done(ok, ok ? NULL : "action failed", req->data);
	g_clear_object(&req->cancel);
	g_free(req);
}

static void complete_commit(gboolean ok)
{
	PendingRequest *req = pending_commits->data;

	pending_commits = g_list_remove(pending_commits, req);
	req->done(ok, ok ? NULL : "commit failed", req->data);
	g_clear_object(&req->cancel);
	g_free(req);
}

static PrefPluginOps make_ops(void);

static gint fake_current(void)
{
	return current_index;
}

static PrefPluginOps make_async_ops(PrefPluginContainer container,
				    gboolean deferred)
{
	PrefPluginOps ops = make_ops();

	ops.container = container;
	ops.deferred_commit = deferred;
	ops.reload = NULL;
	ops.set_enabled = NULL;
	ops.configure = NULL;
	ops.about = NULL;
	ops.commit = NULL;
	ops.reload_async = fake_reload_async;
	ops.set_enabled_async = fake_set_enabled_async;
	ops.configure_async = fake_configure_async;
	ops.commit_async = fake_commit_async;
	ops.error = fake_error;
	return ops;
}

static PrefPluginOps make_ops(void)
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

static void pump_iterations(guint count)
{
	guint i;

	for (i = 0; i < count; i++)
		g_main_context_iteration(NULL, FALSE);
}

static void pump_until_reload(gint target, guint max)
{
	guint i;

	for (i = 0; i < max && reload_calls < target; i++)
		g_main_context_iteration(NULL, FALSE);
}

static PrefPluginPage *visible_page(PrefPluginOps *ops, GtkWidget **list_out)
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

static void test_async_poll_bounded_and_refresh(void)
{
	PrefPluginOps ops = make_async_ops(PREF_CONTAINER_LIST, FALSE);
	PrefPluginPage *page;
	GtkWidget *list;

	reset_fakes();
	reset_async_fakes();
	page = visible_page(&ops, &list);
	pump_iterations(20);
	g_assert_cmpint(async_reload_starts, ==, 1);
	g_assert_cmpint(reload_calls, ==, 0);
	pump_iterations(20);
	g_assert_cmpint(async_reload_starts, ==, 1);
	complete_reload(TRUE);
	g_assert_cmpint(reload_calls, ==, 1);
	g_assert_true(gtk_check_button_get_active(
		GTK_CHECK_BUTTON(row_check(list, 0))));
	g_assert_false(gtk_check_button_get_active(
		GTK_CHECK_BUTTON(row_check(list, 1))));
	pump_iterations(4);
	g_assert_cmpint(async_reload_starts, ==, 2);
	prefplugin_page_set_visible(page, FALSE);
	g_assert_cmpint(g_list_length(pending_reloads), ==, 1);
	g_assert_true(g_cancellable_is_cancelled(
		((PendingRequest *) pending_reloads->data)->cancel));
	gint starts = async_reload_starts;
	pump_iterations(20);
	g_assert_cmpint(async_reload_starts, ==, starts);
	complete_reload(TRUE);
	reset_async_fakes();
}

static void test_async_poll_late_reply_after_destroy(void)
{
	PrefPluginOps ops = make_async_ops(PREF_CONTAINER_LIST, FALSE);
	PrefPluginPage *page;
	GtkWidget *window;
	GtkWidget *list;
	GCancellable *cancel;

	reset_fakes();
	reset_async_fakes();
	page = prefplugin_page_new(&ops);
	window = gtk_window_new();
	gtk_window_set_child(GTK_WINDOW(window),
			     prefplugin_page_widget(page));
	list = find_widget(prefplugin_page_widget(page), GTK_TYPE_LIST_BOX);
	(void) list;
	prefplugin_page_set_poll_interval(page, 0);
	prefplugin_page_set_visible(page, TRUE);
	pump_until_reload(1, 20);
	g_assert_cmpint(async_reload_starts, ==, 1);
	cancel = ((PendingRequest *) pending_reloads->data)->cancel;
	gtk_window_destroy(GTK_WINDOW(window));
	g_assert_true(g_cancellable_is_cancelled(cancel));
	complete_reload(TRUE);
	g_assert_cmpint(reload_calls, ==, 1);
	reset_async_fakes();
}

static void test_async_actions_and_failure(void)
{
	PrefPluginOps ops = make_async_ops(PREF_CONTAINER_LIST, FALSE);
	PrefPluginPage *page;
	GtkWidget *list;
	GtkWidget *check;

	reset_fakes();
	reset_async_fakes();
	page = visible_page(&ops, &list);
	check = row_check(list, 0);
	gtk_check_button_set_active(GTK_CHECK_BUTTON(check), TRUE);
	g_assert_cmpint(async_enable_starts, ==, 1);
	g_assert_cmpint(set_enabled_calls, ==, 0);
	g_assert_true(gtk_check_button_get_active(GTK_CHECK_BUTTON(check)));
	complete_action(TRUE);
	g_assert_true(gtk_check_button_get_active(
		GTK_CHECK_BUTTON(row_check(list, 0))));

	check = row_check(list, 1);
	g_assert_true(gtk_check_button_get_active(GTK_CHECK_BUTTON(check)));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(check), FALSE);
	g_assert_cmpint(async_enable_starts, ==, 2);
	complete_action(FALSE);
	g_assert_cmpint(error_calls, ==, 1);
	g_assert_cmpstr(last_error, ==, "action failed");
	g_assert_true(gtk_check_button_get_active(
		GTK_CHECK_BUTTON(row_check(list, 1))));

	gtk_list_box_select_row(GTK_LIST_BOX(list),
				gtk_list_box_get_row_at_index(
					GTK_LIST_BOX(list), 1));
	prefplugin_page_configure_selected(page);
	g_assert_cmpint(async_configure_starts, ==, 1);
	complete_action(FALSE);
	g_assert_cmpint(error_calls, ==, 2);
	prefplugin_page_set_visible(page, FALSE);
	reset_async_fakes();
}

typedef struct
{
	gint calls;
	gboolean last_ok;
} CommitResult;

static void commit_done(gboolean ok, gpointer data)
{
	CommitResult *result = data;

	result->calls++;
	result->last_ok = ok;
}

static void test_async_commit_state(void)
{
	PrefPluginOps ops = make_async_ops(PREF_CONTAINER_DROPDOWN, TRUE);
	PrefPluginPage *page;
	GtkWidget *drop;
	CommitResult result = { 0, FALSE };

	reset_fakes();
	reset_async_fakes();
	ops.current = fake_current;
	current_index = 0;
	page = prefplugin_page_new(&ops);
	drop = find_widget(prefplugin_page_widget(page), GTK_TYPE_DROP_DOWN);
	gtk_drop_down_set_selected(GTK_DROP_DOWN(drop), 1);
	prefplugin_page_commit_async(page, commit_done, &result);
	g_assert_cmpint(async_commit_starts, ==, 1);
	complete_commit(FALSE);
	g_assert_cmpint(result.calls, ==, 1);
	g_assert_false(result.last_ok);
	g_assert_cmpint(error_calls, ==, 0);
	prefplugin_page_commit_async(page, commit_done, &result);
	g_assert_cmpint(async_commit_starts, ==, 2);
	complete_commit(TRUE);
	g_assert_cmpint(result.calls, ==, 2);
	g_assert_true(result.last_ok);
	prefplugin_page_commit_async(page, commit_done, &result);
	g_assert_cmpint(result.calls, ==, 3);
	g_assert_true(result.last_ok);
	g_assert_cmpint(async_commit_starts, ==, 2);
	reset_async_fakes();
}

int main(void)
{
	gtk_init();

	test_hidden_page_does_not_poll();
	test_poll_reflects_external_changes();
	test_poll_preserves_selection_and_scroll();
	test_toggle_works_while_polling();
	test_async_poll_bounded_and_refresh();
	test_async_poll_late_reply_after_destroy();
	test_async_actions_and_failure();
	test_async_commit_state();

	g_print("test-prefplugin-poll: OK\n");
	return 0;
}
