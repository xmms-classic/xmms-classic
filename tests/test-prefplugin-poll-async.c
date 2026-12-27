#include "test-prefplugin-poll-support.h"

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
static GThread *error_thread;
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
	error_thread = NULL;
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
	error_thread = g_thread_self();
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

void test_async_poll_bounded_and_refresh(void)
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

void test_async_poll_late_reply_after_destroy(void)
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

	ops = make_async_ops(PREF_CONTAINER_LIST, FALSE);
	reset_fakes();
	reset_async_fakes();
	page = prefplugin_page_new(&ops);
	window = gtk_window_new();
	gtk_window_set_child(GTK_WINDOW(window),
			     prefplugin_page_widget(page));
	list = find_widget(prefplugin_page_widget(page), GTK_TYPE_LIST_BOX);
	gtk_list_box_select_row(GTK_LIST_BOX(list),
				gtk_list_box_get_row_at_index(
					GTK_LIST_BOX(list), 1));
	prefplugin_page_configure_selected(page);
	g_assert_cmpint(async_configure_starts, ==, 1);
	cancel = ((PendingRequest *) pending_actions->data)->cancel;
	gtk_window_destroy(GTK_WINDOW(window));
	g_assert_true(g_cancellable_is_cancelled(cancel));
	complete_action(FALSE);
	g_assert_cmpint(error_calls, ==, 0);
	g_assert_null(last_error);
	reset_async_fakes();
}

void test_async_actions_and_failure(void)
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

void test_async_commit_state(void)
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

typedef struct
{
	PendingRequest *request;
	gboolean ok;
}
DeferredDone;

static gboolean deliver_action_on_main(gpointer data)
{
	DeferredDone *deferred = data;
	PendingRequest *req = deferred->request;

	pending_actions = g_list_remove(pending_actions, req);
	req->done(deferred->ok, deferred->ok ? NULL : "late failure",
		  req->data);
	g_clear_object(&req->cancel);
	g_free(req);
	g_free(deferred);
	return G_SOURCE_REMOVE;
}

void test_async_teardown_and_context(void)
{
	PrefPluginOps ops = make_async_ops(PREF_CONTAINER_LIST, FALSE);
	PrefPluginPage *page;
	GtkWidget *window;
	GtkWidget *list;
	GCancellable *cancel1;
	GCancellable *cancel2;
	PendingRequest *req;
	DeferredDone *deferred;

	reset_fakes();
	reset_async_fakes();
	page = prefplugin_page_new(&ops);
	window = gtk_window_new();
	gtk_window_set_child(GTK_WINDOW(window),
			     prefplugin_page_widget(page));
	list = find_widget(prefplugin_page_widget(page), GTK_TYPE_LIST_BOX);
	gtk_list_box_select_row(GTK_LIST_BOX(list),
				gtk_list_box_get_row_at_index(
					GTK_LIST_BOX(list), 0));
	prefplugin_page_configure_selected(page);
	g_assert_cmpint(async_configure_starts, ==, 1);
	req = pending_actions->data;
	deferred = g_new0(DeferredDone, 1);
	deferred->request = req;
	deferred->ok = FALSE;
	g_main_context_invoke(NULL, deliver_action_on_main, deferred);
	while (error_calls == 0)
		g_main_context_iteration(NULL, TRUE);
	g_assert_cmpint(error_calls, ==, 1);
	GThread *current = g_thread_self();
	g_assert_true(error_thread == current);
	g_assert_cmpstr(last_error, ==, "late failure");

	gtk_check_button_set_active(
		GTK_CHECK_BUTTON(row_check(list, 0)), TRUE);
	g_assert_cmpint(async_enable_starts, ==, 1);
	gtk_list_box_select_row(GTK_LIST_BOX(list),
				gtk_list_box_get_row_at_index(
					GTK_LIST_BOX(list), 1));
	prefplugin_page_configure_selected(page);
	g_assert_cmpint(async_configure_starts, ==, 2);
	g_assert_cmpint(g_list_length(pending_actions), ==, 2);
	cancel1 = ((PendingRequest *) pending_actions->data)->cancel;
	cancel2 = ((PendingRequest *) pending_actions->next->data)->cancel;
	gtk_window_destroy(GTK_WINDOW(window));
	g_assert_true(g_cancellable_is_cancelled(cancel1));
	g_assert_true(g_cancellable_is_cancelled(cancel2));
	complete_action(FALSE);
	complete_action(FALSE);
	g_assert_cmpint(error_calls, ==, 1);
	reset_async_fakes();
}
