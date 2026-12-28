#include "test-prefsclient-support.h"

#include <string.h>

static void append_identity(GByteArray *payload, guint16 index,
			    guint16 category, guint16 flags,
			    const gchar *identity, const gchar *description)
{
	XmmsCtrlPluginIdentityEntry entry;
	guint8 encoded[XMMS_CTRL_PLUGIN_IDENTITY_ENTRY_SIZE];
	gsize identity_length = strlen(identity) + 1;
	gsize description_length = strlen(description) + 1;

	entry.index = index;
	entry.category = category;
	entry.flags = flags;
	entry.identity_length = (guint16) identity_length;
	entry.description_length = (guint16) description_length;
	entry.reserved = 0;
	xmms_ctrl_plugin_identity_entry_encode(&entry, encoded);
	g_byte_array_append(payload, encoded, sizeof (encoded));
	g_byte_array_append(payload, (const guint8 *) identity, identity_length);
	g_byte_array_append(payload, (const guint8 *) description,
			    description_length);
}

static void append_snapshot_header(GByteArray *payload, guint32 magic,
				   guint32 count)
{
	guint8 header[XMMS_CTRL_CONFIG_SNAPSHOT_HEADER_SIZE];

	xmms_ctrl_config_snapshot_header_encode(magic, count, header);
	g_byte_array_append(payload, header, sizeof (header));
}

static void rewrite_snapshot_header(GByteArray *payload, guint32 magic,
				    guint32 count)
{
	guint8 header[XMMS_CTRL_CONFIG_SNAPSHOT_HEADER_SIZE];

	if (payload->len < sizeof (header))
		return;
	xmms_ctrl_config_snapshot_header_encode(magic, count, header);
	memcpy(payload->data, header, sizeof (header));
}

