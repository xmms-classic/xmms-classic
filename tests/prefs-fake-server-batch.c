#include "prefs-fake-server.h"

#include "../libxmms/ctrlproto.h"

#include <string.h>
#include <sys/socket.h>

static gboolean send_status(gint fd, gboolean ok)
{
	guint16 status[2] = { ok ? 1 : 0, 0 };

	return xmms_ctrl_send_reply(fd, status, sizeof (status));
}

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

static void append_category_plugins(GByteArray *payload,
				    PrefsFakeServer *fake, guint16 category,
				    guint32 *count)
{
	guint16 flags = PREFS_FAKE_PLUGIN_ENABLED |
			PREFS_FAKE_PLUGIN_SELECTED |
			PREFS_FAKE_PLUGIN_CONFIGURABLE |
			PREFS_FAKE_PLUGIN_ABOUTABLE;

	if (category == XMMS_CTRL_PLUGIN_OUTPUT)
	{
		guint16 output_flags = PREFS_FAKE_PLUGIN_CONFIGURABLE |
				       PREFS_FAKE_PLUGIN_ABOUTABLE;

		append_identity(payload, 0, category,
				output_flags |
				(fake->selected_output == 0 ?
				 PREFS_FAKE_PLUGIN_SELECTED : 0),
				"a.so", "Output A   [a.so]");
		append_identity(payload, 1, category,
				output_flags |
				(fake->selected_output == 1 ?
				 PREFS_FAKE_PLUGIN_SELECTED : 0),
				"b.so", "Output B   [b.so]");
		*count += 2;
	}
	else
	{
		append_identity(payload, 0, category, flags, "only.so",
				"Only   [only.so]");
		(*count)++;
	}
}

static gboolean handle_config_snapshot(PrefsFakeServer *fake, gint fd,
				       gpointer data, guint32 length)
{
	GByteArray *payload;
	guint32 magic;
	guint32 count;
	guint32 offset;
	guint32 i;
	guint32 reply_count = 0;
	GHashTable *seen;

	if (fake->legacy_batch)
		return send_status(fd, FALSE);
	fake->config_snapshot_calls++;
	if (!data || length < XMMS_CTRL_CONFIG_SNAPSHOT_HEADER_SIZE ||
	    !xmms_ctrl_config_snapshot_header_decode(
		    data, XMMS_CTRL_CONFIG_SNAPSHOT_HEADER_SIZE, &magic,
		    &count))
		return send_status(fd, FALSE);
	if (magic != XMMS_CTRL_CONFIG_SNAPSHOT_MAGIC ||
	    count > XMMS_CTRL_MAX_PAYLOAD / 8)
		return send_status(fd, FALSE);
	seen = g_hash_table_new(g_str_hash, g_str_equal);
	payload = g_byte_array_new();
	append_snapshot_header(payload, XMMS_CTRL_CONFIG_SNAPSHOT_MAGIC,
			       fake->malformed_snapshot ? count : 0);
	offset = XMMS_CTRL_CONFIG_SNAPSHOT_HEADER_SIZE;
	for (i = 0; i < count; i++)
	{
		const gchar *section;
		const gchar *key;
		const gchar *nul;
		const gchar *value;
		XmmsCtrlConfigSnapshotEntry entry;
		guint8 encoded[XMMS_CTRL_CONFIG_SNAPSHOT_ENTRY_SIZE];
		gboolean found = TRUE;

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
		fake->snapshot_key_count++;
		if (strcmp(key, "mouse_wheel_change") == 0)
			fake->mouse_snapshot_reads++;
		if (g_hash_table_contains(seen, key))
			fake->duplicate_snapshot_keys++;
		else
			g_hash_table_add(seen, (gpointer) key);
		if (fake->missing_key &&
		    strcmp(fake->missing_key, key) == 0)
			found = FALSE;
		value = found ? g_hash_table_lookup(fake->values, key) : NULL;
		if (found && !value)
		{
			value = "FALSE";
			g_hash_table_replace(fake->values, g_strdup(key),
					     g_strdup(value));
		}
		if (fake->malformed_snapshot && i == 0)
		{
			value = "partial-bad";
			found = TRUE;
		}
		entry.key_length = (guint32) strlen(key) + 1;
		entry.value_length = found ?
			(guint32) strlen(value) + 1 : 0;
		entry.found = found ? 1 : 0;
		entry.reserved = 0;
		xmms_ctrl_config_snapshot_entry_encode(&entry, encoded);
		g_byte_array_append(payload, encoded, sizeof (encoded));
		g_byte_array_append(payload, (const guint8 *) key,
				    entry.key_length);
		if (found)
			g_byte_array_append(payload, (const guint8 *) value,
					    entry.value_length);
		reply_count++;
		if (fake->malformed_snapshot)
			break;
	}
	if (!fake->malformed_snapshot)
	{
		guint8 header[XMMS_CTRL_CONFIG_SNAPSHOT_HEADER_SIZE];

		xmms_ctrl_config_snapshot_header_encode(
			XMMS_CTRL_CONFIG_SNAPSHOT_MAGIC, reply_count, header);
		memcpy(payload->data, header, sizeof (header));
	}
	xmms_ctrl_send_reply(fd, payload->data, payload->len);
	g_hash_table_destroy(seen);
	g_byte_array_free(payload, TRUE);
	return TRUE;
}

