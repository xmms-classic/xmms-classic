#include "prefs_client.h"

#include "libxmms/ctrlproto.h"
#include "libxmms/trace.h"
#include "libxmms/xmmsctrl.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

struct PrefsClient
{
	gint session;
	gint hold_fd;
	GHashTable *baseline;
	GMutex baseline_lock;
	GMutex request_lock;
	GMutex state_lock;
	GCancellable *cancel;
	gint ref_count;
	gboolean closing;
	guint timeout_ms;
};

typedef struct
{
	guint16 command;
	const guchar *argument;
	guint32 length;
	gboolean keep_fd;
	const gchar *baseline_section;
	const gchar *baseline_key;
	const gchar *baseline_value;
} RequestSpec;

typedef struct
{
	gpointer reply;
	guint32 reply_length;
	gint fd;
	gboolean skipped;
	GError *error;
} RawResult;

typedef struct
{
	PrefsClient *client;
	RequestSpec spec;
	guchar *argument;
	gchar *baseline_section;
	gchar *baseline_key;
	gchar *baseline_value;
	gint64 deadline;
	GCancellable *user_cancel;
	void (*callback)(PrefsClient *client, RawResult *result, gpointer data);
	gpointer user_data;
} AsyncRequest;

GQuark prefs_client_error_quark(void)
{
	return g_quark_from_static_string("xmms-prefs-client");
}

static void set_error(GError **error, PrefsClientError code, const gchar *text)
{
	if (error && !*error)
		g_set_error_literal(error, PREFS_CLIENT_ERROR, code, text);
}

static gchar *config_identity(const gchar *section, const gchar *key)
{
	return g_strconcat(section, "\x1f", key, NULL);
}

static gboolean status_ok(gconstpointer data, guint32 length)
{
	XmmsCtrlStatus status;

	if (!data || length < sizeof (status))
		return FALSE;
	memcpy(&status, data, sizeof (status));
	return status.ok != 0;
}

static gboolean parse_status(gconstpointer data, guint32 length,
			     GError **error, PrefsClientError rejected)
{
	if (!data || length < sizeof (XmmsCtrlStatus))
	{
		set_error(error, PREFS_CLIENT_ERROR_PROTOCOL,
			  "The player sent an invalid reply.");
		return FALSE;
	}
	if (!status_ok(data, length))
	{
		set_error(error, rejected,
			  rejected == PREFS_CLIENT_ERROR_DUPLICATE ?
			  "Preferences are already open for this session." :
			  "The player rejected the request.");
		return FALSE;
	}
	return TRUE;
}

static gboolean append_string(GByteArray *array, const gchar *value)
{
	if (!value)
		return FALSE;
	g_byte_array_append(array, (const guint8 *) value, strlen(value) + 1);
	return TRUE;
}

static void raw_result_free(gpointer data)
{
	RawResult *result = data;

	if (!result)
		return;
	if (result->fd >= 0)
		close(result->fd);
	g_free(result->reply);
	g_clear_error(&result->error);
	g_free(result);
}

static PrefsClient *prefs_client_ref(PrefsClient *client)
{
	g_mutex_lock(&client->state_lock);
	client->ref_count++;
	g_mutex_unlock(&client->state_lock);
	return client;
}

static void prefs_client_unref(PrefsClient *client)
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

static gboolean request_cancelled(PrefsClient *client, GCancellable *user)
{
	if (g_cancellable_is_cancelled(client->cancel))
		return TRUE;
	return user && g_cancellable_is_cancelled(user);
}

static gboolean set_cancel_error(PrefsClient *client, GCancellable *user,
				 GError **error)
{
	if (!request_cancelled(client, user))
		return FALSE;
	set_error(error, PREFS_CLIENT_ERROR_CANCELLED,
		  "The request was cancelled.");
	return TRUE;
}

