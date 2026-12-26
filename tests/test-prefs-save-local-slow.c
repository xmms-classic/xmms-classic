#include "test-prefs-save-local-support.h"

#include <string.h>

void test_slow_initial_reads_keep_gtk_usable(void)
{
	PrefsClient *client = connect_client();
	PrefsWindow *window;
	gboolean destroyed = FALSE;
	LoadState state = { FALSE, FALSE };
	GtkWidget *apply;
	gint before = server_request_started();
	gint iterations = 0;

	prefs_fake_server_set_delay(&server, CMD_CONFIG_GET, 400);
	window = prefs_window_new(client);
	g_assert_nonnull(window);
	g_signal_connect(prefs_window_widget(window), "destroy",
			 G_CALLBACK(track_destroy), &destroyed);
	prefs_window_load_async(window, load_done, &state);
	request_target = before + 1;
	while (!state.done && server_request_started() < request_target &&
	       iterations < 500)
	{
		g_main_context_iteration(NULL, FALSE);
		iterations++;
		g_usleep(1000);
	}
	g_assert_cmpint(iterations, >, 1);
	g_assert_cmpint(server_request_started(), >=, request_target);
	g_assert_false(state.done);
	apply = find_button(prefs_window_widget(window), "Apply");
	g_assert_nonnull(apply);
	g_assert_false(gtk_widget_get_sensitive(apply));

	prefs_fake_server_set_delay(&server, CMD_CONFIG_GET, 0);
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
	gint before = server_request_started();
	gint64 until;

	set_entry(stack_page(window, "fonts"), 0, "changed-font");
	prefs_fake_server_set_delay(&server, CMD_CONFIG_SET, 300);
	click(window, "OK");
	request_target = before + 1;
	g_assert_true(pump_until(request_started_reached, NULL));
	g_assert_false(destroyed);
	click(window, "Cancel");
	g_assert_true(destroyed);
	until = g_get_monotonic_time() + 450 * G_TIME_SPAN_MILLISECOND;
	while (g_get_monotonic_time() < until)
	{
		while (g_main_context_iteration(NULL, FALSE))
			;
		g_usleep(1000);
	}
	g_assert_true(destroyed);
	g_assert_cmpint(server.config_set_calls, ==, sets_before);
	g_assert_cmpint(message_calls, ==, 0);
	prefs_client_free(client);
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
	{
		gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;
		gboolean active = TRUE;

		while (active && g_get_monotonic_time() < deadline)
		{
			while (g_main_context_iteration(NULL, FALSE))
				;
			check = find_widget(GTK_WIDGET(
				gtk_list_box_get_row_at_index(
					GTK_LIST_BOX(list), 0)),
				GTK_TYPE_CHECK_BUTTON, 0);
			active = gtk_check_button_get_active(
				GTK_CHECK_BUTTON(check));
			g_usleep(1000);
		}
		g_assert_false(active);
	}
	click(window, "Cancel");
	g_assert_true(destroyed);
	g_assert_cmpint(message_calls, ==, 1);
	prefs_client_free(client);
}
