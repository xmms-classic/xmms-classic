#include <glib.h>
#include <string.h>

#include "test-prefsclient-support.h"

typedef struct
{
	volatile gint done;
	GError *error;
	GHashTable *values;
	GPtrArray *plugins;
} BatchResult;

static void init_result(BatchResult *result)
{
	memset(result, 0, sizeof (*result));
}

static void clear_result(BatchResult *result)
{
	g_clear_error(&result->error);
	g_clear_pointer(&result->values, g_hash_table_unref);
	g_clear_pointer(&result->plugins, g_ptr_array_unref);
}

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

static void assert_snapshot_value(BatchResult *result, const gchar *key,
				  const gchar *expected)
{
	const gchar *value = g_hash_table_lookup(result->values, key);

	g_assert_cmpstr(value, ==, expected);
}

static void assert_snapshot_missing(BatchResult *result, const gchar *key)
{
	const gchar *value = g_hash_table_lookup(result->values, key);

	g_assert_null(value);
}

static void snapshot_done(PrefsClient *client, GHashTable *values,
			  const GError *error, gpointer data)
{
	BatchResult *result = data;
	(void) client;
	result->error = error ? g_error_copy(error) : NULL;
	result->values = values ? g_hash_table_ref(values) : NULL;
	g_atomic_int_inc(&result->done);
}

static void list_done(PrefsClient *client, GPtrArray *plugins,
		      const GError *error, gpointer data)
{
	BatchResult *result = data;
	(void) client;
	result->error = error ? g_error_copy(error) : NULL;
	result->plugins = plugins ? g_ptr_array_ref(plugins) : NULL;
	g_atomic_int_inc(&result->done);
}

static void test_config_snapshot_batch(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	BatchResult result;
	const gchar *keys[] = { "playlist_font", "snap_distance" };
	gchar *many[40];
	guint i;
	gint calls_before;

	server_start(&server, session);
	client = prefs_client_new(session);
	init_result(&result);
	prefs_client_config_snapshot_async(client, "xmms", keys,
					   G_N_ELEMENTS(keys), NULL,
					   snapshot_done, &result);
	pump_until(&result.done, 1, 1000);
	g_assert_null(result.error);
	assert_snapshot_value(&result, "playlist_font", "font-x");
	assert_snapshot_value(&result, "snap_distance", "17");
	g_assert_cmpint(server.config_snapshot_calls, ==, 1);
	g_assert_cmpint(server.config_get_calls, ==, 0);
	clear_result(&result);

	for (i = 0; i < G_N_ELEMENTS(many); i++)
		many[i] = g_strdup_printf("field_%u", i);
	calls_before = server.config_snapshot_calls;
	init_result(&result);
	prefs_client_config_snapshot_async(client, "xmms",
					   (const gchar *const *) many,
					   G_N_ELEMENTS(many), NULL,
					   snapshot_done, &result);
	pump_until(&result.done, 1, 1000);
	g_assert_null(result.error);
	g_assert_nonnull(result.values);
	g_assert_cmpint(server.config_snapshot_calls, ==, calls_before + 1);
	g_assert_cmpint(server.config_get_calls, ==, 0);
	for (i = 0; i < G_N_ELEMENTS(many); i++)
		g_free(many[i]);
	clear_result(&result);
	prefs_client_free(client);
	server_stop(&server);
}

static void test_config_snapshot_missing(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	BatchResult result;
	const gchar *keys[] = { "playlist_font", "not_a_real_key" };

	server_start(&server, session);
	client = prefs_client_new(session);
	init_result(&result);
	prefs_client_config_snapshot_async(client, "xmms", keys,
					   G_N_ELEMENTS(keys), NULL,
					   snapshot_done, &result);
	pump_until(&result.done, 1, 1000);
	g_assert_null(result.error);
	assert_snapshot_value(&result, "playlist_font", "font-x");
	assert_snapshot_missing(&result, "not_a_real_key");
	g_assert_cmpint(server.config_get_calls, ==, 0);
	clear_result(&result);
	prefs_client_free(client);
	server_stop(&server);
}

