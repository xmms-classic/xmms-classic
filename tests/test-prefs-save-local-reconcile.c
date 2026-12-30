#include "test-prefs-save-local-support.h"

#include "../prefs/prefs_client_private.h"
#include "../prefs/prefs_window_private.h"
#include "../prefs/prefplugin_private.h"

#include <string.h>

void reset_reconcile_server_state(void)
{
	g_mutex_lock(&server.lock);
	server.drop_apply_reply = FALSE;
	server.drop_apply_reply_body = FALSE;
	server.drop_apply_changes = FALSE;
	server.drop_apply_changes_from = 0;
	server.hold_apply_reply = FALSE;
	server.apply_reply_reached = FALSE;
	server.apply_reply_released = FALSE;
	server.apply_reply_closed = FALSE;
	g_mutex_unlock(&server.lock);
}

static gint server_apply_calls(void)
{
	gint calls;

	g_mutex_lock(&server.lock);
	calls = server.config_apply_calls;
	g_mutex_unlock(&server.lock);
	return calls;
}

static gint server_changed_sets(void)
{
	gint calls;

	g_mutex_lock(&server.lock);
	calls = server.config_changed_sets;
	g_mutex_unlock(&server.lock);
	return calls;
}

static gint server_set_calls(void)
{
	gint calls;

	g_mutex_lock(&server.lock);
	calls = server.config_set_calls;
	g_mutex_unlock(&server.lock);
	return calls;
}

static gint server_apply_edits(void)
{
	gint edits;

	g_mutex_lock(&server.lock);
	edits = server.config_apply_edits;
	g_mutex_unlock(&server.lock);
	return edits;
}

static gint server_finished(void)
{
	gint finished;

	g_mutex_lock(&server.lock);
	finished = server.finished_requests;
	g_mutex_unlock(&server.lock);
	return finished;
}

static gint server_output_calls(void)
{
	gint calls;

	g_mutex_lock(&server.lock);
	calls = server.output_select_calls;
	g_mutex_unlock(&server.lock);
	return calls;
}

static gint server_selected_output(void)
{
	gint output;

	g_mutex_lock(&server.lock);
	output = server.selected_output;
	g_mutex_unlock(&server.lock);
	return output;
}

static void set_server_apply_mode(gboolean drop_reply, gboolean drop_changes)
{
	g_mutex_lock(&server.lock);
	server.drop_apply_reply = drop_reply;
	server.drop_apply_changes = drop_changes;
	g_mutex_unlock(&server.lock);
}

static gboolean apply_reply_reached(gpointer data)
{
	(void) data;
	return prefs_fake_server_apply_reply_reached(&server);
}

typedef struct
{
	PrefsClient *client;
} QuiesceState;

static gboolean client_quiescent(gpointer data)
{
	QuiesceState *state = data;

	return g_atomic_int_get(&state->client->pending_requests) == 0 &&
	       g_atomic_int_get(&state->client->queued_requests) == 0;
}

static gint finished_target;

static gboolean finished_reached(gpointer data)
{
	(void) data;
	return server_finished() >= finished_target;
}

