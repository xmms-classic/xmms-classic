#include "test-prefsclient-support.h"

#include <string.h>

static void append_identity(GByteArray *payload, guint16 index,
			    guint16 category, guint16 flags,
			    const gchar *identity, const gchar *description)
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
	g_byte_array_append(payload, (const guint8 *) identity, identity_length);
	g_byte_array_append(payload, (const guint8 *) description,
			    description_length);
}

static gboolean send_status(gint fd, gboolean ok)
{
	guint16 status[2] = { ok ? 1 : 0, 0 };

	return xmms_ctrl_send_reply(fd, status, sizeof (status));
}

static const gchar *fake_value(const gchar *key, gboolean *found)
{
	*found = TRUE;
	if (strcmp(key, "playlist_font") == 0)
		return "font-x";
	if (strcmp(key, "snap_distance") == 0)
		return "17";
	if (strcmp(key, "eqpreset_default_file") == 0)
		return "dir_default.preset";
	if (strcmp(key, "eqpreset_extension") == 0)
		return "preset";
	*found = FALSE;
	return NULL;
}

static void handle_config_snapshot(FakeServer *server, gint fd,
				   gconstpointer data, guint32 length)
{
	GByteArray *entries = g_byte_array_new();
	guint32 magic;
	guint32 count = 0;
	guint32 offset;
	guint32 i;
	GPtrArray *keys;
	GHashTable *seen;
	guint32 reply_magic = XMMS_CTRL_CONFIG_SNAPSHOT_MAGIC;

	if (server->legacy_batch)
	{
		send_status(fd, FALSE);
		g_byte_array_free(entries, TRUE);
		return;
	}
	server->config_snapshot_calls++;
	if (!data || length < sizeof (magic) + sizeof (count))
	{
		xmms_ctrl_send_reply(fd, NULL, 0);
		g_byte_array_free(entries, TRUE);
		return;
	}
	memcpy(&magic, data, sizeof (magic));
	memcpy(&count, (const guint8 *) data + sizeof (magic), sizeof (count));
	offset = sizeof (magic) + sizeof (count);
	if (magic != XMMS_CTRL_CONFIG_SNAPSHOT_MAGIC ||
	    count > XMMS_CTRL_MAX_PAYLOAD / 8)
	{
		xmms_ctrl_send_reply(fd, NULL, 0);
		g_byte_array_free(entries, TRUE);
		return;
	}
	keys = g_ptr_array_new();
	seen = g_hash_table_new(g_str_hash, g_str_equal);
	for (i = 0; i < count; i++)
	{
		const gchar *section;
		const gchar *key;
		const gchar *nul;

		if (offset >= length)
			break;
		section = (const gchar *) data + offset;
		nul = memchr(section, '\0', length - offset);
		if (!nul)
			break;
		offset += (guint32) (nul - section) + 1;
		if (offset >= length)
			break;
		key = (const gchar *) data + offset;
		nul = memchr(key, '\0', length - offset);
		if (!nul)
			break;
		offset += (guint32) (nul - key) + 1;
		g_ptr_array_add(keys, (gpointer) key);
		server->snapshot_key_count++;
		if (strcmp(key, "mouse_wheel_change") == 0)
			server->mouse_snapshot_reads++;
		if (g_hash_table_contains(seen, key))
			server->duplicate_snapshot_keys++;
		else
			g_hash_table_add(seen, (gpointer) key);
	}
	{
		guint32 actual = keys->len;

		g_byte_array_append(entries, (const guint8 *) &reply_magic,
				    sizeof (reply_magic));
		g_byte_array_append(entries, (const guint8 *) &actual,
				    sizeof (actual));
		for (i = 0; i < actual; i++)
		{
			const gchar *key = g_ptr_array_index(keys, i);
			gboolean found;
			const gchar *value = fake_value(key, &found);
			XmmsCtrlConfigSnapshotEntry entry;

			entry.key_length = (guint32) strlen(key) + 1;
			entry.value_length = found ?
				(guint32) strlen(value) + 1 : 0;
			entry.found = found ? 1 : 0;
			entry.reserved = 0;
			g_byte_array_append(entries, (const guint8 *) &entry,
					    sizeof (entry));
			g_byte_array_append(entries, (const guint8 *) key,
					    entry.key_length);
			if (found)
				g_byte_array_append(entries,
						    (const guint8 *) value,
						    entry.value_length);
		}
		xmms_ctrl_send_reply(fd, entries->data, entries->len);
	}
	g_hash_table_destroy(seen);
	g_ptr_array_free(keys, TRUE);
	g_byte_array_free(entries, TRUE);
}