static gboolean handle_plugin_list_identities(PrefsFakeServer *fake, gint fd,
					      gpointer data, guint32 length)
{
	GByteArray *payload;
	guint32 magic = XMMS_CTRL_PLUGIN_IDENTITIES_MAGIC;
	guint32 count = 0;

	if (fake->legacy_lists || fake->legacy_batch)
		return send_status(fd, FALSE);
	{
		guint8 header[XMMS_CTRL_CONFIG_SNAPSHOT_HEADER_SIZE];

		payload = g_byte_array_new();
		xmms_ctrl_config_snapshot_header_encode(
			XMMS_CTRL_PLUGIN_IDENTITIES_MAGIC, count, header);
		g_byte_array_append(payload, header, sizeof (header));
	}
	if (length >= XMMS_CTRL_CATEGORY_REQUEST_SIZE)
	{
		XmmsCtrlCategoryRequest request;

		if (xmms_ctrl_category_request_decode(
			    data, XMMS_CTRL_CATEGORY_REQUEST_SIZE, &request))
		{
			fake->list_calls++;
			append_category_plugins(payload, fake, request.category,
						&count);
		}
	}
	{
		guint8 header[XMMS_CTRL_CONFIG_SNAPSHOT_HEADER_SIZE];

		xmms_ctrl_config_snapshot_header_encode(
			XMMS_CTRL_PLUGIN_IDENTITIES_MAGIC, count, header);
		memcpy(payload->data, header, sizeof (header));
	}
	xmms_ctrl_send_reply(fd, payload->data, payload->len);
	g_byte_array_free(payload, TRUE);
	return TRUE;
}

static gboolean handle_plugin_batch(PrefsFakeServer *fake, gint fd,
				    gpointer data, guint32 length)
{
	const guint8 *bytes = data;
	GByteArray *payload;
	guint8 header[XMMS_CTRL_CONFIG_SNAPSHOT_HEADER_SIZE];
	guint32 magic = XMMS_CTRL_PLUGIN_IDENTITIES_MAGIC;
	guint32 count = 0;
	guint32 request_count;
	guint32 i;

	if (fake->legacy_batch || fake->legacy_lists)
		return send_status(fd, FALSE);
	fake->plugin_batch_calls++;
	payload = g_byte_array_new();
	xmms_ctrl_config_snapshot_header_encode(magic, count, header);
	g_byte_array_append(payload, header, sizeof (header));
	if (bytes && length > 0 &&
	    length % XMMS_CTRL_CATEGORY_REQUEST_SIZE == 0)
	{
		request_count = length / XMMS_CTRL_CATEGORY_REQUEST_SIZE;
		if (request_count <= XMMS_CTRL_PLUGIN_BATCH_MAX)
		{
			for (i = 0; i < request_count; i++)
			{
				XmmsCtrlCategoryRequest request;

				if (!xmms_ctrl_category_request_decode(
					    bytes + i *
					    XMMS_CTRL_CATEGORY_REQUEST_SIZE,
					    XMMS_CTRL_CATEGORY_REQUEST_SIZE,
					    &request))
					continue;
				fake->list_calls++;
				append_category_plugins(payload, fake,
							request.category,
							&count);
			}
		}
	}
	xmms_ctrl_config_snapshot_header_encode(magic, count, header);
	memcpy(payload->data, header, sizeof (header));
	xmms_ctrl_send_reply(fd, payload->data, payload->len);
	g_byte_array_free(payload, TRUE);
	return TRUE;
}

