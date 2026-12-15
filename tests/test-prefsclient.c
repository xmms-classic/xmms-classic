#include <glib.h>
#include <glib/gstdio.h>
#include <pthread.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include "../libxmms/ctrlproto.h"
#include "../prefs/prefs_client.h"

#define TEST_PLUGIN_ENABLED_FLAG (1 << 0)
#define TEST_PLUGIN_SELECTED_FLAG (1 << 1)
#define TEST_PLUGIN_CONFIGURABLE_FLAG (1 << 2)
#define TEST_PLUGIN_ABOUTABLE_FLAG (1 << 3)

typedef struct
{
	gint listen_fd;
	gint hold_fd;
	gchar *path;
	gboolean stop;
	gint register_calls;
	gint register_refused;
	gint list_calls;
	gint config_get_calls;
	gint config_set_calls;
	gint enable_calls;
	gint configure_calls;
	gint about_calls;
	gint output_calls;
	gchar *last_section;
	gchar *last_key;
	gchar *last_value;
	guint16 last_category;
	guint16 last_index;
	gboolean last_enabled;
	pthread_t thread;
	GMutex lock;
}
FakeServer;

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
	g_mutex_lock(&server->lock);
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
	case CMD_OUTPUT_SELECT:
		server->output_calls++;
		server->last_index = ((guint16 *) data)[0];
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

