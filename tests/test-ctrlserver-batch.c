#include <string.h>

#include "test-ctrlserver-support.h"

static GByteArray *snapshot_request(const gchar *const *keys, guint n_keys)
{
	GByteArray *payload = g_byte_array_new();
	guint8 header[XMMS_CTRL_CONFIG_SNAPSHOT_HEADER_SIZE];
	guint i;

	xmms_ctrl_config_snapshot_header_encode(
		XMMS_CTRL_CONFIG_SNAPSHOT_MAGIC, n_keys, header);
	g_byte_array_append(payload, header, sizeof (header));
	for (i = 0; i < n_keys; i++)
	{
		const gchar *section = "xmms";

		g_byte_array_append(payload, (const guint8 *) section,
				    strlen(section) + 1);
		g_byte_array_append(payload, (const guint8 *) keys[i],
				    strlen(keys[i]) + 1);
	}
	return payload;
}

static gboolean decode_header(const gpointer reply, guint32 length,
			      guint32 *magic, guint32 *count)
{
	return xmms_ctrl_config_snapshot_header_decode(
		reply, length >= XMMS_CTRL_CONFIG_SNAPSHOT_HEADER_SIZE ?
		XMMS_CTRL_CONFIG_SNAPSHOT_HEADER_SIZE : length, magic, count);
}

static gboolean prefs_status_ok_for_test(gconstpointer reply, guint32 length)
{
	XmmsCtrlStatus status;

	if (!reply || length < sizeof (status))
		return FALSE;
	memcpy(&status, reply, sizeof (status));
	return status.ok != 0;
}

static void test_config_snapshot(void)
{
	FakeBackend fake = { 0 };
	XmmsCtrlBackend backend = fake_backend(&fake);
	XmmsCtrlRegistry *registry = xmms_ctrl_registry_new();
	const gchar *keys[] = { "playlist_font", "snap_distance" };
	GByteArray *request = snapshot_request(keys, G_N_ELEMENTS(keys));
	ServerPktHeader hdr;
	gpointer reply = NULL;
	guint32 magic;
	guint32 count;
	guint32 offset = XMMS_CTRL_CONFIG_SNAPSHOT_HEADER_SIZE;
	guint32 i;
	int sv[2];

	fake.stored_value = g_strdup("font-x");
	g_assert_true(xmms_ctrl_server_handles(CMD_CONFIG_SNAPSHOT));
	g_assert_cmpint(CMD_CONFIG_SNAPSHOT, ==, 86);
	g_assert_cmpmem(request->data, 4, "SCMX", 4);
	g_assert_cmpmem((const guint8 *) request->data + 4, 4,
			"\x02\x00\x00\x00", 4);
	open_pair(sv);
	send_request(sv[0], CMD_CONFIG_SNAPSHOT, request->data, request->len);
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, sv[1]), ==,
			XMMS_CTRL_SERVE_CLOSE);
	recv_reply(sv[0], &hdr, &reply);
	g_assert_cmpuint(hdr.data_length, >, offset);
	g_assert_cmpmem(reply, 4, "SCMX", 4);
	g_assert_cmpmem((const guint8 *) reply + 4, 4,
			"\x02\x00\x00\x00", 4);
	g_assert_true(decode_header(reply, hdr.data_length, &magic, &count));
	g_assert_cmpuint(magic, ==, XMMS_CTRL_CONFIG_SNAPSHOT_MAGIC);
	g_assert_cmpuint(count, ==, 2);
	g_assert_cmpmem((const guint8 *) reply + offset, 4,
			"\x0e\x00\x00\x00", 4);
	g_assert_cmpmem((const guint8 *) reply + offset + 4, 4,
			"\x07\x00\x00\x00", 4);
	g_assert_cmpmem((const guint8 *) reply + offset + 8, 8,
			"\x01\x00\x00\x00\x00\x00\x00\x00", 8);
	for (i = 0; i < count; i++)
	{
		XmmsCtrlConfigSnapshotEntry entry;
		const gchar *key;
		const gchar *value;
		gboolean ok;

		ok = xmms_ctrl_config_snapshot_entry_decode(
			(const guint8 *) reply + offset,
			XMMS_CTRL_CONFIG_SNAPSHOT_ENTRY_SIZE, &entry);
		g_assert_true(ok);
		offset += XMMS_CTRL_CONFIG_SNAPSHOT_ENTRY_SIZE;
		g_assert_cmpuint(entry.found, ==, 1);
		g_assert_cmpuint(entry.reserved, ==, 0);
		key = (const gchar *) reply + offset;
		g_assert_cmpmem(key, entry.key_length, keys[i],
				strlen(keys[i]) + 1);
		offset += entry.key_length;
		value = (const gchar *) reply + offset;
		g_assert_cmpstr(value, ==, "font-x");
		g_assert_cmpuint(entry.value_length, ==,
				 strlen(value) + 1);
		offset += entry.value_length;
	}
	g_assert_cmpuint(offset, ==, hdr.data_length);
	g_assert_cmpstr(fake.enabled_section, ==, "xmms");
	g_assert_cmpstr(fake.enabled_key, ==, "snap_distance");
	g_free(reply);
	g_free(fake.stored_value);
	g_byte_array_free(request, TRUE);
	close_pair(sv);
	xmms_ctrl_registry_free(registry);
}

