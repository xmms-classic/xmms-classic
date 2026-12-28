#include "test-prefsclient-support.h"

#include <glib/gstdio.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

static gint wait_for_fd(gint fd)
{
	fd_set set;
	struct timeval timeout = { 0, 100000 };

	FD_ZERO(&set);
	FD_SET(fd, &set);
	return select(fd + 1, &set, NULL, NULL, &timeout);
}

static gboolean send_status(gint fd, gboolean ok)
{
	guint16 status[2] = { ok ? 1 : 0, 0 };

	return xmms_ctrl_send_reply(fd, status, sizeof (status));
}

static void fake_plugin_entry(GByteArray *payload, guint16 index,
			      guint16 category, guint16 flags,
			      const gchar *description)
{
	guint16 entry[4];
	gsize length = strlen(description) + 1;

	entry[0] = index;
	entry[1] = category;
	entry[2] = flags;
	entry[3] = (guint16) length;
	g_byte_array_append(payload, (const guint8 *) entry, sizeof (entry));
	g_byte_array_append(payload, (const guint8 *) description, length);
}

static void fake_plugin_identity_entry(GByteArray *payload, guint16 index,
				       guint16 category, guint16 flags,
				       const gchar *identity,
				       const gchar *description)
{
	XmmsCtrlPluginIdentityEntry entry;
	gsize identity_length = strlen(identity) + 1;
	gsize description_length = strlen(description) + 1;

	entry.index = index;
	entry.category = category;
	entry.flags = flags;
	entry.identity_length = (guint16) identity_length;
	entry.description_length = (guint16) description_length;
	entry.reserved = 0;
	g_byte_array_append(payload, (const guint8 *) &entry, sizeof (entry));
	g_byte_array_append(payload, (const guint8 *) identity,
			    identity_length);
	g_byte_array_append(payload, (const guint8 *) description,
			    description_length);
}

static void record_identity(FakeServer *server, const gchar *identity)
{
	g_free(server->last_identity);
	server->last_identity = g_strdup(identity);
}

gboolean test_fake_handle_batch_request(FakeServer *server, gint fd,
					guint16 command, gpointer data,
					guint32 length);

