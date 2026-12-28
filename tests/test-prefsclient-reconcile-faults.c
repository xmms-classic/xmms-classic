#include <glib.h>
#include <string.h>

#include "../prefs/prefs_client_private.h"
#include "prefs-fake-server.h"
#include "test-prefsclient-support.h"

typedef struct
{
	volatile gint done;
	GPtrArray *results;
	GError *error;
} FaultResult;

typedef struct
{
	volatile gint done;
	gchar *value;
	GError *error;
} StringResult;

static void fault_done(PrefsClient *client, GPtrArray *results,
		       const GError *error, gpointer data)
{
	FaultResult *result = data;
	(void) client;
	result->results = results ? g_ptr_array_ref(results) : NULL;
	result->error = error ? g_error_copy(error) : NULL;
	g_atomic_int_inc(&result->done);
}

static void string_done(PrefsClient *client, const gchar *value,
			const GError *error, gpointer data)
{
	StringResult *result = data;
	(void) client;
	result->value = g_strdup(value);
	result->error = error ? g_error_copy(error) : NULL;
	g_atomic_int_inc(&result->done);
}

static void clear_fault_result(FaultResult *result)
{
	g_clear_pointer(&result->results, g_ptr_array_unref);
	g_clear_error(&result->error);
}

static gboolean pump_until(gboolean (*predicate)(gpointer), gpointer data)
{
	gint64 deadline = g_get_monotonic_time() + 2 * G_TIME_SPAN_SECOND;

	while (!predicate(data) && g_get_monotonic_time() < deadline)
	{
		while (g_main_context_iteration(NULL, FALSE))
			;
		g_usleep(1000);
	}
	return predicate(data);
}

static gboolean fault_reached(gpointer data)
{
	FaultResult *result = data;

	return g_atomic_int_get(&result->done) >= 1;
}

static gboolean string_reached(gpointer data)
{
	StringResult *result = data;

	return g_atomic_int_get(&result->done) >= 1;
}

static gboolean get_started(gpointer data)
{
	PrefsFakeServer *fake = data;
	gboolean started;

	g_mutex_lock(&fake->lock);
	started = fake->config_get_started > 0;
	g_mutex_unlock(&fake->lock);
	return started;
}

static gboolean apply_queued(gpointer data)
{
	PrefsClient *client = data;

	return g_atomic_int_get(&client->queued_requests) >= 1;
}

static void wait_fault(FaultResult *result)
{
	g_assert_true(pump_until(fault_reached, result));
}

static void start_fake(PrefsFakeServer *fake, gint *session)
{
	*session = new_session() + 700;
	prefs_fake_server_start(fake, *session);
	prefs_fake_server_seed(fake);
}

static GPtrArray *single_change(const gchar *value)
{
	GPtrArray *changes = g_ptr_array_new_with_free_func(
		prefs_client_config_change_free);

	g_ptr_array_add(changes, prefs_client_config_change_new(
		"xmms", "playlist_font", value));
	return changes;
}

static GPtrArray *mixed_changes(void)
{
	GPtrArray *changes = g_ptr_array_new_with_free_func(
		prefs_client_config_change_free);

	g_ptr_array_add(changes, prefs_client_config_change_new(
		"xmms", "playlist_font", "new-font"));
	g_ptr_array_add(changes, prefs_client_config_change_new(
		"xmms", "mainwin_font", "new-main"));
	return changes;
}

static void fake_set_flags(PrefsFakeServer *fake, gboolean drop_reply,
			   gboolean drop_reply_body,
			   gboolean drop_changes, gint drop_from)
{
	g_mutex_lock(&fake->lock);
	fake->drop_apply_reply = drop_reply;
	fake->drop_apply_reply_body = drop_reply_body;
	fake->drop_apply_changes = drop_changes;
	fake->drop_apply_changes_from = drop_from;
	g_mutex_unlock(&fake->lock);
}

static void fake_counts(PrefsFakeServer *fake, gint *apply_calls,
			gint *snapshot_calls, gint *changed_sets,
			gint *set_calls)
{
	g_mutex_lock(&fake->lock);
	*apply_calls = fake->config_apply_calls;
	*snapshot_calls = fake->config_snapshot_calls;
	*changed_sets = fake->config_changed_sets;
	*set_calls = fake->config_set_calls;
	g_mutex_unlock(&fake->lock);
}

