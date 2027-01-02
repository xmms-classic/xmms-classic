#include <glib.h>
#include <signal.h>
#include <string.h>

#include "test-prefsclient-support.h"

static void test_registration(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *first;
	PrefsClient *second;

	server_start(&server, session);
	first = prefs_client_new(session);
	second = prefs_client_new(session);
	g_assert_true(prefs_client_register(first, "preferences"));
	g_assert_true(prefs_client_connected(first));
	g_assert_false(prefs_client_register(second, "preferences"));
	g_assert_false(prefs_client_connected(second));
	prefs_client_free(first);
	prefs_client_free(second);
	server_stop(&server);
	g_assert_cmpint(server.register_calls, ==, 2);
	g_assert_cmpint(server.register_refused, ==, 1);
}

static void test_plugin_list(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	GPtrArray *plugins;
	PrefsPluginEntry *entry;

	server_start(&server, session);
	client = prefs_client_new(session);
	plugins = prefs_client_list_plugins(client, XMMS_CTRL_PLUGIN_INPUT);
	g_assert_nonnull(plugins);
	g_assert_cmpuint(plugins->len, ==, 2);
	entry = g_ptr_array_index(plugins, 0);
	g_assert_cmpuint(entry->index, ==, 0);
	g_assert_cmpuint(entry->flags, ==,
			 TEST_PLUGIN_CONFIGURABLE_FLAG |
			 TEST_PLUGIN_ABOUTABLE_FLAG);
	g_assert_cmpstr(entry->description, ==, "First   [first.so]");
	entry = g_ptr_array_index(plugins, 1);
	g_assert_cmpuint(entry->index, ==, 1);
	g_assert_cmpuint(entry->flags, ==,
			 TEST_PLUGIN_ENABLED_FLAG |
			 TEST_PLUGIN_SELECTED_FLAG);
	g_ptr_array_unref(plugins);
	prefs_client_free(client);
	server_stop(&server);
	g_assert_cmpint(server.last_category, ==, XMMS_CTRL_PLUGIN_INPUT);
}

static void test_plugin_commands(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;

	server_start(&server, session);
	client = prefs_client_new(session);
	g_assert_true(prefs_client_set_plugin_enabled(client,
		XMMS_CTRL_PLUGIN_VIS, 3, FALSE));
	g_assert_true(prefs_client_plugin_configure(client,
		XMMS_CTRL_PLUGIN_INPUT, 2));
	g_assert_true(prefs_client_plugin_about(client,
		XMMS_CTRL_PLUGIN_GENERAL, 4));
	g_assert_true(prefs_client_select_output(client, 5));
	prefs_client_free(client);
	server_stop(&server);
	g_assert_cmpint(server.enable_calls, ==, 1);
	g_assert_cmpint(server.configure_calls, ==, 1);
	g_assert_cmpint(server.about_calls, ==, 1);
	g_assert_cmpint(server.output_calls, ==, 1);
	g_assert_cmpuint(server.last_index, ==, 5);
}

/* The visualization plugin category enumerates through the same
 * command with the new category, and toggles with the same set-enabled
 * command. */
static void test_vis_client_category(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	GPtrArray *plugins;
	PrefsPluginEntry *entry;

	server_start(&server, session);
	client = prefs_client_new(session);
	plugins = prefs_client_list_plugins(client,
					    XMMS_CTRL_PLUGIN_VIS_CLIENT);
	g_assert_nonnull(plugins);
	g_assert_cmpuint(plugins->len, ==, 2);
	entry = g_ptr_array_index(plugins, 0);
	g_assert_cmpuint(entry->category, ==, XMMS_CTRL_PLUGIN_VIS_CLIENT);
	entry = g_ptr_array_index(plugins, 1);
	g_assert_cmpuint(entry->index, ==, 1);
	g_assert_true(prefs_client_set_plugin_enabled(client,
		XMMS_CTRL_PLUGIN_VIS_CLIENT, 1, TRUE));
	prefs_client_free(client);
	server_stop(&server);
	g_assert_cmpint(server.list_calls, ==, 1);
	g_assert_cmpuint(server.last_category, ==,
			 XMMS_CTRL_PLUGIN_VIS_CLIENT);
	g_assert_cmpint(server.enable_calls, ==, 1);
	g_assert_cmpuint(server.last_index, ==, 1);
	g_assert_true(server.last_enabled);
}

/* Preferences poll by asking again, each on its own connection. The
 * second reply carries the state after an external change. */
