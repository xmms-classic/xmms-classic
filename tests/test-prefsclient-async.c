#include <glib.h>
#include <string.h>

#include "../prefs/prefs_client_private.h"
#include "test-prefsclient-support.h"

static void pump_until(volatile gint *done, gint target, guint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
			  (gint64) timeout_ms * G_TIME_SPAN_MILLISECOND;

	while (g_atomic_int_get(done) < target &&
	       g_get_monotonic_time() < deadline)
	{
		while (g_main_context_iteration(NULL, FALSE))
			;
		g_usleep(1000);
	}
	{
		gint reached = g_atomic_int_get(done);

		g_assert_cmpint(reached, >=, target);
	}
}

static gboolean request_started_ready(gpointer data)
{
	FakeServer *server = data;

	return server_request_started(server) >= 1;
}

static gboolean queued_ready(gpointer data)
{
	PrefsClient *client = data;

	return g_atomic_int_get(&client->queued_requests) >= 1;
}

static gboolean pump_state_until(gboolean (*predicate)(gpointer),
				 gpointer data, guint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
			  (gint64) timeout_ms * G_TIME_SPAN_MILLISECOND;

	while (!predicate(data) && g_get_monotonic_time() < deadline)
	{
		while (g_main_context_iteration(NULL, FALSE))
			;
		g_usleep(1000);
	}
	return predicate(data);
}

typedef struct
{
	volatile gint done;
	gchar *value;
	GError *error;
	pthread_t owner;
	gboolean on_owner;
	gboolean main_context;
} AsyncResult;

static void async_string_done(PrefsClient *client, const gchar *value,
			      const GError *error, gpointer data)
{
	AsyncResult *result = data;
	(void) client;
	result->value = g_strdup(value);
	result->error = error ? g_error_copy(error) : NULL;
	result->on_owner = pthread_equal(result->owner, pthread_self());
	result->main_context = g_main_context_is_owner(NULL);
	g_atomic_int_inc(&result->done);
}

static void async_action_done(PrefsClient *client, const GError *error,
			      gpointer data)
{
	AsyncResult *result = data;
	(void) client;
	result->error = error ? g_error_copy(error) : NULL;
	result->on_owner = pthread_equal(result->owner, pthread_self());
	result->main_context = g_main_context_is_owner(NULL);
	g_atomic_int_inc(&result->done);
}

static void async_register_done(PrefsClient *client, const GError *error,
				gpointer data)
{
	AsyncResult *result = data;
	(void) client;
	result->error = error ? g_error_copy(error) : NULL;
	result->on_owner = pthread_equal(result->owner, pthread_self());
	result->main_context = g_main_context_is_owner(NULL);
	g_atomic_int_inc(&result->done);
}

static void async_list_done(PrefsClient *client, GPtrArray *plugins,
			    const GError *error, gpointer data)
{
	AsyncResult *result = data;
	(void) client;
	result->error = error ? g_error_copy(error) : NULL;
	result->value = plugins ? g_strdup_printf("%u", plugins->len) : NULL;
	result->on_owner = pthread_equal(result->owner, pthread_self());
	result->main_context = g_main_context_is_owner(NULL);
	g_atomic_int_inc(&result->done);
}

static void init_result(AsyncResult *result)
{
	memset(result, 0, sizeof (*result));
	result->owner = pthread_self();
}

static void clear_result(AsyncResult *result)
{
	g_free(result->value);
	g_clear_error(&result->error);
}

void test_async_main_context(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	AsyncResult result;

	server_start(&server, session);
	client = prefs_client_new(session);
	server_hold_next(&server, CMD_CONFIG_GET);
	init_result(&result);
	prefs_client_config_get_string_async(client, "xmms", "playlist_font",
					     NULL, async_string_done, &result);
	g_assert_true(pump_state_until(request_started_ready, &server, 1000));
	{
		gint done = g_atomic_int_get(&result.done);

		g_assert_cmpint(done, ==, 0);
	}
	server_release_hold(&server);
	pump_until(&result.done, 1, 2000);
	g_assert_null(result.error);
	g_assert_cmpstr(result.value, ==, "font-x");
	g_assert_true(result.on_owner);
	g_assert_true(result.main_context);
	clear_result(&result);
	prefs_client_free(client);
	server_stop(&server);
}

