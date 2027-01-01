#include "prefs-fake-server.h"

#include "../libxmms/ctrlproto.h"

#include <string.h>
#include <sys/socket.h>

static gboolean send_status(gint fd, gboolean ok)
{
	guint16 status[2] = { ok ? 1 : 0, 0 };

	return xmms_ctrl_send_reply(fd, status, sizeof (status));
}

gboolean prefs_fake_server_handle_apply(PrefsFakeServer *fake, gint fd,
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
			if (!fake->drop_apply_changes &&
			    (fake->drop_apply_changes_from <= 0 ||
			     i < (guint32) fake->drop_apply_changes_from))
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
		while (!fake->apply_reply_released && !fake->stop &&
		       !fake->apply_reply_closed)
		{
			gint64 wake = g_get_monotonic_time() +
				      5 * G_TIME_SPAN_MILLISECOND;
			gchar byte;

			if (recv(fd, &byte, 1,
				 MSG_PEEK | MSG_DONTWAIT) == 0)
			{
				fake->apply_reply_closed = TRUE;
				g_cond_broadcast(&fake->cond);
				break;
			}
			g_cond_wait_until(&fake->cond, &fake->lock, wake);
		}
	}
	if (offset != length || fake->refuse_sets)
	{
		g_byte_array_free(payload, TRUE);
		return send_status(fd, FALSE);
	}
	if (fake->drop_apply_reply ||
	    (held && fake->apply_reply_closed))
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
	if (fake->drop_apply_reply_body)
	{
		ServerPktHeader hdr;

		memset(&hdr, 0, sizeof (hdr));
		hdr.version = XMMS_PROTOCOL_VERSION;
		hdr.data_length = payload->len;
		xmms_ctrl_write_all_tolerate_peer_close(fd, &hdr, sizeof (hdr));
	}
	else
		xmms_ctrl_send_reply(fd, payload->data, payload->len);
	g_byte_array_free(payload, TRUE);
	return TRUE;
}
