#include <glib.h>
#include <string.h>

#include "prefs-fake-server.h"
#include "test-prefsclient-support.h"

typedef struct
{
	volatile gint done;
	GPtrArray *results;
	GError *error;
} ReconcileResult;

static void reconcile_done(PrefsClient *client, GPtrArray *results,
			   const GError *error, gpointer data)
{
	ReconcileResult *result = data;
	(void) client;
	result->results = results ? g_ptr_array_ref(results) : NULL;
	result->error = error ? g_error_copy(error) : NULL;
	g_atomic_int_inc(&result->done);
}

static void clear_reconcile_result(ReconcileResult *result)
{
	g_clear_pointer(&result->results, g_ptr_array_unref);
	g_clear_error(&result->error);
}

static void wait_reconcile(ReconcileResult *result)
{
	gint64 deadline = g_get_monotonic_time() + 2 * G_TIME_SPAN_SECOND;
	gint reached;

	while (g_atomic_int_get(&result->done) < 1 &&
	       g_get_monotonic_time() < deadline)
	{
		while (g_main_context_iteration(NULL, FALSE))
			;
		g_usleep(1000);
	}
	reached = g_atomic_int_get(&result->done);
	g_assert_cmpint(reached, ==, 1);
}

static GPtrArray *reconcile_changes(void)
{
	GPtrArray *changes = g_ptr_array_new_with_free_func(
		prefs_client_config_change_free);

	g_ptr_array_add(changes, prefs_client_config_change_new(
		"xmms", "playlist_font", "new-font"));
	return changes;
}

static gint fake_apply_calls(PrefsFakeServer *fake)
{
	gint calls;

	g_mutex_lock(&fake->lock);
	calls = fake->config_apply_calls;
	g_mutex_unlock(&fake->lock);
	return calls;
}

static gint fake_changed_sets(PrefsFakeServer *fake)
{
	gint calls;

	g_mutex_lock(&fake->lock);
	calls = fake->config_changed_sets;
	g_mutex_unlock(&fake->lock);
	return calls;
}

static gchar *fake_value(PrefsFakeServer *fake, const gchar *key)
{
	return prefs_fake_server_get_value(fake, key);
}

static void set_fake_flag(PrefsFakeServer *fake, gboolean drop_reply,
			  gboolean drop_changes)
{
	g_mutex_lock(&fake->lock);
	fake->drop_apply_reply = drop_reply;
	fake->drop_apply_changes = drop_changes;
	g_mutex_unlock(&fake->lock);
}

static void start_fake(PrefsFakeServer *fake, gint *session)
{
	*session = new_session() + 500;
	prefs_fake_server_start(fake, *session);
	prefs_fake_server_seed(fake);
}

static void test_apply_reconcile_lost_reply_accepted(void)
{
	PrefsFakeServer fake;
	gint session;
	PrefsClient *client;
	GPtrArray *changes;
	ReconcileResult result = { 0 };
	PrefsClientConfigApplyResult *item;
	gchar *value;

	start_fake(&fake, &session);
	set_fake_flag(&fake, TRUE, FALSE);
	client = prefs_client_new(session);
	prefs_client_config_baseline_set(client, "xmms", "playlist_font",
					 "fixed");
	changes = reconcile_changes();
	prefs_client_config_apply_async(client, changes, NULL,
					reconcile_done, &result);
	wait_reconcile(&result);
	g_assert_null(result.error);
	g_assert_nonnull(result.results);
	g_assert_cmpuint(result.results->len, ==, 1);
	item = g_ptr_array_index(result.results, 0);
	g_assert_cmpuint(item->status, ==, PREFS_CLIENT_APPLY_OK);
	g_assert_cmpstr(item->current, ==, "new-font");
	g_assert_cmpint(fake_apply_calls(&fake), ==, 1);
	g_assert_cmpint(fake_changed_sets(&fake), ==, 1);
	value = fake_value(&fake, "playlist_font");
	g_assert_cmpstr(value, ==, "new-font");
	g_free(value);
	clear_reconcile_result(&result);
	memset(&result, 0, sizeof (result));

	set_fake_flag(&fake, FALSE, FALSE);
	prefs_client_config_apply_async(client, changes, NULL,
					reconcile_done, &result);
	wait_reconcile(&result);
	g_assert_null(result.error);
	g_assert_cmpuint(result.results->len, ==, 0);
	g_assert_cmpint(fake_apply_calls(&fake), ==, 1);
	g_assert_cmpint(fake_changed_sets(&fake), ==, 1);
	clear_reconcile_result(&result);
	g_ptr_array_unref(changes);
	prefs_client_free(client);
	prefs_fake_server_stop(&fake);
}