void test_async_timeout(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	AsyncResult result;

	server_start(&server, session);
	client = prefs_client_new(session);
	prefs_client_set_timeout_ms(client, 60);
	server_hold_next(&server, CMD_CONFIG_GET);
	init_result(&result);
	prefs_client_config_get_string_async(client, "xmms", "playlist_font",
					     NULL, async_string_done, &result);
	pump_until(&result.done, 1, 1000);
	g_assert_nonnull(result.error);
	g_assert_cmpint(result.error->code, ==, PREFS_CLIENT_ERROR_TIMEOUT);
	g_assert_true(result.on_owner);
	server_release_hold(&server);
	clear_result(&result);
	prefs_client_free(client);
	server_stop(&server);
}

void test_async_cancel(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	AsyncResult result;
	GCancellable *cancel;
	gboolean started;

	server_start(&server, session);
	client = prefs_client_new(session);
	server_hold_next(&server, CMD_CONFIG_GET);
	cancel = g_cancellable_new();
	init_result(&result);
	prefs_client_config_get_string_async(client, "xmms", "playlist_font",
					     cancel, async_string_done, &result);
	started = pump_state_until(request_started_ready, &server, 1000);
	g_assert_true(started);
	g_cancellable_cancel(cancel);
	pump_until(&result.done, 1, 1000);
	g_assert_nonnull(result.error);
	g_assert_cmpint(result.error->code, ==, PREFS_CLIENT_ERROR_CANCELLED);
	g_assert_true(result.on_owner);
	server_release_hold(&server);
	clear_result(&result);
	g_object_unref(cancel);
	prefs_client_free(client);
	server_stop(&server);
}

void test_async_queued_cancel(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	AsyncResult first;
	AsyncResult second;
	AsyncResult third;
	GCancellable *cancel;

	server_start(&server, session);
	client = prefs_client_new(session);
	server_hold_next(&server, CMD_CONFIG_GET);
	init_result(&first);
	prefs_client_config_get_string_async(client, "xmms", "playlist_font",
					     NULL, async_string_done, &first);
	g_assert_true(pump_state_until(request_started_ready, &server, 1000));
	cancel = g_cancellable_new();
	init_result(&second);
	prefs_client_config_get_string_async(client, "xmms", "snap_distance",
					     cancel, async_string_done,
					     &second);
	g_assert_true(pump_state_until(queued_ready, client, 1000));
	g_cancellable_cancel(cancel);
	pump_until(&second.done, 1, 1000);
	g_assert_nonnull(second.error);
	g_assert_cmpint(second.error->code, ==, PREFS_CLIENT_ERROR_CANCELLED);
	g_assert_true(second.on_owner);
	{
		gint first_done = g_atomic_int_get(&first.done);

		g_assert_cmpint(first_done, ==, 0);
	}
	server_release_hold(&server);
	pump_until(&first.done, 1, 2000);
	g_assert_null(first.error);
	g_assert_cmpstr(first.value, ==, "font-x");
	g_assert_cmpint(server.config_get_calls, ==, 1);
	init_result(&third);
	prefs_client_config_get_string_async(client, "xmms", "snap_distance",
					     NULL, async_string_done, &third);
	pump_until(&third.done, 1, 2000);
	g_assert_null(third.error);
	g_assert_cmpstr(third.value, ==, "17");
	g_assert_cmpint(server.config_get_calls, ==, 2);
	clear_result(&first);
	clear_result(&second);
	clear_result(&third);
	g_object_unref(cancel);
	prefs_client_free(client);
	server_stop(&server);
}

