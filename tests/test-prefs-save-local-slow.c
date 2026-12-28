#include "test-prefs-save-local-support.h"

#include "../prefs/prefs_client_private.h"

#include <string.h>

static gint server_finished_requests(void)
{
	gint finished;

	g_mutex_lock(&server.lock);
	finished = server.finished_requests;
	g_mutex_unlock(&server.lock);
	return finished;
}

static gint finished_target;

static gint snapshot_target;

static gboolean snapshot_started_reached(gpointer data)
{
	gint started;
	(void) data;

	g_mutex_lock(&server.lock);
	started = server.config_snapshot_started;
	g_mutex_unlock(&server.lock);
	return started >= snapshot_target;
}

static gboolean finished_reached(gpointer data)
{
	(void) data;
	return server_finished_requests() >= finished_target;
}

typedef struct
{
	PrefsClient *client;
	PrefsWindow *window;
} QuiesceState;

static gboolean client_quiescent(gpointer data)
{
	QuiesceState *state = data;

	return g_atomic_int_get(&state->client->pending_requests) == 0 &&
	       g_atomic_int_get(&state->client->queued_requests) == 0;
}

static void wait_client_quiescent(PrefsClient *client, PrefsWindow *window)
{
	QuiesceState state = { client, window };

	g_assert_true(pump_until(client_quiescent, &state));
}

void test_slow_initial_reads_keep_gtk_usable(void)
{
	PrefsClient *client = connect_client();
	PrefsWindow *window;
	gboolean destroyed = FALSE;
	LoadState state = { FALSE, FALSE };
	GtkWidget *apply;
	gint before;

	g_mutex_lock(&server.lock);
	before = server.config_snapshot_started;
	g_mutex_unlock(&server.lock);
	prefs_fake_server_hold_next(&server, CMD_CONFIG_SNAPSHOT);
	window = prefs_window_new(client);
	g_assert_nonnull(window);
	g_signal_connect(prefs_window_widget(window), "destroy",
			 G_CALLBACK(track_destroy), &destroyed);
	prefs_window_load_async(window, load_done, &state);
	snapshot_target = before + 1;
	g_assert_true(pump_until(snapshot_started_reached, NULL));
	g_assert_false(state.done);
	apply = find_button(prefs_window_widget(window), "Apply");
	g_assert_nonnull(apply);
	g_assert_false(gtk_widget_get_sensitive(apply));

	prefs_fake_server_release_hold(&server);
	g_assert_true(pump_until(load_ready, &state));
	g_assert_true(state.ok);
	g_assert_true(gtk_widget_get_sensitive(apply));
	g_assert_false(destroyed);
	prefs_client_free(client);
}

void test_slow_apply_close_cancels_late_reply(void)
{
	PrefsClient *client = connect_client();
	gboolean destroyed;
	PrefsWindow *window = build_window(client, &destroyed);
	gint sets_before = server.config_set_calls;
	gint finished_before = server_finished_requests();
	gint before = server_request_started();
	QuiesceState state;

	set_entry(stack_page(window, "fonts"), 0, "changed-font");
	prefs_fake_server_hold_next(&server, CMD_CONFIG_APPLY);
	click(window, "OK");
	request_target = before + 1;
	g_assert_true(pump_until(request_started_reached, NULL));
	g_assert_false(destroyed);
	click(window, "Cancel");
	g_assert_true(destroyed);
	prefs_fake_server_release_hold(&server);
	finished_target = finished_before + 1;
	g_assert_true(pump_until(finished_reached, NULL));
	state.client = client;
	state.window = window;
	wait_client_quiescent(client, window);
	g_assert_true(destroyed);
	g_assert_cmpint(server.config_set_calls, ==, sets_before);
	g_assert_cmpint(message_calls, ==, 0);
	prefs_client_free(client);
}

static gboolean row_toggle_cleared(gpointer data)
{
	GtkWidget *list = data;
	GtkWidget *check = find_widget(GTK_WIDGET(
		gtk_list_box_get_row_at_index(GTK_LIST_BOX(list), 0)),
		GTK_TYPE_CHECK_BUTTON, 0);

	return check && !gtk_check_button_get_active(GTK_CHECK_BUTTON(check));
}