static void test_apply_reconcile_lost_reply_not_applied(void)
{
	PrefsFakeServer fake;
	gint session;
	PrefsClient *client;
	GPtrArray *changes;
	ReconcileResult result = { 0 };
	PrefsClientConfigApplyResult *item;
	gchar *value;

	start_fake(&fake, &session);
	set_fake_flag(&fake, TRUE, TRUE);
	client = prefs_client_new(session);
	prefs_client_config_baseline_set(client, "xmms", "playlist_font",
					 "fixed");
	changes = reconcile_changes();
	prefs_client_config_apply_async(client, changes, NULL,
					reconcile_done, &result);
	wait_reconcile(&result);
	g_assert_nonnull(result.error);
	g_assert_cmpint(result.error->code, ==, PREFS_CLIENT_ERROR_DISCONNECTED);
	g_assert_null(result.results);
	value = fake_value(&fake, "playlist_font");
	g_assert_cmpstr(value, ==, "fixed");
	g_free(value);
	g_assert_cmpint(fake_changed_sets(&fake), ==, 0);
	clear_reconcile_result(&result);
	memset(&result, 0, sizeof (result));

	set_fake_flag(&fake, FALSE, FALSE);
	prefs_client_config_apply_async(client, changes, NULL,
					reconcile_done, &result);
	wait_reconcile(&result);
	g_assert_null(result.error);
	g_assert_cmpuint(result.results->len, ==, 1);
	item = g_ptr_array_index(result.results, 0);
	g_assert_cmpuint(item->status, ==, PREFS_CLIENT_APPLY_OK);
	g_assert_cmpstr(item->current, ==, "new-font");
	g_assert_cmpint(fake_apply_calls(&fake), ==, 2);
	g_assert_cmpint(fake_changed_sets(&fake), ==, 1);
	value = fake_value(&fake, "playlist_font");
	g_assert_cmpstr(value, ==, "new-font");
	g_free(value);
	clear_reconcile_result(&result);
	g_ptr_array_unref(changes);
	prefs_client_free(client);
	prefs_fake_server_stop(&fake);
}

static void test_apply_reconcile_uncertain(void)
{
	PrefsFakeServer fake;
	gint session;
	PrefsClient *client;
	GPtrArray *changes;
	ReconcileResult result = { 0 };
	PrefsClientConfigApplyResult *item;
	gchar *value;

	start_fake(&fake, &session);
	set_fake_flag(&fake, TRUE, FALSE);
	prefs_fake_server_mark_missing(&fake, "playlist_font");
	client = prefs_client_new(session);
	prefs_client_config_baseline_set(client, "xmms", "playlist_font",
					 "fixed");
	changes = reconcile_changes();
	prefs_client_config_apply_async(client, changes, NULL,
					reconcile_done, &result);
	wait_reconcile(&result);
	g_assert_nonnull(result.error);
	g_assert_cmpint(result.error->code, ==, PREFS_CLIENT_ERROR_UNCERTAIN);
	g_assert_null(result.results);
	g_assert_cmpint(fake_changed_sets(&fake), ==, 1);
	value = fake_value(&fake, "playlist_font");
	g_assert_cmpstr(value, ==, "new-font");
	g_free(value);
	clear_reconcile_result(&result);
	memset(&result, 0, sizeof (result));

	set_fake_flag(&fake, FALSE, FALSE);
	prefs_fake_server_mark_missing(&fake, NULL);
	prefs_client_config_apply_async(client, changes, NULL,
					reconcile_done, &result);
	wait_reconcile(&result);
	g_assert_null(result.error);
	g_assert_cmpuint(result.results->len, ==, 1);
	item = g_ptr_array_index(result.results, 0);
	g_assert_cmpuint(item->status, ==, PREFS_CLIENT_APPLY_OK);
	g_assert_cmpstr(item->current, ==, "new-font");
	g_assert_cmpint(fake_apply_calls(&fake), ==, 2);
	g_assert_cmpint(fake_changed_sets(&fake), ==, 1);
	clear_reconcile_result(&result);
	g_ptr_array_unref(changes);
	prefs_client_free(client);
	prefs_fake_server_stop(&fake);
}

static gboolean apply_reply_reached(gpointer data)
{
	return prefs_fake_server_apply_reply_reached(data);
}