static void test_config_snapshot_legacy_fallback(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	BatchResult result;
	const gchar *keys[] = { "playlist_font", "snap_distance",
				"not_a_real_key" };

	server_start(&server, session);
	client = prefs_client_new(session);
	server.legacy_batch = TRUE;
	init_result(&result);
	prefs_client_config_snapshot_async(client, "xmms", keys,
					   G_N_ELEMENTS(keys), NULL,
					   snapshot_done, &result);
	pump_until(&result.done, 1, 1500);
	g_assert_null(result.error);
	assert_snapshot_value(&result, "playlist_font", "font-x");
	assert_snapshot_value(&result, "snap_distance", "17");
	assert_snapshot_missing(&result, "not_a_real_key");
	g_assert_cmpint(server.config_snapshot_calls, ==, 0);
	g_assert_cmpint(server.config_get_calls, ==, 3);
	clear_result(&result);
	prefs_client_free(client);
	server_stop(&server);
}

static void test_config_snapshot_timeout(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	BatchResult result;
	const gchar *keys[] = { "playlist_font", "snap_distance" };

	server_start(&server, session);
	client = prefs_client_new(session);
	prefs_client_set_timeout_ms(client, 80);
	server_hold_next(&server, CMD_CONFIG_SNAPSHOT);
	init_result(&result);
	prefs_client_config_snapshot_async(client, "xmms", keys,
					   G_N_ELEMENTS(keys), NULL,
					   snapshot_done, &result);
	pump_until(&result.done, 1, 1000);
	g_assert_nonnull(result.error);
	g_assert_cmpint(result.error->code, ==, PREFS_CLIENT_ERROR_TIMEOUT);
	g_assert_cmpint(server.config_get_calls, ==, 0);
	server_release_hold(&server);
	clear_result(&result);
	prefs_client_free(client);
	server_stop(&server);
}

static void test_config_snapshot_cancel(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	BatchResult result;
	GCancellable *cancel;
	const gchar *keys[] = { "playlist_font" };

	server_start(&server, session);
	client = prefs_client_new(session);
	server_hold_next(&server, CMD_CONFIG_SNAPSHOT);
	cancel = g_cancellable_new();
	init_result(&result);
	prefs_client_config_snapshot_async(client, "xmms", keys,
					   G_N_ELEMENTS(keys), cancel,
					   snapshot_done, &result);
	g_usleep(50000);
	g_cancellable_cancel(cancel);
	pump_until(&result.done, 1, 1000);
	g_assert_nonnull(result.error);
	g_assert_cmpint(result.error->code, ==,
			PREFS_CLIENT_ERROR_CANCELLED);
	g_assert_cmpint(server.config_get_calls, ==, 0);
	server_release_hold(&server);
	clear_result(&result);
	g_object_unref(cancel);
	prefs_client_free(client);
	server_stop(&server);
}

static void test_plugin_list_batch(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	BatchResult result;
	guint16 categories[] = {
		XMMS_CTRL_PLUGIN_INPUT, XMMS_CTRL_PLUGIN_OUTPUT,
		XMMS_CTRL_PLUGIN_GENERAL, XMMS_CTRL_PLUGIN_VIS,
		XMMS_CTRL_PLUGIN_EFFECT, XMMS_CTRL_PLUGIN_VIS_CLIENT
	};
	guint16 two[] = { XMMS_CTRL_PLUGIN_INPUT, XMMS_CTRL_PLUGIN_OUTPUT };
	gboolean seen[6] = { FALSE };
	guint i;
	gint calls_before;

	server_start(&server, session);
	client = prefs_client_new(session);
	init_result(&result);
	prefs_client_list_plugins_batch_async(client, categories,
					      G_N_ELEMENTS(categories), NULL,
					      list_done, &result);
	pump_until(&result.done, 1, 1500);
	g_assert_null(result.error);
	g_assert_nonnull(result.plugins);
	g_assert_cmpuint(result.plugins->len, ==, 12);
	for (i = 0; i < result.plugins->len; i++)
	{
		PrefsPluginEntry *entry = g_ptr_array_index(result.plugins, i);

		g_assert_cmpint(entry->category, <, G_N_ELEMENTS(seen));
		seen[entry->category] = TRUE;
	}
	for (i = 0; i < G_N_ELEMENTS(seen); i++)
		g_assert_true(seen[i]);
	g_assert_cmpint(server.batch_list_calls, ==, 1);
	g_assert_cmpint(server.list_calls, ==, 0);
	clear_result(&result);

	calls_before = server.batch_list_calls;
	init_result(&result);
	prefs_client_list_plugins_batch_async(client, two,
					      G_N_ELEMENTS(two), NULL,
					      list_done, &result);
	pump_until(&result.done, 1, 1000);
	g_assert_null(result.error);
	g_assert_cmpuint(result.plugins->len, ==, 4);
	g_assert_cmpint(server.batch_list_calls, ==, calls_before + 1);
	clear_result(&result);
	prefs_client_free(client);
	server_stop(&server);
}

