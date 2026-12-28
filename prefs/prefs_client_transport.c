#include "prefs_client_private.h"

#include "libxmms/trace.h"
#include "libxmms/xmmsctrl.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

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
	prefs_client_set_error(error, PREFS_CLIENT_ERROR_CANCELLED,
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
			prefs_client_set_error(error, PREFS_CLIENT_ERROR_TIMEOUT,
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
			prefs_client_set_error(error, PREFS_CLIENT_ERROR_DISCONNECTED,
				  "The player connection failed.");
			return FALSE;
		}
		if (set_cancel_error(client, user, error))
			return FALSE;
		if (ready == 0)
			continue;
		if (polls[0].revents & (G_IO_ERR | G_IO_NVAL))
		{
			prefs_client_set_error(error, PREFS_CLIENT_ERROR_DISCONNECTED,
				  "The player connection closed.");
			return FALSE;
		}
		if (events == G_IO_OUT && (polls[0].revents & G_IO_HUP))
		{
			prefs_client_set_error(error, PREFS_CLIENT_ERROR_DISCONNECTED,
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
			prefs_client_set_error(error, PREFS_CLIENT_ERROR_TIMEOUT,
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
			prefs_client_set_error(error, PREFS_CLIENT_ERROR_TIMEOUT,
				  "The player did not answer in time.");
		else
			prefs_client_set_error(error, PREFS_CLIENT_ERROR_DISCONNECTED,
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
		prefs_client_set_error(error, PREFS_CLIENT_ERROR_DISCONNECTED,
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
		prefs_client_set_error(error, PREFS_CLIENT_ERROR_DISCONNECTED,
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
			prefs_client_set_error(error, PREFS_CLIENT_ERROR_DISCONNECTED,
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
		prefs_client_set_error(error, PREFS_CLIENT_ERROR_DISCONNECTED,
			  "The player connection failed.");
		return FALSE;
	}
	return TRUE;
}

static void request_cond_wake(GCancellable *cancellable, gpointer data)
{
	PrefsClient *client = data;

	(void) cancellable;
	g_mutex_lock(&client->request_lock);
	g_cond_broadcast(&client->request_cond);
	g_mutex_unlock(&client->request_lock);
}

gboolean prefs_client_acquire_request_slot(PrefsClient *client,
					   GCancellable *user,
					   gint64 deadline, GError **error)
{
	gulong client_watch = 0;
	gulong user_watch = 0;
	gboolean queued = FALSE;
	gboolean acquired = FALSE;

	if (client->cancel)
		client_watch = g_cancellable_connect(
			client->cancel, G_CALLBACK(request_cond_wake), client, NULL);
	if (user && user != client->cancel)
		user_watch = g_cancellable_connect(
			user, G_CALLBACK(request_cond_wake), client, NULL);
	g_mutex_lock(&client->request_lock);
	for (;;)
	{
		if (set_cancel_error(client, user, error))
			break;
		if (g_get_monotonic_time() >= deadline)
		{
			prefs_client_set_error(error,
				PREFS_CLIENT_ERROR_TIMEOUT,
				"The player did not answer in time.");
			break;
		}
		if (!client->request_busy)
		{
			client->request_busy = TRUE;
			acquired = TRUE;
			break;
		}
		if (!queued)
		{
			g_atomic_int_inc(&client->queued_requests);
			queued = TRUE;
		}
		g_cond_wait_until(&client->request_cond,
				  &client->request_lock, deadline);
	}
	if (queued)
		g_atomic_int_add(&client->queued_requests, -1);
	g_mutex_unlock(&client->request_lock);
	if (client_watch)
		g_cancellable_disconnect(client->cancel, client_watch);
	if (user_watch)
		g_cancellable_disconnect(user, user_watch);
	return acquired;
}

void prefs_client_release_request_slot(PrefsClient *client)
{
	g_mutex_lock(&client->request_lock);
	client->request_busy = FALSE;
	g_cond_broadcast(&client->request_cond);
	g_mutex_unlock(&client->request_lock);
}

PrefsClientRawResult *prefs_client_execute_request(PrefsClient *client, const PrefsClientRequestSpec *spec,
				  GCancellable *user, gint64 deadline)
{
	PrefsClientRawResult *result = g_new0 (PrefsClientRawResult, 1);
	ClientPktHeader header;
	ServerPktHeader reply_header;
	gint64 started;
	gint fd = -1;

	result->fd = -1;
	if (!prefs_client_acquire_request_slot(client, user, deadline,
					       &result->error))
		return result;
	if (spec->baseline_section && spec->baseline_key)
	{
		gchar *identity = prefs_client_config_identity(spec->baseline_section,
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
	result->sent = TRUE;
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
		prefs_client_set_error(&result->error, PREFS_CLIENT_ERROR_PROTOCOL,
			  "The player sent an invalid reply.");
		goto out;
	}
	if (reply_header.data_length > 0)
	{
		result->reply = g_try_malloc0(reply_header.data_length);
		if (!result->reply)
		{
			prefs_client_set_error(&result->error, PREFS_CLIENT_ERROR_PROTOCOL,
				  "The player sent an invalid reply.");
			goto out;
		}
		if (!read_all_io(client, user, fd, result->reply,
				 reply_header.data_length, deadline,
				 &result->error))
			goto out;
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
	    prefs_client_status_ok(result->reply, result->reply_length))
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
	prefs_client_release_request_slot(client);
	return result;
}

gboolean prefs_client_sync_request(PrefsClient *client, guint16 command,
			     const void *argument, guint32 length,
			     const gchar *baseline_section,
			     const gchar *baseline_key,
			     const gchar *baseline_value,
			     gpointer *reply, guint32 *reply_length,
			     gint *keep_fd)
{
	PrefsClientRequestSpec spec;
	PrefsClientRawResult *result;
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
	result = prefs_client_execute_request(client, &spec, NULL, deadline);
	if (result->error)
	{
		prefs_client_raw_result_free(result);
		return FALSE;
	}
	if (result->skipped)
	{
		prefs_client_raw_result_free(result);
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
	prefs_client_raw_result_free(result);
	return TRUE;
}