static void test_apply_reconcile_truncated_body(void)
{
	PrefsFakeServer fake;
	gint session;
	PrefsClient *client;
	GPtrArray *changes;
	FaultResult result = { 0 };
	PrefsClientConfigApplyResult *item;
	gint apply_calls, snapshot_calls, changed_sets, set_calls;
	gchar *value;

	start_fake(&fake, &session);
	fake_set_flags(&fake, FALSE, TRUE, FALSE, 0);
	client = prefs_client_new(session);
	prefs_client_config_baseline_set(client, "xmms", "playlist_font",
					 "fixed");
	changes = single_change("new-font");
	prefs_client_config_apply_async(client, changes, NULL,
					fault_done, &result);
	wait_fault(&result);
	g_assert_null(result.error);
	g_assert_nonnull(result.results);
	g_assert_cmpuint(result.results->len, ==, 1);
	item = g_ptr_array_index(result.results, 0);
	g_assert_cmpuint(item->status, ==, PREFS_CLIENT_APPLY_OK);
	g_assert_cmpstr(item->current, ==, "new-font");
	fake_counts(&fake, &apply_calls, &snapshot_calls, &changed_sets,
		    &set_calls);
	g_assert_cmpint(apply_calls, ==, 1);
	g_assert_cmpint(snapshot_calls, ==, 1);
	g_assert_cmpint(changed_sets, ==, 1);
	value = prefs_fake_server_get_value(&fake, "playlist_font");
	g_assert_cmpstr(value, ==, "new-font");
	g_free(value);
	clear_fault_result(&result);
	memset(&result, 0, sizeof (result));

	fake_set_flags(&fake, FALSE, FALSE, FALSE, 0);
	prefs_client_config_apply_async(client, changes, NULL,
					fault_done, &result);
	wait_fault(&result);
	g_assert_null(result.error);
	g_assert_cmpuint(result.results->len, ==, 0);
	fake_counts(&fake, &apply_calls, &snapshot_calls, &changed_sets,
		    &set_calls);
	g_assert_cmpint(apply_calls, ==, 1);
	g_assert_cmpint(changed_sets, ==, 1);
	clear_fault_result(&result);
	g_ptr_array_unref(changes);
	prefs_client_free(client);
	prefs_fake_server_stop(&fake);
}

static void test_apply_reconcile_truncated_body_uncertain(void)
{
	PrefsFakeServer fake;
	gint session;
	PrefsClient *client;
	GPtrArray *changes;
	FaultResult result = { 0 };
	PrefsClientConfigApplyResult *item;
	gint apply_calls, snapshot_calls, changed_sets, set_calls;

	start_fake(&fake, &session);
	fake_set_flags(&fake, FALSE, TRUE, FALSE, 0);
	prefs_fake_server_mark_missing(&fake, "playlist_font");
	client = prefs_client_new(session);
	prefs_client_config_baseline_set(client, "xmms", "playlist_font",
					 "fixed");
	changes = single_change("new-font");
	prefs_client_config_apply_async(client, changes, NULL,
					fault_done, &result);
	wait_fault(&result);
	g_assert_nonnull(result.error);
	g_assert_cmpint(result.error->code, ==, PREFS_CLIENT_ERROR_UNCERTAIN);
	g_assert_null(result.results);
	fake_counts(&fake, &apply_calls, &snapshot_calls, &changed_sets,
		    &set_calls);
	g_assert_cmpint(apply_calls, ==, 1);
	g_assert_cmpint(snapshot_calls, ==, 1);
	g_assert_cmpint(changed_sets, ==, 1);
	clear_fault_result(&result);
	memset(&result, 0, sizeof (result));

	fake_set_flags(&fake, FALSE, FALSE, FALSE, 0);
	prefs_fake_server_mark_missing(&fake, NULL);
	prefs_client_config_apply_async(client, changes, NULL,
					fault_done, &result);
	wait_fault(&result);
	g_assert_null(result.error);
	g_assert_cmpuint(result.results->len, ==, 1);
	item = g_ptr_array_index(result.results, 0);
	g_assert_cmpuint(item->status, ==, PREFS_CLIENT_APPLY_OK);
	g_assert_cmpstr(item->current, ==, "new-font");
	fake_counts(&fake, &apply_calls, &snapshot_calls, &changed_sets,
		    &set_calls);
	g_assert_cmpint(apply_calls, ==, 2);
	g_assert_cmpint(changed_sets, ==, 1);
	clear_fault_result(&result);
	g_ptr_array_unref(changes);
	prefs_client_free(client);
	prefs_fake_server_stop(&fake);
}

