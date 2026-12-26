#include "prefs_client.h"

#include "libxmms/ctrlproto.h"
#include "libxmms/trace.h"
#include "libxmms/xmmsctrl.h"

#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct
{
	gchar *value;
	gboolean trusted;
} PrefsBaseline;

struct PrefsClient
{
	gint session;
	gint hold_fd;
	GHashTable *baseline;
};

static gchar *config_identity(const gchar *section, const gchar *key)
{
	return g_strconcat(section, "\x1f", key, NULL);
}

static void baseline_free(gpointer data)
{
	PrefsBaseline *entry = data;

	if (!entry)
		return;
	g_free(entry->value);
	g_free(entry);
}

static gboolean control_request(PrefsClient *client, guint16 command,
				const void *argument, guint32 length,
				gpointer *reply, guint32 *reply_length,
				gint *keep_fd)
{
	ServerPktHeader header;
	gpointer data = NULL;
	gint64 started;
	gint fd;
	gboolean sent;

	if (!client || client->session < 0)
		return FALSE;
	started = g_get_monotonic_time();
	fd = xmms_connect_to_session(client->session);
	if (fd == -1)
		return FALSE;
	/* Control-client commands send one reply and no trailing ack. */
	sent = xmms_ctrl_send_request(fd, command, argument, length);
	if (sent && xmms_trace_enabled())
	{
		gchar detail[32];

		g_snprintf(detail, sizeof (detail), "cmd=%u", command);
		xmms_trace_stage("ipc.request.sent", detail);
	}
	if (!sent || !xmms_ctrl_recv_reply(fd, &header, &data))
	{
		close(fd);
		return FALSE;
	}
	if (xmms_trace_enabled())
	{
		gchar detail[64];

		g_snprintf(detail, sizeof (detail),
			   "cmd=%u bytes=%u waited_us=%" G_GINT64_FORMAT,
			   command, header.data_length,
			   g_get_monotonic_time() - started);
		xmms_trace_stage("ipc.request.done", detail);
	}
	if (keep_fd)
		*keep_fd = fd;
	else
		close(fd);
	if (reply)
	{
		*reply = data;
		if (reply_length)
			*reply_length = header.data_length;
	}
	else
		g_free(data);
	return TRUE;
}

static gboolean client_request(PrefsClient *client, guint16 command,
			const void *argument, guint32 length,
			gpointer *reply, guint32 *reply_length)
{
	return control_request(client, command, argument, length, reply,
			       reply_length, NULL);
}

static gboolean status_ok(gconstpointer data, guint32 length)
{
	XmmsCtrlStatus status;

	if (!data || length < sizeof (status))
		return FALSE;
	memcpy(&status, data, sizeof (status));
	return status.ok != 0;
}

static gboolean send_status(PrefsClient *client, guint16 command,
			    const void *argument, guint32 length)
{
	gpointer reply = NULL;
	guint32 reply_length = 0;
	gboolean ok;

	if (!client_request(client, command, argument, length, &reply, &reply_length))
		return FALSE;
	ok = status_ok(reply, reply_length);
	g_free(reply);
	return ok;
}

static gboolean append_string(GByteArray *array, const gchar *value)
{
	if (!value)
		return FALSE;
	g_byte_array_append(array, (const guint8 *) value, strlen(value) + 1);
	return TRUE;
}

PrefsClient *prefs_client_new(gint session)
{
	PrefsClient *client = g_new0(PrefsClient, 1);

	client->session = session;
	client->hold_fd = -1;
	client->baseline = g_hash_table_new_full(g_str_hash, g_str_equal,
						 g_free, baseline_free);
	return client;
}

void prefs_client_free(PrefsClient *client)
{
	if (!client)
		return;
	if (client->hold_fd >= 0)
		close(client->hold_fd);
	g_hash_table_destroy(client->baseline);
	g_free(client);
}

gboolean prefs_client_register(PrefsClient *client, const gchar *identity)
{
	gpointer reply = NULL;
	guint32 reply_length = 0;
	gint fd = -1;
	gint64 started;
	gboolean accepted;

	if (!client || client->hold_fd >= 0 || !identity)
		return FALSE;
	started = g_get_monotonic_time();
	if (!control_request(client, CMD_CLIENT_REGISTER, identity,
			     strlen(identity) + 1, &reply, &reply_length, &fd))
		return FALSE;
	accepted = status_ok(reply, reply_length);
	g_free(reply);
	if (xmms_trace_enabled())
	{
		gchar detail[64];

		g_snprintf(detail, sizeof (detail),
			   "accepted=%d waited_us=%" G_GINT64_FORMAT,
			   accepted, g_get_monotonic_time() - started);
		xmms_trace_stage("ipc.register", detail);
	}
	if (!accepted)
	{
		close(fd);
		return FALSE;
	}
	/* Keep this fd open; the core closes it when the player exits. */
	client->hold_fd = fd;
	return TRUE;
}

gboolean prefs_client_connected(const PrefsClient *client)
{
	return client && client->hold_fd >= 0;
}

gint prefs_client_hold_fd(const PrefsClient *client)
{
	return client ? client->hold_fd : -1;
}

