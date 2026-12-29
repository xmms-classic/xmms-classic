/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "test-two-core-launch-support.h"
#include "../libxmms/xmmsctrl_internal.h"
#include "../libxmms/ctrlproto.h"
#include "../libxmms/ctrlproto_batch.h"

#define CONFIG_WAIT_ATTEMPTS 500
#define CONFIG_WAIT_DELAY_US 20000

static GByteArray *config_payload(const gchar *section, const gchar *key,
				  const gchar *value)
{
	GByteArray *payload = g_byte_array_new();

	g_byte_array_append(payload, (const guint8 *) section,
			    strlen(section) + 1);
	g_byte_array_append(payload, (const guint8 *) key, strlen(key) + 1);
	if (value)
		g_byte_array_append(payload, (const guint8 *) value,
				    strlen(value) + 1);
	return payload;
}

void two_core_config_set(gint session, const gchar *section, const gchar *key,
			 const gchar *value)
{
	GByteArray *payload = config_payload(section, key, value);
	gpointer reply = NULL;
	guint32 length = 0;

	g_assert_true(xmms_ctrl_client_request(session, CMD_CONFIG_SET,
					       payload->data, payload->len,
					       &reply, &length));
	g_assert_nonnull(reply);
	g_assert_cmpuint(length, ==, sizeof (XmmsCtrlStatus));
	g_assert_cmpuint(((XmmsCtrlStatus *) reply)->ok, ==, 1);
	g_free(reply);
	g_byte_array_free(payload, TRUE);
}

gchar *two_core_config_get(gint session, const gchar *section,
			   const gchar *key)
{
	GByteArray *payload = config_payload(section, key, NULL);
	gpointer reply = NULL;
	guint32 length = 0;

	g_assert_true(xmms_ctrl_client_request(session, CMD_CONFIG_GET,
					       payload->data, payload->len,
					       &reply, &length));
	g_assert_nonnull(reply);
	g_assert_cmpuint(length, >, sizeof (XmmsCtrlConfigReply));
	g_assert_cmpuint(((XmmsCtrlConfigReply *) reply)->found, ==, 1);
	{
		gchar *value = g_strdup((const gchar *) reply +
					sizeof (XmmsCtrlConfigReply));

		g_free(reply);
		g_byte_array_free(payload, TRUE);
		return value;
	}
}

guint32 two_core_config_apply(gint session, const gchar *section,
			      const gchar *key, const gchar *baseline,
			      const gchar *value, gchar **current_out)
{
	GByteArray *payload = g_byte_array_new();
	guint8 header[XMMS_CTRL_CONFIG_APPLY_HEADER_SIZE];
	guint8 edit[XMMS_CTRL_CONFIG_APPLY_EDIT_SIZE];
	guint32 section_len = strlen(section) + 1;
	guint32 key_len = strlen(key) + 1;
	guint32 baseline_len = strlen(baseline) + 1;
	guint32 value_len = strlen(value) + 1;
	gpointer reply = NULL;
	guint32 length = 0;
	guint32 magic = 0, count = 0, status = 0;
	XmmsCtrlConfigApplyEntry entry;
	const gchar *current;
	guint32 offset;

	xmms_ctrl_config_snapshot_header_encode(XMMS_CTRL_CONFIG_APPLY_MAGIC,
						1, header);
	g_byte_array_append(payload, header, sizeof (header));
	xmms_ctrl_config_apply_edit_encode(section_len, key_len, baseline_len,
					   value_len, edit);
	g_byte_array_append(payload, edit, sizeof (edit));
	g_byte_array_append(payload, (const guint8 *) section, section_len);
	g_byte_array_append(payload, (const guint8 *) key, key_len);
	g_byte_array_append(payload, (const guint8 *) baseline, baseline_len);
	g_byte_array_append(payload, (const guint8 *) value, value_len);
	g_assert_true(xmms_ctrl_client_request(session, CMD_CONFIG_APPLY,
					       payload->data, payload->len,
					       &reply, &length));
	g_assert_nonnull(reply);
	g_assert_cmpuint(length, >=, XMMS_CTRL_CONFIG_APPLY_HEADER_SIZE +
			 XMMS_CTRL_CONFIG_APPLY_ENTRY_SIZE);
	g_assert_true(xmms_ctrl_config_snapshot_header_decode(
		reply, XMMS_CTRL_CONFIG_APPLY_HEADER_SIZE, &magic, &count));
	g_assert_cmpuint(magic, ==, XMMS_CTRL_CONFIG_APPLY_MAGIC);
	g_assert_cmpuint(count, ==, 1);
	offset = XMMS_CTRL_CONFIG_APPLY_HEADER_SIZE;
	{
		gboolean decoded = xmms_ctrl_config_apply_entry_decode(
			(const guint8 *) reply + offset,
			XMMS_CTRL_CONFIG_APPLY_ENTRY_SIZE, &entry);

		g_assert_true(decoded);
	}
	offset += XMMS_CTRL_CONFIG_APPLY_ENTRY_SIZE;
	status = entry.status;
	if (current_out)
	{
		g_assert_cmpuint(length, >=, offset + entry.key_length +
				 entry.value_length);
		current = (const gchar *) reply + offset + entry.key_length;
		*current_out = g_strdup(current);
	}
	g_free(reply);
	g_byte_array_free(payload, TRUE);
	return status;
}

void two_core_wait_config(gint session, const gchar *key,
			  const gchar *expected)
{
	for (guint attempt = 0; attempt < CONFIG_WAIT_ATTEMPTS; attempt++)
	{
		gchar *value = two_core_config_get(session, "xmms", key);

		if (g_strcmp0(value, expected) == 0)
		{
			g_free(value);
			return;
		}
		g_free(value);
		g_usleep(CONFIG_WAIT_DELAY_US);
	}
	{
		gchar *value = two_core_config_get(session, "xmms", key);

		g_assert_cmpstr(value, ==, expected);
		g_free(value);
	}
}