void test_lost_apply_reply_reconciles(void)
{
	PrefsClient *client = connect_client();
	PrefsWindow *window;
	gboolean destroyed;
	GtkWidget *drop;
	GtkWidget *entry;
	gchar *value;
	gint target;
	gint apply_before = server_apply_calls();
	gint changed_before = server_changed_sets();
	gint set_before = server_set_calls();

	window = build_window(client, &destroyed);
	set_entry(stack_page(window, "fonts"), 0, "recovered-font");
	drop = find_widget(stack_page(window, "audio"), GTK_TYPE_DROP_DOWN, 0);
	target = window->output_page->baseline == 1 ? 0 : 1;
	gtk_drop_down_set_selected(GTK_DROP_DOWN(drop), target);
	set_server_apply_mode(TRUE, FALSE);
	click(window, "Apply");
	wait_apply(window);
	g_assert_false(destroyed);
	g_assert_cmpint(message_calls, ==, 0);
	g_assert_cmpint(server_apply_calls(), ==, apply_before + 1);
	g_assert_cmpint(server_changed_sets(), ==, changed_before + 1);
	g_assert_cmpint(server_output_calls(), ==, 1);
	g_assert_cmpint(server_selected_output(), ==, target);
	value = prefs_fake_server_get_value(&server, "playlist_font");
	g_assert_cmpstr(value, ==, "recovered-font");
	g_free(value);
	entry = find_widget(stack_page(window, "fonts"), GTK_TYPE_ENTRY, 0);
	g_assert_cmpstr(gtk_editable_get_text(GTK_EDITABLE(entry)), ==,
			"recovered-font");

	set_server_apply_mode(FALSE, FALSE);
	click(window, "Apply");
	wait_apply(window);
	g_assert_cmpint(server_apply_calls(), ==, apply_before + 1);
	g_assert_cmpint(server_changed_sets(), ==, changed_before + 1);
	g_assert_cmpint(server_output_calls(), ==, 1);
	g_assert_cmpint(server_set_calls(), ==, set_before + 1);
	click(window, "OK");
	g_assert_true(pump_until(destroyed_ready, &destroyed));
	g_assert_cmpint(server_changed_sets(), ==, changed_before + 1);
	prefs_client_free(client);
}

void test_uncertain_apply_reply_preserves_pending(void)
{
	PrefsClient *client = connect_client();
	PrefsWindow *window;
	gboolean destroyed;
	GtkWidget *drop;
	GtkWidget *entry;
	gchar *value;
	gint target;
	gint apply_before = server_apply_calls();
	gint changed_before = server_changed_sets();

	window = build_window(client, &destroyed);
	set_entry(stack_page(window, "fonts"), 0, "pending-font");
	drop = find_widget(stack_page(window, "audio"), GTK_TYPE_DROP_DOWN, 0);
	target = window->output_page->baseline == 1 ? 0 : 1;
	gtk_drop_down_set_selected(GTK_DROP_DOWN(drop), target);
	set_server_apply_mode(TRUE, FALSE);
	prefs_fake_server_mark_missing(&server, "playlist_font");
	click(window, "Apply");
	g_assert_true(pump_until(message_ready, NULL));
	wait_apply(window);
	g_assert_false(destroyed);
	g_assert_cmpint(message_calls, ==, 1);
	g_assert_nonnull(strstr(last_message, "Unable to confirm"));
	g_assert_nonnull(strstr(last_message, "may or may not"));
	g_assert_cmpint(server_changed_sets(), ==, changed_before + 1);
	g_assert_cmpint(server_output_calls(), ==, 0);
	g_assert_cmpint(server_selected_output(), ==, 0);
	entry = find_widget(stack_page(window, "fonts"), GTK_TYPE_ENTRY, 0);
	g_assert_cmpstr(gtk_editable_get_text(GTK_EDITABLE(entry)), ==,
			"pending-font");
	value = prefs_fake_server_get_value(&server, "playlist_font");
	g_assert_cmpstr(value, ==, "pending-font");
	g_free(value);

	set_server_apply_mode(FALSE, FALSE);
	prefs_fake_server_mark_missing(&server, NULL);
	click(window, "Apply");
	wait_apply(window);
	g_assert_cmpint(message_calls, ==, 1);
	g_assert_cmpint(server_apply_calls(), ==, apply_before + 2);
	g_assert_cmpint(server_changed_sets(), ==, changed_before + 1);
	g_assert_cmpint(server_output_calls(), ==, 1);
	g_assert_cmpint(server_selected_output(), ==, target);
	click(window, "OK");
	g_assert_true(pump_until(destroyed_ready, &destroyed));
	g_assert_cmpint(server_changed_sets(), ==, changed_before + 1);
	prefs_client_free(client);
}