static gboolean wait_io(PrefsClient *client, GCancellable *user, gint fd,
			GIOCondition events, gint64 deadline, GError **error)
{
	for (;;)
	{
		GPollFD polls[3];
		GPollFD cancel_polls[2];
		GCancellable *cancels[2];
		guint count = 1;
		guint cancel_count = 0;
		gint64 now;
		gint timeout_ms;
		gint ready;
		guint i;

		if (set_cancel_error(client, user, error))
			return FALSE;
		now = g_get_monotonic_time();
		if (deadline >= 0 && now >= deadline)
		{
			set_error(error, PREFS_CLIENT_ERROR_TIMEOUT,
				  "The player did not answer in time.");
			return FALSE;
		}
		polls[0].fd = fd;
		polls[0].events = events;
		polls[0].revents = 0;
		if (client->cancel && !g_cancellable_is_cancelled(client->cancel) &&
		    g_cancellable_make_pollfd(client->cancel,
					     &cancel_polls[cancel_count]))
		{
			cancels[cancel_count] = client->cancel;
			polls[count].fd = cancel_polls[cancel_count].fd;
			polls[count].events = cancel_polls[cancel_count].events;
			polls[count].revents = 0;
			cancel_count++;
			count++;
		}
		if (user && user != client->cancel &&
		    !g_cancellable_is_cancelled(user) &&
		    g_cancellable_make_pollfd(user,
					     &cancel_polls[cancel_count]))
		{
			cancels[cancel_count] = user;
			polls[count].fd = cancel_polls[cancel_count].fd;
			polls[count].events = cancel_polls[cancel_count].events;
			polls[count].revents = 0;
			cancel_count++;
			count++;
		}
		timeout_ms = deadline < 0 ? -1 :
			(gint) ((deadline - now + 999) / 1000);
		ready = g_poll(polls, count, timeout_ms);
		for (i = 0; i < cancel_count; i++)
			g_cancellable_release_fd(cancels[i]);
		if (ready < 0)
		{
			if (errno == EINTR)
				continue;
			set_error(error, PREFS_CLIENT_ERROR_DISCONNECTED,
				  "The player connection failed.");
			return FALSE;
		}
		if (set_cancel_error(client, user, error))
			return FALSE;
		if (ready == 0)
			continue;
		if (polls[0].revents & (G_IO_ERR | G_IO_NVAL))
		{
			set_error(error, PREFS_CLIENT_ERROR_DISCONNECTED,
				  "The player connection closed.");
			return FALSE;
		}
		if (events == G_IO_OUT && (polls[0].revents & G_IO_HUP))
		{
			set_error(error, PREFS_CLIENT_ERROR_DISCONNECTED,
				  "The player connection closed.");
			return FALSE;
		}
		return TRUE;
	}
}

static gint connect_client(PrefsClient *client, GCancellable *user,
			   gint64 deadline, GError **error)
{
	gint remaining_ms;
	gint fd;
	gint flags;

	if (set_cancel_error(client, user, error))
		return -1;
	{
		gint64 left = deadline - g_get_monotonic_time();

		if (left <= 0)
		{
			set_error(error, PREFS_CLIENT_ERROR_TIMEOUT,
				  "The player did not answer in time.");
			return -1;
		}
		remaining_ms = (gint) ((left + 999) / 1000);
	}
	fd = xmms_connect_to_session_timeout(client->session, remaining_ms);
	if (fd < 0)
	{
		if (set_cancel_error(client, user, error))
			return -1;
		if (g_get_monotonic_time() >= deadline)
			set_error(error, PREFS_CLIENT_ERROR_TIMEOUT,
				  "The player did not answer in time.");
		else
			set_error(error, PREFS_CLIENT_ERROR_DISCONNECTED,
				  "The player is not reachable.");
		return -1;
	}
	if (set_cancel_error(client, user, error))
	{
		close(fd);
		return -1;
	}
	flags = fcntl(fd, F_GETFL, 0);
	if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0)
	{
		close(fd);
		set_error(error, PREFS_CLIENT_ERROR_DISCONNECTED,
			  "The player connection failed.");
		return -1;
	}
	return fd;
}

