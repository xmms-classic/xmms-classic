#include "test-ctrlserver-support.h"
#include "test-ctrlserver-wake.h"

static gboolean send_status_command(const XmmsCtrlBackend *backend,
				    XmmsCtrlRegistry *registry,
				    guint16 command, const void *payload,
				    guint32 length)
{
	ServerPktHeader hdr;
	XmmsCtrlStatus status;
	gpointer reply = NULL;
	int sv[2];

	open_pair(sv);
	send_request(sv[0], command, payload, length);
	g_assert_cmpint(xmms_ctrl_serve_one(backend, registry, sv[1]), ==,
			XMMS_CTRL_SERVE_CLOSE);
	recv_reply(sv[0], &hdr, &reply);
	g_assert_cmpuint(hdr.data_length, ==, sizeof (status));
	memcpy(&status, reply, sizeof (status));
	g_free(reply);
	close_pair(sv);
	return status.ok != 0;
}

static void append_identity(GByteArray *payload, const gchar *identity)
{
	g_byte_array_append(payload, (const guint8 *) identity,
			    strlen(identity) + 1);
}

static void clear_set(FakeBackend *fake)
{
	fake->set_called = FALSE;
	g_clear_pointer(&fake->set_identity, g_free);
	fake->set_enabled = FALSE;
}

static void test_plugin_identity_list(void)
{
	XmmsCtrlCategoryRequest request = { XMMS_CTRL_PLUGIN_VIS, 0 };
	XmmsCtrlPluginIdentityEntry entry;
	FakeBackend fake = { 0 };
	XmmsCtrlBackend backend;
	XmmsCtrlRegistry *registry;
	ServerPktHeader hdr;
	gpointer reply = NULL;
	guint32 count;
	guint32 offset;
	int sv[2];

	g_assert_cmpint(CMD_PLUGIN_LIST_IDENTITIES, ==, 74);
	g_assert_cmpint(CMD_PLUGIN_SET_ENABLED_IDENTITY, ==, 75);
	g_assert_cmpint(CMD_PLUGIN_CONFIGURE_IDENTITY, ==, 76);
	g_assert_cmpint(CMD_PLUGIN_ABOUT_IDENTITY, ==, 77);
	g_assert_cmpint(CMD_OUTPUT_SELECT_IDENTITY, ==, 78);
	g_assert_cmpuint(sizeof(XmmsCtrlPluginIdentityEntry), ==, 12);
	g_assert_cmpuint(sizeof(XmmsCtrlPluginIdentityState), ==, 4);
	g_assert_cmpuint(sizeof(XmmsCtrlPluginIdentityRef), ==, 4);
	g_assert_cmpuint(XMMS_CTRL_V2_CAP_PLUGIN_IDENTITIES, ==, 2);
	g_assert_true(xmms_ctrl_server_handles(CMD_PLUGIN_LIST_IDENTITIES));
	g_assert_true(xmms_ctrl_server_handles(CMD_OUTPUT_SELECT_IDENTITY));

	fake_add_plugin(&fake, 0, XMMS_CTRL_PLUGIN_VIS,
			XMMS_CTRL_PLUGIN_ENABLED |
			XMMS_CTRL_PLUGIN_CONFIGURABLE,
			"libspectrum.so", "Spectrum   [libspectrum.so]");
	fake_add_plugin(&fake, 1, XMMS_CTRL_PLUGIN_VIS,
			XMMS_CTRL_PLUGIN_ABOUTABLE,
			"libscope.so", "Scope   [libscope.so]");
	backend = fake_backend(&fake);
	registry = xmms_ctrl_registry_new();

	open_pair(sv);
	send_request(sv[0], CMD_PLUGIN_LIST_IDENTITIES, &request,
		     sizeof (request));
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, sv[1]), ==,
			XMMS_CTRL_SERVE_CLOSE);
	recv_reply(sv[0], &hdr, &reply);

	{
		guint32 magic;

		memcpy(&magic, reply, sizeof (magic));
		g_assert_cmpuint(magic, ==, XMMS_CTRL_PLUGIN_IDENTITIES_MAGIC);
	}
	memcpy(&count, (gchar *) reply + sizeof (guint32), sizeof (count));
	g_assert_cmpuint(count, ==, 2);
	offset = sizeof (guint32) * 2;
	memcpy(&entry, (gchar *) reply + offset, sizeof (entry));
	offset += sizeof (entry);
	g_assert_cmpuint(entry.index, ==, 0);
	g_assert_cmpuint(entry.category, ==, XMMS_CTRL_PLUGIN_VIS);
	g_assert_cmpuint(entry.flags, ==,
			 XMMS_CTRL_PLUGIN_ENABLED |
			 XMMS_CTRL_PLUGIN_CONFIGURABLE);
	g_assert_cmpuint(entry.identity_length, ==, strlen("libspectrum.so") + 1);
	g_assert_cmpuint(entry.description_length, ==,
			 strlen("Spectrum   [libspectrum.so]") + 1);
	g_assert_cmpmem((gchar *) reply + offset, entry.identity_length,
			"libspectrum.so", strlen("libspectrum.so") + 1);
	offset += entry.identity_length;
	g_assert_cmpmem((gchar *) reply + offset, entry.description_length,
			"Spectrum   [libspectrum.so]",
			strlen("Spectrum   [libspectrum.so]") + 1);
	offset += entry.description_length;

	memcpy(&entry, (gchar *) reply + offset, sizeof (entry));
	offset += sizeof (entry);
	g_assert_cmpuint(entry.index, ==, 1);
	g_assert_cmpuint(entry.flags, ==, XMMS_CTRL_PLUGIN_ABOUTABLE);
	g_assert_cmpmem((gchar *) reply + offset, entry.identity_length,
			"libscope.so", strlen("libscope.so") + 1);
	offset += entry.identity_length;
	offset += entry.description_length;
	g_assert_cmpuint(offset, ==, hdr.data_length);

	g_free(reply);
	close_pair(sv);
	xmms_ctrl_registry_free(registry);
	g_ptr_array_unref(fake.plugins);
}

