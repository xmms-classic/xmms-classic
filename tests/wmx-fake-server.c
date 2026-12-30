#include "wmx-fake-server.h"
#include "wmx-fake-server-internal.h"

#include <errno.h>
#include <glib/gstdio.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include "../libxmms/xmmsctrl_internal.h"

static void handle_connection(gpointer data, gpointer user_data)
{
	WmxFakeConnection *connection = data;
	WmxFakeServer *server = user_data;
	ClientPktHeader header;
	gpointer payload = NULL;
	if (xmms_ctrl_recv_request_timeout(connection->fd, &header, &payload,
					   500))
	{
		if (server->mode == WMX_FAKE_SUBSCRIBED &&
		    header.command == CMD_PING && payload &&
		    xmms_ctrl_v2_probe_is_hello(payload, header.data_length))
		{
			wmx_fake_subscription_loop(server, connection->fd, &header,
					  payload, header.data_length);
		}
		else
			wmx_fake_handle_v1(server, connection->fd, &header, payload,
				  header.data_length);
	}
	g_free(payload);
	close(connection->fd);
	g_free(connection);
}

static gpointer accept_worker(gpointer data)
{
	WmxFakeServer *server = data;

	while (!g_atomic_int_get(&server->stop))
	{
		struct pollfd pfd = { server->listen_fd, POLLIN, 0 };
		gint ready = poll(&pfd, 1, 20);
		gint fd;

		if (ready < 0 && errno == EINTR)
			continue;
		if (ready <= 0)
			continue;
		fd = accept(server->listen_fd, NULL, NULL);
		if (fd < 0)
			continue;
		{
			WmxFakeConnection *connection = g_new0(
				WmxFakeConnection, 1);

			connection->fd = fd;
			connection->server = server;
			g_thread_pool_push(server->pool, connection, NULL);
		}
	}
	return NULL;
}

WmxFakeServer *wmx_fake_server_new(gint session, WmxFakeMode mode)
{
	WmxFakeServer *server = g_new0(WmxFakeServer, 1);

	server->session = session;
	server->mode = mode;
	server->listen_fd = -1;
	server->subscription_fd = -1;
	server->delay_command = -1;
	server->playing = TRUE;
	server->volume_left = 50;
	server->volume_right = 50;
	server->playlist_pos = 0;
	server->playlist_length = 1;
	server->track_ms = 10000;
	server->revision = 1;
	server->position_revision = 1;
	server->playback_id = 100;
	g_strlcpy(server->title, "Track", sizeof (server->title));
	memset(server->instance_id, 0x2a, sizeof (server->instance_id));
	g_mutex_init(&server->lock);
	g_cond_init(&server->cond);
	g_queue_init(&server->positions);
	server->commands = g_array_new(FALSE, TRUE, sizeof (WmxFakeCommand));
	return server;
}

void wmx_fake_server_start(WmxFakeServer *server)
{
	struct sockaddr_un address;
	gsize address_length;
	GError *error = NULL;

	server->path = g_strdup_printf("%s/xmms_%s.%d", g_get_tmp_dir(),
				       g_get_user_name(), server->session);
	g_unlink(server->path);
	server->listen_fd = socket(AF_UNIX, SOCK_STREAM, 0);
	g_assert_cmpint(server->listen_fd, >=, 0);
	memset(&address, 0, sizeof (address));
	address.sun_family = AF_UNIX;
	g_strlcpy(address.sun_path, server->path, sizeof (address.sun_path));
	address_length = xmms_ctrl_socket_address(server->session, &address);
	g_assert_cmpuint(address_length, >, 0);
	{
		gint bound = bind(server->listen_fd,
				  (struct sockaddr *) &address, address_length);
		gint listening = listen(server->listen_fd, 32);

		g_assert_cmpint(bound, ==, 0);
		g_assert_cmpint(listening, ==, 0);
	}
	server->pool = g_thread_pool_new(handle_connection, server, 8, FALSE,
					 &error);
	g_assert_no_error(error);
	server->accept_thread = g_thread_new("wmx-fake-accept",
					     accept_worker, server);
}

void wmx_fake_server_stop(WmxFakeServer *server)
{
	guint i;
	WmxFakePosition *position;

	if (!server->accept_thread)
		return;
	g_atomic_int_set(&server->stop, 1);
	g_mutex_lock(&server->lock);
	g_cond_broadcast(&server->cond);
	g_mutex_unlock(&server->lock);
	g_thread_join(server->accept_thread);
	server->accept_thread = NULL;
	g_thread_pool_free(server->pool, TRUE, TRUE);
	server->pool = NULL;
	close(server->listen_fd);
	server->listen_fd = -1;
	g_unlink(server->path);
	for (i = 0; i < server->commands->len; i++)
		g_free(((WmxFakeCommand *) server->commands->data)[i].text);
	g_array_free(server->commands, TRUE);
	server->commands = NULL;
	while ((position = g_queue_pop_head(&server->positions)) != NULL)
		g_free(position);
}