static void test_config_snapshot_missing_and_invalid(void)
{
	FakeBackend fake = { 0 };
	XmmsCtrlBackend backend = fake_backend(&fake);
	XmmsCtrlRegistry *registry = xmms_ctrl_registry_new();
	const gchar *keys[] = { "playlist_font" };
	GByteArray *request = snapshot_request(keys, G_N_ELEMENTS(keys));
	ServerPktHeader hdr;
	gpointer reply = NULL;
	XmmsCtrlConfigSnapshotEntry entry;
	guint32 count;
	guint32 magic;
	int sv[2];

	open_pair(sv);
	send_request(sv[0], CMD_CONFIG_SNAPSHOT, request->data, request->len);
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, sv[1]), ==,
			XMMS_CTRL_SERVE_CLOSE);
	recv_reply(sv[0], &hdr, &reply);
	g_assert_cmpuint(hdr.data_length, ==,
			 XMMS_CTRL_CONFIG_SNAPSHOT_HEADER_SIZE +
			 XMMS_CTRL_CONFIG_SNAPSHOT_ENTRY_SIZE +
			 strlen("playlist_font") + 1);
	g_assert_true(decode_header(reply, hdr.data_length, &magic, &count));
	g_assert_cmpuint(count, ==, 1);
	{
		gboolean ok = xmms_ctrl_config_snapshot_entry_decode(
			(const guint8 *) reply +
			XMMS_CTRL_CONFIG_SNAPSHOT_HEADER_SIZE,
			XMMS_CTRL_CONFIG_SNAPSHOT_ENTRY_SIZE, &entry);

		g_assert_true(ok);
	}
	g_assert_cmpuint(entry.found, ==, 0);
	g_assert_cmpuint(entry.value_length, ==, 0);
	g_free(reply);
	reply = NULL;

	send_request(sv[0], CMD_CONFIG_SNAPSHOT, NULL, 0);
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, sv[1]), ==,
			XMMS_CTRL_SERVE_CLOSE);
	recv_reply(sv[0], &hdr, &reply);
	g_assert_true(decode_header(reply, hdr.data_length, &magic, &count));
	g_assert_cmpuint(count, ==, 0);
	g_free(reply);
	close_pair(sv);
	g_byte_array_free(request, TRUE);
	xmms_ctrl_registry_free(registry);
}