static gboolean handle_identity_state(PrefsFakeServer *fake, gint fd,
				      gpointer data, guint32 length)
{
	XmmsCtrlPluginIdentityState state;
	const gchar *identity;
	guint32 offset = XMMS_CTRL_PLUGIN_IDENTITY_STATE_SIZE;

	if (!data || length <= offset ||
	    !xmms_ctrl_plugin_identity_state_decode(
		    data, XMMS_CTRL_PLUGIN_IDENTITY_STATE_SIZE, &state))
		return send_status(fd, FALSE);
	identity = (const gchar *) data + offset;
	fake->enable_calls++;
	g_free(fake->last_identity);
	fake->last_identity = g_strdup(identity);
	return send_status(fd, !fake->refuse_enable);
}

static gboolean handle_identity_ref(PrefsFakeServer *fake, gint fd,
				    gpointer data, guint32 length, gboolean configure)
{
	XmmsCtrlPluginIdentityRef ref;
	const gchar *identity;
	guint32 offset = XMMS_CTRL_PLUGIN_IDENTITY_REF_SIZE;

	if (!data || length <= offset ||
	    !xmms_ctrl_plugin_identity_ref_decode(
		    data, XMMS_CTRL_PLUGIN_IDENTITY_REF_SIZE, &ref))
		return send_status(fd, FALSE);
	identity = (const gchar *) data + offset;
	if (configure)
		fake->configure_calls++;
	else
		fake->about_calls++;
	g_free(fake->last_identity);
	fake->last_identity = g_strdup(identity);
	return send_status(fd, TRUE);
}

static gboolean handle_output_identity(PrefsFakeServer *fake, gint fd,
				       gpointer data, guint32 length)
{
	const gchar *nul;

	if (!data || length == 0)
		return send_status(fd, FALSE);
	nul = memchr(data, '\0', length);
	if (!nul)
		return send_status(fd, FALSE);
	fake->output_select_calls++;
	g_free(fake->last_identity);
	fake->last_identity = g_strndup(data, (gsize) (nul - (const gchar *) data));
	if (strcmp(fake->last_identity, "a.so") == 0)
		fake->last_output_index = 0;
	else if (strcmp(fake->last_identity, "b.so") == 0)
		fake->last_output_index = 1;
	if (fake->refuse_output)
		return send_status(fd, FALSE);
	if (strcmp(fake->last_identity, "a.so") == 0)
		fake->selected_output = 0;
	else if (strcmp(fake->last_identity, "b.so") == 0)
		fake->selected_output = 1;
	return send_status(fd, TRUE);
}