void test_close_after_acceptance_reconciles(void)
{
	PrefsClient *client = connect_client();
	PrefsWindow *window;
	gboolean destroyed;
	QuiesceState quiesce;
	gint changed_before = server_changed_sets();
	gint set_before = server_set_calls();
	gint finished_before = server_finished();
	gchar *value;

	window = build_window(client, &destroyed);
	set_entry(stack_page(window, "fonts"), 0, "close-font");
	prefs_fake_server_hold_apply_reply(&server);
	click(window, "OK");
	g_assert_true(pump_until(apply_reply_reached, NULL));
	g_assert_false(destroyed);
	click(window, "Cancel");
	g_assert_true(destroyed);
	prefs_fake_server_release_apply_reply(&server);
	finished_target = finished_before + 2;
	g_assert_true(pump_until(finished_reached, NULL));
	quiesce.client = client;
	g_assert_true(pump_until(client_quiescent, &quiesce));
	g_assert_cmpint(server_changed_sets(), ==, changed_before + 1);
	g_assert_cmpint(server_set_calls(), ==, set_before + 1);
	g_assert_cmpint(message_calls, ==, 0);
	value = prefs_fake_server_get_value(&server, "playlist_font");
	g_assert_cmpstr(value, ==, "close-font");
	g_free(value);
	g_assert_true(prefs_client_config_set_string(client, "xmms",
						      "playlist_font",
						      "close-font"));
	g_assert_cmpint(server_set_calls(), ==, set_before + 1);
	prefs_client_free(client);
}

static void test_truncated_reply_body_uncertain_preserves_pending(void)
{
	PrefsClient *client = connect_client();
	PrefsWindow *window;
	gboolean destroyed;
	GtkWidget *entry;
	gchar *value;
	gint apply_before = server_apply_calls();
	gint changed_before = server_changed_sets();

	window = build_window(client, &destroyed);
	set_entry(stack_page(window, "fonts"), 0, "truncated-font");
	g_mutex_lock(&server.lock);
	server.drop_apply_reply_body = TRUE;
	g_mutex_unlock(&server.lock);
	prefs_fake_server_mark_missing(&server, "playlist_font");
	click(window, "Apply");
	g_assert_true(pump_until(message_ready, NULL));
	wait_apply(window);
	g_assert_false(destroyed);
	g_assert_cmpint(message_calls, ==, 1);
	g_assert_nonnull(strstr(last_message, "Unable to confirm"));
	g_assert_cmpint(server_apply_calls(), ==, apply_before + 1);
	g_assert_cmpint(server_changed_sets(), ==, changed_before + 1);
	entry = find_widget(stack_page(window, "fonts"), GTK_TYPE_ENTRY, 0);
	g_assert_cmpstr(gtk_editable_get_text(GTK_EDITABLE(entry)), ==,
			"truncated-font");
	value = prefs_fake_server_get_value(&server, "playlist_font");
	g_assert_cmpstr(value, ==, "truncated-font");
	g_free(value);

	g_mutex_lock(&server.lock);
	server.drop_apply_reply_body = FALSE;
	g_mutex_unlock(&server.lock);
	prefs_fake_server_mark_missing(&server, NULL);
	click(window, "Apply");
	wait_apply(window);
	g_assert_cmpint(message_calls, ==, 1);
	g_assert_cmpint(server_apply_calls(), ==, apply_before + 2);
	g_assert_cmpint(server_changed_sets(), ==, changed_before + 1);
	click(window, "OK");
	g_assert_true(pump_until(destroyed_ready, &destroyed));
	g_assert_cmpint(server_changed_sets(), ==, changed_before + 1);
	prefs_client_free(client);
}