void wmx_fake_server_free(WmxFakeServer *server)
{
	if (!server)
		return;
	if (server->accept_thread || server->listen_fd >= 0)
		wmx_fake_server_stop(server);
	g_free(server->path);
	g_cond_clear(&server->cond);
	g_mutex_clear(&server->lock);
	g_free(server);
}

void wmx_fake_server_set_delay(WmxFakeServer *server, gint command,
			       gint delay_ms)
{
	g_mutex_lock(&server->lock);
	server->delay_command = command;
	server->delay_ms = delay_ms;
	g_mutex_unlock(&server->lock);
}

void wmx_fake_server_set_playing(WmxFakeServer *server, gboolean playing)
{
	g_mutex_lock(&server->lock);
	server->playing = playing;
	g_mutex_unlock(&server->lock);
}

void wmx_fake_server_set_volume(WmxFakeServer *server, gint left, gint right)
{
	g_mutex_lock(&server->lock);
	server->volume_left = left;
	server->volume_right = right;
	g_mutex_unlock(&server->lock);
}

void wmx_fake_server_set_output_time(WmxFakeServer *server, gint time_ms)
{
	g_mutex_lock(&server->lock);
	server->output_time = time_ms;
	g_mutex_unlock(&server->lock);
}

void wmx_fake_server_set_playlist(WmxFakeServer *server, gint pos,
				  gint length, gint track_ms)
{
	g_mutex_lock(&server->lock);
	server->playlist_pos = pos;
	server->playlist_length = length;
	server->track_ms = track_ms;
	g_mutex_unlock(&server->lock);
}

void wmx_fake_server_set_title(WmxFakeServer *server, const gchar *title)
{
	g_mutex_lock(&server->lock);
	g_strlcpy(server->title, title ? title : "", sizeof (server->title));
	g_mutex_unlock(&server->lock);
}

void wmx_fake_server_reset_commands(WmxFakeServer *server)
{
	g_mutex_lock(&server->lock);
	wmx_fake_clear_commands_locked(server);
	g_mutex_unlock(&server->lock);
}

void wmx_fake_server_push_position(WmxFakeServer *server, guint32 time_ms)
{
	WmxFakePosition *position = g_new0(WmxFakePosition, 1);

	g_mutex_lock(&server->lock);
	server->position_revision++;
	position->revision = server->position_revision;
	position->playback_id = server->playback_id;
	position->time_ms = time_ms;
	g_queue_push_tail(&server->positions, position);
	g_cond_broadcast(&server->cond);
	g_mutex_unlock(&server->lock);
}

guint wmx_fake_server_subscribe_count(WmxFakeServer *server)
{
	guint count;

	g_mutex_lock(&server->lock);
	count = server->subscribe_count;
	g_mutex_unlock(&server->lock);
	return count;
}

guint wmx_fake_server_command_count(WmxFakeServer *server)
{
	guint count;

	g_mutex_lock(&server->lock);
	count = server->commands ? server->commands->len : 0;
	g_mutex_unlock(&server->lock);
	return count;
}

guint wmx_fake_server_count(WmxFakeServer *server, guint16 command)
{
	guint count = 0;
	guint i;

	g_mutex_lock(&server->lock);
	for (i = 0; server->commands && i < server->commands->len; i++)
	{
		WmxFakeCommand *record = &g_array_index(server->commands,
							WmxFakeCommand, i);

		if (record->command == command)
			count++;
	}
	g_mutex_unlock(&server->lock);
	return count;
}

gboolean wmx_fake_server_command_at(WmxFakeServer *server, guint index,
				    guint16 *command, gint *value,
				    gchar **text)
{
	gboolean found = FALSE;

	g_mutex_lock(&server->lock);
	if (server->commands && index < server->commands->len)
	{
		WmxFakeCommand *record = &g_array_index(server->commands,
							WmxFakeCommand, index);

		if (command)
			*command = record->command;
		if (value)
			*value = record->value;
		if (text)
			*text = g_strdup(record->text);
		found = TRUE;
	}
	g_mutex_unlock(&server->lock);
	return found;
}

gint wmx_fake_server_last_volume(WmxFakeServer *server)
{
	gint volume = -1;
	guint i;

	g_mutex_lock(&server->lock);
	for (i = 0; server->commands && i < server->commands->len; i++)
	{
		WmxFakeCommand *record = &g_array_index(server->commands,
							WmxFakeCommand, i);

		if (record->command == CMD_SET_VOLUME)
			volume = record->value;
	}
	g_mutex_unlock(&server->lock);
	return volume;
}

gint wmx_fake_server_output_time(WmxFakeServer *server)
{
	gint time_ms;

	g_mutex_lock(&server->lock);
	time_ms = server->output_time;
	g_mutex_unlock(&server->lock);
	return time_ms;
}

gint wmx_fake_server_ping_count(WmxFakeServer *server)
{
	gint count;

	g_mutex_lock(&server->lock);
	count = (gint) server->ping_count;
	g_mutex_unlock(&server->lock);
	return count;
}