GPtrArray *prefs_client_list_plugins(PrefsClient *client, guint16 category)
{
	XmmsCtrlCategoryRequest request_data = { category, 0 };
	GPtrArray *plugins;
	gpointer reply = NULL;
	guint32 reply_length = 0;
	guint32 count;
	guint32 offset = sizeof (count);
	guint32 i;

	if (!client_request(client, CMD_PLUGIN_LIST, &request_data,
		     sizeof (request_data), &reply, &reply_length) ||
	    !reply || reply_length < sizeof (count))
	{
		g_free(reply);
		return NULL;
	}
	memcpy(&count, reply, sizeof (count));
	plugins = g_ptr_array_new_with_free_func(prefs_plugin_entry_free);
	for (i = 0; i < count; i++)
	{
		XmmsCtrlPluginEntry wire;
		PrefsPluginEntry *entry;

		if (reply_length - offset < sizeof (wire))
			break;
		memcpy(&wire, (guint8 *) reply + offset, sizeof (wire));
		offset += sizeof (wire);
		if (wire.description_length == 0 ||
		    reply_length - offset < wire.description_length)
			break;
		entry = g_new0(PrefsPluginEntry, 1);
		entry->index = wire.index;
		entry->category = wire.category;
		entry->flags = wire.flags;
		entry->description =
			g_strndup((gchar *) reply + offset,
				  wire.description_length - 1);
		offset += wire.description_length;
		g_ptr_array_add(plugins, entry);
	}
	g_free(reply);
	return plugins;
}

void prefs_plugin_entry_free(gpointer data)
{
	PrefsPluginEntry *entry = data;

	if (!entry)
		return;
	g_free(entry->description);
	g_free(entry);
}

gboolean prefs_client_set_plugin_enabled(PrefsClient *client, guint16 category,
					 guint16 index, gboolean enabled)
{
	XmmsCtrlPluginState state = { category, index, enabled ? 1 : 0, 0 };

	return send_status(client, CMD_PLUGIN_SET_ENABLED, &state,
			   sizeof (state));
}

gboolean prefs_client_plugin_configure(PrefsClient *client, guint16 category,
				       guint16 index)
{
	XmmsCtrlPluginRef ref = { category, index };

	return send_status(client, CMD_PLUGIN_CONFIGURE, &ref, sizeof (ref));
}

gboolean prefs_client_plugin_about(PrefsClient *client, guint16 category,
				   guint16 index)
{
	XmmsCtrlPluginRef ref = { category, index };

	return send_status(client, CMD_PLUGIN_ABOUT, &ref, sizeof (ref));
}

gboolean prefs_client_select_output(PrefsClient *client, guint16 index)
{
	XmmsCtrlOutputSelect select = { index, 0 };

	return send_status(client, CMD_OUTPUT_SELECT, &select, sizeof (select));
}

void prefs_client_config_baseline_set(PrefsClient *client,
				      const gchar *section,
				      const gchar *key,
				      const gchar *value,
				      gboolean trusted)
{
	PrefsBaseline *entry;
	gchar *identity;

	if (!client || !section || !key)
		return;
	identity = config_identity(section, key);
	if (!value)
	{
		g_hash_table_remove(client->baseline, identity);
		g_free(identity);
		return;
	}
	entry = g_new0(PrefsBaseline, 1);
	entry->value = g_strdup(value);
	entry->trusted = trusted;
	g_hash_table_replace(client->baseline, identity, entry);
}

void prefs_client_config_baseline_set_bool(PrefsClient *client,
					   const gchar *section,
					   const gchar *key,
					   gboolean value)
{
	prefs_client_config_baseline_set(client, section, key,
					 value ? "TRUE" : "FALSE", TRUE);
}

void prefs_client_config_baseline_set_int(PrefsClient *client,
					  const gchar *section,
					  const gchar *key,
					  gint value)
{
	gchar *text = g_strdup_printf("%d", value);

	prefs_client_config_baseline_set(client, section, key, text, TRUE);
	g_free(text);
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
	if (client_request(client, CMD_CONFIG_GET, request_data->data,
		    request_data->len, &reply, &reply_length) &&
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
						 *value, TRUE);
	g_free(reply);
	g_byte_array_free(request_data, TRUE);
	return found;
}

gboolean prefs_client_config_set_string(PrefsClient *client,
					const gchar *section,
					const gchar *key, const gchar *value)
{
	GByteArray *request_data;
	PrefsBaseline *entry;
	gchar *identity;
	gboolean ok;

	if (!client || !section || !key || !value)
		return FALSE;
	identity = config_identity(section, key);
	entry = g_hash_table_lookup(client->baseline, identity);
	if (entry && g_strcmp0(entry->value, value) == 0)
	{
		g_free(identity);
		return TRUE;
	}
	request_data = g_byte_array_new();
	if (!append_string(request_data, section) ||
	    !append_string(request_data, key) ||
	    !append_string(request_data, value))
	{
		g_byte_array_free(request_data, TRUE);
		g_free(identity);
		return FALSE;
	}
	ok = send_status(client, CMD_CONFIG_SET, request_data->data,
			 request_data->len);
	g_byte_array_free(request_data, TRUE);
	if (ok)
		prefs_client_config_baseline_set(client, section, key,
						 value, TRUE);
	g_free(identity);
	return ok;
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
