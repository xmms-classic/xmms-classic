#include "prefs-fake-server.h"

#include "../libxmms/ctrlproto.h"

#include <string.h>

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
	guint32 reply_magic = XMMS_CTRL_CONFIG_SNAPSHOT_MAGIC;
	guint32 reply_count = 0;
	GHashTable *seen;

	if (fake->legacy_batch)
		return send_status(fd, FALSE);
	fake->config_snapshot_calls++;
	if (!data || length < sizeof (magic) + sizeof (count))
		return send_status(fd, FALSE);
	memcpy(&magic, data, sizeof (magic));
	memcpy(&count, (const guint8 *) data + sizeof (magic), sizeof (count));
	if (magic != XMMS_CTRL_CONFIG_SNAPSHOT_MAGIC ||
	    count > XMMS_CTRL_MAX_PAYLOAD / 8)
		return send_status(fd, FALSE);
	seen = g_hash_table_new(g_str_hash, g_str_equal);
	payload = g_byte_array_new();
	g_byte_array_append(payload, (const guint8 *) &reply_magic,
			    sizeof (reply_magic));
	g_byte_array_append(payload, (const guint8 *) &reply_count,
			    sizeof (reply_count));
	offset = sizeof (magic) + sizeof (count);
	for (i = 0; i < count; i++)
	{
		const gchar *section;
		const gchar *key;
		const gchar *nul;
		const gchar *value;
		XmmsCtrlConfigSnapshotEntry entry;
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
		entry.key_length = (guint32) strlen(key) + 1;
		entry.value_length = found ?
			(guint32) strlen(value) + 1 : 0;
		entry.found = found ? 1 : 0;
		entry.reserved = 0;
		g_byte_array_append(payload, (const guint8 *) &entry,
				    sizeof (entry));
		g_byte_array_append(payload, (const guint8 *) key,
				    entry.key_length);
		if (found)
			g_byte_array_append(payload, (const guint8 *) value,
					    entry.value_length);
		reply_count++;
	}
	memcpy(payload->data + sizeof (reply_magic), &reply_count,
	       sizeof (reply_count));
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
	payload = g_byte_array_new();
	g_byte_array_append(payload, (const guint8 *) &magic, sizeof (magic));
	g_byte_array_append(payload, (const guint8 *) &count, sizeof (count));
	if (length >= sizeof (XmmsCtrlCategoryRequest))
	{
		XmmsCtrlCategoryRequest request;

		memcpy(&request, data, sizeof (request));
		fake->list_calls++;
		append_category_plugins(payload, fake, request.category, &count);
	}
	memcpy(payload->data + sizeof (magic), &count, sizeof (count));
	xmms_ctrl_send_reply(fd, payload->data, payload->len);
	g_byte_array_free(payload, TRUE);
	return TRUE;
}

static gboolean handle_plugin_batch(PrefsFakeServer *fake, gint fd,
				    gpointer data, guint32 length)
{
	GByteArray *payload;
	guint32 magic = XMMS_CTRL_PLUGIN_IDENTITIES_MAGIC;
	guint32 count = 0;
	guint32 request_count;
	guint32 i;

	if (fake->legacy_batch || fake->legacy_lists)
		return send_status(fd, FALSE);
	fake->plugin_batch_calls++;
	payload = g_byte_array_new();
	g_byte_array_append(payload, (const guint8 *) &magic, sizeof (magic));
	g_byte_array_append(payload, (const guint8 *) &count, sizeof (count));
	if (data && length > 0 &&
	    length % sizeof (XmmsCtrlCategoryRequest) == 0)
	{
		request_count = length / sizeof (XmmsCtrlCategoryRequest);
		if (request_count <= XMMS_CTRL_PLUGIN_BATCH_MAX)
		{
			for (i = 0; i < request_count; i++)
			{
				XmmsCtrlCategoryRequest request;

				memcpy(&request,
				       (const guint8 *) data +
				       i * sizeof (XmmsCtrlCategoryRequest),
				       sizeof (request));
				fake->list_calls++;
				append_category_plugins(payload, fake,
							request.category,
							&count);
			}
		}
	}
	memcpy(payload->data + sizeof (magic), &count, sizeof (count));
	xmms_ctrl_send_reply(fd, payload->data, payload->len);
	g_byte_array_free(payload, TRUE);
	return TRUE;
}

static gboolean handle_identity_state(PrefsFakeServer *fake, gint fd,
				      gpointer data, guint32 length)
{
	XmmsCtrlPluginIdentityState state;
	const gchar *identity;
	guint32 offset = sizeof (state);

	if (!data || length <= offset)
		return send_status(fd, FALSE);
	memcpy(&state, data, sizeof (state));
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
	guint32 offset = sizeof (ref);

	if (!data || length <= offset)
		return send_status(fd, FALSE);
	memcpy(&ref, data, sizeof (ref));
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

gboolean prefs_fake_server_handle_batch(PrefsFakeServer *fake, gint fd,
					guint16 command, gpointer data, guint32 length)
{
	switch (command)
	{
	case CMD_CONFIG_SNAPSHOT:
		return handle_config_snapshot(fake, fd, data, length);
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