static void handle_plugin_batch(FakeServer *server, gint fd,
				gconstpointer data, guint32 length)
{
	GByteArray *payload = g_byte_array_new();
	guint32 magic = XMMS_CTRL_PLUGIN_IDENTITIES_MAGIC;
	guint32 count = 0;
	guint32 request_count;
	guint32 i;
	guint16 flags = TEST_PLUGIN_ENABLED_FLAG |
			TEST_PLUGIN_SELECTED_FLAG |
			TEST_PLUGIN_CONFIGURABLE_FLAG |
			TEST_PLUGIN_ABOUTABLE_FLAG;

	if (server->legacy_batch || server->legacy_lists)
	{
		send_status(fd, FALSE);
		g_byte_array_free(payload, TRUE);
		return;
	}
	server->batch_list_calls++;
	if (!data || length == 0 ||
	    length % sizeof (XmmsCtrlCategoryRequest) != 0)
	{
		g_byte_array_append(payload, (const guint8 *) &magic,
				    sizeof (magic));
		g_byte_array_append(payload, (const guint8 *) &count,
				    sizeof (count));
		xmms_ctrl_send_reply(fd, payload->data, payload->len);
		g_byte_array_free(payload, TRUE);
		return;
	}
	request_count = length / sizeof (XmmsCtrlCategoryRequest);
	if (request_count > XMMS_CTRL_PLUGIN_BATCH_MAX)
	{
		g_byte_array_append(payload, (const guint8 *) &magic,
				    sizeof (magic));
		g_byte_array_append(payload, (const guint8 *) &count,
				    sizeof (count));
		xmms_ctrl_send_reply(fd, payload->data, payload->len);
		g_byte_array_free(payload, TRUE);
		return;
	}
	g_byte_array_append(payload, (const guint8 *) &magic, sizeof (magic));
	g_byte_array_append(payload, (const guint8 *) &count, sizeof (count));
	for (i = 0; i < request_count; i++)
	{
		XmmsCtrlCategoryRequest request;

		memcpy(&request, (const guint8 *) data +
		       i * sizeof (XmmsCtrlCategoryRequest), sizeof (request));
		if (server->reverse_lists)
		{
			append_identity(payload, 0, request.category,
					TEST_PLUGIN_SELECTED_FLAG,
					"second.so", "Second   [second.so]");
			append_identity(payload, 1, request.category,
					TEST_PLUGIN_CONFIGURABLE_FLAG |
					TEST_PLUGIN_ABOUTABLE_FLAG,
					"first.so", "First   [first.so]");
		}
		else
		{
			append_identity(payload, 0, request.category,
					TEST_PLUGIN_CONFIGURABLE_FLAG |
					TEST_PLUGIN_ABOUTABLE_FLAG,
					"first.so", "First   [first.so]");
			append_identity(payload, 1, request.category,
					TEST_PLUGIN_SELECTED_FLAG |
					TEST_PLUGIN_ENABLED_FLAG,
					"second.so", "Second   [second.so]");
		}
		count += 2;
	}
	memcpy(payload->data + sizeof (magic), &count, sizeof (count));
	xmms_ctrl_send_reply(fd, payload->data, payload->len);
	g_byte_array_free(payload, TRUE);
}

gboolean test_fake_handle_batch_request(FakeServer *server, gint fd,
					guint16 command, gpointer data,
					guint32 length)
{
	switch (command)
	{
	case CMD_CONFIG_SNAPSHOT:
		handle_config_snapshot(server, fd, data, length);
		return TRUE;
	case CMD_PLUGIN_LIST_BATCH_IDENTITIES:
		handle_plugin_batch(server, fd, data, length);
		return TRUE;
	default:
		return FALSE;
	}
}
