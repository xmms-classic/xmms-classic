#include "prefs_client_private.h"

#include <string.h>

typedef struct
{
	PrefsClient *client;
	GCancellable *cancel;
	PrefsClientConfigSnapshotFunc callback;
	gpointer data;
	gchar *section;
	GPtrArray *keys;
	guint index;
	GHashTable *values;
} SnapshotContext;

static void snapshot_context_free(SnapshotContext *context)
{
	prefs_client_unref(context->client);
	g_clear_object(&context->cancel);
	g_free(context->section);
	g_ptr_array_free(context->keys, TRUE);
	if (context->values)
		g_hash_table_unref(context->values);
	g_free(context);
}

static void snapshot_finish(SnapshotContext *context, const GError *error)
{
	PrefsClientConfigSnapshotFunc callback = context->callback;
	gpointer data = context->data;

	callback(context->client, error ? NULL : context->values, error, data);
	snapshot_context_free(context);
}

static void snapshot_failure(SnapshotContext *context,
			     PrefsClientError code, const gchar *text)
{
	GError *error = NULL;

	prefs_client_set_error(&error, code, text);
	snapshot_finish(context, error);
	g_clear_error(&error);
}

static void snapshot_fallback_next(SnapshotContext *context);

static void snapshot_fallback_ready(PrefsClient *client, const gchar *value,
				    const GError *error, gpointer data)
{
	SnapshotContext *context = data;
	(void) client;

	if (error)
	{
		if (error->code != PREFS_CLIENT_ERROR_NOT_FOUND)
		{
			snapshot_finish(context, error);
			return;
		}
	}
	else if (value)
	{
		const gchar *key = g_ptr_array_index(context->keys,
						     context->index);

		g_hash_table_replace(context->values, g_strdup(key),
				     g_strdup(value));
	}
	context->index++;
	snapshot_fallback_next(context);
}

static void snapshot_fallback_next(SnapshotContext *context)
{
	const gchar *key;

	if (context->cancel && g_cancellable_is_cancelled(context->cancel))
	{
		snapshot_failure(context, PREFS_CLIENT_ERROR_CANCELLED,
				 "The request was cancelled.");
		return;
	}
	if (context->index >= context->keys->len)
	{
		guint i;

		for (i = 0; i < context->keys->len; i++)
		{
			const gchar *name = g_ptr_array_index(context->keys, i);
			const gchar *value = g_hash_table_lookup(
				context->values, name);

			if (value)
				prefs_client_config_baseline_set(
					context->client, context->section,
					name, value);
		}
		snapshot_finish(context, NULL);
		return;
	}
	key = g_ptr_array_index(context->keys, context->index);
	prefs_client_config_get_string_async(context->client, context->section,
					     key, context->cancel,
					     snapshot_fallback_ready, context);
}

static gboolean parse_config_snapshot(gconstpointer reply, guint32 length,
				      GHashTable **out_values)
{
	const guint8 *bytes = reply;
	guint32 magic;
	guint32 count;
	guint32 offset = XMMS_CTRL_CONFIG_SNAPSHOT_HEADER_SIZE;
	guint32 i;
	GHashTable *values;

	if (!reply || length < offset ||
	    !xmms_ctrl_config_snapshot_header_decode(bytes, offset, &magic,
						     &count) ||
	    magic != XMMS_CTRL_CONFIG_SNAPSHOT_MAGIC ||
	    count > XMMS_CTRL_MAX_PAYLOAD /
		    XMMS_CTRL_CONFIG_SNAPSHOT_ENTRY_SIZE)
		return FALSE;
	values = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
	for (i = 0; i < count; i++)
	{
		XmmsCtrlConfigSnapshotEntry entry;
		const gchar *key;
		const gchar *value = NULL;

		if (length - offset < XMMS_CTRL_CONFIG_SNAPSHOT_ENTRY_SIZE ||
		    !xmms_ctrl_config_snapshot_entry_decode(
			    bytes + offset,
			    XMMS_CTRL_CONFIG_SNAPSHOT_ENTRY_SIZE, &entry))
			goto invalid;
		offset += XMMS_CTRL_CONFIG_SNAPSHOT_ENTRY_SIZE;
		if (entry.found > 1 || entry.key_length == 0 ||
		    entry.key_length > length - offset)
			goto invalid;
		key = (const gchar *) bytes + offset;
		if (key[entry.key_length - 1] != '\0')
			goto invalid;
		offset += entry.key_length;
		if (entry.found)
		{
			if (entry.value_length == 0 ||
			    entry.value_length > length - offset)
				goto invalid;
			value = (const gchar *) bytes + offset;
			if (value[entry.value_length - 1] != '\0')
				goto invalid;
			offset += entry.value_length;
			g_hash_table_replace(
				values,
				g_strndup(key, entry.key_length - 1),
				g_strndup(value, entry.value_length - 1));
		}
		else if (entry.value_length != 0)
			goto invalid;
	}
	if (offset != length)
		goto invalid;
	*out_values = values;
	return TRUE;
invalid:
	g_hash_table_unref(values);
	return FALSE;
}

