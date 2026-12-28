#include "prefs_client_private.h"

#include <string.h>

typedef struct
{
	PrefsClient *client;
	GCancellable *cancel;
	PrefsClientListFunc callback;
	gpointer data;
	GArray *categories;
	guint index;
	GPtrArray *plugins;
} BatchListContext;

static void batch_context_free(BatchListContext *context)
{
	prefs_client_unref(context->client);
	g_clear_object(&context->cancel);
	g_array_free(context->categories, TRUE);
	if (context->plugins)
		g_ptr_array_unref(context->plugins);
	g_free(context);
}

static void batch_finish(BatchListContext *context, GPtrArray *plugins,
			 const GError *error)
{
	context->callback(context->client, plugins, error, context->data);
	batch_context_free(context);
}

static void batch_failure(BatchListContext *context, PrefsClientError code,
			  const gchar *text)
{
	GError *error = NULL;

	prefs_client_set_error(&error, code, text);
	batch_finish(context, NULL, error);
	g_clear_error(&error);
}

static void batch_fallback_next(BatchListContext *context);

static void batch_fallback_ready(PrefsClient *client, GPtrArray *plugins,
				 const GError *error, gpointer data)
{
	BatchListContext *context = data;
	guint i;
	(void) client;

	if (error)
	{
		batch_finish(context, NULL, error);
		return;
	}
	for (i = 0; plugins && i < plugins->len; i++)
		g_ptr_array_add(context->plugins,
				prefs_plugin_entry_copy(
					g_ptr_array_index(plugins, i)));
	batch_fallback_next(context);
}

static void batch_fallback_next(BatchListContext *context)
{
	const guint16 *categories;

	if (context->cancel && g_cancellable_is_cancelled(context->cancel))
	{
		batch_failure(context, PREFS_CLIENT_ERROR_CANCELLED,
			      "The request was cancelled.");
		return;
	}
	if (context->index >= context->categories->len)
	{
		batch_finish(context, context->plugins, NULL);
		return;
	}
	categories = (const guint16 *) context->categories->data;
	prefs_client_list_plugins_async(context->client,
					categories[context->index++],
					context->cancel,
					batch_fallback_ready, context);
}

static void batch_ready(PrefsClient *client, PrefsClientRawResult *result,
			gpointer data)
{
	BatchListContext *context = data;
	GPtrArray *plugins = NULL;
	GError *error = NULL;

	(void) client;
	if (!result->error)
	{
		plugins = prefs_client_parse_plugin_list_identities(
			result->reply, result->reply_length, &error);
		g_clear_error(&error);
		if (plugins)
		{
			g_ptr_array_unref(context->plugins);
			context->plugins = plugins;
			batch_finish(context, context->plugins, NULL);
			return;
		}
	}
	else if (result->error->code != PREFS_CLIENT_ERROR_PROTOCOL &&
		 result->error->code != PREFS_CLIENT_ERROR_REJECTED)
	{
		batch_finish(context, NULL, result->error);
		return;
	}
	context->index = 0;
	batch_fallback_next(context);
}

void prefs_client_list_plugins_batch_async(PrefsClient *client,
					   const guint16 *categories,
					   guint n_categories,
					   GCancellable *cancellable,
					   PrefsClientListFunc callback,
					   gpointer data)
{
	BatchListContext *context;
	GByteArray *payload;
	guint i;

	if (!client || !callback)
		return;
	if (!categories || n_categories == 0 ||
	    n_categories > XMMS_CTRL_PLUGIN_BATCH_MAX)
	{
		prefs_client_async_failure_list(client, callback, data,
						PREFS_CLIENT_ERROR_REJECTED,
						"The player rejected the request.");
		return;
	}
	if (cancellable && g_cancellable_is_cancelled(cancellable))
	{
		prefs_client_async_failure_list(client, callback, data,
						PREFS_CLIENT_ERROR_CANCELLED,
						"The request was cancelled.");
		return;
	}
	context = g_new0 (BatchListContext, 1);
	context->client = prefs_client_ref(client);
	context->cancel = cancellable ? g_object_ref(cancellable) : NULL;
	context->callback = callback;
	context->data = data;
	context->categories = g_array_new(FALSE, FALSE, sizeof (guint16));
	for (i = 0; i < n_categories; i++)
		g_array_append_val(context->categories, categories[i]);
	context->plugins = g_ptr_array_new_with_free_func(prefs_plugin_entry_free);
	payload = g_byte_array_new();
	for (i = 0; i < n_categories; i++)
	{
		XmmsCtrlCategoryRequest request = { categories[i], 0 };
		guint8 encoded[XMMS_CTRL_CATEGORY_REQUEST_SIZE];

		xmms_ctrl_category_request_encode(&request, encoded);
		g_byte_array_append(payload, encoded, sizeof (encoded));
	}
	prefs_client_async_request(client, CMD_PLUGIN_LIST_BATCH_IDENTITIES,
				   payload->data, payload->len, FALSE,
				   NULL, NULL, NULL, cancellable, batch_ready,
				   context);
	g_byte_array_free(payload, TRUE);
}

