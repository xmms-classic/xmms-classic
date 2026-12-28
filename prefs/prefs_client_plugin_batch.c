#include "prefs_client_private.h"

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

typedef struct
{
	PrefsClient *client;
	PrefsClientListFunc callback;
	gpointer data;
	PrefsClientError code;
	const gchar *text;
}
BatchFailure;

static void batch_failure_free(gpointer data)
{
	BatchFailure *failure = data;

	prefs_client_unref(failure->client);
	g_free(failure);
}

static void batch_failure_thread(GTask *task, gpointer source, gpointer data,
				 GCancellable *cancellable)
{
	BatchFailure *failure = data;

	(void) source;
	(void) cancellable;
	g_task_return_new_error(task, PREFS_CLIENT_ERROR, failure->code,
				"%s", failure->text);
}

static void batch_failure_ready(GObject *source, GAsyncResult *result,
				gpointer data)
{
	BatchFailure *failure = data;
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

static void batch_schedule_failure(PrefsClient *client,
				   PrefsClientListFunc callback, gpointer data,
				   PrefsClientError code, const gchar *text)
{
	BatchFailure *failure = g_new0(BatchFailure, 1);
	GTask *task;

	failure->client = prefs_client_ref(client);
	failure->callback = callback;
	failure->data = data;
	failure->code = code;
	failure->text = text;
	task = g_task_new(NULL, NULL, batch_failure_ready, failure);
	g_task_set_check_cancellable(task, FALSE);
	g_task_set_task_data(task, failure, batch_failure_free);
	g_task_run_in_thread(task, batch_failure_thread);
	g_object_unref(task);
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
		batch_schedule_failure(client, callback, data,
				       PREFS_CLIENT_ERROR_REJECTED,
				       "The player rejected the request.");
		return;
	}
	if (cancellable && g_cancellable_is_cancelled(cancellable))
	{
		batch_schedule_failure(client, callback, data,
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