static void handle_request(FakeServer *server, gint fd)
{
	ClientPktHeader header;
	gpointer data = NULL;
	gboolean keep_open = FALSE;

	if (!xmms_ctrl_recv_request(fd, &header, &data))
	{
		close(fd);
		return;
	}
	{
		gboolean delayed = FALSE;
		gboolean held = FALSE;
		gint delay_us = 0;

		g_mutex_lock(&server->lock);
		server->request_started++;
		if (server->hold_once && server->hold_command == header.command)
		{
			server->hold_once = FALSE;
			held = TRUE;
			while (!server->hold_released)
				g_cond_wait(&server->cond, &server->lock);
		}
		if (server->delay_us > 0 &&
		    (server->delay_command < 0 ||
		     server->delay_command == header.command))
		{
			delayed = TRUE;
			delay_us = server->delay_us;
		}
		g_mutex_unlock(&server->lock);
		if (delayed)
			g_usleep((gulong) delay_us);
		if (delayed || held)
		{
			gchar byte;

			if (recv(fd, &byte, 1, MSG_PEEK | MSG_DONTWAIT) == 0)
			{
				g_free(data);
				close(fd);
				return;
			}
		}
	}
	g_mutex_lock(&server->lock);
	if (test_fake_handle_batch_request(server, fd, header.command, data,
					   header.data_length))
	{
		g_mutex_unlock(&server->lock);
		g_free(data);
		if (!keep_open)
			close(fd);
		return;
	}
	switch (header.command)
	{
	case CMD_CLIENT_REGISTER:
		server->register_calls++;
		if (server->hold_fd < 0 && data && strcmp(data, "preferences") == 0)
		{
			server->hold_fd = fd;
			keep_open = TRUE;
			send_status(fd, TRUE);
		}
		else
		{
			server->register_refused++;
			send_status(fd, FALSE);
		}
		break;
	case CMD_PLUGIN_LIST_IDENTITIES:
		{
			GByteArray *payload;
			guint32 magic = XMMS_CTRL_PLUGIN_IDENTITIES_MAGIC;
			guint32 count = 2;
			guint16 category = ((guint16 *) data)[0];
			gboolean reverse;

			if (server->legacy_lists)
			{
				send_status(fd, FALSE);
				break;
			}
			payload = g_byte_array_new();
			server->list_calls++;
			server->last_category = category;
			reverse = server->reverse_lists;
			g_byte_array_append(payload, (const guint8 *) &magic,
					    sizeof (magic));
			g_byte_array_append(payload, (const guint8 *) &count,
					    sizeof (count));
			if (reverse)
			{
				fake_plugin_identity_entry(payload, 0, category,
					(TEST_PLUGIN_SELECTED_FLAG |
					 (server->list_calls == 1 ?
					  TEST_PLUGIN_ENABLED_FLAG : 0)),
					"second.so", "Second   [second.so]");
				fake_plugin_identity_entry(payload, 1, category,
					(TEST_PLUGIN_CONFIGURABLE_FLAG |
					 TEST_PLUGIN_ABOUTABLE_FLAG),
					"first.so", "First   [first.so]");
			}
			else
			{
				fake_plugin_identity_entry(payload, 0, category,
					(TEST_PLUGIN_CONFIGURABLE_FLAG |
					 TEST_PLUGIN_ABOUTABLE_FLAG),
					"first.so", "First   [first.so]");
				fake_plugin_identity_entry(payload, 1, category,
					(TEST_PLUGIN_SELECTED_FLAG |
					 (server->list_calls == 1 ?
					  TEST_PLUGIN_ENABLED_FLAG : 0)),
					"second.so", "Second   [second.so]");
			}
			xmms_ctrl_send_reply(fd, payload->data, payload->len);
			g_byte_array_free(payload, TRUE);
			break;
		}
	case CMD_PLUGIN_LIST:
		{
			GByteArray *payload = g_byte_array_new();
			guint32 count = 2;
			guint16 category = ((guint16 *) data)[0];

			server->list_calls++;
			server->last_category = category;
			g_byte_array_append(payload, (const guint8 *) &count,
					    sizeof (count));
			fake_plugin_entry(payload, 0, category,
					  TEST_PLUGIN_CONFIGURABLE_FLAG |
					  TEST_PLUGIN_ABOUTABLE_FLAG,
					  "First   [first.so]");
			/* The core's state changes between polls: the second
			 * enumeration reports the plugin disabled. */
			fake_plugin_entry(payload, 1, category,
					  TEST_PLUGIN_SELECTED_FLAG |
					  (server->list_calls == 1 ?
					   TEST_PLUGIN_ENABLED_FLAG : 0),
					  "Second   [second.so]");
			xmms_ctrl_send_reply(fd, payload->data, payload->len);
			g_byte_array_free(payload, TRUE);
			break;
		}
	case CMD_CONFIG_GET:
		{
			gchar *section = data;
			gchar *key = section + strlen(section) + 1;
			GByteArray *payload = g_byte_array_new();
			guint16 reply[2] = { 0, 0 };

			server->config_get_calls++;
			if (strcmp(key, "mouse_wheel_change") == 0)
				server->mouse_get_calls++;
			g_free(server->last_section);
			g_free(server->last_key);
			server->last_section = g_strdup(section);
			server->last_key = g_strdup(key);
			if (strcmp(key, "playlist_font") == 0)
			{
				reply[0] = 1;
				g_byte_array_append(payload,
						    (const guint8 *) reply,
						    sizeof (reply));
				g_byte_array_append(payload,
						    (const guint8 *) "font-x", 7);
			}
			else if (strcmp(key, "snap_distance") == 0)
			{
				reply[0] = 1;
				g_byte_array_append(payload,
						    (const guint8 *) reply,
						    sizeof (reply));
				g_byte_array_append(payload,
						    (const guint8 *) "17", 3);
			}
			else if (strcmp(key, "eqpreset_default_file") == 0)
			{
				reply[0] = 1;
				g_byte_array_append(payload,
						    (const guint8 *) reply,
						    sizeof (reply));
				g_byte_array_append(payload,
					(const guint8 *) "dir_default.preset",
					strlen("dir_default.preset") + 1);
			}
			else if (strcmp(key, "eqpreset_extension") == 0)
			{
				reply[0] = 1;
				g_byte_array_append(payload,
						    (const guint8 *) reply,
						    sizeof (reply));
				g_byte_array_append(payload,
					(const guint8 *) "preset",
					strlen("preset") + 1);
			}
			else
				g_byte_array_append(payload,
						    (const guint8 *) reply,
						    sizeof (reply));
			xmms_ctrl_send_reply(fd, payload->data, payload->len);
			g_byte_array_free(payload, TRUE);
			break;
		}
	case CMD_CONFIG_SET:
		{
			gchar *section = data;
			gchar *key = section + strlen(section) + 1;
			gchar *value = key + strlen(key) + 1;

			server->config_set_calls++;
			g_free(server->last_section);
			g_free(server->last_key);
			g_free(server->last_value);
			server->last_section = g_strdup(section);
			server->last_key = g_strdup(key);
			server->last_value = g_strdup(value);
			send_status(fd, TRUE);
			break;
		}
	case CMD_PLUGIN_SET_ENABLED:
		{
			guint16 *state = data;

			server->enable_calls++;
			server->last_category = state[0];
			server->last_index = state[1];
			server->last_enabled = state[2] != 0;
			send_status(fd, TRUE);
			break;
		}
	case CMD_PLUGIN_CONFIGURE:
		server->configure_calls++;
		server->last_category = ((guint16 *) data)[0];
		server->last_index = ((guint16 *) data)[1];
		send_status(fd, TRUE);
		break;
	case CMD_PLUGIN_ABOUT:
		server->about_calls++;
		server->last_category = ((guint16 *) data)[0];
		server->last_index = ((guint16 *) data)[1];
		send_status(fd, TRUE);
		break;
	case CMD_PLUGIN_SET_ENABLED_IDENTITY:
		{
			guint16 *state = data;

			server->enable_calls++;
			server->last_category = state[0];
			server->last_enabled = state[1] != 0;
			record_identity(server,
					(const gchar *) data + sizeof (guint16) * 2);
			send_status(fd, TRUE);
			break;
		}
	case CMD_PLUGIN_CONFIGURE_IDENTITY:
		server->configure_calls++;
		server->last_category = ((guint16 *) data)[0];
		record_identity(server, (const gchar *) data + sizeof (guint16) * 2);
		send_status(fd, TRUE);
		break;
	case CMD_PLUGIN_ABOUT_IDENTITY:
		server->about_calls++;
		server->last_category = ((guint16 *) data)[0];
		record_identity(server, (const gchar *) data + sizeof (guint16) * 2);
		send_status(fd, TRUE);
		break;
	case CMD_OUTPUT_SELECT:
		server->output_calls++;
		server->last_index = ((guint16 *) data)[0];
		send_status(fd, TRUE);
		break;
	case CMD_OUTPUT_SELECT_IDENTITY:
		server->output_calls++;
		record_identity(server, data);
		send_status(fd, TRUE);
		break;
	default:
		send_status(fd, FALSE);
		break;
	}
	g_mutex_unlock(&server->lock);
	g_free(data);
	if (!keep_open)
		close(fd);
}