typedef struct
{
	PrefsClient *client;
	GCancellable *cancel;
	PrefsClientConfigApplyFunc callback;
	gpointer data;
	GPtrArray *edits;
	GPtrArray *results;
}
ApplyContext;

static void apply_result_free(gpointer data)
{
	PrefsClientConfigApplyResult *result = data;

	if (!result)
		return;
	g_free(result->section);
	g_free(result->key);
	g_free(result->value);
	g_free(result->current);
	g_free(result);
}

static PrefsClientConfigApplyResult *apply_result_new(
	const PrefsClientConfigChange *edit, guint status, const gchar *current)
{
	PrefsClientConfigApplyResult *result =
		g_new0(PrefsClientConfigApplyResult, 1);

	result->section = g_strdup(edit->section);
	result->key = g_strdup(edit->key);
	result->value = g_strdup(edit->value);
	result->current = g_strdup(current);
	result->status = status;
	return result;
}

static void apply_context_free(ApplyContext *context)
{
	prefs_client_unref(context->client);
	g_clear_object(&context->cancel);
	if (context->edits)
		g_ptr_array_unref(context->edits);
	if (context->results)
		g_ptr_array_unref(context->results);
	g_free(context);
}

static void apply_finish(ApplyContext *context, const GError *error)
{
	PrefsClientConfigApplyFunc callback = context->callback;
	PrefsClient *client = prefs_client_ref(context->client);
	GPtrArray *results = error ? NULL :
		g_ptr_array_ref(context->results);

	callback(client, results, error, context->data);
	if (results)
		g_ptr_array_unref(results);
	prefs_client_unref(client);
	apply_context_free(context);
}

static void apply_failure(ApplyContext *context, PrefsClientError code,
			  const gchar *text)
{
	GError *error = NULL;

	prefs_client_set_error(&error, code, text);
	apply_finish(context, error);
	g_clear_error(&error);
}

static gboolean parse_config_apply_reply(gconstpointer reply, guint32 length,
					 GPtrArray *edits,
					 GPtrArray *results)
{
	const guint8 *bytes = reply;
	guint32 magic;
	guint32 count;
	guint32 offset = XMMS_CTRL_CONFIG_APPLY_HEADER_SIZE;
	guint32 i;

	if (!reply || length < offset ||
	    !xmms_ctrl_config_snapshot_header_decode(bytes, offset, &magic,
						     &count) ||
	    magic != XMMS_CTRL_CONFIG_APPLY_MAGIC ||
	    count != edits->len)
		return FALSE;
	for (i = 0; i < count; i++)
	{
		XmmsCtrlConfigApplyEntry entry;
		const PrefsClientConfigChange *edit =
			g_ptr_array_index(edits, i);
		const gchar *key;
		const gchar *current = NULL;
		PrefsClientConfigApplyResult *result;

		if (length - offset < XMMS_CTRL_CONFIG_APPLY_ENTRY_SIZE ||
		    !xmms_ctrl_config_apply_entry_decode(bytes + offset,
			    XMMS_CTRL_CONFIG_APPLY_ENTRY_SIZE, &entry))
			return FALSE;
		offset += XMMS_CTRL_CONFIG_APPLY_ENTRY_SIZE;
		if (entry.reserved || entry.status > XMMS_CTRL_CONFIG_APPLY_CONFLICT ||
		    entry.key_length == 0 || entry.key_length > length - offset)
			return FALSE;
		key = (const gchar *) bytes + offset;
		if (key[entry.key_length - 1] != '\0' ||
		    g_strcmp0(edit->key, key) != 0)
			return FALSE;
		offset += entry.key_length;
		if (entry.value_length > length - offset)
			return FALSE;
		if (entry.value_length)
		{
			current = (const gchar *) bytes + offset;
			if (current[entry.value_length - 1] != '\0')
				return FALSE;
			offset += entry.value_length;
		}
		result = apply_result_new(edit, entry.status, current);
		g_ptr_array_add(results, result);
	}
	return offset == length;
}

static void apply_ready(PrefsClient *client, PrefsClientRawResult *result,
			gpointer data)
{
	ApplyContext *context = data;
	GError *error = NULL;

	if (result->error)
	{
		apply_finish(context, result->error);
		return;
	}
	if (result->reply_length == sizeof (XmmsCtrlStatus) &&
	    !prefs_client_status_ok(result->reply, result->reply_length))
	{
		apply_failure(context, PREFS_CLIENT_ERROR_REJECTED,
			      "The player rejected the request.");
		return;
	}
	if (!parse_config_apply_reply(result->reply, result->reply_length,
				      context->edits, context->results))
	{
		prefs_client_set_error(&error, PREFS_CLIENT_ERROR_PROTOCOL,
				       "The player sent an invalid reply.");
		apply_finish(context, error);
		g_clear_error(&error);
		return;
	}
	{
		guint i;

		for (i = 0; i < context->results->len; i++)
		{
			PrefsClientConfigApplyResult *item =
				g_ptr_array_index(context->results, i);
			const gchar *base = item->current ? item->current :
				item->value;

			prefs_client_config_baseline_set(client, item->section,
							 item->key, base);
		}
	}
	apply_finish(context, NULL);
}