static void test_repeated_enumeration(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	GPtrArray *first;
	GPtrArray *second;
	PrefsPluginEntry *entry;

	server_start(&server, session);
	client = prefs_client_new(session);
	first = prefs_client_list_plugins(client,
					  XMMS_CTRL_PLUGIN_VIS_CLIENT);
	second = prefs_client_list_plugins(client,
					   XMMS_CTRL_PLUGIN_VIS_CLIENT);
	g_assert_nonnull(first);
	g_assert_nonnull(second);
	g_assert_cmpuint(first->len, ==, 2);
	g_assert_cmpuint(second->len, ==, 2);
	entry = g_ptr_array_index(first, 1);
	g_assert_true(entry->flags & TEST_PLUGIN_ENABLED_FLAG);
	entry = g_ptr_array_index(second, 1);
	g_assert_false(entry->flags & TEST_PLUGIN_ENABLED_FLAG);
	g_ptr_array_unref(first);
	g_ptr_array_unref(second);
	prefs_client_free(client);
	server_stop(&server);
	g_assert_cmpint(server.list_calls, ==, 2);
	g_assert_cmpuint(server.last_category, ==,
			 XMMS_CTRL_PLUGIN_VIS_CLIENT);
}


static void test_plugin_stable_identities(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	GPtrArray *plugins;
	PrefsPluginEntry *entry;

	server_start(&server, session);
	client = prefs_client_new(session);
	plugins = prefs_client_list_plugins(client, XMMS_CTRL_PLUGIN_INPUT);
	g_assert_nonnull(plugins);
	g_assert_cmpuint(plugins->len, ==, 2);
	entry = g_ptr_array_index(plugins, 0);
	g_assert_cmpstr(entry->identity, ==, "first.so");
	entry = g_ptr_array_index(plugins, 1);
	g_assert_cmpstr(entry->identity, ==, "second.so");
	g_ptr_array_unref(plugins);
	g_assert_true(prefs_client_set_plugin_enabled_by_identity(
		client, XMMS_CTRL_PLUGIN_INPUT, "second.so", FALSE));
	g_assert_cmpstr(server.last_identity, ==, "second.so");
	g_assert_false(server.last_enabled);
	g_assert_true(prefs_client_plugin_configure_by_identity(
		client, XMMS_CTRL_PLUGIN_INPUT, "second.so"));
	g_assert_cmpstr(server.last_identity, ==, "second.so");
	g_assert_true(prefs_client_plugin_about_by_identity(
		client, XMMS_CTRL_PLUGIN_INPUT, "second.so"));
	g_assert_true(prefs_client_select_output_by_identity(
		client, "second.so"));
	g_assert_cmpstr(server.last_identity, ==, "second.so");
	prefs_client_free(client);
	server_stop(&server);

	server_start(&server, session);
	server.reverse_lists = TRUE;
	client = prefs_client_new(session);
	plugins = prefs_client_list_plugins(client, XMMS_CTRL_PLUGIN_OUTPUT);
	g_assert_nonnull(plugins);
	g_assert_cmpuint(plugins->len, ==, 2);
	entry = g_ptr_array_index(plugins, 0);
	g_assert_cmpuint(entry->index, ==, 0);
	g_assert_cmpstr(entry->identity, ==, "second.so");
	entry = g_ptr_array_index(plugins, 1);
	g_assert_cmpuint(entry->index, ==, 1);
	g_assert_cmpstr(entry->identity, ==, "first.so");
	g_ptr_array_unref(plugins);
	g_assert_true(prefs_client_select_output_by_identity(
		client, "first.so"));
	g_assert_cmpstr(server.last_identity, ==, "first.so");
	prefs_client_free(client);
	server_stop(&server);
}

static void test_plugin_legacy_fallback(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	GPtrArray *plugins;
	PrefsPluginEntry *entry;

	server_start(&server, session);
	server.legacy_lists = TRUE;
	client = prefs_client_new(session);
	plugins = prefs_client_list_plugins(client, XMMS_CTRL_PLUGIN_INPUT);
	g_assert_nonnull(plugins);
	g_assert_cmpuint(plugins->len, ==, 2);
	entry = g_ptr_array_index(plugins, 0);
	g_assert_null(entry->identity);
	g_assert_cmpuint(entry->index, ==, 0);
	entry = g_ptr_array_index(plugins, 1);
	g_assert_null(entry->identity);
	g_assert_cmpuint(entry->index, ==, 1);
	g_ptr_array_unref(plugins);
	g_assert_true(prefs_client_set_plugin_enabled(
		client, XMMS_CTRL_PLUGIN_VIS, 3, FALSE));
	g_assert_true(prefs_client_plugin_configure(
		client, XMMS_CTRL_PLUGIN_INPUT, 2));
	g_assert_true(prefs_client_select_output(client, 5));
	prefs_client_free(client);
	server_stop(&server);
	g_assert_cmpint(server.list_calls, ==, 1);
	g_assert_cmpuint(server.last_index, ==, 5);
}