static gpointer server_thread(gpointer data)
{
	FakeServer *server = data;

	while (!server->stop)
	{
		gint fd;

		if (wait_for_fd(server->listen_fd) <= 0)
			continue;
		fd = accept(server->listen_fd, NULL, NULL);
		if (fd == -1)
			continue;
		handle_request(server, fd);
	}
	return NULL;
}

void server_start(FakeServer *server, gint session)
{
	struct sockaddr_un address;
	gchar *path;

	memset(server, 0, sizeof (*server));
	server->hold_fd = -1;
	server->delay_command = -1;
	server->hold_command = -1;
	g_mutex_init(&server->lock);
	g_cond_init(&server->cond);
	path = g_strdup_printf("%s/xmms_%s.%d", g_get_tmp_dir(),
			       g_get_user_name(), session);
	g_unlink(path);
	server->path = path;
	server->listen_fd = socket(AF_UNIX, SOCK_STREAM, 0);
	g_assert_cmpint(server->listen_fd, >=, 0);
	memset(&address, 0, sizeof (address));
	address.sun_family = AF_UNIX;
	g_strlcpy(address.sun_path, path, sizeof (address.sun_path));
	{
		gint bound = bind(server->listen_fd,
				  (struct sockaddr *) &address,
				  sizeof (address));
		gint listening;

		g_assert_cmpint(bound, ==, 0);
		listening = listen(server->listen_fd, 8);
		g_assert_cmpint(listening, ==, 0);
	}
	pthread_create(&server->thread, NULL, server_thread, server);
}

void server_stop(FakeServer *server)
{
	if (server->hold_fd >= 0)
	{
		close(server->hold_fd);
		server->hold_fd = -1;
	}
	server->stop = TRUE;
	pthread_join(server->thread, NULL);
	close(server->listen_fd);
	g_unlink(server->path);
	g_free(server->path);
	g_mutex_clear(&server->lock);
}

gint new_session(void)
{
	return 20000 + (gint) (getpid() % 10000);
}

void server_hold_next(FakeServer *server, gint command)
{
	g_mutex_lock(&server->lock);
	server->hold_command = command;
	server->hold_once = TRUE;
	server->hold_released = FALSE;
	g_mutex_unlock(&server->lock);
}

void server_release_hold(FakeServer *server)
{
	g_mutex_lock(&server->lock);
	server->hold_released = TRUE;
	g_cond_broadcast(&server->cond);
	g_mutex_unlock(&server->lock);
}

gint server_request_started(FakeServer *server)
{
	gint started;

	g_mutex_lock(&server->lock);
	started = server->request_started;
	g_mutex_unlock(&server->lock);
	return started;
}