static void test_plugin_list_batch(void)
{
	FakeBackend fake = { 0 };
	XmmsCtrlBackend backend = fake_backend(&fake);
	XmmsCtrlRegistry *registry = xmms_ctrl_registry_new();
	guint8 requests[XMMS_CTRL_CATEGORY_REQUEST_SIZE * 2] = {
		0x03, 0x00, 0x00, 0x00,
		0x02, 0x00, 0x00, 0x00
	};
	ServerPktHeader hdr;
	gpointer reply = NULL;
	guint32 magic;
	guint32 count;
	guint32 offset = XMMS_CTRL_CONFIG_SNAPSHOT_HEADER_SIZE;
	XmmsCtrlPluginIdentityEntry entry;
	guint32 i;
	int sv[2];

	fake_add_plugin(&fake, 0, XMMS_CTRL_PLUGIN_VIS,
			XMMS_CTRL_PLUGIN_ENABLED, "libspectrum.so",
			"Spectrum   [libspectrum.so]");
	fake_add_plugin(&fake, 0, XMMS_CTRL_PLUGIN_GENERAL,
			XMMS_CTRL_PLUGIN_ABOUTABLE, "libgeneral.so",
			"General   [libgeneral.so]");
	fake_add_plugin(&fake, 0, XMMS_CTRL_PLUGIN_INPUT,
			XMMS_CTRL_PLUGIN_CONFIGURABLE, "libinput.so",
			"Input   [libinput.so]");
	g_assert_true(xmms_ctrl_server_handles(
		CMD_PLUGIN_LIST_BATCH_IDENTITIES));
	g_assert_true(xmms_ctrl_plugin_identity_command(
		CMD_PLUGIN_LIST_BATCH_IDENTITIES));
	g_assert_cmpint(CMD_PLUGIN_LIST_BATCH_IDENTITIES, ==, 87);
	open_pair(sv);
	send_request(sv[0], CMD_PLUGIN_LIST_BATCH_IDENTITIES,
		     requests, sizeof (requests));
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, sv[1]), ==,
			XMMS_CTRL_SERVE_CLOSE);
	recv_reply(sv[0], &hdr, &reply);
	g_assert_cmpmem(reply, 4, "IPMX", 4);
	g_assert_cmpmem((const guint8 *) reply + 4, 4,
			"\x02\x00\x00\x00", 4);
	g_assert_true(decode_header(reply, hdr.data_length, &magic, &count));
	g_assert_cmpuint(magic, ==, XMMS_CTRL_PLUGIN_IDENTITIES_MAGIC);
	g_assert_cmpuint(count, ==, 2);
	g_assert_cmpmem((const guint8 *) reply + offset, 4,
			"\x00\x00\x03\x00", 4);
	for (i = 0; i < count; i++)
	{
		guint8 expected_category = requests[
			i * XMMS_CTRL_CATEGORY_REQUEST_SIZE];

		{
			gboolean ok = xmms_ctrl_plugin_identity_entry_decode(
				(const guint8 *) reply + offset,
				XMMS_CTRL_PLUGIN_IDENTITY_ENTRY_SIZE, &entry);

			g_assert_true(ok);
		}
		offset += XMMS_CTRL_PLUGIN_IDENTITY_ENTRY_SIZE;
		g_assert_cmpuint(entry.category, ==, expected_category);
		g_assert_cmpuint(entry.reserved, ==, 0);
		g_assert_cmpuint(entry.identity_length, >, 0);
		g_assert_cmpuint(entry.description_length, >, 0);
		offset += entry.identity_length;
		offset += entry.description_length;
	}
	g_assert_cmpuint(offset, ==, hdr.data_length);
	g_free(reply);
	reply = NULL;

	{
		guint8 bad[3] = { 1, 2, 3 };

		send_request(sv[0], CMD_PLUGIN_LIST_BATCH_IDENTITIES,
			     bad, sizeof (bad));
		g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry,
						    sv[1]), ==,
				XMMS_CTRL_SERVE_CLOSE);
		recv_reply(sv[0], &hdr, &reply);
		g_assert_true(decode_header(reply, hdr.data_length, &magic,
					    &count));
		g_assert_cmpuint(count, ==, 0);
		g_free(reply);
	}
	close_pair(sv);
	g_ptr_array_unref(fake.plugins);
	xmms_ctrl_registry_free(registry);
}

