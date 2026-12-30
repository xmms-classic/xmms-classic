#include "prefs_client_private.h"

#include "libxmms/trace.h"

#include <string.h>
#include <unistd.h>

GQuark prefs_client_error_quark(void)
{
	return g_quark_from_static_string("xmms-prefs-client");
}

void prefs_client_set_error(GError **error, PrefsClientError code, const gchar *text)
{
	if (error && !*error)
		g_set_error_literal(error, PREFS_CLIENT_ERROR, code, text);
}

gchar *prefs_client_config_identity(const gchar *section, const gchar *key)
{
	return g_strconcat(section, "\x1f", key, NULL);
}

gboolean prefs_client_status_ok(gconstpointer data, guint32 length)
{
	XmmsCtrlStatus status;

	if (!data || length < sizeof (status))
		return FALSE;
	memcpy(&status, data, sizeof (status));
	return status.ok != 0;
}

gboolean prefs_client_parse_status(gconstpointer data, guint32 length,
			     GError **error, PrefsClientError rejected)
{
	if (!data || length < sizeof (XmmsCtrlStatus))
	{
		prefs_client_set_error(error, PREFS_CLIENT_ERROR_PROTOCOL,
			  "The player sent an invalid reply.");
		return FALSE;
	}
	if (!prefs_client_status_ok(data, length))
	{
		prefs_client_set_error(error, rejected,
			  rejected == PREFS_CLIENT_ERROR_DUPLICATE ?
			  "Preferences are already open for this session." :
			  "The player rejected the request.");
		return FALSE;
	}
	return TRUE;
}

gboolean prefs_client_append_string(GByteArray *array, const gchar *value)
{
	if (!value)
		return FALSE;
	g_byte_array_append(array, (const guint8 *) value, strlen(value) + 1);
	return TRUE;
}

void prefs_client_raw_result_free(gpointer data)
{
	PrefsClientRawResult *result = data;

	if (!result)
		return;
	if (result->fd >= 0)
		close(result->fd);
	g_free(result->reply);
	g_clear_error(&result->error);
	g_free(result);
}

PrefsClient *prefs_client_ref(PrefsClient *client)
{
	g_mutex_lock(&client->state_lock);
	client->ref_count++;
	g_mutex_unlock(&client->state_lock);
	return client;
}

void prefs_client_unref(PrefsClient *client)
{
	gboolean last;

	g_mutex_lock(&client->state_lock);
	client->ref_count--;
	last = client->ref_count == 0;
	g_mutex_unlock(&client->state_lock);
	if (!last)
		return;
	if (client->hold_fd >= 0)
		close(client->hold_fd);
	g_hash_table_destroy(client->baseline);
	g_mutex_clear(&client->baseline_lock);
	g_cond_clear(&client->request_cond);
	g_mutex_clear(&client->request_lock);
	g_mutex_clear(&client->state_lock);
	g_clear_object(&client->cancel);
	g_free(client);
}

PrefsClient *prefs_client_new(gint session)
{
	PrefsClient *client = g_new0(PrefsClient, 1);

	client->session = session;
	client->hold_fd = -1;
	client->timeout_ms = XMMS_CTRL_REQUEST_TIMEOUT_MS;
	client->ref_count = 1;
	client->cancel = g_cancellable_new();
	client->baseline = g_hash_table_new_full(g_str_hash, g_str_equal,
						 g_free, g_free);
	g_mutex_init(&client->baseline_lock);
	g_mutex_init(&client->request_lock);
	g_cond_init(&client->request_cond);
	client->request_busy = FALSE;
	client->queued_requests = 0;
	client->pending_requests = 0;
	g_mutex_init(&client->state_lock);
	return client;
}

void prefs_client_free(PrefsClient *client)
{
	if (!client)
		return;
	g_mutex_lock(&client->state_lock);
	client->closing = TRUE;
	if (client->hold_fd >= 0)
	{
		close(client->hold_fd);
		client->hold_fd = -1;
	}
	if (client->cancel)
		g_cancellable_cancel(client->cancel);
	g_mutex_unlock(&client->state_lock);
	prefs_client_unref(client);
}

gint prefs_client_get_session(const PrefsClient *client)
{
	return client ? client->session : -1;
}

void prefs_client_set_timeout_ms(PrefsClient *client, guint timeout_ms)
{
	if (!client)
		return;
	g_mutex_lock(&client->state_lock);
	client->timeout_ms = timeout_ms;
	g_mutex_unlock(&client->state_lock);
}

guint prefs_client_get_timeout_ms(const PrefsClient *client)
{
	guint timeout;

	if (!client)
		return XMMS_CTRL_REQUEST_TIMEOUT_MS;
	g_mutex_lock(&((PrefsClient *) client)->state_lock);
	timeout = client->timeout_ms;
	g_mutex_unlock(&((PrefsClient *) client)->state_lock);
	return timeout;
}

typedef struct
{
	PrefsClientRegisterFunc callback;
	gpointer data;
	gchar *identity;
	gchar *capabilities;
	GCancellable *cancellable;
	gint64 started;
	gboolean retried_plain;
} RegisterContext;

static void register_ready(PrefsClient *client, PrefsClientRawResult *result,
			   gpointer data);

static void start_register_request(PrefsClient *client,
				   RegisterContext *context,
				   gboolean with_capabilities)
{
	GByteArray *payload = g_byte_array_new();

	g_byte_array_append(payload, (const guint8 *) context->identity,
			    strlen(context->identity) + 1);
	if (with_capabilities && context->capabilities)
		g_byte_array_append(payload,
				    (const guint8 *) context->capabilities,
				    strlen(context->capabilities) + 1);
	prefs_client_async_request(client, CMD_CLIENT_REGISTER, payload->data,
				   payload->len, TRUE, NULL, NULL, NULL,
				   context->cancellable, register_ready,
				   context);
	g_byte_array_free(payload, TRUE);
}