static gboolean handle_config_apply(PrefsFakeServer *fake, gint fd,
				    gconstpointer data, guint32 length)
{
	const guint8 *bytes = data;
	GByteArray *payload;
	guint8 header[XMMS_CTRL_CONFIG_APPLY_HEADER_SIZE];
	guint32 magic;
	guint32 count = 0;
	guint32 offset = XMMS_CTRL_CONFIG_APPLY_HEADER_SIZE;
	guint32 i;
	gboolean held = FALSE;

	fake->config_apply_calls++;
	if (fake->legacy_batch || !data || length < offset ||
	    !xmms_ctrl_config_snapshot_header_decode(bytes, offset, &magic,
						     &count) ||
	    magic != XMMS_CTRL_CONFIG_APPLY_MAGIC ||
	    count > XMMS_CTRL_CONFIG_APPLY_MAX)
		return send_status(fd, FALSE);
	payload = g_byte_array_new();
	xmms_ctrl_config_snapshot_header_encode(
		XMMS_CTRL_CONFIG_APPLY_MAGIC, count, header);
	g_byte_array_append(payload, header, sizeof (header));
	for (i = 0; i < count; i++)
	{
		guint32 section_len, key_len, baseline_len, value_len;
		const gchar *section, *key, *baseline, *value, *previous;
		const gchar *current;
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
		fake->config_apply_edits++;
		fake->config_set_calls++;
		g_free(fake->last_apply_key);
		g_free(fake->last_apply_baseline);
		g_free(fake->last_apply_value);
		fake->last_apply_key = g_strdup(key);
		fake->last_apply_baseline = g_strdup(baseline);
		fake->last_apply_value = g_strdup(value);
		g_free(fake->last_set_key);
		g_free(fake->last_set_value);
		fake->last_set_key = g_strdup(key);
		fake->last_set_value = g_strdup(value);
		previous = g_hash_table_lookup(fake->values, key);
		if (previous && strcmp(previous, baseline) != 0 &&
		    strcmp(previous, value) != 0)
		{
			status = XMMS_CTRL_CONFIG_APPLY_CONFLICT;
			current = previous;
		}
		else
		{
			current = value;
			if (!fake->drop_apply_changes)
			{
				if (!previous || strcmp(previous, value) != 0)
					fake->config_changed_sets++;
				if (!fake->refuse_sets)
					g_hash_table_replace(fake->values,
							     g_strdup(key),
							     g_strdup(value));
			}
		}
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
	if (fake->hold_apply_reply)
	{
		held = TRUE;
		fake->apply_reply_reached = TRUE;
		g_cond_broadcast(&fake->cond);
		while (!fake->apply_reply_released && !fake->stop)
			g_cond_wait(&fake->cond, &fake->lock);
	}
	if (offset != length || fake->refuse_sets)
	{
		g_byte_array_free(payload, TRUE);
		return send_status(fd, FALSE);
	}
	if (fake->drop_apply_reply)
	{
		g_byte_array_free(payload, TRUE);
		return TRUE;
	}
	if (held)
	{
		gchar byte;

		if (recv(fd, &byte, 1, MSG_PEEK | MSG_DONTWAIT) == 0)
		{
			g_byte_array_free(payload, TRUE);
			return TRUE;
		}
	}
	xmms_ctrl_send_reply(fd, payload->data, payload->len);
	g_byte_array_free(payload, TRUE);
	return TRUE;
}

gboolean prefs_fake_server_handle_batch(PrefsFakeServer *fake, gint fd,
					guint16 command, gpointer data, guint32 length)
{
	switch (command)
	{
	case CMD_CONFIG_SNAPSHOT:
		return handle_config_snapshot(fake, fd, data, length);
	case CMD_CONFIG_APPLY:
		return handle_config_apply(fake, fd, data, length);
	case CMD_PLUGIN_LIST_IDENTITIES:
		return handle_plugin_list_identities(fake, fd, data, length);
	case CMD_PLUGIN_LIST_BATCH_IDENTITIES:
		return handle_plugin_batch(fake, fd, data, length);
	case CMD_PLUGIN_SET_ENABLED_IDENTITY:
		return handle_identity_state(fake, fd, data, length);
	case CMD_PLUGIN_CONFIGURE_IDENTITY:
		return handle_identity_ref(fake, fd, data, length, TRUE);
	case CMD_PLUGIN_ABOUT_IDENTITY:
		return handle_identity_ref(fake, fd, data, length, FALSE);
	case CMD_OUTPUT_SELECT_IDENTITY:
		return handle_output_identity(fake, fd, data, length);
	default:
		return FALSE;
	}
}