static GByteArray *apply_request(const gchar *const *sections,
				 const gchar *const *keys,
				 const gchar *const *baselines,
				 const gchar *const *values, guint count)
{
	GByteArray *payload = g_byte_array_new();
	guint8 header[XMMS_CTRL_CONFIG_APPLY_HEADER_SIZE];
	guint i;

	xmms_ctrl_config_snapshot_header_encode(
		XMMS_CTRL_CONFIG_APPLY_MAGIC, count, header);
	g_byte_array_append(payload, header, sizeof (header));
	for (i = 0; i < count; i++)
	{
		guint32 section_len = strlen(sections[i]) + 1;
		guint32 key_len = strlen(keys[i]) + 1;
		guint32 baseline_len = strlen(baselines[i]) + 1;
		guint32 value_len = strlen(values[i]) + 1;
		guint8 encoded[XMMS_CTRL_CONFIG_APPLY_EDIT_SIZE];

		xmms_ctrl_config_apply_edit_encode(section_len, key_len,
			baseline_len, value_len, encoded);
		g_byte_array_append(payload, encoded, sizeof (encoded));
		g_byte_array_append(payload, (const guint8 *) sections[i],
				    section_len);
		g_byte_array_append(payload, (const guint8 *) keys[i], key_len);
		g_byte_array_append(payload, (const guint8 *) baselines[i],
				    baseline_len);
		g_byte_array_append(payload, (const guint8 *) values[i],
				    value_len);
	}
	return payload;
}