static void test_config_round_trip(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	gchar *value = NULL;
	gint snap_distance;

	server_start(&server, session);
	client = prefs_client_new(session);
	g_assert_true(prefs_client_config_get_string(client, "xmms",
						     "playlist_font",
						     &value));
	g_assert_cmpstr(value, ==, "font-x");
	g_free(value);
	snap_distance = prefs_client_config_get_int(client, "xmms",
						    "snap_distance");
	g_assert_true(prefs_client_config_set_string(client, "xmms",
						     "mainwin_font",
						     "fixed"));
	g_assert_true(prefs_client_config_set_bool(client, "xmms",
						   "dim_titlebar", TRUE));
	g_assert_true(prefs_client_config_set_int(client, "xmms",
						  "pause_between_songs_time",
						  3));
	prefs_client_free(client);
	server_stop(&server);
	g_assert_cmpint(snap_distance, ==, 17);
	g_assert_cmpint(server.config_get_calls, ==, 2);
	g_assert_cmpint(server.config_set_calls, ==, 3);
	g_assert_cmpstr(server.last_key, ==, "pause_between_songs_time");
	g_assert_cmpstr(server.last_value, ==, "3");
}

static void test_config_preset_settings(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	gchar *value = NULL;

	server_start(&server, session);
	client = prefs_client_new(session);
	g_assert_true(prefs_client_config_get_string(client, "xmms",
						"eqpreset_default_file",
						&value));
	g_assert_cmpstr(value, ==, "dir_default.preset");
	g_free(value);
	value = NULL;
	g_assert_true(prefs_client_config_get_string(client, "xmms",
						"eqpreset_extension",
						&value));
	g_assert_cmpstr(value, ==, "preset");
	g_free(value);
	value = NULL;
	g_assert_false(prefs_client_config_get_string(client, "xmms",
						     "no_such_key", &value));
	g_assert_null(value);
	g_assert_true(prefs_client_config_set_string(client, "xmms",
						"eqpreset_default_file",
						"custom.preset"));
	g_assert_true(prefs_client_config_set_string(client, "xmms",
						"eqpreset_extension", "eqp"));
	prefs_client_free(client);
	server_stop(&server);
	g_assert_cmpint(server.config_get_calls, ==, 3);
	g_assert_cmpint(server.config_set_calls, ==, 2);
	g_assert_cmpstr(server.last_key, ==, "eqpreset_extension");
	g_assert_cmpstr(server.last_value, ==, "eqp");
}

typedef struct
{
	volatile gint done;
	GPtrArray *results;
	GError *error;
} ApplyResult;

static void apply_done(PrefsClient *client, GPtrArray *results,
		       const GError *error, gpointer data)
{
	ApplyResult *result = data;
	(void) client;
	result->results = results ? g_ptr_array_ref(results) : NULL;
	result->error = error ? g_error_copy(error) : NULL;
	g_atomic_int_inc(&result->done);
}

static void apply_result_clear(ApplyResult *result)
{
	g_clear_pointer(&result->results, g_ptr_array_unref);
	g_clear_error(&result->error);
}

static GPtrArray *new_changes(void)
{
	return g_ptr_array_new_with_free_func(
		prefs_client_config_change_free);
}

static void wait_apply_done(ApplyResult *result)
{
	while (g_atomic_int_get(&result->done) < 1)
	{
		while (g_main_context_iteration(NULL, FALSE))
			;
		g_usleep(1000);
	}
}

static void run_apply(PrefsClient *client, GPtrArray *changes,
		      ApplyResult *result)
{
	prefs_client_config_apply_async(client, changes, NULL, apply_done,
					result);
	wait_apply_done(result);
}

static void test_config_apply_batch(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	GPtrArray *changes;
	ApplyResult result = { 0 };
	PrefsClientConfigApplyResult *item;

	server_start(&server, session);
	client = prefs_client_new(session);
	prefs_client_config_baseline_set(client, "xmms", "playlist_font",
					 "font-x");
	prefs_client_config_baseline_set(client, "xmms", "snap_distance",
					 "17");
	changes = new_changes();
	g_ptr_array_add(changes, prefs_client_config_change_new(
		"xmms", "playlist_font", "new-font"));
	g_ptr_array_add(changes, prefs_client_config_change_new(
		"xmms", "snap_distance", "17"));
	run_apply(client, changes, &result);
	g_assert_null(result.error);
	g_assert_cmpint(server.config_apply_calls, ==, 1);
	g_assert_cmpint(server.config_apply_edits, ==, 1);
	g_assert_cmpstr(server.last_apply_key, ==, "playlist_font");
	g_assert_cmpstr(server.last_apply_baseline, ==, "font-x");
	g_assert_cmpstr(server.last_apply_value, ==, "new-font");
	g_assert_cmpuint(result.results->len, ==, 1);
	item = g_ptr_array_index(result.results, 0);
	g_assert_cmpuint(item->status, ==, PREFS_CLIENT_APPLY_OK);
	g_assert_cmpstr(item->current, ==, "new-font");
	apply_result_clear(&result);
	memset(&result, 0, sizeof (result));
	run_apply(client, changes, &result);
	g_assert_null(result.error);
	g_assert_cmpint(server.config_apply_calls, ==, 1);
	g_assert_cmpuint(result.results->len, ==, 0);
	apply_result_clear(&result);
	g_ptr_array_unref(changes);
	prefs_client_free(client);
	server_stop(&server);
}