static void append_identity_header(GByteArray *payload, guint32 count)
{
	guint8 header[XMMS_CTRL_CONFIG_SNAPSHOT_HEADER_SIZE];

	xmms_ctrl_config_snapshot_header_encode(
		XMMS_CTRL_PLUGIN_IDENTITIES_MAGIC, count, header);
	g_byte_array_append(payload, header, sizeof (header));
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

	if (server->legacy_batch)
	{
		send_status(fd, FALSE);
		g_byte_array_free(entries, TRUE);
		return;
	}
	server->config_snapshot_calls++;
	if (!data || length < XMMS_CTRL_CONFIG_SNAPSHOT_HEADER_SIZE ||
	    !xmms_ctrl_config_snapshot_header_decode(
		    data, XMMS_CTRL_CONFIG_SNAPSHOT_HEADER_SIZE, &magic,
		    &count))
	{
		xmms_ctrl_send_reply(fd, NULL, 0);
		g_byte_array_free(entries, TRUE);
		return;
	}
	offset = XMMS_CTRL_CONFIG_SNAPSHOT_HEADER_SIZE;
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

		append_snapshot_header(entries,
				       XMMS_CTRL_CONFIG_SNAPSHOT_MAGIC,
				       actual);
		for (i = 0; i < actual; i++)
		{
			const gchar *key = g_ptr_array_index(keys, i);
			gboolean found;
			const gchar *value = fake_value(key, &found);
			XmmsCtrlConfigSnapshotEntry entry;
			guint8 encoded[XMMS_CTRL_CONFIG_SNAPSHOT_ENTRY_SIZE];

			if (server->malformed_snapshot && i == 0)
			{
				value = "partial-bad";
				found = TRUE;
			}
			entry.key_length = (guint32) strlen(key) + 1;
			entry.value_length = found ?
				(guint32) strlen(value) + 1 : 0;
			entry.found = found ? 1 : 0;
			entry.reserved = 0;
			xmms_ctrl_config_snapshot_entry_encode(&entry,
							       encoded);
			g_byte_array_append(entries, encoded,
					    sizeof (encoded));
			g_byte_array_append(entries, (const guint8 *) key,
					    entry.key_length);
			if (found)
				g_byte_array_append(entries,
						    (const guint8 *) value,
						    entry.value_length);
			if (server->malformed_snapshot)
				break;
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
	guint32 count = 0;
	guint32 request_count;
	guint32 i;
	guint16 flags = TEST_PLUGIN_ENABLED_FLAG |
			TEST_PLUGIN_SELECTED_FLAG |
			TEST_PLUGIN_CONFIGURABLE_FLAG |
			TEST_PLUGIN_ABOUTABLE_FLAG;
	const guint8 *bytes = data;

	if (server->legacy_batch || server->legacy_lists)
	{
		send_status(fd, FALSE);
		g_byte_array_free(payload, TRUE);
		return;
	}
	server->batch_list_calls++;
	append_snapshot_header(payload, XMMS_CTRL_PLUGIN_IDENTITIES_MAGIC, 0);
	if (!data || length == 0 ||
	    length % XMMS_CTRL_CATEGORY_REQUEST_SIZE != 0)
	{
		xmms_ctrl_send_reply(fd, payload->data, payload->len);
		g_byte_array_free(payload, TRUE);
		return;
	}
	request_count = length / XMMS_CTRL_CATEGORY_REQUEST_SIZE;
	if (request_count > XMMS_CTRL_PLUGIN_BATCH_MAX)
	{
		xmms_ctrl_send_reply(fd, payload->data, payload->len);
		g_byte_array_free(payload, TRUE);
		return;
	}
	for (i = 0; i < request_count; i++)
	{
		XmmsCtrlCategoryRequest request;

		if (!xmms_ctrl_category_request_decode(
			    bytes + i * XMMS_CTRL_CATEGORY_REQUEST_SIZE,
			    XMMS_CTRL_CATEGORY_REQUEST_SIZE, &request))
			continue;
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
	rewrite_snapshot_header(payload, XMMS_CTRL_PLUGIN_IDENTITIES_MAGIC,
				count);
	xmms_ctrl_send_reply(fd, payload->data, payload->len);
	g_byte_array_free(payload, TRUE);
}

static void handle_plugin_identities(FakeServer *server, gint fd,
				      gconstpointer data, guint32 length)
{
	GByteArray *payload;
	XmmsCtrlCategoryRequest request;
	guint16 category;
	gboolean reverse;

	if (server->legacy_lists ||
	    !data || length < XMMS_CTRL_CATEGORY_REQUEST_SIZE ||
	    !xmms_ctrl_category_request_decode(
		    data, XMMS_CTRL_CATEGORY_REQUEST_SIZE, &request))
	{
		send_status(fd, FALSE);
		return;
	}
	category = request.category;
	payload = g_byte_array_new();
	server->list_calls++;
	server->last_category = category;
	reverse = server->reverse_lists;
	append_identity_header(payload, 2);
	if (reverse)
	{
		append_identity(payload, 0, category,
				TEST_PLUGIN_SELECTED_FLAG |
				(server->list_calls == 1 ?
				 TEST_PLUGIN_ENABLED_FLAG : 0),
				"second.so", "Second   [second.so]");
		append_identity(payload, 1, category,
				TEST_PLUGIN_CONFIGURABLE_FLAG |
				TEST_PLUGIN_ABOUTABLE_FLAG,
				"first.so", "First   [first.so]");
	}
	else
	{
		append_identity(payload, 0, category,
				TEST_PLUGIN_CONFIGURABLE_FLAG |
				TEST_PLUGIN_ABOUTABLE_FLAG,
				"first.so", "First   [first.so]");
		append_identity(payload, 1, category,
				TEST_PLUGIN_SELECTED_FLAG |
				(server->list_calls == 1 ?
				 TEST_PLUGIN_ENABLED_FLAG : 0),
				"second.so", "Second   [second.so]");
	}
	xmms_ctrl_send_reply(fd, payload->data, payload->len);
	g_byte_array_free(payload, TRUE);
}

static void handle_config_apply(FakeServer *server, gint fd,
				gconstpointer data, guint32 length)
{
	const guint8 *bytes = data;
	GByteArray *payload;
	guint32 magic;
	guint32 count = 0;
	guint32 offset = XMMS_CTRL_CONFIG_APPLY_HEADER_SIZE;
	guint32 i;

	server->config_apply_calls++;
	if (!data || length < offset ||
	    !xmms_ctrl_config_snapshot_header_decode(bytes, offset, &magic,
						     &count) ||
	    magic != XMMS_CTRL_CONFIG_APPLY_MAGIC ||
	    count > XMMS_CTRL_CONFIG_APPLY_MAX)
	{
		send_status(fd, FALSE);
		return;
	}
	payload = g_byte_array_new();
	append_snapshot_header(payload, XMMS_CTRL_CONFIG_APPLY_MAGIC, count);
	for (i = 0; i < count; i++)
	{
		guint32 section_len, key_len, baseline_len, value_len;
		const gchar *section, *key, *baseline, *value, *current;
		XmmsCtrlConfigApplyEntry entry;
		guint8 encoded[XMMS_CTRL_CONFIG_APPLY_ENTRY_SIZE];
		guint32 status = XMMS_CTRL_CONFIG_APPLY_OK;

		if (length - offset < XMMS_CTRL_CONFIG_APPLY_EDIT_SIZE ||
		    !xmms_ctrl_config_apply_edit_decode(bytes + offset,
			    XMMS_CTRL_CONFIG_APPLY_EDIT_SIZE, &section_len,
			    &key_len, &baseline_len, &value_len))
			break;
		offset += XMMS_CTRL_CONFIG_APPLY_EDIT_SIZE;
		if (!section_len || !key_len || !baseline_len || !value_len ||
		    section_len > length - offset)
			break;
		section = (const gchar *) bytes + offset;
		offset += section_len;
		if (key_len > length - offset)
			break;
		key = (const gchar *) bytes + offset;
		offset += key_len;
		if (baseline_len > length - offset)
			break;
		baseline = (const gchar *) bytes + offset;
		offset += baseline_len;
		if (value_len > length - offset)
			break;
		value = (const gchar *) bytes + offset;
		offset += value_len;
		if (section[section_len - 1] != '\0' ||
		    key[key_len - 1] != '\0' ||
		    baseline[baseline_len - 1] != '\0' ||
		    value[value_len - 1] != '\0')
			break;
		server->config_apply_edits++;
		g_free(server->last_apply_key);
		g_free(server->last_apply_baseline);
		g_free(server->last_apply_value);
		server->last_apply_key = g_strdup(key);
		server->last_apply_baseline = g_strdup(baseline);
		server->last_apply_value = g_strdup(value);
		if (server->apply_conflict && i == 0)
		{
			status = XMMS_CTRL_CONFIG_APPLY_CONFLICT;
			current = server->apply_current ?
				server->apply_current : "server-value";
		}
		else
			current = value;
		entry.status = status;
		entry.reserved = 0;
		entry.key_length = (guint32) strlen(key) + 1;
		entry.value_length = (guint32) strlen(current) + 1;
		xmms_ctrl_config_apply_entry_encode(&entry, encoded);
		g_byte_array_append(payload, encoded, sizeof (encoded));
		g_byte_array_append(payload, (const guint8 *) key,
				    entry.key_length);
		g_byte_array_append(payload, (const guint8 *) current,
				    entry.value_length);
	}
	if (offset != length || server->refuse_apply || server->legacy_batch)
	{
		g_byte_array_free(payload, TRUE);
		send_status(fd, FALSE);
		return;
	}
	xmms_ctrl_send_reply(fd, payload->data, payload->len);
	g_byte_array_free(payload, TRUE);
}

gboolean test_fake_handle_batch_request(FakeServer *server, gint fd,
					guint16 command, gpointer data,
					guint32 length)
{
	switch (command)
	{
	case CMD_PLUGIN_LIST_IDENTITIES:
		handle_plugin_identities(server, fd, data, length);
		return TRUE;
	case CMD_CONFIG_SNAPSHOT:
		handle_config_snapshot(server, fd, data, length);
		return TRUE;
	case CMD_CONFIG_APPLY:
		handle_config_apply(server, fd, data, length);
		return TRUE;
	case CMD_PLUGIN_LIST_BATCH_IDENTITIES:
		handle_plugin_batch(server, fd, data, length);
		return TRUE;
	default:
		return FALSE;
	}
}