static void test_apply_reconcile_mixed_outcome(void)
{
	PrefsFakeServer fake;
	gint session;
	PrefsClient *client;
	GPtrArray *changes;
	FaultResult result = { 0 };
	PrefsClientConfigApplyResult *item;
	gint apply_calls, snapshot_calls, changed_sets, set_calls;
	gchar *value;

	start_fake(&fake, &session);
	fake_set_flags(&fake, TRUE, FALSE, FALSE, 1);
	client = prefs_client_new(session);
	prefs_client_config_baseline_set(client, "xmms", "playlist_font",
					 "fixed");
	prefs_client_config_baseline_set(client, "xmms", "mainwin_font",
					 "fixed");
	changes = mixed_changes();
	prefs_client_config_apply_async(client, changes, NULL,
					fault_done, &result);
	wait_fault(&result);
	g_assert_nonnull(result.error);
	g_assert_cmpint(result.error->code, ==, PREFS_CLIENT_ERROR_UNCERTAIN);
	g_assert_null(result.results);
	g_assert_nonnull(strstr(result.error->message, "remaining"));
	fake_counts(&fake, &apply_calls, &snapshot_calls, &changed_sets,
		    &set_calls);
	g_assert_cmpint(apply_calls, ==, 1);
	g_assert_cmpint(snapshot_calls, ==, 1);
	g_assert_cmpint(changed_sets, ==, 1);
	value = prefs_fake_server_get_value(&fake, "playlist_font");
	g_assert_cmpstr(value, ==, "new-font");
	g_free(value);
	value = prefs_fake_server_get_value(&fake, "mainwin_font");
	g_assert_cmpstr(value, ==, "fixed");
	g_free(value);
	clear_fault_result(&result);
	memset(&result, 0, sizeof (result));

	fake_set_flags(&fake, FALSE, FALSE, FALSE, 0);
	prefs_client_config_apply_async(client, changes, NULL,
					fault_done, &result);
	wait_fault(&result);
	g_assert_null(result.error);
	g_assert_nonnull(result.results);
	g_assert_cmpuint(result.results->len, ==, 1);
	item = g_ptr_array_index(result.results, 0);
	g_assert_cmpstr(item->key, ==, "mainwin_font");
	g_assert_cmpuint(item->status, ==, PREFS_CLIENT_APPLY_OK);
	g_assert_cmpstr(item->current, ==, "new-main");
	fake_counts(&fake, &apply_calls, &snapshot_calls, &changed_sets,
		    &set_calls);
	g_assert_cmpint(apply_calls, ==, 2);
	g_assert_cmpint(changed_sets, ==, 2);
	g_assert_cmpint(set_calls, ==, 3);
	value = prefs_fake_server_get_value(&fake, "mainwin_font");
	g_assert_cmpstr(value, ==, "new-main");
	g_free(value);
	value = prefs_fake_server_get_value(&fake, "playlist_font");
	g_assert_cmpstr(value, ==, "new-font");
	g_free(value);
	clear_fault_result(&result);
	g_ptr_array_unref(changes);
	prefs_client_free(client);
	prefs_fake_server_stop(&fake);
}

static void test_apply_reconcile_cancel_before_acceptance(void)
{
	PrefsFakeServer fake;
	gint session;
	PrefsClient *client;
	GPtrArray *changes;
	FaultResult result = { 0 };
	StringResult string_result = { 0 };
	GCancellable *cancel;
	gint apply_calls, snapshot_calls, changed_sets, set_calls;
	gchar *value;

	start_fake(&fake, &session);
	client = prefs_client_new(session);
	prefs_client_config_baseline_set(client, "xmms", "playlist_font",
					 "fixed");
	prefs_fake_server_hold_next(&fake, CMD_CONFIG_GET);
	prefs_client_config_get_string_async(client, "xmms", "playlist_font",
					     NULL, string_done,
					     &string_result);
	g_assert_true(pump_until(get_started, &fake));
	changes = single_change("new-font");
	cancel = g_cancellable_new();
	prefs_client_config_apply_async(client, changes, cancel,
					fault_done, &result);
	g_assert_true(pump_until(apply_queued, client));
	g_cancellable_cancel(cancel);
	wait_fault(&result);
	g_assert_nonnull(result.error);
	g_assert_cmpint(result.error->code, ==, PREFS_CLIENT_ERROR_CANCELLED);
	g_assert_null(result.results);
	fake_counts(&fake, &apply_calls, &snapshot_calls, &changed_sets,
		    &set_calls);
	g_assert_cmpint(apply_calls, ==, 0);
	g_assert_cmpint(snapshot_calls, ==, 0);
	g_assert_cmpint(changed_sets, ==, 0);
	clear_fault_result(&result);
	memset(&result, 0, sizeof (result));

	prefs_fake_server_release_hold(&fake);
	g_assert_true(pump_until(string_reached, &string_result));
	g_assert_null(string_result.error);
	g_assert_cmpstr(string_result.value, ==, "fixed");
	g_clear_error(&string_result.error);
	g_free(string_result.value);

	prefs_client_config_apply_async(client, changes, NULL,
					fault_done, &result);
	wait_fault(&result);
	g_assert_null(result.error);
	g_assert_cmpuint(result.results->len, ==, 1);
	fake_counts(&fake, &apply_calls, &snapshot_calls, &changed_sets,
		    &set_calls);
	g_assert_cmpint(apply_calls, ==, 1);
	g_assert_cmpint(changed_sets, ==, 1);
	value = prefs_fake_server_get_value(&fake, "playlist_font");
	g_assert_cmpstr(value, ==, "new-font");
	g_free(value);
	clear_fault_result(&result);
	g_object_unref(cancel);
	g_ptr_array_unref(changes);
	prefs_client_free(client);
	prefs_fake_server_stop(&fake);
}

