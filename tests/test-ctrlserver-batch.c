#include <string.h>

#include "test-ctrlserver-support.h"

static GByteArray *snapshot_request(const gchar *const *keys, guint n_keys)
{
	GByteArray *payload = g_byte_array_new();
	guint32 magic = XMMS_CTRL_CONFIG_SNAPSHOT_MAGIC;
	guint32 count = n_keys;
	guint i;

	g_byte_array_append(payload, (const guint8 *) &magic, sizeof (magic));
	g_byte_array_append(payload, (const guint8 *) &count, sizeof (count));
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
	guint32 offset = sizeof (magic) + sizeof (count);
	guint32 i;
	int sv[2];

	fake.stored_value = g_strdup("font-x");
	g_assert_true(xmms_ctrl_server_handles(CMD_CONFIG_SNAPSHOT));
	g_assert_cmpint(CMD_CONFIG_SNAPSHOT, ==, 86);
	open_pair(sv);
	send_request(sv[0], CMD_CONFIG_SNAPSHOT, request->data, request->len);
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, sv[1]), ==,
			XMMS_CTRL_SERVE_CLOSE);
	recv_reply(sv[0], &hdr, &reply);
	g_assert_cmpuint(hdr.data_length, >, offset);
	memcpy(&magic, reply, sizeof (magic));
	memcpy(&count, (const guint8 *) reply + sizeof (magic),
	       sizeof (count));
	g_assert_cmpuint(magic, ==, XMMS_CTRL_CONFIG_SNAPSHOT_MAGIC);
	g_assert_cmpuint(count, ==, 2);
	for (i = 0; i < count; i++)
	{
		XmmsCtrlConfigSnapshotEntry entry;
		const gchar *key;
		const gchar *value;

		memcpy(&entry, (const guint8 *) reply + offset, sizeof (entry));
		offset += sizeof (entry);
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
	int sv[2];

	open_pair(sv);
	send_request(sv[0], CMD_CONFIG_SNAPSHOT, request->data, request->len);
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, sv[1]), ==,
			XMMS_CTRL_SERVE_CLOSE);
	recv_reply(sv[0], &hdr, &reply);
	g_assert_cmpuint(hdr.data_length, ==,
			 sizeof (guint32) * 2 + sizeof (entry) +
			 strlen("playlist_font") + 1);
	memcpy(&count, (const guint8 *) reply + sizeof (guint32),
	       sizeof (count));
	g_assert_cmpuint(count, ==, 1);
	memcpy(&entry, (const guint8 *) reply + sizeof (guint32) * 2,
	       sizeof (entry));
	g_assert_cmpuint(entry.found, ==, 0);
	g_assert_cmpuint(entry.value_length, ==, 0);
	g_free(reply);
	reply = NULL;

	send_request(sv[0], CMD_CONFIG_SNAPSHOT, NULL, 0);
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, sv[1]), ==,
			XMMS_CTRL_SERVE_CLOSE);
	recv_reply(sv[0], &hdr, &reply);
	memcpy(&count, (const guint8 *) reply + sizeof (guint32),
	       sizeof (count));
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
	XmmsCtrlCategoryRequest requests[] = {
		{ XMMS_CTRL_PLUGIN_VIS, 0 },
		{ XMMS_CTRL_PLUGIN_GENERAL, 0 }
	};
	ServerPktHeader hdr;
	gpointer reply = NULL;
	guint32 magic;
	guint32 count;
	guint32 offset = sizeof (magic) + sizeof (count);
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
	memcpy(&magic, reply, sizeof (magic));
	memcpy(&count, (const guint8 *) reply + sizeof (magic),
	       sizeof (count));
	g_assert_cmpuint(magic, ==, XMMS_CTRL_PLUGIN_IDENTITIES_MAGIC);
	g_assert_cmpuint(count, ==, 2);
	for (i = 0; i < count; i++)
	{
		memcpy(&entry, (const guint8 *) reply + offset, sizeof (entry));
		offset += sizeof (entry);
		g_assert_cmpuint(entry.category, ==, requests[i].category);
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
		memcpy(&count, (const guint8 *) reply + sizeof (magic),
		       sizeof (count));
		g_assert_cmpuint(count, ==, 0);
		g_free(reply);
	}
	close_pair(sv);
	g_ptr_array_unref(fake.plugins);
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
}
