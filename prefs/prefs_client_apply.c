#include "prefs_client_private.h"

#include <string.h>

typedef struct
{
	PrefsClient *client;
	GCancellable *cancel;
	PrefsClientConfigApplyFunc callback;
	gpointer data;
	GPtrArray *edits;
	GPtrArray *baselines;
	GPtrArray *results;
	GError *pending_error;
} ApplyContext;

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
	const PrefsClientConfigChange *edit, guint status, const gchar *current,
	gboolean observed)
{
	PrefsClientConfigApplyResult *result =
		g_new0(PrefsClientConfigApplyResult, 1);

	result->section = g_strdup(edit->section);
	result->key = g_strdup(edit->key);
	result->value = g_strdup(edit->value);
	result->current = g_strdup(current);
	result->status = status;
	result->observed = observed;
	return result;
}

static gboolean apply_results_need_refresh(GPtrArray *results)
{
	guint i;

	for (i = 0; results && i < results->len; i++)
	{
		PrefsClientConfigApplyResult *item =
			g_ptr_array_index(results, i);

		if (item->observed &&
		    item->status == PREFS_CLIENT_APPLY_CONFLICT &&
		    g_strcmp0(item->current, item->value) != 0)
			return TRUE;
	}
	return FALSE;
}

static void apply_context_free(ApplyContext *context)
{
	prefs_client_unref(context->client);
	g_clear_object(&context->cancel);
	if (context->edits)
		g_ptr_array_unref(context->edits);
	if (context->baselines)
		g_ptr_array_unref(context->baselines);
	if (context->results)
		g_ptr_array_unref(context->results);
	g_clear_error(&context->pending_error);
	g_free(context);
}

static void apply_finish(ApplyContext *context, const GError *error)
{
	PrefsClientConfigApplyFunc callback = context->callback;
	PrefsClient *client = prefs_client_ref(context->client);
	gboolean keep = !error || apply_results_need_refresh(context->results);
	GPtrArray *results = keep ? g_ptr_array_ref(context->results) : NULL;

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
		result = apply_result_new(edit, entry.status, current, TRUE);
		g_ptr_array_add(results, result);
	}
	return offset == length;
}

static void apply_reconcile_failed(ApplyContext *context)
{
	GError *error = NULL;

	prefs_client_set_error(&error, PREFS_CLIENT_ERROR_UNCERTAIN,
		"The player did not confirm the changes. They may or may not "
		"have been saved.");
	apply_finish(context, error);
	g_clear_error(&error);
}

static void apply_reconcile_not_applied(ApplyContext *context)
{
	guint i;

	for (i = 0; i < context->edits->len; i++)
	{
		PrefsClientConfigChange *edit = g_ptr_array_index(
			context->edits, i);
		const gchar *baseline = g_ptr_array_index(context->baselines, i);

		prefs_client_config_baseline_set(context->client, edit->section,
						 edit->key, baseline);
	}
	apply_finish(context, context->pending_error);
}

static void apply_reconcile_ready(PrefsClient *client, GHashTable *values,
				  const GError *error, gpointer data)
{
	ApplyContext *context = data;
	guint i;
	gboolean any_unapplied = FALSE;
	gboolean any_observed = FALSE;
	GError *partial = NULL;
	const gchar **observed_values;

	if (error || !values)
	{
		apply_reconcile_failed(context);
		return;
	}
	observed_values = g_new0(const gchar *, context->edits->len);
	for (i = 0; i < context->edits->len; i++)
	{
		PrefsClientConfigChange *edit = g_ptr_array_index(
			context->edits, i);

		observed_values[i] = g_hash_table_lookup(values, edit->key);
		if (!observed_values[i])
		{
			g_free(observed_values);
			apply_reconcile_failed(context);
			return;
		}
	}
	for (i = 0; i < context->edits->len; i++)
	{
		PrefsClientConfigChange *edit = g_ptr_array_index(
			context->edits, i);
		const gchar *baseline = g_ptr_array_index(context->baselines, i);
		const gchar *observed = observed_values[i];
		PrefsClientConfigApplyResult *result;
		gboolean at_baseline = g_strcmp0(observed, baseline) == 0;
		guint status = g_strcmp0(observed, edit->value) == 0 ?
			PREFS_CLIENT_APPLY_OK : PREFS_CLIENT_APPLY_CONFLICT;

		if (at_baseline)
			any_unapplied = TRUE;
		else
		{
			any_observed = TRUE;
			prefs_client_config_baseline_set(client, edit->section,
							 edit->key,
							 observed);
		}
		result = apply_result_new(edit, status, observed, !at_baseline);
		g_ptr_array_add(context->results, result);
	}
	g_free(observed_values);
	if (any_unapplied)
	{
		if (!any_observed)
		{
			apply_reconcile_not_applied(context);
			return;
		}
		prefs_client_set_error(&partial, PREFS_CLIENT_ERROR_UNCERTAIN,
			"Some changes were saved and others were not confirmed. "
			"Retry to apply the remaining settings.");
		apply_finish(context, partial);
		g_clear_error(&partial);
		return;
	}
	apply_finish(context, NULL);
}

static gboolean apply_error_needs_reconcile(const PrefsClientRawResult *result)
{
	if (!result->sent || !result->error)
		return FALSE;
	return result->error->code == PREFS_CLIENT_ERROR_DISCONNECTED ||
	       result->error->code == PREFS_CLIENT_ERROR_TIMEOUT ||
	       result->error->code == PREFS_CLIENT_ERROR_CANCELLED;
}

static void apply_reconcile(ApplyContext *context, const GError *error,
			    const gchar *section)
{
	GPtrArray *keys = g_ptr_array_new_with_free_func(g_free);
	GHashTable *seen = g_hash_table_new(g_str_hash, g_str_equal);
	guint i;

	context->pending_error = g_error_copy(error);
	for (i = 0; i < context->edits->len; i++)
	{
		const PrefsClientConfigChange *edit = g_ptr_array_index(
			context->edits, i);

		if (g_strcmp0(edit->section, section) != 0 ||
		    g_hash_table_contains(seen, edit->key))
		{
			g_hash_table_destroy(seen);
			g_ptr_array_free(keys, TRUE);
			apply_reconcile_failed(context);
			return;
		}
		g_hash_table_add(seen, (gpointer) edit->key);
		g_ptr_array_add(keys, g_strdup(edit->key));
	}
	g_hash_table_destroy(seen);
	prefs_client_config_snapshot_async(context->client, section,
		(const gchar *const *) keys->pdata, keys->len, NULL,
		apply_reconcile_ready, context);
	g_ptr_array_free(keys, TRUE);
}

static void apply_ready(PrefsClient *client, PrefsClientRawResult *result,
			gpointer data)
{
	ApplyContext *context = data;
	GError *error = NULL;

	if (result->error)
	{
		if (apply_error_needs_reconcile(result))
		{
			PrefsClientConfigChange *first = g_ptr_array_index(
				context->edits, 0);

			apply_reconcile(context, result->error,
					first->section);
			return;
		}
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
	context = g_new0 (ApplyContext, 1);
	context->client = prefs_client_ref(client);
	context->cancel = cancellable ? g_object_ref(cancellable) : NULL;
	context->callback = callback;
	context->data = data;
	context->edits = g_ptr_array_new_with_free_func(
		prefs_client_config_change_free);
	context->baselines = g_ptr_array_new_with_free_func(g_free);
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
		g_ptr_array_add(context->baselines, baseline_copy);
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