static void test_apply_reconcile_reconnect_preserves_pending(void)
{
	PrefsFakeServer fake;
	gint session;
	PrefsClient *client;
	GPtrArray *changes;
	FaultResult result = { 0 };
	PrefsClientConfigApplyResult *item;
	gint apply_calls, snapshot_calls, changed_sets, set_calls;
	gchar *value;

	start_fake(&fake, &session);
	fake_set_flags(&fake, TRUE, FALSE, TRUE, 0);
	client = prefs_client_new(session);
	prefs_client_config_baseline_set(client, "xmms", "playlist_font",
					 "fixed");
	changes = single_change("new-font");
	prefs_client_config_apply_async(client, changes, NULL,
					fault_done, &result);
	wait_fault(&result);
	g_assert_nonnull(result.error);
	g_assert_cmpint(result.error->code, ==, PREFS_CLIENT_ERROR_DISCONNECTED);
	g_assert_null(result.results);
	fake_counts(&fake, &apply_calls, &snapshot_calls, &changed_sets,
		    &set_calls);
	g_assert_cmpint(apply_calls, ==, 1);
	g_assert_cmpint(snapshot_calls, ==, 1);
	g_assert_cmpint(changed_sets, ==, 0);
	value = prefs_fake_server_get_value(&fake, "playlist_font");
	g_assert_cmpstr(value, ==, "fixed");
	g_free(value);
	clear_fault_result(&result);
	memset(&result, 0, sizeof (result));

	prefs_fake_server_stop(&fake);
	prefs_fake_server_start(&fake, session);
	prefs_fake_server_seed(&fake);
	prefs_client_config_apply_async(client, changes, NULL,
					fault_done, &result);
	wait_fault(&result);
	g_assert_null(result.error);
	g_assert_nonnull(result.results);
	g_assert_cmpuint(result.results->len, ==, 1);
	item = g_ptr_array_index(result.results, 0);
	g_assert_cmpuint(item->status, ==, PREFS_CLIENT_APPLY_OK);
	g_assert_cmpstr(item->current, ==, "new-font");
	fake_counts(&fake, &apply_calls, &snapshot_calls, &changed_sets,
		    &set_calls);
	g_assert_cmpint(apply_calls, ==, 1);
	g_assert_cmpint(changed_sets, ==, 1);
	value = prefs_fake_server_get_value(&fake, "playlist_font");
	g_assert_cmpstr(value, ==, "new-font");
	g_free(value);
	clear_fault_result(&result);
	g_ptr_array_unref(changes);
	prefs_client_free(client);
	prefs_fake_server_stop(&fake);
}

void register_prefsclient_reconcile_fault_tests(void)
{
	g_test_add_func("/prefsclient/config-apply-reconcile-truncated-body",
			test_apply_reconcile_truncated_body);
	g_test_add_func(
		"/prefsclient/config-apply-reconcile-truncated-body-uncertain",
		test_apply_reconcile_truncated_body_uncertain);
	g_test_add_func("/prefsclient/config-apply-reconcile-mixed-outcome",
			test_apply_reconcile_mixed_outcome);
	g_test_add_func(
		"/prefsclient/config-apply-reconcile-cancel-before-acceptance",
		test_apply_reconcile_cancel_before_acceptance);
	g_test_add_func(
		"/prefsclient/config-apply-reconcile-reconnect-pending",
		test_apply_reconcile_reconnect_preserves_pending);
}