static void register_ready(PrefsClient *client, PrefsClientRawResult *result,
			   gpointer data)
{
	RegisterContext *context = data;
	GError *error = NULL;
	gboolean accepted = FALSE;

	if (result->error)
		error = result->error;
	else
		accepted = prefs_client_parse_status(result->reply, result->reply_length,
					&error,
					PREFS_CLIENT_ERROR_DUPLICATE);
	if (!result->error && !accepted && context->capabilities &&
	    !context->retried_plain)
	{
		g_clear_error(&error);
		context->retried_plain = TRUE;
		start_register_request(client, context, FALSE);
		return;
	}
	if (!error && accepted)
	{
		g_mutex_lock(&client->state_lock);
		if (client->closing)
		{
			g_mutex_unlock(&client->state_lock);
			if (result->fd >= 0)
			{
				close(result->fd);
				result->fd = -1;
			}
			prefs_client_set_error(&error, PREFS_CLIENT_ERROR_CANCELLED,
				  "The request was cancelled.");
		}
		else
		{
			client->hold_fd = result->fd;
			result->fd = -1;
			g_mutex_unlock(&client->state_lock);
		}
	}
	if (xmms_trace_enabled())
	{
		gchar detail[64];

		g_snprintf(detail, sizeof (detail),
			   "accepted=%d waited_us=%" G_GINT64_FORMAT,
			   accepted && !error,
			   g_get_monotonic_time() - context->started);
		xmms_trace_stage("ipc.register", detail);
	}
	context->callback(client, error, context->data);
	g_clear_object(&context->cancellable);
	g_free(context->identity);
	g_free(context->capabilities);
	g_free(context);
}

void prefs_client_register_capabilities_async(
	PrefsClient *client, const gchar *identity,
	const gchar *capabilities, GCancellable *cancellable,
	PrefsClientRegisterFunc callback, gpointer data)
{
	RegisterContext *context;

	if (!client || !callback)
		return;
	context = g_new0 (RegisterContext, 1);
	context->callback = callback;
	context->data = data;
	context->identity = g_strdup(identity);
	context->capabilities = g_strdup(capabilities);
	context->cancellable = cancellable ? g_object_ref(cancellable) : NULL;
	context->started = g_get_monotonic_time();
	if (!identity || client->hold_fd >= 0)
	{
		GError *error = NULL;

		prefs_client_set_error(&error, !identity ?
			  PREFS_CLIENT_ERROR_REJECTED :
			  PREFS_CLIENT_ERROR_DUPLICATE,
			  !identity ?
			  "The player rejected the request." :
			  "Preferences are already open for this session.");
		if (xmms_trace_enabled())
		{
			gchar detail[64];

			g_snprintf(detail, sizeof (detail),
				   "accepted=0 waited_us=0");
			xmms_trace_stage("ipc.register", detail);
		}
		context->callback(client, error, context->data);
		g_clear_error(&error);
		g_clear_object(&context->cancellable);
		g_free(context->identity);
		g_free(context->capabilities);
		g_free(context);
		return;
	}
	start_register_request(client, context, TRUE);
}

void prefs_client_register_async(PrefsClient *client, const gchar *identity,
				 GCancellable *cancellable,
				 PrefsClientRegisterFunc callback,
				 gpointer data)
{
	prefs_client_register_capabilities_async(client, identity, NULL,
						  cancellable, callback, data);
}

gboolean prefs_client_register(PrefsClient *client, const gchar *identity)
{
	gpointer reply = NULL;
	guint32 reply_length = 0;
	gint fd = -1;
	gboolean accepted;

	if (!client || client->hold_fd >= 0 || !identity)
		return FALSE;
	if (!prefs_client_sync_request(client, CMD_CLIENT_REGISTER, identity,
			  strlen(identity) + 1, NULL, NULL, NULL,
			  &reply, &reply_length, &fd))
		return FALSE;
	accepted = prefs_client_status_ok(reply, reply_length);
	g_free(reply);
	if (xmms_trace_enabled())
	{
		gchar detail[64];

		g_snprintf(detail, sizeof (detail), "accepted=%d waited_us=0",
			   accepted);
		xmms_trace_stage("ipc.register", detail);
	}
	if (!accepted)
	{
		if (fd >= 0)
			close(fd);
		return FALSE;
	}
	client->hold_fd = fd;
	return TRUE;
}

gboolean prefs_client_connected(const PrefsClient *client)
{
	gboolean connected;

	if (!client)
		return FALSE;
	g_mutex_lock(&((PrefsClient *) client)->state_lock);
	connected = client->hold_fd >= 0;
	g_mutex_unlock(&((PrefsClient *) client)->state_lock);
	return connected;
}

gint prefs_client_hold_fd(const PrefsClient *client)
{
	gint fd;

	if (!client)
		return -1;
	g_mutex_lock(&((PrefsClient *) client)->state_lock);
	fd = client->hold_fd;
	g_mutex_unlock(&((PrefsClient *) client)->state_lock);
	return fd;
}

PrefsClientConfigChange *prefs_client_config_change_new(const gchar *section,
						       const gchar *key,
						       const gchar *value)
{
	PrefsClientConfigChange *change = g_new0(PrefsClientConfigChange, 1);

	change->section = g_strdup(section);
	change->key = g_strdup(key);
	change->value = g_strdup(value);
	return change;
}

void prefs_client_config_change_free(gpointer data)
{
	PrefsClientConfigChange *change = data;

	if (!change)
		return;
	g_free(change->section);
	g_free(change->key);
	g_free(change->value);
	g_free(change);
}