void test_async_queued_deadline(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	AsyncResult first;
	AsyncResult second;

	server_start(&server, session);
	client = prefs_client_new(session);
	prefs_client_set_timeout_ms(client, 60000);
	server_hold_next(&server, CMD_CONFIG_GET);
	init_result(&first);
	prefs_client_config_get_string_async(client, "xmms", "playlist_font",
					     NULL, async_string_done, &first);
	g_assert_true(pump_state_until(request_started_ready, &server, 1000));
	prefs_client_set_timeout_ms(client, 60);
	init_result(&second);
	prefs_client_config_get_string_async(client, "xmms", "snap_distance",
					     NULL, async_string_done, &second);
	g_assert_true(pump_state_until(queued_ready, client, 1000));
	pump_until(&second.done, 1, 2000);
	g_assert_nonnull(second.error);
	g_assert_cmpint(second.error->code, ==, PREFS_CLIENT_ERROR_TIMEOUT);
	g_assert_true(second.on_owner);
	{
		gint first_done = g_atomic_int_get(&first.done);

		g_assert_cmpint(first_done, ==, 0);
	}
	server_release_hold(&server);
	pump_until(&first.done, 1, 2000);
	g_assert_null(first.error);
	g_assert_cmpstr(first.value, ==, "font-x");
	g_assert_cmpint(server.config_get_calls, ==, 1);
	clear_result(&first);
	clear_result(&second);
	prefs_client_free(client);
	server_stop(&server);
}

void test_async_disconnect_vs_duplicate(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *first;
	PrefsClient *second;
	PrefsClient *missing;
	AsyncResult duplicate;
	AsyncResult disconnected;

	server_start(&server, session);
	first = prefs_client_new(session);
	second = prefs_client_new(session);
	missing = prefs_client_new(session + 1);
	g_assert_true(prefs_client_register(first, "preferences"));
	init_result(&duplicate);
	prefs_client_register_async(second, "preferences", NULL,
				    async_register_done, &duplicate);
	pump_until(&duplicate.done, 1, 1000);
	g_assert_nonnull(duplicate.error);
	g_assert_cmpint(duplicate.error->code, ==,
			PREFS_CLIENT_ERROR_DUPLICATE);
	g_assert_true(duplicate.on_owner);
	init_result(&disconnected);
	prefs_client_register_async(missing, "preferences", NULL,
				    async_register_done, &disconnected);
	pump_until(&disconnected.done, 1, 1000);
	g_assert_nonnull(disconnected.error);
	g_assert_cmpint(disconnected.error->code, ==,
			PREFS_CLIENT_ERROR_DISCONNECTED);
	g_assert_true(disconnected.on_owner);
	g_assert_cmpint(duplicate.error->code, !=,
			disconnected.error->code);
	clear_result(&duplicate);
	clear_result(&disconnected);
	prefs_client_free(first);
	prefs_client_free(second);
	prefs_client_free(missing);
	server_stop(&server);
}

void test_async_plugin_commands(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	AsyncResult result;

	server_start(&server, session);
	client = prefs_client_new(session);
	init_result(&result);
	prefs_client_list_plugins_async(client, XMMS_CTRL_PLUGIN_INPUT,
				       NULL, async_list_done, &result);
	pump_until(&result.done, 1, 1000);
	g_assert_null(result.error);
	g_assert_cmpstr(result.value, ==, "2");
	clear_result(&result);
	init_result(&result);
	prefs_client_set_plugin_enabled_async(client, XMMS_CTRL_PLUGIN_VIS, 3,
					      FALSE, NULL,
					      async_action_done, &result);
	prefs_client_plugin_configure_async(client, XMMS_CTRL_PLUGIN_INPUT,
					    2, NULL,
					    async_action_done, &result);
	prefs_client_plugin_about_async(client, XMMS_CTRL_PLUGIN_GENERAL, 4,
					NULL, async_action_done, &result);
	prefs_client_select_output_async(client, 5, NULL,
					 async_action_done, &result);
	pump_until(&result.done, 4, 2000);
	g_assert_null(result.error);
	clear_result(&result);
	prefs_client_free(client);
	server_stop(&server);
	g_assert_cmpint(server.enable_calls, ==, 1);
	g_assert_cmpint(server.configure_calls, ==, 1);
	g_assert_cmpint(server.about_calls, ==, 1);
	g_assert_cmpint(server.output_calls, ==, 1);
}