static gboolean apply_reply_closed(gpointer data)
{
	return prefs_fake_server_apply_reply_closed(data);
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

static void test_apply_reconcile_cancel_after_acceptance(void)
{
	PrefsFakeServer fake;
	gint session;
	PrefsClient *client;
	GPtrArray *changes;
	ReconcileResult result = { 0 };
	PrefsClientConfigApplyResult *item;
	GCancellable *cancel;
	gchar *value;

	start_fake(&fake, &session);
	prefs_fake_server_hold_apply_reply(&fake);
	client = prefs_client_new(session);
	prefs_client_config_baseline_set(client, "xmms", "playlist_font",
					 "fixed");
	changes = reconcile_changes();
	cancel = g_cancellable_new();
	prefs_client_config_apply_async(client, changes, cancel,
					reconcile_done, &result);
	g_assert_true(pump_until(apply_reply_reached, &fake));
	g_cancellable_cancel(cancel);
	g_assert_true(pump_until(apply_reply_closed, &fake));
	prefs_fake_server_release_apply_reply(&fake);
	wait_reconcile(&result);
	g_assert_null(result.error);
	g_assert_nonnull(result.results);
	g_assert_cmpuint(result.results->len, ==, 1);
	item = g_ptr_array_index(result.results, 0);
	g_assert_cmpuint(item->status, ==, PREFS_CLIENT_APPLY_OK);
	g_assert_cmpstr(item->current, ==, "new-font");
	g_assert_cmpint(fake_apply_calls(&fake), ==, 1);
	g_assert_cmpint(fake_changed_sets(&fake), ==, 1);
	value = fake_value(&fake, "playlist_font");
	g_assert_cmpstr(value, ==, "new-font");
	g_free(value);
	clear_reconcile_result(&result);
	memset(&result, 0, sizeof (result));

	prefs_client_config_apply_async(client, changes, NULL,
					reconcile_done, &result);
	wait_reconcile(&result);
	g_assert_null(result.error);
	g_assert_cmpuint(result.results->len, ==, 0);
	g_assert_cmpint(fake_apply_calls(&fake), ==, 1);
	g_assert_cmpint(fake_changed_sets(&fake), ==, 1);
	clear_reconcile_result(&result);
	g_object_unref(cancel);
	g_ptr_array_unref(changes);
	prefs_client_free(client);
	prefs_fake_server_stop(&fake);
}

static void test_apply_reconcile_mixed_conflict_observation(void)
{
	PrefsFakeServer fake;
	gint session;
	PrefsClient *client;
	GPtrArray *changes;
	ReconcileResult result = { 0 };
	PrefsClientConfigApplyResult *item;

	start_fake(&fake, &session);
	prefs_fake_server_set_value(&fake, "playlist_font", "peer-font");
	g_mutex_lock(&fake.lock);
	fake.drop_apply_reply = TRUE;
	fake.drop_apply_changes_from = 1;
	g_mutex_unlock(&fake.lock);
	client = prefs_client_new(session);
	prefs_client_config_baseline_set(client, "xmms", "playlist_font",
					 "fixed");
	prefs_client_config_baseline_set(client, "xmms", "mainwin_font",
					 "fixed");
	changes = g_ptr_array_new_with_free_func(
		prefs_client_config_change_free);
	g_ptr_array_add(changes, prefs_client_config_change_new(
		"xmms", "playlist_font", "mine-font"));
	g_ptr_array_add(changes, prefs_client_config_change_new(
		"xmms", "mainwin_font", "mine-main"));
	prefs_client_config_apply_async(client, changes, NULL,
					reconcile_done, &result);
	wait_reconcile(&result);
	g_assert_nonnull(result.error);
	g_assert_cmpint(result.error->code, ==, PREFS_CLIENT_ERROR_UNCERTAIN);
	g_assert_nonnull(result.results);
	g_assert_cmpuint(result.results->len, ==, 2);
	item = g_ptr_array_index(result.results, 0);
	g_assert_cmpstr(item->key, ==, "playlist_font");
	g_assert_cmpuint(item->status, ==, PREFS_CLIENT_APPLY_CONFLICT);
	g_assert_cmpstr(item->current, ==, "peer-font");
	g_assert_true(item->observed);
	item = g_ptr_array_index(result.results, 1);
	g_assert_cmpstr(item->key, ==, "mainwin_font");
	g_assert_cmpuint(item->status, ==, PREFS_CLIENT_APPLY_CONFLICT);
	g_assert_cmpstr(item->current, ==, "fixed");
	g_assert_false(item->observed);
	clear_reconcile_result(&result);
	g_ptr_array_unref(changes);
	prefs_client_free(client);
	prefs_fake_server_stop(&fake);
}

void register_prefsclient_reconcile_tests(void)
{
	g_test_add_func("/prefsclient/config-apply-reconcile-mixed-conflict",
			test_apply_reconcile_mixed_conflict_observation);
	g_test_add_func("/prefsclient/config-apply-reconcile-accepted",
			test_apply_reconcile_lost_reply_accepted);
	g_test_add_func("/prefsclient/config-apply-reconcile-not-applied",
			test_apply_reconcile_lost_reply_not_applied);
	g_test_add_func("/prefsclient/config-apply-reconcile-uncertain",
			test_apply_reconcile_uncertain);
	g_test_add_func("/prefsclient/config-apply-reconcile-cancel",
			test_apply_reconcile_cancel_after_acceptance);
}
