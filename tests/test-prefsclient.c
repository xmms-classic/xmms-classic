#include <glib.h>
#include <glib/gstdio.h>
#include <pthread.h>
#include <signal.h>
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
	gint delay_command;
	gint delay_us;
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
	if (server->delay_us > 0 &&
	    (server->delay_command < 0 ||
	     server->delay_command == header.command))
	{
		gchar byte;

		g_usleep(server->delay_us);
		if (recv(fd, &byte, 1, MSG_PEEK | MSG_DONTWAIT) == 0)
		{
			g_mutex_unlock(&server->lock);
			g_free(data);
			close(fd);
			return;
		}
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
	server->delay_command = -1;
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

static void set_delay(FakeServer *server, gint command, gint delay_us)
{
	g_mutex_lock(&server->lock);
	server->delay_command = command;
	server->delay_us = delay_us;
	g_mutex_unlock(&server->lock);
}

static void pump_until(volatile gint *done, gint target, guint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
			  (gint64) timeout_ms * G_TIME_SPAN_MILLISECOND;

	while (g_atomic_int_get(done) < target &&
	       g_get_monotonic_time() < deadline)
	{
		while (g_main_context_iteration(NULL, FALSE))
			;
		g_usleep(1000);
	}
	{
		gint reached = g_atomic_int_get(done);

		g_assert_cmpint(reached, >=, target);
	}
}

typedef struct
{
	volatile gint done;
	gchar *value;
	GError *error;
	pthread_t owner;
	gboolean on_owner;
	gboolean main_context;
} AsyncResult;

static void async_string_done(PrefsClient *client, const gchar *value,
			      const GError *error, gpointer data)
{
	AsyncResult *result = data;
	(void) client;
	result->value = g_strdup(value);
	result->error = error ? g_error_copy(error) : NULL;
	result->on_owner = pthread_equal(result->owner, pthread_self());
	result->main_context = g_main_context_is_owner(NULL);
	g_atomic_int_inc(&result->done);
}

static void async_action_done(PrefsClient *client, const GError *error,
			      gpointer data)
{
	AsyncResult *result = data;
	(void) client;
	result->error = error ? g_error_copy(error) : NULL;
	result->on_owner = pthread_equal(result->owner, pthread_self());
	result->main_context = g_main_context_is_owner(NULL);
	g_atomic_int_inc(&result->done);
}

static void async_register_done(PrefsClient *client, const GError *error,
				gpointer data)
{
	AsyncResult *result = data;
	(void) client;
	result->error = error ? g_error_copy(error) : NULL;
	result->on_owner = pthread_equal(result->owner, pthread_self());
	result->main_context = g_main_context_is_owner(NULL);
	g_atomic_int_inc(&result->done);
}

static void async_list_done(PrefsClient *client, GPtrArray *plugins,
			    const GError *error, gpointer data)
{
	AsyncResult *result = data;
	(void) client;
	result->error = error ? g_error_copy(error) : NULL;
	result->value = plugins ? g_strdup_printf("%u", plugins->len) : NULL;
	result->on_owner = pthread_equal(result->owner, pthread_self());
	result->main_context = g_main_context_is_owner(NULL);
	g_atomic_int_inc(&result->done);
}

static void init_result(AsyncResult *result)
{
	memset(result, 0, sizeof (*result));
	result->owner = pthread_self();
}

static void clear_result(AsyncResult *result)
{
	g_free(result->value);
	g_clear_error(&result->error);
}

static void test_async_main_context(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	AsyncResult result;
	gint64 started;
	gint ticks = 0;

	server_start(&server, session);
	client = prefs_client_new(session);
	set_delay(&server, CMD_CONFIG_GET, 80000);
	init_result(&result);
	started = g_get_monotonic_time();
	prefs_client_config_get_string_async(client, "xmms", "playlist_font",
					     NULL, async_string_done, &result);
	{
		gint done = g_atomic_int_get(&result.done);

		g_assert_cmpint(done, ==, 0);
	}
	while (g_atomic_int_get(&result.done) == 0 &&
	       g_get_monotonic_time() - started < 2 * G_TIME_SPAN_SECOND)
	{
		while (g_main_context_iteration(NULL, FALSE))
			;
		ticks++;
		g_usleep(1000);
	}
	g_assert_cmpint(ticks, >, 1);
	{
		gint64 elapsed = g_get_monotonic_time() - started;

		g_assert_cmpint(elapsed, >=, 70000);
	}
	g_assert_null(result.error);
	g_assert_cmpstr(result.value, ==, "font-x");
	g_assert_true(result.on_owner);
	g_assert_true(result.main_context);
	clear_result(&result);
	prefs_client_free(client);
	server_stop(&server);
}

static void test_async_timeout(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	AsyncResult result;
	gint64 started;

	server_start(&server, session);
	client = prefs_client_new(session);
	prefs_client_set_timeout_ms(client, 60);
	set_delay(&server, CMD_CONFIG_GET, 300000);
	init_result(&result);
	started = g_get_monotonic_time();
	prefs_client_config_get_string_async(client, "xmms", "playlist_font",
					     NULL, async_string_done, &result);
	pump_until(&result.done, 1, 1000);
	g_assert_nonnull(result.error);
	g_assert_cmpint(result.error->code, ==, PREFS_CLIENT_ERROR_TIMEOUT);
	{
		gint64 elapsed = g_get_monotonic_time() - started;

		g_assert_cmpint(elapsed, <, 250000);
	}
	clear_result(&result);
	prefs_client_free(client);
	server_stop(&server);
}

static gboolean add_cancel(gpointer data)
{
	g_cancellable_cancel(G_CANCELLABLE(data));
	return G_SOURCE_REMOVE;
}

static void test_async_cancel(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	AsyncResult result;
	GCancellable *cancel;
	gint64 started;

	server_start(&server, session);
	client = prefs_client_new(session);
	set_delay(&server, CMD_CONFIG_GET, 300000);
	cancel = g_cancellable_new();
	init_result(&result);
	started = g_get_monotonic_time();
	prefs_client_config_get_string_async(client, "xmms", "playlist_font",
					     cancel, async_string_done, &result);
	g_timeout_add(20, add_cancel, cancel);
	pump_until(&result.done, 1, 1000);
	g_assert_nonnull(result.error);
	g_assert_cmpint(result.error->code, ==, PREFS_CLIENT_ERROR_CANCELLED);
	{
		gint64 elapsed = g_get_monotonic_time() - started;

		g_assert_cmpint(elapsed, <, 250000);
	}
	clear_result(&result);
	g_object_unref(cancel);
	prefs_client_free(client);
	server_stop(&server);
}

static void test_async_disconnect_vs_duplicate(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *first;
	PrefsClient *second;
	PrefsClient *missing;
	AsyncResult duplicate;
	AsyncResult disconnected;

	server_start(&server, session);
	first = prefs_client_new(session);
	second = prefs_client_new(session);
	missing = prefs_client_new(session + 1);
	g_assert_true(prefs_client_register(first, "preferences"));
	init_result(&duplicate);
	prefs_client_register_async(second, "preferences", NULL,
				    async_register_done, &duplicate);
	pump_until(&duplicate.done, 1, 1000);
	g_assert_nonnull(duplicate.error);
	g_assert_cmpint(duplicate.error->code, ==,
			PREFS_CLIENT_ERROR_DUPLICATE);
	g_assert_true(duplicate.on_owner);
	init_result(&disconnected);
	prefs_client_register_async(missing, "preferences", NULL,
				    async_register_done, &disconnected);
	pump_until(&disconnected.done, 1, 1000);
	g_assert_nonnull(disconnected.error);
	g_assert_cmpint(disconnected.error->code, ==,
			PREFS_CLIENT_ERROR_DISCONNECTED);
	g_assert_true(disconnected.on_owner);
	g_assert_cmpint(duplicate.error->code, !=,
			disconnected.error->code);
	clear_result(&duplicate);
	clear_result(&disconnected);
	prefs_client_free(first);
	prefs_client_free(second);
	prefs_client_free(missing);
	server_stop(&server);
}

static void test_async_plugin_commands(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	AsyncResult result;

	server_start(&server, session);
	client = prefs_client_new(session);
	init_result(&result);
	prefs_client_list_plugins_async(client, XMMS_CTRL_PLUGIN_INPUT,
				       NULL, async_list_done, &result);
	pump_until(&result.done, 1, 1000);
	g_assert_null(result.error);
	g_assert_cmpstr(result.value, ==, "2");
	clear_result(&result);
	init_result(&result);
	prefs_client_set_plugin_enabled_async(client, XMMS_CTRL_PLUGIN_VIS, 3,
					      FALSE, NULL,
					      async_action_done, &result);
	prefs_client_plugin_configure_async(client, XMMS_CTRL_PLUGIN_INPUT,
					    2, NULL,
					    async_action_done, &result);
	prefs_client_plugin_about_async(client, XMMS_CTRL_PLUGIN_GENERAL, 4,
					NULL, async_action_done, &result);
	prefs_client_select_output_async(client, 5, NULL,
					 async_action_done, &result);
	pump_until(&result.done, 4, 2000);
	g_assert_null(result.error);
	clear_result(&result);
	prefs_client_free(client);
	server_stop(&server);
	g_assert_cmpint(server.enable_calls, ==, 1);
	g_assert_cmpint(server.configure_calls, ==, 1);
	g_assert_cmpint(server.about_calls, ==, 1);
	g_assert_cmpint(server.output_calls, ==, 1);
}

static void test_async_baseline_skip(void)
{
	FakeServer server;
	gint session = new_session();
	PrefsClient *client;
	AsyncResult result;

	server_start(&server, session);
	client = prefs_client_new(session);
	prefs_client_config_baseline_set(client, "xmms", "playlist_font",
					 "fixed");
	init_result(&result);
	prefs_client_config_set_string_async(client, "xmms", "playlist_font",
					     "fixed", NULL,
					     async_action_done, &result);
	pump_until(&result.done, 1, 1000);
	g_assert_null(result.error);
	g_assert_cmpint(server.config_set_calls, ==, 0);
	clear_result(&result);
	init_result(&result);
	prefs_client_config_set_string_async(client, "xmms", "playlist_font",
					     "changed", NULL,
					     async_action_done, &result);
	pump_until(&result.done, 1, 1000);
	g_assert_null(result.error);
	g_assert_cmpint(server.config_set_calls, ==, 1);
	clear_result(&result);
	prefs_client_free(client);
	server_stop(&server);
}

int main(int argc, char **argv)
{
	signal(SIGPIPE, SIG_IGN);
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
	g_test_add_func("/prefsclient/async-main-context",
			test_async_main_context);
	g_test_add_func("/prefsclient/async-timeout", test_async_timeout);
	g_test_add_func("/prefsclient/async-cancel", test_async_cancel);
	g_test_add_func("/prefsclient/async-disconnect-duplicate",
			test_async_disconnect_vs_duplicate);
	g_test_add_func("/prefsclient/async-plugin-commands",
			test_async_plugin_commands);
	g_test_add_func("/prefsclient/async-baseline-skip",
			test_async_baseline_skip);
	return g_test_run();
}