static void server_start(FakeServer *server, gint session)
{
	struct sockaddr_un address;
	gchar *path;

	memset(server, 0, sizeof (*server));
	server->hold_fd = -1;
	g_mutex_init(&server->lock);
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

static void server_stop(FakeServer *server)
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

static gint new_session(void)
{
	return 20000 + (gint) (getpid() % 10000);
}

static void test_registration(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *first;
	PrefsClient *second;

	server_start(&server, session);
	first = prefs_client_new(session);
	second = prefs_client_new(session);
	g_assert_true(prefs_client_register(first, "preferences"));
	g_assert_true(prefs_client_connected(first));
	g_assert_false(prefs_client_register(second, "preferences"));
	g_assert_false(prefs_client_connected(second));
	prefs_client_free(first);
	prefs_client_free(second);
	server_stop(&server);
	g_assert_cmpint(server.register_calls, ==, 2);
	g_assert_cmpint(server.register_refused, ==, 1);
}

static void test_plugin_list(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	GPtrArray *plugins;
	PrefsPluginEntry *entry;

	server_start(&server, session);
	client = prefs_client_new(session);
	plugins = prefs_client_list_plugins(client, XMMS_CTRL_PLUGIN_INPUT);
	g_assert_nonnull(plugins);
	g_assert_cmpuint(plugins->len, ==, 2);
	entry = g_ptr_array_index(plugins, 0);
	g_assert_cmpuint(entry->index, ==, 0);
	g_assert_cmpuint(entry->flags, ==,
			 TEST_PLUGIN_CONFIGURABLE_FLAG |
			 TEST_PLUGIN_ABOUTABLE_FLAG);
	g_assert_cmpstr(entry->description, ==, "First   [first.so]");
	entry = g_ptr_array_index(plugins, 1);
	g_assert_cmpuint(entry->index, ==, 1);
	g_assert_cmpuint(entry->flags, ==,
			 TEST_PLUGIN_ENABLED_FLAG |
			 TEST_PLUGIN_SELECTED_FLAG);
	g_ptr_array_unref(plugins);
	prefs_client_free(client);
	server_stop(&server);
	g_assert_cmpint(server.last_category, ==, XMMS_CTRL_PLUGIN_INPUT);
}

static void test_plugin_commands(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;

	server_start(&server, session);
	client = prefs_client_new(session);
	g_assert_true(prefs_client_set_plugin_enabled(client,
		XMMS_CTRL_PLUGIN_VIS, 3, FALSE));
	g_assert_true(prefs_client_plugin_configure(client,
		XMMS_CTRL_PLUGIN_INPUT, 2));
	g_assert_true(prefs_client_plugin_about(client,
		XMMS_CTRL_PLUGIN_GENERAL, 4));
	g_assert_true(prefs_client_select_output(client, 5));
	prefs_client_free(client);
	server_stop(&server);
	g_assert_cmpint(server.enable_calls, ==, 1);
	g_assert_cmpint(server.configure_calls, ==, 1);
	g_assert_cmpint(server.about_calls, ==, 1);
	g_assert_cmpint(server.output_calls, ==, 1);
	g_assert_cmpuint(server.last_index, ==, 5);
}

/* The Wayland visualization section enumerates through the same
 * command with the new category, and toggles with the same set-enabled
 * command. */
static void test_vis_client_category(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	GPtrArray *plugins;
	PrefsPluginEntry *entry;

	server_start(&server, session);
	client = prefs_client_new(session);
	plugins = prefs_client_list_plugins(client,
					    XMMS_CTRL_PLUGIN_VIS_CLIENT);
	g_assert_nonnull(plugins);
	g_assert_cmpuint(plugins->len, ==, 2);
	entry = g_ptr_array_index(plugins, 0);
	g_assert_cmpuint(entry->category, ==, XMMS_CTRL_PLUGIN_VIS_CLIENT);
	entry = g_ptr_array_index(plugins, 1);
	g_assert_cmpuint(entry->index, ==, 1);
	g_assert_true(prefs_client_set_plugin_enabled(client,
		XMMS_CTRL_PLUGIN_VIS_CLIENT, 1, TRUE));
	prefs_client_free(client);
	server_stop(&server);
	g_assert_cmpint(server.list_calls, ==, 1);
	g_assert_cmpuint(server.last_category, ==,
			 XMMS_CTRL_PLUGIN_VIS_CLIENT);
	g_assert_cmpint(server.enable_calls, ==, 1);
	g_assert_cmpuint(server.last_index, ==, 1);
	g_assert_true(server.last_enabled);
}

/* Preferences poll by asking again, each on its own connection. The
 * second reply carries the state after an external change. */
static void test_repeated_enumeration(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	GPtrArray *first;
	GPtrArray *second;
	PrefsPluginEntry *entry;

	server_start(&server, session);
	client = prefs_client_new(session);
	first = prefs_client_list_plugins(client,
					  XMMS_CTRL_PLUGIN_VIS_CLIENT);
	second = prefs_client_list_plugins(client,
					   XMMS_CTRL_PLUGIN_VIS_CLIENT);
	g_assert_nonnull(first);
	g_assert_nonnull(second);
	g_assert_cmpuint(first->len, ==, 2);
	g_assert_cmpuint(second->len, ==, 2);
	entry = g_ptr_array_index(first, 1);
	g_assert_true(entry->flags & TEST_PLUGIN_ENABLED_FLAG);
	entry = g_ptr_array_index(second, 1);
	g_assert_false(entry->flags & TEST_PLUGIN_ENABLED_FLAG);
	g_ptr_array_unref(first);
	g_ptr_array_unref(second);
	prefs_client_free(client);
	server_stop(&server);
	g_assert_cmpint(server.list_calls, ==, 2);
	g_assert_cmpuint(server.last_category, ==,
			 XMMS_CTRL_PLUGIN_VIS_CLIENT);
}

static void test_config_round_trip(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	gchar *value = NULL;
	gint snap_distance;

	server_start(&server, session);
	client = prefs_client_new(session);
	g_assert_true(prefs_client_config_get_string(client, "xmms",
						     "playlist_font",
						     &value));
	g_assert_cmpstr(value, ==, "font-x");
	g_free(value);
	snap_distance = prefs_client_config_get_int(client, "xmms",
						    "snap_distance");
	g_assert_true(prefs_client_config_set_string(client, "xmms",
						     "mainwin_font",
						     "fixed"));
	g_assert_true(prefs_client_config_set_bool(client, "xmms",
						   "dim_titlebar", TRUE));
	g_assert_true(prefs_client_config_set_int(client, "xmms",
						  "pause_between_songs_time",
						  3));
	prefs_client_free(client);
	server_stop(&server);
	g_assert_cmpint(snap_distance, ==, 17);
	g_assert_cmpint(server.config_get_calls, ==, 2);
	g_assert_cmpint(server.config_set_calls, ==, 3);
	g_assert_cmpstr(server.last_key, ==, "pause_between_songs_time");
	g_assert_cmpstr(server.last_value, ==, "3");
}

int main(int argc, char **argv)
{
	/* The fake server binds the filesystem path, so pin the client
	 * helper to the same mode even if a snap environment leaks in. */
	g_unsetenv("XMMS_SOCKET_ABSTRACT");
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/prefsclient/registration", test_registration);
	g_test_add_func("/prefsclient/plugin-list", test_plugin_list);
	g_test_add_func("/prefsclient/plugin-commands", test_plugin_commands);
	g_test_add_func("/prefsclient/vis-client-category",
			test_vis_client_category);
	g_test_add_func("/prefsclient/repeated-enumeration",
			test_repeated_enumeration);
	g_test_add_func("/prefsclient/config-round-trip",
			test_config_round_trip);
	return g_test_run();
}