static void test_plugin_list_batch_legacy(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	BatchResult result;
	guint16 two[] = { XMMS_CTRL_PLUGIN_INPUT, XMMS_CTRL_PLUGIN_OUTPUT };

	server_start(&server, session);
	client = prefs_client_new(session);
	server.legacy_batch = TRUE;
	init_result(&result);
	prefs_client_list_plugins_batch_async(client, two,
					      G_N_ELEMENTS(two), NULL,
					      list_done, &result);
	pump_until(&result.done, 1, 1500);
	g_assert_null(result.error);
	g_assert_cmpuint(result.plugins->len, ==, 4);
	g_assert_cmpint(server.batch_list_calls, ==, 0);
	g_assert_cmpint(server.list_calls, ==, 2);
	g_assert_nonnull(((PrefsPluginEntry *)
		g_ptr_array_index(result.plugins, 0))->identity);
	clear_result(&result);
	prefs_client_free(client);
	server_stop(&server);

	server_start(&server, session);
	client = prefs_client_new(session);
	server.legacy_batch = TRUE;
	server.legacy_lists = TRUE;
	init_result(&result);
	prefs_client_list_plugins_batch_async(client, two,
					      G_N_ELEMENTS(two), NULL,
					      list_done, &result);
	pump_until(&result.done, 1, 1500);
	g_assert_null(result.error);
	g_assert_cmpuint(result.plugins->len, ==, 4);
	g_assert_null(((PrefsPluginEntry *)
		g_ptr_array_index(result.plugins, 0))->identity);
	g_assert_cmpint(server.list_calls, ==, 2);
	clear_result(&result);
	prefs_client_free(client);
	server_stop(&server);
}