static gboolean write_all_io(PrefsClient *client, GCancellable *user, gint fd,
			     const gpointer buffer, gsize length,
			     gint64 deadline, GError **error)
{
	const guchar *cursor = buffer;
	gsize left = length;

	while (left > 0)
	{
		ssize_t written = send(fd, cursor, left,
				       MSG_DONTWAIT | MSG_NOSIGNAL);

		if (written > 0)
		{
			cursor += written;
			left -= (gsize) written;
			continue;
		}
		if (written < 0 && errno == EINTR)
			continue;
		if (written < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
		{
			if (!wait_io(client, user, fd, G_IO_OUT, deadline,
				     error))
				return FALSE;
			continue;
		}
		set_error(error, PREFS_CLIENT_ERROR_DISCONNECTED,
			  "The player connection closed.");
		return FALSE;
	}
	return TRUE;
}

static gboolean read_all_io(PrefsClient *client, GCancellable *user, gint fd,
			    gpointer buffer, gsize length, gint64 deadline,
			    GError **error)
{
	guchar *cursor = buffer;
	gsize left = length;

	while (left > 0)
	{
		ssize_t got = recv(fd, cursor, left, MSG_DONTWAIT);

		if (got > 0)
		{
			cursor += got;
			left -= (gsize) got;
			continue;
		}
		if (got == 0)
		{
			set_error(error, PREFS_CLIENT_ERROR_DISCONNECTED,
				  "The player connection closed.");
			return FALSE;
		}
		if (errno == EINTR)
			continue;
		if (errno == EAGAIN || errno == EWOULDBLOCK)
		{
			if (!wait_io(client, user, fd, G_IO_IN, deadline,
				     error))
				return FALSE;
			continue;
		}
		set_error(error, PREFS_CLIENT_ERROR_DISCONNECTED,
			  "The player connection failed.");
		return FALSE;
	}
	return TRUE;
}

static RawResult *execute_request(PrefsClient *client, const RequestSpec *spec,
				  GCancellable *user, gint64 deadline)
{
	RawResult *result = g_new0 (RawResult, 1);
	ClientPktHeader header;
	ServerPktHeader reply_header;
	gint64 started;
	gint fd = -1;

	result->fd = -1;
	if (set_cancel_error(client, user, &result->error))
		return result;
	if (g_get_monotonic_time() >= deadline)
	{
		set_error(&result->error, PREFS_CLIENT_ERROR_TIMEOUT,
			  "The player did not answer in time.");
		return result;
	}
	g_mutex_lock(&client->request_lock);
	if (set_cancel_error(client, user, &result->error))
		goto out;
	if (g_get_monotonic_time() >= deadline)
	{
		set_error(&result->error, PREFS_CLIENT_ERROR_TIMEOUT,
			  "The player did not answer in time.");
		goto out;
	}
	if (spec->baseline_section && spec->baseline_key)
	{
		gchar *identity = config_identity(spec->baseline_section,
						  spec->baseline_key);
		const gchar *baseline;
		gboolean same;

		g_mutex_lock(&client->baseline_lock);
		baseline = g_hash_table_lookup(client->baseline, identity);
		same = g_strcmp0(baseline, spec->baseline_value) == 0;
		g_mutex_unlock(&client->baseline_lock);
		g_free(identity);
		if (same)
		{
			result->skipped = TRUE;
			goto out;
		}
	}
	started = g_get_monotonic_time();
	fd = connect_client(client, user, deadline, &result->error);
	if (fd < 0)
		goto out;
	header.version = XMMS_PROTOCOL_VERSION;
	header.command = spec->command;
	header.data_length = spec->length;
	if (!write_all_io(client, user, fd, &header, sizeof (header),
			  deadline, &result->error) ||
	    (spec->length > 0 &&
	     !write_all_io(client, user, fd, spec->argument, spec->length,
			   deadline, &result->error)))
		goto out;
	if (xmms_trace_enabled())
	{
		gchar detail[32];

		g_snprintf(detail, sizeof (detail), "cmd=%u", spec->command);
		xmms_trace_stage("ipc.request.sent", detail);
	}
	if (!read_all_io(client, user, fd, &reply_header,
			 sizeof (reply_header), deadline, &result->error))
		goto out;
	if (reply_header.version != XMMS_PROTOCOL_VERSION ||
	    reply_header.data_length > XMMS_CTRL_MAX_PAYLOAD)
	{
		set_error(&result->error, PREFS_CLIENT_ERROR_PROTOCOL,
			  "The player sent an invalid reply.");
		goto out;
	}
	if (reply_header.data_length > 0)
	{
		result->reply = g_try_malloc0(reply_header.data_length);
		if (!result->reply ||
		    !read_all_io(client, user, fd, result->reply,
				 reply_header.data_length, deadline,
				 &result->error))
		{
			set_error(&result->error, PREFS_CLIENT_ERROR_PROTOCOL,
				  "The player sent an invalid reply.");
			goto out;
		}
		result->reply_length = reply_header.data_length;
	}
	if (xmms_trace_enabled())
	{
		gchar detail[64];

		g_snprintf(detail, sizeof (detail),
			   "cmd=%u bytes=%u waited_us=%" G_GINT64_FORMAT,
			   spec->command, reply_header.data_length,
			   g_get_monotonic_time() - started);
		xmms_trace_stage("ipc.request.done", detail);
	}
	if (spec->baseline_section && spec->baseline_key &&
	    spec->command == CMD_CONFIG_SET &&
	    status_ok(result->reply, result->reply_length))
		prefs_client_config_baseline_set(client, spec->baseline_section,
						 spec->baseline_key,
						 spec->baseline_value);
	if (spec->keep_fd)
	{
		result->fd = fd;
		fd = -1;
	}
out:
	if (fd >= 0)
		close(fd);
	g_mutex_unlock(&client->request_lock);
	return result;
}

static gboolean sync_request(PrefsClient *client, guint16 command,
			     const void *argument, guint32 length,
			     const gchar *baseline_section,
			     const gchar *baseline_key,
			     const gchar *baseline_value,
			     gpointer *reply, guint32 *reply_length,
			     gint *keep_fd)
{
	RequestSpec spec;
	RawResult *result;
	gint64 deadline;

	if (!client || client->session < 0)
		return FALSE;
	spec.command = command;
	spec.argument = argument;
	spec.length = length;
	spec.keep_fd = keep_fd != NULL;
	spec.baseline_section = baseline_section;
	spec.baseline_key = baseline_key;
	spec.baseline_value = baseline_value;
	deadline = g_get_monotonic_time() +
		   (gint64) prefs_client_get_timeout_ms(client) * 1000;
	result = execute_request(client, &spec, NULL, deadline);
	if (result->error)
	{
		raw_result_free(result);
		return FALSE;
	}
	if (result->skipped)
	{
		raw_result_free(result);
		if (reply)
		{
			XmmsCtrlStatus status = { 1, 0 };

			*reply = g_memdup2(&status, sizeof (status));
			if (reply_length)
				*reply_length = sizeof (status);
		}
		return TRUE;
	}
	if (keep_fd && result->fd >= 0)
	{
		*keep_fd = result->fd;
		result->fd = -1;
	}
	if (reply)
	{
		*reply = result->reply;
		result->reply = NULL;
		if (reply_length)
			*reply_length = result->reply_length;
	}
	raw_result_free(result);
	return TRUE;
}

static void request_thread(GTask *task, gpointer source, gpointer data,
			   GCancellable *cancellable)
{
	AsyncRequest *request = data;
	RawResult *result;
	RequestSpec spec;

	(void) source;
	(void) cancellable;
	spec.command = request->spec.command;
	spec.argument = request->argument;
	spec.length = request->spec.length;
	spec.keep_fd = request->spec.keep_fd;
	spec.baseline_section = request->baseline_section;
	spec.baseline_key = request->baseline_key;
	spec.baseline_value = request->baseline_value;
	result = execute_request(request->client, &spec,
				 request->user_cancel, request->deadline);
	g_task_return_pointer(task, result, raw_result_free);
}

static void task_ready(GObject *source, GAsyncResult *result, gpointer data)
{
	AsyncRequest *request = data;
	RawResult *raw;
	GError *error = NULL;

	(void) source;
	raw = g_task_propagate_pointer(G_TASK(result), &error);
	if (!raw)
	{
		raw = g_new0 (RawResult, 1);
		raw->fd = -1;
		raw->error = error;
	}
	if (request->callback)
		request->callback(request->client, raw, request->user_data);
	raw_result_free(raw);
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

static void async_request(PrefsClient *client, guint16 command,
			  const void *argument, guint32 length,
			  gboolean keep_fd, const gchar *baseline_section,
			  const gchar *baseline_key,
			  const gchar *baseline_value,
			  GCancellable *cancellable,
			  void (*callback)(PrefsClient *, RawResult *,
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
	task = g_task_new(NULL, NULL, task_ready, request);
	g_task_set_check_cancellable(task, FALSE);
	g_task_set_task_data(task, request, free_request);
	g_task_run_in_thread(task, request_thread);
	g_object_unref(task);
}

typedef struct
{
	PrefsClientRegisterFunc callback;
	gpointer data;
	gint64 started;
} RegisterContext;

static void register_ready(PrefsClient *client, RawResult *result,
			   gpointer data)
{
	RegisterContext *context = data;
	GError *error = NULL;
	gboolean accepted = FALSE;

	if (result->error)
		error = result->error;
	else
		accepted = parse_status(result->reply, result->reply_length,
					&error,
					PREFS_CLIENT_ERROR_DUPLICATE);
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
			set_error(&error, PREFS_CLIENT_ERROR_CANCELLED,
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
	g_free(context);
}

void prefs_client_register_async(PrefsClient *client, const gchar *identity,
				 GCancellable *cancellable,
				 PrefsClientRegisterFunc callback,
				 gpointer data)
{
	RegisterContext *context;

	if (!client || !callback)
		return;
	context = g_new0 (RegisterContext, 1);
	context->callback = callback;
	context->data = data;
	context->started = g_get_monotonic_time();
	if (!identity || client->hold_fd >= 0)
	{
		GError *error = NULL;

		set_error(&error, !identity ?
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
		g_free(context);
		return;
	}
	async_request(client, CMD_CLIENT_REGISTER, identity,
		      strlen(identity) + 1, TRUE, NULL, NULL, NULL,
		      cancellable, register_ready, context);
}

gboolean prefs_client_register(PrefsClient *client, const gchar *identity)
{
	gpointer reply = NULL;
	guint32 reply_length = 0;
	gint fd = -1;
	gboolean accepted;

	if (!client || client->hold_fd >= 0 || !identity)
		return FALSE;
	if (!sync_request(client, CMD_CLIENT_REGISTER, identity,
			  strlen(identity) + 1, NULL, NULL, NULL,
			  &reply, &reply_length, &fd))
		return FALSE;
	accepted = status_ok(reply, reply_length);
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

static GPtrArray *parse_plugin_list(gconstpointer reply, guint32 reply_length,
				    GError **error)
{
	GPtrArray *plugins;
	const guint8 *bytes = reply;
	guint32 count;
	guint32 offset = sizeof (count);
	guint32 i;

	if (!reply || reply_length < sizeof (count))
	{
		set_error(error, PREFS_CLIENT_ERROR_PROTOCOL,
			  "The player sent an invalid reply.");
		return NULL;
	}
	memcpy(&count, bytes, sizeof (count));
	if (count > XMMS_CTRL_MAX_PAYLOAD / sizeof (XmmsCtrlPluginEntry))
	{
		set_error(error, PREFS_CLIENT_ERROR_PROTOCOL,
			  "The player sent an invalid reply.");
		return NULL;
	}
	plugins = g_ptr_array_new_with_free_func(prefs_plugin_entry_free);
	for (i = 0; i < count; i++)
	{
		XmmsCtrlPluginEntry wire;
		PrefsPluginEntry *entry;

		if (reply_length - offset < sizeof (wire))
			break;
		memcpy(&wire, bytes + offset, sizeof (wire));
		offset += sizeof (wire);
		if (wire.description_length == 0 ||
		    reply_length - offset < wire.description_length)
			break;
		entry = g_new0(PrefsPluginEntry, 1);
		entry->index = wire.index;
		entry->category = wire.category;
		entry->flags = wire.flags;
		entry->description =
			g_strndup((const gchar *) bytes + offset,
				  wire.description_length - 1);
		offset += wire.description_length;
		g_ptr_array_add(plugins, entry);
	}
	return plugins;
}

GPtrArray *prefs_client_list_plugins(PrefsClient *client, guint16 category)
{
	XmmsCtrlCategoryRequest request_data = { category, 0 };
	gpointer reply = NULL;
	guint32 reply_length = 0;
	GPtrArray *plugins;

	if (!sync_request(client, CMD_PLUGIN_LIST, &request_data,
			  sizeof (request_data), NULL, NULL, NULL,
			  &reply, &reply_length, NULL))
		return NULL;
	plugins = parse_plugin_list(reply, reply_length, NULL);
	g_free(reply);
	return plugins;
}

typedef struct
{
	PrefsClientListFunc callback;
	gpointer data;
} ListContext;

static void list_ready(PrefsClient *client, RawResult *result, gpointer data)
{
	ListContext *context = data;
	GPtrArray *plugins = NULL;
	GError *error = NULL;

	if (result->error)
		error = result->error;
	else
		plugins = parse_plugin_list(result->reply, result->reply_length,
					     &error);
	context->callback(client, plugins, error, context->data);
	if (plugins)
		g_ptr_array_unref(plugins);
	g_free(context);
}

void prefs_client_list_plugins_async(PrefsClient *client, guint16 category,
				     GCancellable *cancellable,
				     PrefsClientListFunc callback,
				     gpointer data)
{
	XmmsCtrlCategoryRequest request = { category, 0 };
	ListContext *context;

	if (!client || !callback)
		return;
	context = g_new0 (ListContext, 1);
	context->callback = callback;
	context->data = data;
	async_request(client, CMD_PLUGIN_LIST, &request, sizeof (request),
		      FALSE, NULL, NULL, NULL, cancellable, list_ready,
		      context);
}

void prefs_plugin_entry_free(gpointer data)
{
	PrefsPluginEntry *entry = data;

	if (!entry)
		return;
	g_free(entry->description);
	g_free(entry);
}

typedef struct
{
	PrefsClientActionFunc callback;
	gpointer data;
	PrefsClientError rejected;
} ActionContext;

static void action_ready(PrefsClient *client, RawResult *result, gpointer data)
{
	ActionContext *context = data;
	GError *error = NULL;

	if (result->error)
		error = result->error;
	else if (!result->skipped)
		parse_status(result->reply, result->reply_length, &error,
			     context->rejected);
	context->callback(client, error, context->data);
	g_free(context);
}

static void action_async(PrefsClient *client, guint16 command,
			 const void *argument, guint32 length,
			 GCancellable *cancellable,
			 PrefsClientActionFunc callback, gpointer data,
			 PrefsClientError rejected)
{
	ActionContext *context;

	if (!client || !callback)
		return;
	context = g_new0 (ActionContext, 1);
	context->callback = callback;
	context->data = data;
	context->rejected = rejected;
	async_request(client, command, argument, length, FALSE,
		      NULL, NULL, NULL, cancellable, action_ready, context);
}

static gboolean send_status(PrefsClient *client, guint16 command,
			    const void *argument, guint32 length)
{
	gpointer reply = NULL;
	guint32 reply_length = 0;
	gboolean ok;

	if (!sync_request(client, command, argument, length, NULL, NULL, NULL,
			  &reply, &reply_length, NULL))
		return FALSE;
	ok = status_ok(reply, reply_length);
	g_free(reply);
	return ok;
}

gboolean prefs_client_set_plugin_enabled(PrefsClient *client, guint16 category,
					 guint16 index, gboolean enabled)
{
	XmmsCtrlPluginState state = { category, index, enabled ? 1 : 0, 0 };

	return send_status(client, CMD_PLUGIN_SET_ENABLED, &state,
			   sizeof (state));
}

void prefs_client_set_plugin_enabled_async(PrefsClient *client,
					   guint16 category, guint16 index,
					   gboolean enabled,
					   GCancellable *cancellable,
					   PrefsClientActionFunc callback,
					   gpointer data)
{
	XmmsCtrlPluginState state = { category, index, enabled ? 1 : 0, 0 };

	action_async(client, CMD_PLUGIN_SET_ENABLED, &state, sizeof (state),
		     cancellable, callback, data,
		     PREFS_CLIENT_ERROR_REJECTED);
}

gboolean prefs_client_plugin_configure(PrefsClient *client, guint16 category,
				       guint16 index)
{
	XmmsCtrlPluginRef ref = { category, index };

	return send_status(client, CMD_PLUGIN_CONFIGURE, &ref, sizeof (ref));
}

void prefs_client_plugin_configure_async(PrefsClient *client,
					 guint16 category, guint16 index,
					 GCancellable *cancellable,
					 PrefsClientActionFunc callback,
					 gpointer data)
{
	XmmsCtrlPluginRef ref = { category, index };

	action_async(client, CMD_PLUGIN_CONFIGURE, &ref, sizeof (ref),
		     cancellable, callback, data,
		     PREFS_CLIENT_ERROR_REJECTED);
}

gboolean prefs_client_plugin_about(PrefsClient *client, guint16 category,
				   guint16 index)
{
	XmmsCtrlPluginRef ref = { category, index };

	return send_status(client, CMD_PLUGIN_ABOUT, &ref, sizeof (ref));
}

void prefs_client_plugin_about_async(PrefsClient *client, guint16 category,
				     guint16 index,
				     GCancellable *cancellable,
				     PrefsClientActionFunc callback,
				     gpointer data)
{
	XmmsCtrlPluginRef ref = { category, index };

	action_async(client, CMD_PLUGIN_ABOUT, &ref, sizeof (ref),
		     cancellable, callback, data,
		     PREFS_CLIENT_ERROR_REJECTED);
}

gboolean prefs_client_select_output(PrefsClient *client, guint16 index)
{
	XmmsCtrlOutputSelect select = { index, 0 };

	return send_status(client, CMD_OUTPUT_SELECT, &select, sizeof (select));
}

void prefs_client_select_output_async(PrefsClient *client, guint16 index,
				      GCancellable *cancellable,
				      PrefsClientActionFunc callback,
				      gpointer data)
{
	XmmsCtrlOutputSelect select = { index, 0 };

	action_async(client, CMD_OUTPUT_SELECT, &select, sizeof (select),
		     cancellable, callback, data,
		     PREFS_CLIENT_ERROR_REJECTED);
}

void prefs_client_config_baseline_set(PrefsClient *client,
				      const gchar *section,
				      const gchar *key,
				      const gchar *value)
{
	gchar *identity;

	if (!client || !section || !key)
		return;
	identity = config_identity(section, key);
	g_mutex_lock(&client->baseline_lock);
	if (!value)
	{
		g_hash_table_remove(client->baseline, identity);
		g_free(identity);
	}
	else
		g_hash_table_replace(client->baseline, identity,
				     g_strdup(value));
	g_mutex_unlock(&client->baseline_lock);
}

void prefs_client_config_baseline_set_bool(PrefsClient *client,
					   const gchar *section,
					   const gchar *key,
					   gboolean value)
{
	prefs_client_config_baseline_set(client, section, key,
					 value ? "TRUE" : "FALSE");
}

void prefs_client_config_baseline_set_int(PrefsClient *client,
					  const gchar *section,
					  const gchar *key,
					  gint value)
{
	gchar *text = g_strdup_printf("%d", value);

	prefs_client_config_baseline_set(client, section, key, text);
	g_free(text);
}

typedef struct
{
	PrefsClientStringFunc callback;
	gpointer data;
	gchar *section;
	gchar *key;
} StringContext;

static void get_string_ready(PrefsClient *client, RawResult *result,
			     gpointer data)
{
	StringContext *context = data;
	XmmsCtrlConfigReply config;
	GError *error = NULL;
	gchar *value = NULL;

	if (result->error)
		error = result->error;
	else if (!result->reply ||
		 result->reply_length < sizeof (config))
		set_error(&error, PREFS_CLIENT_ERROR_PROTOCOL,
			  "The player sent an invalid reply.");
	else
	{
		memcpy(&config, result->reply, sizeof (config));
		if (!config.found)
			set_error(&error, PREFS_CLIENT_ERROR_NOT_FOUND,
				  "The setting is not present.");
		else if (result->reply_length > sizeof (config))
		{
			const gchar *text = (const gchar *) result->reply +
					    sizeof (config);
			guint32 available = result->reply_length -
					    sizeof (config);

			if (memchr(text, '\0', available))
				value = g_strdup(text);
		}
		if (!error && !value)
			set_error(&error, PREFS_CLIENT_ERROR_PROTOCOL,
				  "The player sent an invalid reply.");
	}
	if (value)
		prefs_client_config_baseline_set(client, context->section,
						 context->key, value);
	context->callback(client, value, error, context->data);
	g_free(value);
	g_free(context->section);
	g_free(context->key);
	g_free(context);
}

void prefs_client_config_get_string_async(PrefsClient *client,
					  const gchar *section,
					  const gchar *key,
					  GCancellable *cancellable,
					  PrefsClientStringFunc callback,
					  gpointer data)
{
	GByteArray *request_data;
	StringContext *context;

	if (!client || !callback)
		return;
	request_data = g_byte_array_new();
	if (!append_string(request_data, section) ||
	    !append_string(request_data, key))
	{
		g_byte_array_free(request_data, TRUE);
		return;
	}
	context = g_new0 (StringContext, 1);
	context->callback = callback;
	context->data = data;
	context->section = g_strdup(section);
	context->key = g_strdup(key);
	async_request(client, CMD_CONFIG_GET, request_data->data,
		      request_data->len, FALSE, NULL, NULL, NULL, cancellable,
		      get_string_ready, context);
	g_byte_array_free(request_data, TRUE);
}

gboolean prefs_client_config_get_string(PrefsClient *client,
					const gchar *section,
					const gchar *key, gchar **value)
{
	GByteArray *request_data;
	XmmsCtrlConfigReply config;
	gpointer reply = NULL;
	guint32 reply_length = 0;
	gboolean found = FALSE;

	if (!value)
		return FALSE;
	*value = NULL;
	request_data = g_byte_array_new();
	if (!append_string(request_data, section) ||
	    !append_string(request_data, key))
	{
		g_byte_array_free(request_data, TRUE);
		return FALSE;
	}
	if (sync_request(client, CMD_CONFIG_GET, request_data->data,
			 request_data->len, NULL, NULL, NULL, &reply,
			 &reply_length, NULL) &&
	    reply && reply_length >= sizeof (config))
	{
		memcpy(&config, reply, sizeof (config));
		if (config.found && reply_length > sizeof (config))
		{
			const gchar *text = (const gchar *) reply +
					    sizeof (config);
			guint32 available = reply_length - sizeof (config);

			if (memchr(text, '\0', available))
			{
				*value = g_strdup(text);
				found = TRUE;
			}
		}
	}
	if (found)
		prefs_client_config_baseline_set(client, section, key,
						 *value);
	g_free(reply);
	g_byte_array_free(request_data, TRUE);
	return found;
}

gboolean prefs_client_config_set_string(PrefsClient *client,
					const gchar *section,
					const gchar *key, const gchar *value)
{
	GByteArray *request_data;
	gpointer reply = NULL;
	guint32 reply_length = 0;
	gboolean ok;

	if (!client || !section || !key || !value)
		return FALSE;
	request_data = g_byte_array_new();
	if (!append_string(request_data, section) ||
	    !append_string(request_data, key) ||
	    !append_string(request_data, value))
	{
		g_byte_array_free(request_data, TRUE);
		return FALSE;
	}
	if (!sync_request(client, CMD_CONFIG_SET, request_data->data,
			  request_data->len, section, key, value, &reply,
			  &reply_length, NULL))
	{
		g_byte_array_free(request_data, TRUE);
		return FALSE;
	}
	ok = status_ok(reply, reply_length);
	if (ok)
		prefs_client_config_baseline_set(client, section, key, value);
	g_free(reply);
	g_byte_array_free(request_data, TRUE);
	return ok;
}

void prefs_client_config_set_string_async(PrefsClient *client,
					  const gchar *section,
					  const gchar *key,
					  const gchar *value,
					  GCancellable *cancellable,
					  PrefsClientActionFunc callback,
					  gpointer data)
{
	GByteArray *request_data;
	ActionContext *context;

	if (!client || !callback || !section || !key || !value)
		return;
	request_data = g_byte_array_new();
	if (!append_string(request_data, section) ||
	    !append_string(request_data, key) ||
	    !append_string(request_data, value))
	{
		g_byte_array_free(request_data, TRUE);
		return;
	}
	context = g_new0 (ActionContext, 1);
	context->callback = callback;
	context->data = data;
	context->rejected = PREFS_CLIENT_ERROR_REJECTED;
	async_request(client, CMD_CONFIG_SET, request_data->data,
		      request_data->len, FALSE, section, key, value,
		      cancellable, action_ready, context);
	g_byte_array_free(request_data, TRUE);
}

typedef struct
{
	PrefsClientBoolFunc callback;
	gpointer data;
	gchar *section;
	gchar *key;
} BoolContext;

typedef struct
{
	PrefsClientIntFunc callback;
	gpointer data;
	gchar *section;
	gchar *key;
} IntContext;

static void get_bool_ready(PrefsClient *client, const gchar *value,
			   const GError *error, gpointer data)
{
	BoolContext *context = data;
	gboolean parsed = FALSE;

	if (!error && value)
	{
		parsed = g_ascii_strcasecmp(value, "TRUE") == 0 ||
			 g_ascii_strcasecmp(value, "YES") == 0 ||
			 g_strcmp0(value, "1") == 0;
		prefs_client_config_baseline_set_bool(client,
						      context->section,
						      context->key, parsed);
	}
	context->callback(client, parsed, error, context->data);
	g_free(context->section);
	g_free(context->key);
	g_free(context);
}

void prefs_client_config_get_bool_value_async(PrefsClient *client,
					      const gchar *section,
					      const gchar *key,
					      GCancellable *cancellable,
					      PrefsClientBoolFunc callback,
					      gpointer data)
{
	BoolContext *context;

	if (!client || !callback)
		return;
	context = g_new0 (BoolContext, 1);
	context->callback = callback;
	context->data = data;
	context->section = g_strdup(section);
	context->key = g_strdup(key);
	prefs_client_config_get_string_async(client, section, key,
					     cancellable, get_bool_ready,
					     context);
}

gboolean prefs_client_config_get_bool_value(PrefsClient *client,
					    const gchar *section,
					    const gchar *key,
					    gboolean *value)
{
	gchar *text = NULL;
	gboolean ok;

	if (!value)
		return FALSE;
	ok = prefs_client_config_get_string(client, section, key, &text);
	if (!ok || !text)
	{
		g_free(text);
		return FALSE;
	}
	*value = g_ascii_strcasecmp(text, "TRUE") == 0 ||
		 g_ascii_strcasecmp(text, "YES") == 0 ||
		 g_strcmp0(text, "1") == 0;
	g_free(text);
	prefs_client_config_baseline_set_bool(client, section, key, *value);
	return TRUE;
}

gboolean prefs_client_config_get_bool(PrefsClient *client,
				      const gchar *section, const gchar *key)
{
	gboolean value = FALSE;

	prefs_client_config_get_bool_value(client, section, key, &value);
	return value;
}

gboolean prefs_client_config_set_bool(PrefsClient *client,
				      const gchar *section, const gchar *key,
				      gboolean value)
{
	return prefs_client_config_set_string(client, section, key,
					      value ? "TRUE" : "FALSE");
}

typedef struct
{
	PrefsClientActionFunc callback;
	gpointer data;
} BoolSetContext;

static void set_bool_ready(PrefsClient *client, const GError *error,
			   gpointer data)
{
	BoolSetContext *context = data;

	context->callback(client, error, context->data);
	g_free(context);
}

void prefs_client_config_set_bool_async(PrefsClient *client,
					const gchar *section,
					const gchar *key, gboolean value,
					GCancellable *cancellable,
					PrefsClientActionFunc callback,
					gpointer data)
{
	BoolSetContext *context;

	if (!client || !callback)
		return;
	context = g_new0 (BoolSetContext, 1);
	context->callback = callback;
	context->data = data;
	prefs_client_config_set_string_async(client, section, key,
					     value ? "TRUE" : "FALSE",
					     cancellable, set_bool_ready,
					     context);
}

static void get_int_ready(PrefsClient *client, const gchar *value,
			  const GError *error, gpointer data)
{
	IntContext *context = data;
	gint parsed = 0;

	if (!error && value)
	{
		parsed = atoi(value);
		prefs_client_config_baseline_set_int(client,
						     context->section,
						     context->key, parsed);
	}
	context->callback(client, parsed, error, context->data);
	g_free(context->section);
	g_free(context->key);
	g_free(context);
}

void prefs_client_config_get_int_value_async(PrefsClient *client,
					     const gchar *section,
					     const gchar *key,
					     GCancellable *cancellable,
					     PrefsClientIntFunc callback,
					     gpointer data)
{
	IntContext *context;

	if (!client || !callback)
		return;
	context = g_new0 (IntContext, 1);
	context->callback = callback;
	context->data = data;
	context->section = g_strdup(section);
	context->key = g_strdup(key);
	prefs_client_config_get_string_async(client, section, key,
					     cancellable, get_int_ready,
					     context);
}

gboolean prefs_client_config_get_int_value(PrefsClient *client,
					   const gchar *section,
					   const gchar *key,
					   gint *value)
{
	gchar *text = NULL;
	gboolean ok;

	if (!value)
		return FALSE;
	ok = prefs_client_config_get_string(client, section, key, &text);
	if (!ok || !text)
	{
		g_free(text);
		return FALSE;
	}
	*value = atoi(text);
	g_free(text);
	prefs_client_config_baseline_set_int(client, section, key, *value);
	return TRUE;
}

gint prefs_client_config_get_int(PrefsClient *client, const gchar *section,
				 const gchar *key)
{
	gint value = 0;

	prefs_client_config_get_int_value(client, section, key, &value);
	return value;
}

gboolean prefs_client_config_set_int(PrefsClient *client, const gchar *section,
				     const gchar *key, gint value)
{
	gchar *text = g_strdup_printf("%d", value);
	gboolean ok = prefs_client_config_set_string(client, section, key,
						     text);

	g_free(text);
	return ok;
}

typedef struct
{
	PrefsClientActionFunc callback;
	gpointer data;
} IntSetContext;

static void set_int_ready(PrefsClient *client, const GError *error,
			  gpointer data)
{
	IntSetContext *context = data;

	context->callback(client, error, context->data);
	g_free(context);
}

void prefs_client_config_set_int_async(PrefsClient *client,
				       const gchar *section,
				       const gchar *key, gint value,
				       GCancellable *cancellable,
				       PrefsClientActionFunc callback,
				       gpointer data)
{
	IntSetContext *context;
	gchar *text;

	if (!client || !callback)
		return;
	context = g_new0 (IntSetContext, 1);
	context->callback = callback;
	context->data = data;
	text = g_strdup_printf("%d", value);
	prefs_client_config_set_string_async(client, section, key, text,
					     cancellable, set_int_ready,
					     context);
	g_free(text);
}