static void test_plugin_identity_operations(void)
{
	XmmsCtrlPluginIdentityState state = { XMMS_CTRL_PLUGIN_VIS, 1 };
	XmmsCtrlPluginIdentityRef ref = { XMMS_CTRL_PLUGIN_VIS, 0 };
	const gchar output_identity[] = "libalsa.so";
	FakeBackend fake = { 0 };
	XmmsCtrlBackend backend;
	XmmsCtrlRegistry *registry;
	GByteArray *payload;

	fake_add_plugin(&fake, 0, XMMS_CTRL_PLUGIN_VIS, 0, "libscope.so",
			"Scope   [libscope.so]");
	fake_add_plugin(&fake, 0, XMMS_CTRL_PLUGIN_OUTPUT, 0, "libalsa.so",
			"ALSA   [libalsa.so]");
	backend = fake_backend(&fake);
	registry = xmms_ctrl_registry_new();

	payload = g_byte_array_new();
	g_byte_array_append(payload, (const guint8 *) &state, sizeof (state));
	append_identity(payload, "libscope.so");
	g_assert_true(send_status_command(&backend, registry,
					  CMD_PLUGIN_SET_ENABLED_IDENTITY,
					  payload->data, payload->len));
	g_assert_true(fake.set_called);
	g_assert_cmpuint(fake.set_category, ==, XMMS_CTRL_PLUGIN_VIS);
	g_assert_cmpstr(fake.set_identity, ==, "libscope.so");
	g_assert_true(fake.set_enabled);
	g_byte_array_free(payload, TRUE);

	payload = g_byte_array_new();
	g_byte_array_append(payload, (const guint8 *) &ref, sizeof (ref));
	append_identity(payload, "libscope.so");
	g_assert_true(send_status_command(&backend, registry,
					  CMD_PLUGIN_CONFIGURE_IDENTITY,
					  payload->data, payload->len));
	g_assert_true(fake.configure_called);
	g_assert_cmpstr(fake.configure_identity, ==, "libscope.so");
	g_assert_true(send_status_command(&backend, registry,
					  CMD_PLUGIN_ABOUT_IDENTITY,
					  payload->data, payload->len));
	g_assert_true(fake.about_called);
	g_assert_cmpstr(fake.about_identity, ==, "libscope.so");
	g_byte_array_free(payload, TRUE);

	g_assert_true(send_status_command(&backend, registry,
					  CMD_OUTPUT_SELECT_IDENTITY,
					  output_identity,
					  sizeof (output_identity)));
	g_assert_true(fake.select_called);
	g_assert_cmpstr(fake.output_identity, ==, "libalsa.so");

	clear_set(&fake);
	payload = g_byte_array_new();
	{
		XmmsCtrlPluginIdentityState missing = {
			XMMS_CTRL_PLUGIN_VIS, 1
		};

		g_byte_array_append(payload, (const guint8 *) &missing,
				    sizeof (missing));
	}
	append_identity(payload, "missing.so");
	g_assert_false(send_status_command(&backend, registry,
					   CMD_PLUGIN_SET_ENABLED_IDENTITY,
					   payload->data, payload->len));
	g_assert_false(fake.set_called);
	g_byte_array_free(payload, TRUE);
	g_assert_false(send_status_command(&backend, registry,
					   CMD_OUTPUT_SELECT_IDENTITY,
					   "missing.so", strlen("missing.so") + 1));

	xmms_ctrl_registry_free(registry);
	g_free(fake.set_identity);
	g_free(fake.configure_identity);
	g_free(fake.about_identity);
	g_free(fake.output_identity);
	g_ptr_array_unref(fake.plugins);
}