void test_plugin_toggle_failure_is_explicit(void)
{
	PrefsClient *client = connect_client();
	gboolean destroyed;
	PrefsWindow *window = build_window(client, &destroyed);
	GtkWidget *page = stack_page(window, "effects");
	GtkWidget *check = find_widget(page, GTK_TYPE_CHECK_BUTTON, 0);
	GtkWidget *list = find_widget(page, GTK_TYPE_LIST_BOX, 0);
	gint calls_before;

	g_assert_nonnull(check);
	g_assert_true(gtk_check_button_get_active(GTK_CHECK_BUTTON(check)));
	g_mutex_lock(&server.lock);
	server.refuse_enable = TRUE;
	g_mutex_unlock(&server.lock);
	calls_before = server_enable_calls();
	gtk_check_button_set_active(GTK_CHECK_BUTTON(check), FALSE);
	enable_target = calls_before + 1;
	g_assert_true(pump_until(enable_reached, NULL));
	g_assert_true(pump_until(message_ready, NULL));
	g_assert_cmpint(message_calls, ==, 1);
	g_assert_nonnull(last_message);
	g_assert_nonnull(strstr(last_message, "rejected"));
	check = find_widget(GTK_WIDGET(gtk_list_box_get_row_at_index(
		GTK_LIST_BOX(list), 0)), GTK_TYPE_CHECK_BUTTON, 0);
	g_assert_true(gtk_check_button_get_active(GTK_CHECK_BUTTON(check)));

	g_mutex_lock(&server.lock);
	server.refuse_enable = FALSE;
	g_mutex_unlock(&server.lock);
	gtk_check_button_set_active(GTK_CHECK_BUTTON(check), FALSE);
	enable_target = calls_before + 2;
	g_assert_true(pump_until(enable_reached, NULL));
	g_assert_true(pump_until(row_toggle_cleared, list));
	click(window, "Cancel");
	g_assert_true(destroyed);
	g_assert_cmpint(message_calls, ==, 1);
	prefs_client_free(client);
}

void test_slow_plugin_action_close_cancels(void)
{
	PrefsClient *client = connect_client();
	gboolean destroyed;
	PrefsWindow *window = build_window(client, &destroyed);
	GtkWidget *page = stack_page(window, "effects");
	GtkWidget *check = find_widget(page, GTK_TYPE_CHECK_BUTTON, 0);
	gint finished_before = server_finished_requests();
	gint before = server_request_started();

	g_assert_nonnull(check);
	prefs_fake_server_hold_next(&server, CMD_PLUGIN_SET_ENABLED_IDENTITY);
	gtk_check_button_set_active(GTK_CHECK_BUTTON(check), FALSE);
	request_target = before + 1;
	g_assert_true(pump_until(request_started_reached, NULL));
	g_assert_false(destroyed);
	click(window, "Cancel");
	g_assert_true(destroyed);
	prefs_fake_server_release_hold(&server);
	finished_target = finished_before + 1;
	g_assert_true(pump_until(finished_reached, NULL));
	wait_client_quiescent(client, window);
	g_assert_true(destroyed);
	g_assert_cmpint(server_enable_calls(), ==, 0);
	g_assert_cmpint(message_calls, ==, 0);
	prefs_client_free(client);
}

static gboolean snapshot_started_ready(gpointer data)
{
	gboolean started;

	(void) data;
	g_mutex_lock(&server.lock);
	started = server.config_snapshot_started > 0;
	g_mutex_unlock(&server.lock);
	return started;
}

void test_initial_load_guards_and_cancels(void)
{
	PrefsClient *client;
	PrefsWindow *window;
	LoadState state = { FALSE, FALSE };
	GtkWidget *realtime;
	GtkWidget *check;
	gboolean destroyed = FALSE;

	client = connect_client();
	prefs_fake_server_set_delay(&server, CMD_CONFIG_SNAPSHOT, 150);
	prefs_fake_server_set_value(&server, "smooth_title_scroll", "TRUE");
	window = prefs_window_new(client);
	g_signal_connect(prefs_window_widget(window), "destroy",
			 G_CALLBACK(track_destroy), &destroyed);
	realtime = find_check_button(stack_page(window, "options"),
				     "Use realtime priority when available");
	check = find_check_button(stack_page(window, "options"),
				  "Smooth title scroll");
	g_assert_nonnull(realtime);
	g_assert_nonnull(check);
	g_assert_false(gtk_check_button_get_active(GTK_CHECK_BUTTON(realtime)));
	g_assert_false(gtk_check_button_get_active(GTK_CHECK_BUTTON(check)));
	prefs_window_load_async(window, load_done, &state);
	g_assert_true(pump_until(snapshot_started_ready, NULL));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(realtime), TRUE);
	g_assert_cmpint(message_calls, ==, 0);
	g_object_ref(check);
	gtk_window_destroy(GTK_WINDOW(prefs_window_widget(window)));
	g_assert_true(destroyed);
	g_assert_true(pump_until(load_ready, &state));
	g_assert_false(state.ok);
	g_assert_false(gtk_check_button_get_active(GTK_CHECK_BUTTON(check)));
	g_assert_cmpint(message_calls, ==, 0);
	g_object_unref(check);
	prefs_client_free(client);
}