void prefs_client_config_apply_async(PrefsClient *client, GPtrArray *changes,
				     GCancellable *cancellable,
				     PrefsClientConfigApplyFunc callback,
				     gpointer data)
{
	ApplyContext *context;
	GByteArray *payload;
	GByteArray *body;
	GError *error = NULL;
	guint32 count = 0;
	guint i;

	if (!client || !callback)
		return;
	if (cancellable && g_cancellable_is_cancelled(cancellable))
	{
		prefs_client_set_error(&error, PREFS_CLIENT_ERROR_CANCELLED,
				       "The request was cancelled.");
		prefs_client_async_apply_result(client, NULL, error, callback,
						data);
		g_clear_error(&error);
		return;
	}
	context = g_new0(ApplyContext, 1);
	context->client = prefs_client_ref(client);
	context->cancel = cancellable ? g_object_ref(cancellable) : NULL;
	context->callback = callback;
	context->data = data;
	context->edits = g_ptr_array_new_with_free_func(
		prefs_client_config_change_free);
	context->results = g_ptr_array_new_with_free_func(apply_result_free);
	body = g_byte_array_new();
	if (changes && changes->len > XMMS_CTRL_CONFIG_APPLY_MAX)
		goto rejected;
	for (i = 0; changes && i < changes->len; i++)
	{
		PrefsClientConfigChange *change =
			g_ptr_array_index(changes, i);
		gchar *identity;
		const gchar *baseline;
		gchar *baseline_copy;
		guint32 section_len, key_len, baseline_len, value_len;
		guint8 encoded[XMMS_CTRL_CONFIG_APPLY_EDIT_SIZE];

		if (!change || !change->section || !change->key ||
		    !change->value)
			goto rejected;
		identity = prefs_client_config_identity(change->section,
							change->key);
		g_mutex_lock(&client->baseline_lock);
		baseline = g_hash_table_lookup(client->baseline, identity);
		baseline_copy = g_strdup(baseline ? baseline : "");
		g_mutex_unlock(&client->baseline_lock);
		g_free(identity);
		if (g_strcmp0(baseline_copy, change->value) == 0)
		{
			g_free(baseline_copy);
			continue;
		}
		section_len = (guint32) strlen(change->section) + 1;
		key_len = (guint32) strlen(change->key) + 1;
		baseline_len = (guint32) strlen(baseline_copy) + 1;
		value_len = (guint32) strlen(change->value) + 1;
		xmms_ctrl_config_apply_edit_encode(section_len, key_len,
			baseline_len, value_len, encoded);
		g_byte_array_append(body, encoded, sizeof (encoded));
		prefs_client_append_string(body, change->section);
		prefs_client_append_string(body, change->key);
		prefs_client_append_string(body, baseline_copy);
		prefs_client_append_string(body, change->value);
		g_free(baseline_copy);
		g_ptr_array_add(context->edits,
			prefs_client_config_change_new(change->section,
				change->key, change->value));
		count++;
	}
	if (count == 0)
	{
		GPtrArray *empty = g_ptr_array_new_with_free_func(
			apply_result_free);

		g_byte_array_free(body, TRUE);
		prefs_client_async_apply_result(client, empty, NULL,
						callback, data);
		g_ptr_array_unref(empty);
		apply_context_free(context);
		return;
	}
	payload = g_byte_array_new();
	{
		guint8 header[XMMS_CTRL_CONFIG_APPLY_HEADER_SIZE];

		xmms_ctrl_config_snapshot_header_encode(
			XMMS_CTRL_CONFIG_APPLY_MAGIC, count, header);
		g_byte_array_append(payload, header, sizeof (header));
	}
	g_byte_array_append(payload, body->data, body->len);
	g_byte_array_free(body, TRUE);
	prefs_client_async_request(client, CMD_CONFIG_APPLY,
		payload->data, payload->len, FALSE, NULL, NULL, NULL,
		cancellable, apply_ready, context);
	g_byte_array_free(payload, TRUE);
	return;
rejected:
	g_byte_array_free(body, TRUE);
	prefs_client_set_error(&error, PREFS_CLIENT_ERROR_REJECTED,
			       "The player rejected the request.");
	prefs_client_async_apply_result(client, NULL, error, callback, data);
	g_clear_error(&error);
	apply_context_free(context);
}