static void test_plugin_legacy_indices(void)
{
	XmmsCtrlPluginState state = { XMMS_CTRL_PLUGIN_VIS, 1, 1, 0 };
	FakeBackend fake = { 0 };
	XmmsCtrlBackend backend;
	XmmsCtrlRegistry *registry;

	fake_add_plugin(&fake, 0, XMMS_CTRL_PLUGIN_VIS, 0, "first.so",
			"First   [first.so]");
	fake_add_plugin(&fake, 1, XMMS_CTRL_PLUGIN_VIS, 0, "second.so",
			"Second   [second.so]");
	fake_add_plugin(&fake, 2, XMMS_CTRL_PLUGIN_VIS, 0, "third.so",
			"Third   [third.so]");
	backend = fake_backend(&fake);
	registry = xmms_ctrl_registry_new();

	g_assert_true(send_status_command(&backend, registry,
					  CMD_PLUGIN_SET_ENABLED, &state,
					  sizeof (state)));
	g_assert_cmpstr(fake.set_identity, ==, "second.so");
	g_assert_true(fake.set_enabled);

	g_ptr_array_set_size(fake.plugins, 0);
	fake_add_plugin(&fake, 0, XMMS_CTRL_PLUGIN_VIS, 0, "third.so",
			"Third   [third.so]");
	fake_add_plugin(&fake, 1, XMMS_CTRL_PLUGIN_VIS, 0, "first.so",
			"First   [first.so]");
	clear_set(&fake);
	g_assert_true(send_status_command(&backend, registry,
					  CMD_PLUGIN_SET_ENABLED, &state,
					  sizeof (state)));
	g_assert_cmpstr(fake.set_identity, ==, "first.so");

	g_ptr_array_set_size(fake.plugins, 0);
	fake_add_plugin(&fake, 0, XMMS_CTRL_PLUGIN_VIS, 0, "third.so",
			"Third   [third.so]");
	clear_set(&fake);
	g_assert_false(send_status_command(&backend, registry,
					   CMD_PLUGIN_SET_ENABLED, &state,
					   sizeof (state)));
	g_assert_false(fake.set_called);
	state.index = 0;
	g_assert_true(send_status_command(&backend, registry,
					  CMD_PLUGIN_SET_ENABLED, &state,
					  sizeof (state)));
	g_assert_cmpstr(fake.set_identity, ==, "third.so");

	xmms_ctrl_registry_free(registry);
	g_free(fake.set_identity);
	g_ptr_array_unref(fake.plugins);
}

static void test_plugin_ambiguous_identity(void)
{
	XmmsCtrlPluginIdentityState identity_state = {
		XMMS_CTRL_PLUGIN_VIS, 1
	};
	XmmsCtrlPluginState index_state = {
		XMMS_CTRL_PLUGIN_VIS, 0, 1, 0
	};
	FakeBackend fake = { 0 };
	XmmsCtrlBackend backend;
	XmmsCtrlRegistry *registry;
	GByteArray *payload;

	fake_add_plugin(&fake, 0, XMMS_CTRL_PLUGIN_VIS, 0, "duplicate.so",
			"One   [duplicate.so]");
	fake_add_plugin(&fake, 1, XMMS_CTRL_PLUGIN_VIS, 0, "duplicate.so",
			"Two   [duplicate.so]");
	backend = fake_backend(&fake);
	registry = xmms_ctrl_registry_new();

	payload = g_byte_array_new();
	g_byte_array_append(payload, (const guint8 *) &identity_state,
			    sizeof (identity_state));
	append_identity(payload, "duplicate.so");
	g_assert_false(send_status_command(&backend, registry,
					   CMD_PLUGIN_SET_ENABLED_IDENTITY,
					   payload->data, payload->len));
	g_assert_false(fake.set_called);
	g_byte_array_free(payload, TRUE);

	g_assert_false(send_status_command(&backend, registry,
					   CMD_PLUGIN_SET_ENABLED, &index_state,
					   sizeof (index_state)));
	g_assert_false(fake.set_called);

	xmms_ctrl_registry_free(registry);
	g_ptr_array_unref(fake.plugins);
}

