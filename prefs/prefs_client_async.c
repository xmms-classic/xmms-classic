#include "prefs_client_private.h"

#include <string.h>

typedef struct
{
	PrefsClient *client;
	PrefsClientRequestSpec spec;
	guchar *argument;
	gchar *baseline_section;
	gchar *baseline_key;
	gchar *baseline_value;
	gint64 deadline;
	GCancellable *user_cancel;
	PrefsClientRawCallback callback;
	gpointer user_data;
} AsyncRequest;


static void request_thread(GTask *task, gpointer source, gpointer data,
			   GCancellable *cancellable)
{
	AsyncRequest *request = data;
	PrefsClientRawResult *result;
	PrefsClientRequestSpec spec;

	(void) source;
	(void) cancellable;
	spec.command = request->spec.command;
	spec.argument = request->argument;
	spec.length = request->spec.length;
	spec.keep_fd = request->spec.keep_fd;
	spec.baseline_section = request->baseline_section;
	spec.baseline_key = request->baseline_key;
	spec.baseline_value = request->baseline_value;
	result = prefs_client_execute_request(request->client, &spec,
				 request->user_cancel, request->deadline);
	g_task_return_pointer(task, result, prefs_client_raw_result_free);
}

static void task_ready(GObject *source, GAsyncResult *result, gpointer data)
{
	AsyncRequest *request = data;
	PrefsClientRawResult *raw;
	GError *error = NULL;

	(void) source;
	raw = g_task_propagate_pointer(G_TASK(result), &error);
	if (!raw)
	{
		raw = g_new0 (PrefsClientRawResult, 1);
		raw->fd = -1;
		raw->error = error;
	}
	if (request->callback)
		request->callback(request->client, raw, request->user_data);
	g_atomic_int_add(&request->client->pending_requests, -1);
	prefs_client_raw_result_free(raw);
}

static void free_request(gpointer data)
{
	AsyncRequest *request = data;

	if (!request)
		return;
	prefs_client_unref(request->client);
	g_free(request->argument);
	g_free(request->baseline_section);
	g_free(request->baseline_key);
	g_free(request->baseline_value);
	g_clear_object(&request->user_cancel);
	g_free(request);
}

void prefs_client_async_request(PrefsClient *client, guint16 command,
			  const void *argument, guint32 length,
			  gboolean keep_fd, const gchar *baseline_section,
			  const gchar *baseline_key,
			  const gchar *baseline_value,
			  GCancellable *cancellable,
			  void (*callback)(PrefsClient *, PrefsClientRawResult *,
					   gpointer),
			  gpointer data)
{
	AsyncRequest *request;
	GTask *task;

	if (!client)
		return;
	request = g_new0 (AsyncRequest, 1);
	request->client = prefs_client_ref(client);
	request->spec.command = command;
	request->spec.length = length;
	request->spec.keep_fd = keep_fd;
	if (length > 0 && argument)
	{
		request->argument = g_malloc(length);
		memcpy(request->argument, argument, length);
	}
	if (baseline_section)
		request->baseline_section = g_strdup(baseline_section);
	if (baseline_key)
		request->baseline_key = g_strdup(baseline_key);
	if (baseline_value)
		request->baseline_value = g_strdup(baseline_value);
	request->user_cancel = cancellable ? g_object_ref(cancellable) : NULL;
	request->deadline = g_get_monotonic_time() +
			    (gint64) prefs_client_get_timeout_ms(client) * 1000;
	request->callback = callback;
	request->user_data = data;
	g_atomic_int_inc(&client->pending_requests);
	task = g_task_new(NULL, NULL, task_ready, request);
	g_task_set_check_cancellable(task, FALSE);
	g_task_set_task_data(task, request, free_request);
	g_task_run_in_thread(task, request_thread);
	g_object_unref(task);
}

typedef enum
{
	FAILURE_LIST,
	FAILURE_SNAPSHOT,
	FAILURE_APPLY
} FailureKind;

typedef struct
{
	PrefsClient *client;
	gpointer data;
	gboolean success;
	PrefsClientError code;
	const gchar *text;
	gchar *message;
	FailureKind kind;
	GPtrArray *results;
	union
	{
		PrefsClientListFunc list;
		PrefsClientConfigSnapshotFunc snapshot;
		PrefsClientConfigApplyFunc apply;
	} callback;
} Failure;

static void failure_free(gpointer data)
{
	Failure *failure = data;

	prefs_client_unref(failure->client);
	if (failure->results)
		g_ptr_array_unref(failure->results);
	g_free(failure->message);
	g_free(failure);
}

static void failure_thread(GTask *task, gpointer source, gpointer data,
			   GCancellable *cancellable)
{
	Failure *failure = data;

	(void) source;
	(void) cancellable;
	if (failure->success)
		g_task_return_boolean(task, TRUE);
	else
		g_task_return_new_error(task, PREFS_CLIENT_ERROR, failure->code,
					"%s", failure->message ?
					failure->message : failure->text);
}

static void failure_ready(GObject *source, GAsyncResult *result,
			  gpointer data)
{
	Failure *failure = data;
	GError *error = NULL;

	(void) source;
	g_task_propagate_boolean(G_TASK(result), &error);
	if (failure->kind == FAILURE_LIST)
		failure->callback.list(failure->client, NULL, error,
				       failure->data);
	else if (failure->kind == FAILURE_SNAPSHOT)
		failure->callback.snapshot(failure->client, NULL, error,
					   failure->data);
	else
		failure->callback.apply(failure->client,
					error ? NULL : failure->results,
					error, failure->data);
	g_clear_error(&error);
}

static void schedule_failure(Failure *failure)
{
	GTask *task;

	task = g_task_new(NULL, NULL, failure_ready, failure);
	g_task_set_check_cancellable(task, FALSE);
	g_task_set_task_data(task, failure, failure_free);
	g_task_run_in_thread(task, failure_thread);
	g_object_unref(task);
}

void prefs_client_async_failure_list(PrefsClient *client,
				     PrefsClientListFunc callback,
				     gpointer data, PrefsClientError code,
				     const gchar *text)
{
	Failure *failure = g_new0(Failure, 1);

	failure->client = prefs_client_ref(client);
	failure->callback.list = callback;
	failure->data = data;
	failure->code = code;
	failure->text = text;
	failure->kind = FAILURE_LIST;
	schedule_failure(failure);
}

void prefs_client_async_failure_snapshot(PrefsClient *client,
					 PrefsClientConfigSnapshotFunc callback,
					 gpointer data,
					 PrefsClientError code,
					 const gchar *text)
{
	Failure *failure = g_new0(Failure, 1);

	failure->client = prefs_client_ref(client);
	failure->callback.snapshot = callback;
	failure->data = data;
	failure->code = code;
	failure->text = text;
	failure->kind = FAILURE_SNAPSHOT;
	schedule_failure(failure);
}

void prefs_client_async_apply_result(PrefsClient *client, GPtrArray *results,
				     const GError *error,
				     PrefsClientConfigApplyFunc callback,
				     gpointer data)
{
	Failure *failure = g_new0(Failure, 1);

	failure->client = prefs_client_ref(client);
	failure->callback.apply = callback;
	failure->data = data;
	failure->kind = FAILURE_APPLY;
	if (error)
	{
		failure->code = error->code;
		failure->message = g_strdup(error->message);
	}
	else
		failure->success = TRUE;
	failure->results = results ? g_ptr_array_ref(results) : NULL;
	schedule_failure(failure);
}