static void test_dropped_connection_preserves_pending(void)
{
	PrefsClient *client = connect_client();
	PrefsWindow *window;
	gboolean destroyed;
	GtkWidget *entry;
	gchar *value;
	gint apply_before = server_apply_calls();
	gint changed_before = server_changed_sets();

	window = build_window(client, &destroyed);
	set_entry(stack_page(window, "fonts"), 0, "reconnected-font");
	set_server_apply_mode(TRUE, TRUE);
	click(window, "Apply");
	g_assert_true(pump_until(message_ready, NULL));
	wait_apply(window);
	g_assert_false(destroyed);
	g_assert_cmpint(message_calls, ==, 1);
	g_assert_nonnull(strstr(last_message, "Unable to apply"));
	g_assert_cmpint(server_apply_calls(), ==, apply_before + 1);
	g_assert_cmpint(server_changed_sets(), ==, changed_before);
	entry = find_widget(stack_page(window, "fonts"), GTK_TYPE_ENTRY, 0);
	g_assert_cmpstr(gtk_editable_get_text(GTK_EDITABLE(entry)), ==,
			"reconnected-font");
	value = prefs_fake_server_get_value(&server, "playlist_font");
	g_assert_cmpstr(value, ==, "fixed");
	g_free(value);

	set_server_apply_mode(FALSE, FALSE);
	click(window, "Apply");
	wait_apply(window);
	g_assert_cmpint(message_calls, ==, 1);
	g_assert_cmpint(server_apply_calls(), ==, apply_before + 2);
	g_assert_cmpint(server_changed_sets(), ==, changed_before + 1);
	value = prefs_fake_server_get_value(&server, "playlist_font");
	g_assert_cmpstr(value, ==, "reconnected-font");
	g_free(value);
	click(window, "OK");
	g_assert_true(pump_until(destroyed_ready, &destroyed));
	g_assert_cmpint(server_changed_sets(), ==, changed_before + 1);
	prefs_client_free(client);
}

static void test_stale_unchanged_field_not_replayed(void)
{
	PrefsClient *client = connect_client();
	PrefsWindow *window;
	gboolean destroyed;
	GtkWidget *dim;
	gint edits_before = server_apply_edits();
	gint changed_before = server_changed_sets();
	gchar *value;

	window = build_window(client, &destroyed);
	prefs_fake_server_set_value(&server, "snap_distance", "30");
	dim = find_check_button(stack_page(window, "options"),
				"Dim titlebar when inactive");
	g_assert_nonnull(dim);
	gtk_check_button_set_active(GTK_CHECK_BUTTON(dim), TRUE);
	click(window, "Apply");
	wait_apply(window);
	g_assert_false(destroyed);
	g_assert_cmpint(message_calls, ==, 0);
	g_assert_cmpint(server_apply_edits(), ==, edits_before + 1);
	g_assert_cmpint(server_changed_sets(), ==, changed_before + 1);
	value = prefs_fake_server_get_value(&server, "snap_distance");
	g_assert_cmpstr(value, ==, "30");
	g_free(value);
	click(window, "OK");
	g_assert_true(pump_until(destroyed_ready, &destroyed));
	g_assert_cmpint(server_apply_edits(), ==, edits_before + 1);
	g_assert_cmpint(server_changed_sets(), ==, changed_before + 1);
	prefs_client_free(client);
}