static void test_config_snapshot_malformed_fallback(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	BatchResult result;
	const gchar *keys[] = { "leaked_key", "playlist_font" };
	server_start(&server, session);
	client = prefs_client_new(session);
	server.malformed_snapshot = TRUE;
	init_result(&result);
	prefs_client_config_snapshot_async(client, "xmms", keys,
					   G_N_ELEMENTS(keys), NULL,
					   snapshot_done, &result);
	pump_until(&result.done, 1, 1500);
	g_assert_null(result.error);
	assert_snapshot_missing(&result, "leaked_key");
	assert_snapshot_value(&result, "playlist_font", "font-x");
	g_assert_cmpint(server.config_snapshot_calls, ==, 1);
	g_assert_cmpint(server.config_get_calls, ==, 2);
	clear_result(&result);
	prefs_client_free(client);
	server_stop(&server);
}
static void test_config_snapshot_invalid_is_async(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	BatchResult result;
	GCancellable *cancel;
	const gchar *keys[] = { "playlist_font" };
	server_start(&server, session);
	client = prefs_client_new(session);
	init_result(&result);
	prefs_client_config_snapshot_async(client, NULL, keys, 1, NULL,
					   snapshot_done, &result);
	{
		gint done = g_atomic_int_get(&result.done);
		g_assert_cmpint(done, ==, 0);
	}
	pump_until(&result.done, 1, 1000);
	g_assert_nonnull(result.error);
	g_assert_cmpint(result.error->code, ==, PREFS_CLIENT_ERROR_REJECTED);
	clear_result(&result);
	cancel = g_cancellable_new();
	g_cancellable_cancel(cancel);
	init_result(&result);
	prefs_client_config_snapshot_async(client, "xmms", keys, 1, cancel,
					   snapshot_done, &result);
	{
		gint done = g_atomic_int_get(&result.done);
		g_assert_cmpint(done, ==, 0);
	}
	pump_until(&result.done, 1, 1000);
	g_assert_nonnull(result.error);
	g_assert_cmpint(result.error->code, ==, PREFS_CLIENT_ERROR_CANCELLED);
	g_assert_cmpint(server.config_snapshot_calls, ==, 0);
	g_assert_cmpint(server.config_get_calls, ==, 0);
	clear_result(&result);
	g_object_unref(cancel);
	prefs_client_free(client);
	server_stop(&server);
}
static void test_plugin_list_batch_invalid_is_async(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	BatchResult result;
	GCancellable *cancel;
	guint16 two[] = { XMMS_CTRL_PLUGIN_INPUT };
	server_start(&server, session);
	client = prefs_client_new(session);
	init_result(&result);
	prefs_client_list_plugins_batch_async(client, NULL, 0, NULL,
					      list_done, &result);
	{
		gint done = g_atomic_int_get(&result.done);
		g_assert_cmpint(done, ==, 0);
	}
	pump_until(&result.done, 1, 1000);
	g_assert_nonnull(result.error);
	g_assert_cmpint(result.error->code, ==, PREFS_CLIENT_ERROR_REJECTED);
	clear_result(&result);
	cancel = g_cancellable_new();
	g_cancellable_cancel(cancel);
	init_result(&result);
	prefs_client_list_plugins_batch_async(client, two, 1, cancel,
					      list_done, &result);
	{
		gint done = g_atomic_int_get(&result.done);
		g_assert_cmpint(done, ==, 0);
	}
	pump_until(&result.done, 1, 1000);
	g_assert_nonnull(result.error);
	g_assert_cmpint(result.error->code, ==, PREFS_CLIENT_ERROR_CANCELLED);
	g_assert_cmpint(server.batch_list_calls, ==, 0);
	g_assert_cmpint(server.list_calls, ==, 0);
	clear_result(&result);
	g_object_unref(cancel);
	prefs_client_free(client);
	server_stop(&server);
}
static void test_plugin_list_batch_cancel(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	BatchResult result;
	GCancellable *cancel;
	guint16 two[] = { XMMS_CTRL_PLUGIN_INPUT, XMMS_CTRL_PLUGIN_OUTPUT };
	server_start(&server, session);
	client = prefs_client_new(session);
	server_hold_next(&server, CMD_PLUGIN_LIST_BATCH_IDENTITIES);
	cancel = g_cancellable_new();
	init_result(&result);
	prefs_client_list_plugins_batch_async(client, two,
					      G_N_ELEMENTS(two), cancel,
					      list_done, &result);
	g_usleep(100000);
	g_cancellable_cancel(cancel);
	pump_until(&result.done, 1, 1000);
	g_assert_nonnull(result.error);
	g_assert_cmpint(result.error->code, ==,
			PREFS_CLIENT_ERROR_CANCELLED);
	g_assert_cmpint(server.list_calls, ==, 0);
	server_release_hold(&server);
	clear_result(&result);
	g_object_unref(cancel);
	prefs_client_free(client);
	server_stop(&server);
}

void register_prefsclient_batch_tests(void)
{
	g_test_add_func("/prefsclient/config-snapshot-batch",
			test_config_snapshot_batch);
	g_test_add_func("/prefsclient/config-snapshot-missing",
			test_config_snapshot_missing);
	g_test_add_func("/prefsclient/config-snapshot-legacy-fallback",
			test_config_snapshot_legacy_fallback);
	g_test_add_func("/prefsclient/config-snapshot-timeout",
			test_config_snapshot_timeout);
	g_test_add_func("/prefsclient/config-snapshot-cancel",
			test_config_snapshot_cancel);
	g_test_add_func("/prefsclient/config-snapshot-malformed-fallback",
			test_config_snapshot_malformed_fallback);
	g_test_add_func("/prefsclient/config-snapshot-invalid-is-async",
			test_config_snapshot_invalid_is_async);
	g_test_add_func("/prefsclient/plugin-list-batch",
			test_plugin_list_batch);
	g_test_add_func("/prefsclient/plugin-list-batch-legacy",
			test_plugin_list_batch_legacy);
	g_test_add_func("/prefsclient/plugin-list-batch-invalid-is-async",
			test_plugin_list_batch_invalid_is_async);
	g_test_add_func("/prefsclient/plugin-list-batch-cancel",
			test_plugin_list_batch_cancel);
}