static void test_config_apply_conflict(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	GPtrArray *changes;
	ApplyResult result = { 0 };
	PrefsClientConfigApplyResult *item;

	server_start(&server, session);
	server.apply_conflict = TRUE;
	server.apply_current = g_strdup("core-font");
	client = prefs_client_new(session);
	prefs_client_config_baseline_set(client, "xmms", "playlist_font",
					 "font-x");
	changes = new_changes();
	g_ptr_array_add(changes, prefs_client_config_change_new(
		"xmms", "playlist_font", "mine"));
	run_apply(client, changes, &result);
	g_assert_null(result.error);
	item = g_ptr_array_index(result.results, 0);
	g_assert_cmpuint(item->status, ==, PREFS_CLIENT_APPLY_CONFLICT);
	g_assert_cmpstr(item->current, ==, "core-font");
	g_assert_cmpstr(server.last_apply_baseline, ==, "font-x");
	apply_result_clear(&result);
	memset(&result, 0, sizeof (result));
	server.apply_conflict = FALSE;
	run_apply(client, changes, &result);
	g_assert_null(result.error);
	g_assert_cmpstr(server.last_apply_baseline, ==, "core-font");
	apply_result_clear(&result);
	g_ptr_array_unref(changes);
	prefs_client_free(client);
	server_stop(&server);
}

void register_prefsclient_batch_tests(void);
void register_prefsclient_reconcile_tests(void);

int main(int argc, char **argv)
{
	signal(SIGPIPE, SIG_IGN);
	/* The fake server binds the filesystem path, so pin the client
	 * helper to the same mode even if a snap environment leaks in. */
	g_unsetenv("XMMS_SOCKET_ABSTRACT");
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/prefsclient/registration", test_registration);
	g_test_add_func("/prefsclient/plugin-list", test_plugin_list);
	g_test_add_func("/prefsclient/plugin-commands", test_plugin_commands);
	g_test_add_func("/prefsclient/plugin-stable-identities",
			test_plugin_stable_identities);
	g_test_add_func("/prefsclient/plugin-legacy-fallback",
			test_plugin_legacy_fallback);
	g_test_add_func("/prefsclient/vis-client-category",
			test_vis_client_category);
	g_test_add_func("/prefsclient/repeated-enumeration",
			test_repeated_enumeration);
	g_test_add_func("/prefsclient/config-round-trip",
			test_config_round_trip);
	g_test_add_func("/prefsclient/config-preset-settings",
			test_config_preset_settings);
	g_test_add_func("/prefsclient/async-main-context",
			test_async_main_context);
	g_test_add_func("/prefsclient/async-timeout", test_async_timeout);
	g_test_add_func("/prefsclient/async-cancel", test_async_cancel);
	g_test_add_func("/prefsclient/async-queued-cancel",
			test_async_queued_cancel);
	g_test_add_func("/prefsclient/async-queued-deadline",
			test_async_queued_deadline);
	g_test_add_func("/prefsclient/async-disconnect-duplicate",
			test_async_disconnect_vs_duplicate);
	g_test_add_func("/prefsclient/async-plugin-commands",
			test_async_plugin_commands);
	g_test_add_func("/prefsclient/async-plugin-identities",
			test_async_plugin_identities);
	g_test_add_func("/prefsclient/async-baseline-skip",
			test_async_baseline_skip);
	g_test_add_func("/prefsclient/async-apply-result-disconnected",
			test_async_apply_result_disconnected);
	g_test_add_func("/prefsclient/config-apply-batch",
			test_config_apply_batch);
	g_test_add_func("/prefsclient/config-apply-conflict",
			test_config_apply_conflict);
	register_prefsclient_batch_tests();
	register_prefsclient_reconcile_tests();
	register_prefsclient_reconcile_fault_tests();
	return g_test_run();
}