static void snapshot_ready(PrefsClient *client, PrefsClientRawResult *result,
			   gpointer data)
{
	SnapshotContext *context = data;
	GHashTable *parsed = NULL;

	if (result->error)
	{
		if (result->error->code == PREFS_CLIENT_ERROR_PROTOCOL ||
		    result->error->code == PREFS_CLIENT_ERROR_REJECTED)
		{
			g_hash_table_remove_all(context->values);
			context->index = 0;
			snapshot_fallback_next(context);
			return;
		}
		snapshot_finish(context, result->error);
		return;
	}
	if (!parse_config_snapshot(result->reply, result->reply_length,
				   &parsed))
	{
		g_hash_table_remove_all(context->values);
		context->index = 0;
		snapshot_fallback_next(context);
		return;
	}
	g_hash_table_unref(context->values);
	context->values = parsed;
	{
		guint i;

		for (i = 0; i < context->keys->len; i++)
		{
			const gchar *name = g_ptr_array_index(context->keys, i);
			const gchar *value = g_hash_table_lookup(
				context->values, name);

			if (value)
				prefs_client_config_baseline_set(client,
					context->section, name, value);
		}
	}
	snapshot_finish(context, NULL);
}

typedef struct
{
	PrefsClient *client;
	PrefsClientConfigSnapshotFunc callback;
	gpointer data;
	PrefsClientError code;
	const gchar *text;
}
SnapshotFailure;

static void snapshot_failure_free(gpointer data)
{
	SnapshotFailure *failure = data;

	prefs_client_unref(failure->client);
	g_free(failure);
}

static void snapshot_failure_thread(GTask *task, gpointer source,
				    gpointer data, GCancellable *cancellable)
{
	SnapshotFailure *failure = data;

	(void) source;
	(void) cancellable;
	g_task_return_new_error(task, PREFS_CLIENT_ERROR, failure->code,
				"%s", failure->text);
}

static void snapshot_failure_ready(GObject *source, GAsyncResult *result,
				   gpointer data)
{
	SnapshotFailure *failure = data;
	GError *error = NULL;

	(void) source;
	if (!g_task_propagate_boolean(G_TASK(result), &error))
		failure->callback(failure->client, NULL, error,
				  failure->data);
	else
		failure->callback(failure->client, NULL, NULL,
				  failure->data);
	g_clear_error(&error);
}

static void snapshot_schedule_failure(PrefsClient *client,
				      PrefsClientConfigSnapshotFunc callback,
				      gpointer data, PrefsClientError code,
				      const gchar *text)
{
	SnapshotFailure *failure = g_new0(SnapshotFailure, 1);
	GTask *task;

	failure->client = prefs_client_ref(client);
	failure->callback = callback;
	failure->data = data;
	failure->code = code;
	failure->text = text;
	task = g_task_new(NULL, NULL, snapshot_failure_ready, failure);
	g_task_set_check_cancellable(task, FALSE);
	g_task_set_task_data(task, failure, snapshot_failure_free);
	g_task_run_in_thread(task, snapshot_failure_thread);
	g_object_unref(task);
}

void prefs_client_config_snapshot_async(PrefsClient *client,
					const gchar *section,
					const gchar *const *keys,
					guint n_keys,
					GCancellable *cancellable,
					PrefsClientConfigSnapshotFunc callback,
					gpointer data)
{
	SnapshotContext *context;
	GByteArray *payload;
	guint8 header[XMMS_CTRL_CONFIG_SNAPSHOT_HEADER_SIZE];
	guint i;

	if (!client || !callback)
		return;
	if (!section || (n_keys > 0 && !keys))
	{
		snapshot_schedule_failure(client, callback, data,
					  PREFS_CLIENT_ERROR_REJECTED,
					  "The player rejected the request.");
		return;
	}
	if (cancellable && g_cancellable_is_cancelled(cancellable))
	{
		snapshot_schedule_failure(client, callback, data,
					  PREFS_CLIENT_ERROR_CANCELLED,
					  "The request was cancelled.");
		return;
	}
	context = g_new0 (SnapshotContext, 1);
	context->client = prefs_client_ref(client);
	context->cancel = cancellable ? g_object_ref(cancellable) : NULL;
	context->callback = callback;
	context->data = data;
	context->section = g_strdup(section);
	context->keys = g_ptr_array_new_with_free_func(g_free);
	for (i = 0; i < n_keys; i++)
		g_ptr_array_add(context->keys, g_strdup(keys[i]));
	context->values = g_hash_table_new_full(g_str_hash, g_str_equal,
						g_free, g_free);
	payload = g_byte_array_new();
	xmms_ctrl_config_snapshot_header_encode(
		XMMS_CTRL_CONFIG_SNAPSHOT_MAGIC, n_keys, header);
	g_byte_array_append(payload, header, sizeof (header));
	for (i = 0; i < n_keys; i++)
	{
		prefs_client_append_string(payload, section);
		prefs_client_append_string(payload, keys[i]);
	}
	prefs_client_async_request(client, CMD_CONFIG_SNAPSHOT,
				   payload->data, payload->len, FALSE,
				   NULL, NULL, NULL, cancellable,
				   snapshot_ready, context);
	g_byte_array_free(payload, TRUE);
}