static void test_mixed_reconcile_conflict_refreshes_without_replay(void)
{
	PrefsClient *client = connect_client();
	PrefsWindow *window;
	gboolean destroyed;
	GtkWidget *font;
	GtkWidget *main_font;
	gint apply_before = server_apply_calls();
	gint edits_before = server_apply_edits();
	gint changed_before = server_changed_sets();
	gchar *value;

	window = build_window(client, &destroyed);
	prefs_fake_server_set_value(&server, "playlist_font", "peer-font");
	set_entry(stack_page(window, "fonts"), 0, "mine-font");
	set_entry(stack_page(window, "fonts"), 1, "mine-main");
	g_mutex_lock(&server.lock);
	server.drop_apply_reply = TRUE;
	server.drop_apply_changes_from = 1;
	g_mutex_unlock(&server.lock);
	click(window, "Apply");
	g_assert_true(pump_until(message_ready, NULL));
	wait_apply(window);
	g_assert_false(destroyed);
	g_assert_cmpint(message_calls, ==, 1);
	g_assert_nonnull(strstr(last_message, "Unable to confirm"));
	g_assert_cmpint(server_apply_calls(), ==, apply_before + 1);
	g_assert_cmpint(server_changed_sets(), ==, changed_before);
	font = find_widget(stack_page(window, "fonts"), GTK_TYPE_ENTRY, 0);
	main_font = find_widget(stack_page(window, "fonts"),
				GTK_TYPE_ENTRY, 1);
	g_assert_cmpstr(gtk_editable_get_text(GTK_EDITABLE(font)), ==,
			"peer-font");
	g_assert_cmpstr(gtk_editable_get_text(GTK_EDITABLE(main_font)), ==,
			"mine-main");

	g_mutex_lock(&server.lock);
	server.drop_apply_reply = FALSE;
	server.drop_apply_changes_from = 0;
	g_mutex_unlock(&server.lock);
	click(window, "Apply");
	wait_apply(window);
	g_assert_cmpint(message_calls, ==, 1);
	g_assert_cmpint(server_apply_calls(), ==, apply_before + 2);
	g_assert_cmpint(server_apply_edits(), ==, edits_before + 3);
	g_assert_cmpint(server_changed_sets(), ==, changed_before + 1);
	value = prefs_fake_server_get_value(&server, "playlist_font");
	g_assert_cmpstr(value, ==, "peer-font");
	g_free(value);
	value = prefs_fake_server_get_value(&server, "mainwin_font");
	g_assert_cmpstr(value, ==, "mine-main");
	g_free(value);
	click(window, "OK");
	g_assert_true(pump_until(destroyed_ready, &destroyed));
	g_assert_cmpint(server_changed_sets(), ==, changed_before + 1);
	prefs_client_free(client);
}

static void test_cancel_after_edit_writes_nothing(void)
{
	PrefsClient *client = connect_client();
	PrefsWindow *window;
	gboolean destroyed;
	gint apply_before = server_apply_calls();
	gint sets_before = server_set_calls();

	window = build_window(client, &destroyed);
	set_entry(stack_page(window, "fonts"), 0, "discard-font");
	click(window, "Cancel");
	g_assert_true(destroyed);
	g_assert_cmpint(server_apply_calls(), ==, apply_before);
	g_assert_cmpint(server_set_calls(), ==, sets_before);
	g_assert_cmpint(message_calls, ==, 0);
	prefs_client_free(client);
}

void register_prefs_save_reconcile_tests(void)
{
	g_test_add_func("/prefs-save/edited-cancel-writes-nothing",
			test_cancel_after_edit_writes_nothing);
	g_test_add_func("/prefs-save/stale-unchanged-not-replayed",
			test_stale_unchanged_field_not_replayed);
	g_test_add_func("/prefs-save/mixed-reconcile-conflict-refresh",
			test_mixed_reconcile_conflict_refreshes_without_replay);
	g_test_add_func("/prefs-save/lost-reply-reconciles",
			test_lost_apply_reply_reconciles);
	g_test_add_func("/prefs-save/uncertain-reply-preserves-pending",
			test_uncertain_apply_reply_preserves_pending);
	g_test_add_func("/prefs-save/close-after-acceptance-reconciles",
			test_close_after_acceptance_reconciles);
	g_test_add_func(
		"/prefs-save/truncated-reply-body-preserves-pending",
		test_truncated_reply_body_uncertain_preserves_pending);
	g_test_add_func("/prefs-save/dropped-connection-preserves-pending",
			test_dropped_connection_preserves_pending);
}
