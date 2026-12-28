#ifndef XMMS_TEST_PREFS_CLIENT_SUPPORT_H
#define XMMS_TEST_PREFS_CLIENT_SUPPORT_H

#include <glib.h>
#include <pthread.h>

#include "../libxmms/ctrlproto.h"
#include "../prefs/prefs_client.h"

#define TEST_PLUGIN_ENABLED_FLAG (1 << 0)
#define TEST_PLUGIN_SELECTED_FLAG (1 << 1)
#define TEST_PLUGIN_CONFIGURABLE_FLAG (1 << 2)
#define TEST_PLUGIN_ABOUTABLE_FLAG (1 << 3)

typedef struct
{
	gint listen_fd;
	gint hold_fd;
	gchar *path;
	gboolean stop;
	gint register_calls;
	gint register_refused;
	gint list_calls;
	gint batch_list_calls;
	gint config_get_calls;
	gint config_snapshot_calls;
	gint snapshot_key_count;
	gint duplicate_snapshot_keys;
	gint mouse_snapshot_reads;
	gint mouse_get_calls;
	gint config_set_calls;
	gint config_apply_calls;
	gint config_apply_edits;
	gint enable_calls;
	gint configure_calls;
	gint about_calls;
	gint output_calls;
	gint delay_command;
	gint delay_us;
	gint request_started;
	gboolean hold_once;
	gint hold_command;
	gboolean hold_released;
	gchar *last_section;
	gchar *last_key;
	gchar *last_value;
	gchar *last_apply_key;
	gchar *last_apply_baseline;
	gchar *last_apply_value;
	gchar *apply_current;
	guint16 last_category;
	guint16 last_index;
	gchar *last_identity;
	gboolean last_enabled;
	gboolean legacy_lists;
	gboolean legacy_batch;
	gboolean reverse_lists;
	gboolean malformed_snapshot;
	gboolean refuse_apply;
	gboolean apply_conflict;
	pthread_t thread;
	GMutex lock;
	GCond cond;
} FakeServer;

void server_start(FakeServer *server, gint session);
void server_stop(FakeServer *server);
gint new_session(void);
void server_hold_next(FakeServer *server, gint command);
void server_release_hold(FakeServer *server);
gint server_request_started(FakeServer *server);

void test_async_main_context(void);
void test_async_timeout(void);
void test_async_cancel(void);
void test_async_queued_cancel(void);
void test_async_queued_deadline(void);
void test_async_disconnect_vs_duplicate(void);
void test_async_plugin_commands(void);
void test_async_baseline_skip(void);
void test_async_plugin_identities(void);
void test_async_apply_result_disconnected(void);
void register_prefsclient_reconcile_fault_tests(void);

#endif