static void test_config_apply(void)
{
	FakeBackend fake = { 0 };
	XmmsCtrlBackend backend = fake_backend(&fake);
	XmmsCtrlRegistry *registry = xmms_ctrl_registry_new();
	const gchar *sections[] = { "xmms", "xmms" };
	const gchar *keys[] = { "dim_titlebar", "snap_distance" };
	const gchar *baselines[] = { "FALSE", "17" };
	const gchar *values[] = { "TRUE", "20" };
	GByteArray *request = apply_request(sections, keys, baselines, values, 2);
	ServerPktHeader hdr;
	gpointer reply = NULL;
	guint32 offset = XMMS_CTRL_CONFIG_APPLY_HEADER_SIZE;
	guint32 magic;
	guint32 count;
	guint i;
	int sv[2];

	g_assert_true(xmms_ctrl_server_handles(CMD_CONFIG_APPLY));
	g_assert_true(xmms_ctrl_batch_command(CMD_CONFIG_APPLY));
	g_assert_cmpint(CMD_CONFIG_APPLY, ==, 88);
	g_assert_cmpmem(request->data, 4, "ACMX", 4);
	open_pair(sv);
	send_request(sv[0], CMD_CONFIG_APPLY, request->data, request->len);
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, sv[1]), ==,
			XMMS_CTRL_SERVE_CLOSE);
	recv_reply(sv[0], &hdr, &reply);
	g_assert_cmpmem(reply, 4, "ACMX", 4);
	g_assert_true(xmms_ctrl_config_snapshot_header_decode(
		reply, XMMS_CTRL_CONFIG_APPLY_HEADER_SIZE, &magic, &count));
	g_assert_cmpuint(magic, ==, XMMS_CTRL_CONFIG_APPLY_MAGIC);
	g_assert_cmpuint(count, ==, 2);
	g_assert_true(fake.config_apply_called);
	g_assert_cmpuint(fake.apply_count, ==, 2);
	g_assert_cmpstr(fake.apply_section, ==, "xmms");
	g_assert_cmpstr(fake.apply_key, ==, "snap_distance");
	g_assert_cmpstr(fake.apply_baseline, ==, "17");
	g_assert_cmpstr(fake.apply_value, ==, "20");
	for (i = 0; i < count; i++)
	{
		XmmsCtrlConfigApplyEntry entry;
		const gchar *key;
		const gchar *current;

		{
			gboolean decoded = xmms_ctrl_config_apply_entry_decode(
				(const guint8 *) reply + offset,
				XMMS_CTRL_CONFIG_APPLY_ENTRY_SIZE, &entry);

			g_assert_true(decoded);
		}
		offset += XMMS_CTRL_CONFIG_APPLY_ENTRY_SIZE;
		g_assert_cmpuint(entry.status, ==, XMMS_CTRL_CONFIG_APPLY_OK);
		g_assert_cmpuint(entry.reserved, ==, 0);
		key = (const gchar *) reply + offset;
		g_assert_cmpstr(key, ==, keys[i]);
		offset += entry.key_length;
		current = (const gchar *) reply + offset;
		g_assert_cmpstr(current, ==, "20");
		offset += entry.value_length;
	}
	g_assert_cmpuint(offset, ==, hdr.data_length);
	g_free(reply);
	reply = NULL;

	fake.conflict_config_apply = TRUE;
	g_free(fake.stored_value);
	fake.stored_value = g_strdup("core-value");
	send_request(sv[0], CMD_CONFIG_APPLY, request->data, request->len);
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, sv[1]), ==,
			XMMS_CTRL_SERVE_CLOSE);
	recv_reply(sv[0], &hdr, &reply);
	g_assert_true(xmms_ctrl_config_snapshot_header_decode(
		reply, XMMS_CTRL_CONFIG_APPLY_HEADER_SIZE, &magic, &count));
	{
		XmmsCtrlConfigApplyEntry entry;

		{
			gboolean decoded = xmms_ctrl_config_apply_entry_decode(
				(const guint8 *) reply +
				XMMS_CTRL_CONFIG_APPLY_HEADER_SIZE,
				XMMS_CTRL_CONFIG_APPLY_ENTRY_SIZE, &entry);

			g_assert_true(decoded);
		}
		g_assert_cmpuint(entry.status, ==,
				 XMMS_CTRL_CONFIG_APPLY_CONFLICT);
		g_assert_cmpstr((const gchar *) reply +
			XMMS_CTRL_CONFIG_APPLY_HEADER_SIZE +
			XMMS_CTRL_CONFIG_APPLY_ENTRY_SIZE +
			entry.key_length, ==, "core-value");
	}
	g_free(reply);
	reply = NULL;

	fake.refuse_config_apply = TRUE;
	send_request(sv[0], CMD_CONFIG_APPLY, request->data, request->len);
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, sv[1]), ==,
			XMMS_CTRL_SERVE_CLOSE);
	recv_reply(sv[0], &hdr, &reply);
	g_assert_cmpuint(hdr.data_length, ==, sizeof (XmmsCtrlStatus));
	g_assert_false(prefs_status_ok_for_test(reply, hdr.data_length));
	g_free(reply);
	reply = NULL;

	fake.refuse_config_apply = FALSE;
	fake.conflict_config_apply = FALSE;
	{
		guint8 bad[3] = { 1, 2, 3 };

		send_request(sv[0], CMD_CONFIG_APPLY, bad, sizeof (bad));
		g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry,
						    sv[1]), ==,
				XMMS_CTRL_SERVE_CLOSE);
		recv_reply(sv[0], &hdr, &reply);
		g_assert_cmpuint(hdr.data_length, ==, sizeof (XmmsCtrlStatus));
		g_free(reply);
	}
	g_free(fake.stored_value);
	close_pair(sv);
	g_byte_array_free(request, TRUE);
	xmms_ctrl_registry_free(registry);
}

void register_ctrlserver_batch_tests(void)
{
	g_test_add_func("/ctrlserver/config-snapshot",
			test_config_snapshot);
	g_test_add_func("/ctrlserver/config-snapshot-missing",
			test_config_snapshot_missing_and_invalid);
	g_test_add_func("/ctrlserver/plugin-batch-identities",
			test_plugin_list_batch);
	g_test_add_func("/ctrlserver/config-apply", test_config_apply);
}