void test_async_baseline_skip(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	AsyncResult result;

	server_start(&server, session);
	client = prefs_client_new(session);
	prefs_client_config_baseline_set(client, "xmms", "playlist_font",
					 "fixed");
	init_result(&result);
	prefs_client_config_set_string_async(client, "xmms", "playlist_font",
					     "fixed", NULL,
					     async_action_done, &result);
	pump_until(&result.done, 1, 1000);
	g_assert_null(result.error);
	g_assert_cmpint(server.config_set_calls, ==, 0);
	clear_result(&result);
	init_result(&result);
	prefs_client_config_set_string_async(client, "xmms", "playlist_font",
					     "changed", NULL,
					     async_action_done, &result);
	pump_until(&result.done, 1, 1000);
	g_assert_null(result.error);
	g_assert_cmpint(server.config_set_calls, ==, 1);
	clear_result(&result);
	prefs_client_free(client);
	server_stop(&server);
}

void test_async_plugin_identities(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	AsyncResult result;

	server_start(&server, session);
	client = prefs_client_new(session);
	init_result(&result);
	prefs_client_list_plugins_async(client, XMMS_CTRL_PLUGIN_INPUT,
				       NULL, async_list_done, &result);
	pump_until(&result.done, 1, 1000);
	g_assert_null(result.error);
	g_assert_cmpstr(result.value, ==, "2");
	clear_result(&result);
	init_result(&result);
	prefs_client_set_plugin_enabled_by_identity_async(
		client, XMMS_CTRL_PLUGIN_VIS, "vis.so", TRUE, NULL,
		async_action_done, &result);
	pump_until(&result.done, 1, 1000);
	g_assert_null(result.error);
	g_assert_cmpstr(server.last_identity, ==, "vis.so");
	clear_result(&result);
	init_result(&result);
	prefs_client_plugin_configure_by_identity_async(
		client, XMMS_CTRL_PLUGIN_INPUT, "input.so", NULL,
		async_action_done, &result);
	pump_until(&result.done, 1, 1000);
	g_assert_null(result.error);
	g_assert_cmpstr(server.last_identity, ==, "input.so");
	clear_result(&result);
	init_result(&result);
	prefs_client_plugin_about_by_identity_async(
		client, XMMS_CTRL_PLUGIN_GENERAL, "general.so", NULL,
		async_action_done, &result);
	pump_until(&result.done, 1, 1000);
	g_assert_null(result.error);
	g_assert_cmpstr(server.last_identity, ==, "general.so");
	clear_result(&result);
	init_result(&result);
	prefs_client_select_output_by_identity_async(
		client, "output.so", NULL, async_action_done, &result);
	pump_until(&result.done, 1, 1000);
	g_assert_null(result.error);
	g_assert_cmpstr(server.last_identity, ==, "output.so");
	clear_result(&result);
	prefs_client_free(client);
	server_stop(&server);
	g_assert_cmpint(server.enable_calls, ==, 1);
	g_assert_cmpint(server.configure_calls, ==, 1);
	g_assert_cmpint(server.about_calls, ==, 1);
	g_assert_cmpint(server.output_calls, ==, 1);

	server_start(&server, session);
	server.legacy_lists = TRUE;
	client = prefs_client_new(session);
	init_result(&result);
	prefs_client_list_plugins_async(client, XMMS_CTRL_PLUGIN_INPUT,
				       NULL, async_list_done, &result);
	pump_until(&result.done, 1, 1000);
	g_assert_null(result.error);
	g_assert_cmpstr(result.value, ==, "2");
	clear_result(&result);
	prefs_client_free(client);
	server_stop(&server);
	g_assert_cmpint(server.list_calls, ==, 1);
}