void test_startup_failure_shows_error_keeps_page_insensitive(void)
{
	PrefsClient *client;
	PrefsWindow *window;
	LoadState state = { FALSE, FALSE };
	GtkWidget *apply;
	GtkWidget *ok;
	gboolean destroyed = FALSE;

	client = connect_client();
	prefs_fake_server_mark_missing(&server, "playlist_font");
	window = prefs_window_new(client);
	g_signal_connect(prefs_window_widget(window), "destroy",
			 G_CALLBACK(track_destroy), &destroyed);
	prefs_window_load_async(window, load_done, &state);
	g_assert_true(pump_until(load_ready, &state));
	g_assert_false(state.ok);
	g_assert_cmpint(message_calls, ==, 1);
	g_assert_nonnull(last_message);
	g_assert_nonnull(strstr(last_message, "Unable to read preferences"));
	apply = find_button(prefs_window_widget(window), "Apply");
	ok = find_button(prefs_window_widget(window), "OK");
	g_assert_nonnull(apply);
	g_assert_nonnull(ok);
	g_assert_false(gtk_widget_get_sensitive(apply));
	g_assert_false(gtk_widget_get_sensitive(ok));
	gtk_window_destroy(GTK_WINDOW(prefs_window_widget(window)));
	g_assert_true(destroyed);
	prefs_client_free(client);
}

void test_options_conflict_refreshes_ui(void)
{
	PrefsClient *client = connect_client();
	PrefsWindow *window;
	gboolean destroyed;
	GtkWidget *entry;
	gchar *value;
	gint apply_calls;

	window = build_window(client, &destroyed);
	entry = find_widget(stack_page(window, "fonts"), GTK_TYPE_ENTRY, 0);
	set_entry(stack_page(window, "fonts"), 0, "mine-font");
	prefs_fake_server_set_value(&server, "playlist_font", "core-font");
	apply_calls = server.config_apply_calls;
	click(window, "Apply");
	wait_apply(window);
	g_assert_false(destroyed);
	g_assert_cmpstr(gtk_editable_get_text(GTK_EDITABLE(entry)), ==,
			"core-font");
	g_assert_cmpstr(server.last_apply_key, ==, "playlist_font");
	g_assert_cmpstr(server.last_apply_baseline, ==, "fixed");
	g_assert_cmpstr(server.last_apply_value, ==, "mine-font");
	g_assert_cmpint(message_calls, ==, 1);
	g_assert_nonnull(last_message);
	g_assert_nonnull(strstr(last_message,
				 "Some settings were changed in the player."));
	value = prefs_fake_server_get_value(&server, "playlist_font");
	g_assert_cmpstr(value, ==, "core-font");
	g_free(value);
	g_assert_cmpint(server.config_apply_calls, ==, apply_calls + 1);
	click(window, "Apply");
	wait_apply(window);
	g_assert_cmpint(server.config_apply_calls, ==, apply_calls + 1);
	click(window, "Cancel");
	g_assert_true(destroyed);
	prefs_client_free(client);
}

void test_equalizer_conflict_refreshes_ui(void)
{
	PrefsClient *client = connect_client();
	PrefsWindow *window;
	gboolean destroyed;
	GtkWidget *entry;
	gchar *value;
	gint apply_calls;

	window = build_window(client, &destroyed);
	entry = find_widget(stack_page(window, "equalizer"),
			    GTK_TYPE_ENTRY, 0);
	set_entry(stack_page(window, "equalizer"), 0, "mine.preset");
	prefs_fake_server_set_value(&server, "eqpreset_default_file",
				    "core.preset");
	apply_calls = server.config_apply_calls;
	click(window, "Apply");
	wait_apply(window);
	g_assert_false(destroyed);
	g_assert_cmpstr(gtk_editable_get_text(GTK_EDITABLE(entry)), ==,
			"core.preset");
	g_assert_cmpstr(server.last_apply_key, ==, "eqpreset_default_file");
	g_assert_cmpstr(server.last_apply_baseline, ==,
			"dir_default.preset");
	g_assert_cmpstr(server.last_apply_value, ==, "mine.preset");
	g_assert_cmpint(message_calls, ==, 1);
	g_assert_nonnull(last_message);
	g_assert_nonnull(strstr(last_message,
				 "Some settings were changed in the player."));
	value = prefs_fake_server_get_value(&server, "eqpreset_default_file");
	g_assert_cmpstr(value, ==, "core.preset");
	g_free(value);
	g_assert_cmpint(server.config_apply_calls, ==, apply_calls + 1);
	click(window, "Apply");
	wait_apply(window);
	g_assert_cmpint(server.config_apply_calls, ==, apply_calls + 1);
	click(window, "Cancel");
	g_assert_true(destroyed);
	prefs_client_free(client);
}