static void test_plugin_v2_capability(void)
{
	WakeHarness harness;
	XmmsCtrlV2HelloReply reply = { 0 };
	XmmsCtrlV2Client *client;
	XmmsCtrlV2Reply v2_reply = { { 0 }, NULL };
	XmmsCtrlCategoryRequest category = { XMMS_CTRL_PLUGIN_VIS, 0 };
	gint fd;
	guint32 id = 0;

	wake_start(&harness);
	fd = wake_connect(&harness);
	g_assert_cmpint(xmms_ctrl_v2_handshake(
		fd, 2, 2, XMMS_CTRL_V2_CAP_PING |
		XMMS_CTRL_V2_CAP_PLUGIN_IDENTITIES, &reply, 2000), ==,
		XMMS_CTRL_V2_HANDSHAKE_OK);
	g_assert_cmpuint(reply.capabilities, ==,
			 XMMS_CTRL_V2_CAP_PING |
			 XMMS_CTRL_V2_CAP_PLUGIN_IDENTITIES);
	close(fd);

	fd = wake_connect(&harness);
	memset(&reply, 0, sizeof (reply));
	g_assert_cmpint(xmms_ctrl_v2_handshake(fd, 2, 2,
					       XMMS_CTRL_V2_CAP_PING,
					       &reply, 2000), ==,
			XMMS_CTRL_V2_HANDSHAKE_OK);
	client = xmms_ctrl_v2_client_new(fd);
	g_assert_true(xmms_ctrl_v2_client_send_request(
		client, CMD_PLUGIN_LIST_IDENTITIES, &category,
		sizeof (category), &id));
	g_assert_cmpint(xmms_ctrl_v2_client_wait_reply(
		client, id, CMD_PLUGIN_LIST_IDENTITIES, &v2_reply, 1000), ==,
		XMMS_CTRL_V2_OUTCOME_REJECTED);
	g_free(v2_reply.data);
	v2_reply.data = NULL;
	xmms_ctrl_v2_client_free(client);

	fd = wake_connect(&harness);
	memset(&reply, 0, sizeof (reply));
	g_assert_cmpint(xmms_ctrl_v2_handshake(
		fd, 2, 2, XMMS_CTRL_V2_CAP_PING |
		XMMS_CTRL_V2_CAP_PLUGIN_IDENTITIES, &reply, 2000), ==,
		XMMS_CTRL_V2_HANDSHAKE_OK);
	client = xmms_ctrl_v2_client_new(fd);
	g_assert_true(xmms_ctrl_v2_client_send_request(
		client, CMD_PLUGIN_LIST_IDENTITIES, &category,
		sizeof (category), &id));
	g_assert_true(wake_wait(&harness, WAKE_COUNT_SERVED, 1, 2000));
	ctrl_dispatch_drain(xmms_ctrl_reactor_outbox(harness.reactor),
			    &wake_ops);
	g_assert_cmpint(xmms_ctrl_v2_client_wait_reply(
		client, id, CMD_PLUGIN_LIST_IDENTITIES, &v2_reply, 1000), ==,
		XMMS_CTRL_V2_OUTCOME_OK);
	g_free(v2_reply.data);
	xmms_ctrl_v2_client_free(client);

	{
		gint v1_fd = wake_connect(&harness);
		ServerPktHeader hdr;
		gpointer reply = NULL;
		guint32 magic;

		send_request(v1_fd, CMD_PLUGIN_LIST_IDENTITIES, &category,
			     sizeof (category));
		g_assert_true(wake_wait(&harness, WAKE_COUNT_SERVED, 2, 2000));
		ctrl_dispatch_drain(xmms_ctrl_reactor_outbox(harness.reactor),
				    &wake_ops);
		recv_reply(v1_fd, &hdr, &reply);
		memcpy(&magic, reply, sizeof (magic));
		g_assert_cmpuint(magic, ==, XMMS_CTRL_PLUGIN_IDENTITIES_MAGIC);
		g_free(reply);
		close(v1_fd);
	}
	wake_stop(&harness);
}

void register_ctrlserver_plugin_id_tests(void);
void register_ctrlserver_plugin_id_tests(void)
{
	g_test_add_func("/ctrlserver/plugin-identity-list",
			test_plugin_identity_list);
	g_test_add_func("/ctrlserver/plugin-identity-operations",
			test_plugin_identity_operations);
	g_test_add_func("/ctrlserver/plugin-legacy-indices",
			test_plugin_legacy_indices);
	g_test_add_func("/ctrlserver/plugin-ambiguous-identity",
			test_plugin_ambiguous_identity);
	g_test_add_func("/ctrlserver/plugin-v2-capability",
			test_plugin_v2_capability);
}
