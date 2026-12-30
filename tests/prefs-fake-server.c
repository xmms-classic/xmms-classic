#include <glib.h>
#include <glib/gstdio.h>
#include <pthread.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include "prefs-fake-server.h"
#include "../libxmms/ctrlproto.h"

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

static void send_value(gint fd, const gchar *value)
{
	GByteArray *payload = g_byte_array_new();
	guint16 found[2] = { 1, 0 };

	g_byte_array_append(payload, (const guint8 *) found, sizeof (found));
	g_byte_array_append(payload, (const guint8 *) value,
			    strlen(value) + 1);
	xmms_ctrl_send_reply(fd, payload->data, payload->len);
	g_byte_array_free(payload, TRUE);
}

static void send_missing(gint fd)
{
	guint16 found[2] = { 0, 0 };

	xmms_ctrl_send_reply(fd, found, sizeof (found));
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

static void request_finished(PrefsFakeServer *fake)
{
	g_mutex_lock(&fake->lock);
	fake->finished_requests++;
	g_cond_broadcast(&fake->cond);
	g_mutex_unlock(&fake->lock);
}

static void handle_request(PrefsFakeServer *fake, gint fd)
{
	ClientPktHeader header;
	gpointer data = NULL;
	gboolean keep_open = FALSE;

	if (!xmms_ctrl_recv_request(fd, &header, &data))
	{
		close(fd);
		return;
	}
	if (prefs_fake_server_handle_v2_probe(fd, header.command, data,
					      header.data_length))
	{
		g_free(data);
		return;
	}
	{
		gboolean delayed = FALSE;
		gboolean held = FALSE;
		gint delay_ms = 0;

		g_mutex_lock(&fake->lock);
		fake->request_started++;
		if (header.command == CMD_CONFIG_GET)
			fake->config_get_started++;
		if (header.command == CMD_CONFIG_SNAPSHOT)
			fake->config_snapshot_started++;
		if (fake->hold_once && fake->hold_command == header.command)
		{
			fake->hold_once = FALSE;
			held = TRUE;
			while (!fake->hold_released)
				g_cond_wait(&fake->cond, &fake->lock);
		}
		if (fake->delay_ms > 0 &&
		    (fake->delay_command < 0 ||
		     fake->delay_command == header.command))
		{
			delayed = TRUE;
			delay_ms = fake->delay_ms;
		}
		g_mutex_unlock(&fake->lock);
		if (delayed)
			g_usleep((gulong) delay_ms * 1000);
		if (delayed || held)
		{
			gchar byte;

			if (recv(fd, &byte, 1, MSG_PEEK | MSG_DONTWAIT) == 0)
			{
				g_free(data);
				close(fd);
				request_finished(fake);
				return;
			}
		}
	}
	g_mutex_lock(&fake->lock);
	if (!prefs_fake_server_handle_batch(fake, fd, header.command, data,
					     header.data_length))
	switch (header.command)
	{
	case CMD_CLIENT_REGISTER:
		fake->register_calls++;
		if (fake->hold_fd < 0 && data &&
		    strcmp(data, "preferences") == 0)
		{
			fake->hold_fd = fd;
			keep_open = TRUE;
			send_status(fd, TRUE);
		}
		else
			send_status(fd, FALSE);
		break;
	case CMD_PLUGIN_LIST:
		{
			GByteArray *payload = g_byte_array_new();
			XmmsCtrlCategoryRequest request;
			guint32 count;
			guint16 category;
			guint16 flags = PREFS_FAKE_PLUGIN_ENABLED |
					PREFS_FAKE_PLUGIN_SELECTED |
					PREFS_FAKE_PLUGIN_CONFIGURABLE |
					PREFS_FAKE_PLUGIN_ABOUTABLE;

			if (!data || header.data_length <
				    XMMS_CTRL_CATEGORY_REQUEST_SIZE ||
			    !xmms_ctrl_category_request_decode(
				    data, XMMS_CTRL_CATEGORY_REQUEST_SIZE,
				    &request))
			{
				send_status(fd, FALSE);
				break;
			}
			category = request.category;
			fake->list_calls++;
			if (category == XMMS_CTRL_PLUGIN_OUTPUT)
			{
				guint16 output_flags =
					PREFS_FAKE_PLUGIN_CONFIGURABLE |
					PREFS_FAKE_PLUGIN_ABOUTABLE;
				count = 2;
				g_byte_array_append(payload,
						    (const guint8 *) &count,
						    sizeof (count));
				fake_plugin_entry(payload, 0, category,
					output_flags |
					(fake->selected_output == 0 ?
					 PREFS_FAKE_PLUGIN_SELECTED : 0),
					"Output A   [a.so]");
				fake_plugin_entry(payload, 1, category,
					output_flags |
					(fake->selected_output == 1 ?
					 PREFS_FAKE_PLUGIN_SELECTED : 0),
					"Output B   [b.so]");
			}
			else
			{
				count = 1;
				g_byte_array_append(payload,
						    (const guint8 *) &count,
						    sizeof (count));
				fake_plugin_entry(payload, 0, category, flags,
						  "Only   [only.so]");
			}
			xmms_ctrl_send_reply(fd, payload->data, payload->len);
			g_byte_array_free(payload, TRUE);
			break;
		}
	case CMD_CONFIG_GET:
		{
			gchar *section = data;
			gchar *key = section + strlen(section) + 1;
			const gchar *value;

			fake->config_get_calls++;
			if (strcmp(key, "mouse_wheel_change") == 0)
				fake->mouse_get_calls++;
			if (fake->missing_key &&
			    strcmp(fake->missing_key, key) == 0)
			{
				send_missing(fd);
				break;
			}
			value = g_hash_table_lookup(fake->values, key);
			if (!value)
			{
				value = "FALSE";
				g_hash_table_replace(fake->values,
						     g_strdup(key),
						     g_strdup(value));
			}
			send_value(fd, value);
			break;
		}
	case CMD_CONFIG_SET:
		{
			gchar *section = data;
			gchar *key = section + strlen(section) + 1;
			gchar *value = key + strlen(key) + 1;
			const gchar *previous;

			fake->config_set_calls++;
			g_free(fake->last_set_key);
			g_free(fake->last_set_value);
			fake->last_set_key = g_strdup(key);
			fake->last_set_value = g_strdup(value);
			previous = g_hash_table_lookup(fake->values, key);
			if (!previous || strcmp(previous, value) != 0)
				fake->config_changed_sets++;
			if (fake->refuse_sets)
				send_status(fd, FALSE);
			else
			{
				g_hash_table_replace(fake->values,
						     g_strdup(key),
						     g_strdup(value));
				send_status(fd, TRUE);
			}
			break;
		}
	case CMD_PLUGIN_SET_ENABLED:
		fake->enable_calls++;
		send_status(fd, !fake->refuse_enable);
		break;
	case CMD_OUTPUT_SELECT:
		{
			guint16 *select = data;

			fake->output_select_calls++;
			fake->last_output_index = select[0];
			if (fake->refuse_output)
				send_status(fd, FALSE);
			else
			{
				fake->selected_output = select[0];
				send_status(fd, TRUE);
			}
			break;
		}
	default:
		send_status(fd, FALSE);
		break;
	}
	g_mutex_unlock(&fake->lock);
	g_free(data);
	if (!keep_open)
		close(fd);
	request_finished(fake);
}

static gpointer server_thread(gpointer data)
{
	PrefsFakeServer *fake = data;

	while (!fake->stop)
	{
		gint fd;

		if (wait_for_fd(fake->listen_fd) <= 0)
			continue;
		fd = accept(fake->listen_fd, NULL, NULL);
		if (fd == -1)
			continue;
		handle_request(fake, fd);
	}
	return NULL;
}

void prefs_fake_server_start(PrefsFakeServer *fake, gint session)
{
	struct sockaddr_un address;
	gchar *path;

	memset(fake, 0, sizeof (*fake));
	fake->hold_fd = -1;
	fake->delay_command = -1;
	fake->hold_command = -1;
	g_mutex_init(&fake->lock);
	g_cond_init(&fake->cond);
	fake->values = g_hash_table_new_full(g_str_hash, g_str_equal,
					     g_free, g_free);
	path = g_strdup_printf("%s/xmms_%s.%d", g_get_tmp_dir(),
			       g_get_user_name(), session);
	g_unlink(path);
	fake->path = path;
	fake->listen_fd = socket(AF_UNIX, SOCK_STREAM, 0);
	g_assert_cmpint(fake->listen_fd, >=, 0);
	memset(&address, 0, sizeof (address));
	address.sun_family = AF_UNIX;
	g_strlcpy(address.sun_path, path, sizeof (address.sun_path));
	{
		gint bound = bind(fake->listen_fd,
				  (struct sockaddr *) &address,
				  sizeof (address));
		gint listening;

		g_assert_cmpint(bound, ==, 0);
		listening = listen(fake->listen_fd, 8);
		g_assert_cmpint(listening, ==, 0);
	}
	pthread_create(&fake->thread, NULL, server_thread, fake);
}

void prefs_fake_server_stop(PrefsFakeServer *fake)
{
	if (fake->hold_fd >= 0)
	{
		close(fake->hold_fd);
		fake->hold_fd = -1;
	}
	g_mutex_lock(&fake->lock);
	fake->stop = TRUE;
	fake->hold_released = TRUE;
	fake->apply_reply_released = TRUE;
	g_cond_broadcast(&fake->cond);
	g_mutex_unlock(&fake->lock);
	pthread_join(fake->thread, NULL);
	close(fake->listen_fd);
	g_unlink(fake->path);
	g_free(fake->path);
	g_free(fake->missing_key);
	g_free(fake->last_set_key);
	g_free(fake->last_set_value);
	g_free(fake->last_apply_key);
	g_free(fake->last_apply_baseline);
	g_free(fake->last_apply_value);
	g_free(fake->last_identity);
	g_cond_clear(&fake->cond);
	g_mutex_clear(&fake->lock);
	g_hash_table_destroy(fake->values);
}

void prefs_fake_server_mark_missing(PrefsFakeServer *fake, const gchar *key)
{
	g_mutex_lock(&fake->lock);
	g_free(fake->missing_key);
	fake->missing_key = g_strdup(key);
	g_mutex_unlock(&fake->lock);
}

void prefs_fake_server_hold_next(PrefsFakeServer *fake, gint command)
{
	g_mutex_lock(&fake->lock);
	fake->hold_command = command;
	fake->hold_once = TRUE;
	fake->hold_released = FALSE;
	g_mutex_unlock(&fake->lock);
}

void prefs_fake_server_release_hold(PrefsFakeServer *fake)
{
	g_mutex_lock(&fake->lock);
	fake->hold_released = TRUE;
	g_cond_broadcast(&fake->cond);
	g_mutex_unlock(&fake->lock);
}

void prefs_fake_server_hold_apply_reply(PrefsFakeServer *fake)
{
	g_mutex_lock(&fake->lock);
	fake->hold_apply_reply = TRUE;
	fake->apply_reply_reached = FALSE;
	fake->apply_reply_released = FALSE;
	fake->apply_reply_closed = FALSE;
	g_mutex_unlock(&fake->lock);
}

void prefs_fake_server_release_apply_reply(PrefsFakeServer *fake)
{
	g_mutex_lock(&fake->lock);
	fake->apply_reply_released = TRUE;
	fake->hold_apply_reply = FALSE;
	g_cond_broadcast(&fake->cond);
	g_mutex_unlock(&fake->lock);
}

gboolean prefs_fake_server_apply_reply_reached(PrefsFakeServer *fake)
{
	gboolean reached;

	g_mutex_lock(&fake->lock);
	reached = fake->apply_reply_reached;
	g_mutex_unlock(&fake->lock);
	return reached;
}

gboolean prefs_fake_server_apply_reply_closed(PrefsFakeServer *fake)
{
	gboolean closed;

	g_mutex_lock(&fake->lock);
	closed = fake->apply_reply_closed;
	g_mutex_unlock(&fake->lock);
	return closed;
}

void prefs_fake_server_set_delay(PrefsFakeServer *fake, gint command,
				 gint delay_ms)
{
	g_mutex_lock(&fake->lock);
	fake->delay_command = command;
	fake->delay_ms = delay_ms;
	g_mutex_unlock(&fake->lock);
}

void prefs_fake_server_set_value(PrefsFakeServer *fake, const gchar *key,
				 const gchar *value)
{
	g_mutex_lock(&fake->lock);
	g_hash_table_replace(fake->values, g_strdup(key), g_strdup(value));
	g_mutex_unlock(&fake->lock);
}

gchar *prefs_fake_server_get_value(PrefsFakeServer *fake, const gchar *key)
{
	const gchar *value;
	gchar *copy;

	g_mutex_lock(&fake->lock);
	value = g_hash_table_lookup(fake->values, key);
	copy = g_strdup(value);
	g_mutex_unlock(&fake->lock);
	return copy;
}

void prefs_fake_server_release_client(PrefsFakeServer *fake)
{
	g_mutex_lock(&fake->lock);
	if (fake->hold_fd >= 0)
	{
		close(fake->hold_fd);
		fake->hold_fd = -1;
	}
	g_mutex_unlock(&fake->lock);
}

void prefs_fake_server_seed(PrefsFakeServer *fake)
{
	static const struct
	{
		const gchar *key;
		const gchar *value;
	}
	seeds[] =
	{
		{ "playlist_font", "fixed" },
		{ "mainwin_font", "fixed" },
		{ "generic_title_format", "%p - %t" },
		{ "snap_distance", "17" },
		{ "pause_between_songs_time", "3" },
		{ "mouse_wheel_change", "4" },
		{ "eqpreset_default_file", "dir_default.preset" },
		{ "eqpreset_extension", "preset" },
	};
	guint i;

	for (i = 0; i < G_N_ELEMENTS(seeds); i++)
		g_hash_table_replace(fake->values, g_strdup(seeds[i].key),
				     g_strdup(seeds[i].value));
}
