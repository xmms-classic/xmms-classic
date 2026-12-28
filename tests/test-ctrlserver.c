#include <signal.h>
#include <string.h>
#include <unistd.h>
#include "test-ctrlserver-support.h"

void register_ctrlserver_flow_tests(void);
void register_ctrlserver_order_tests(void);
void register_ctrlserver_wake_tests(void);
void register_ctrlserver_callback_tests(void);
void register_ctrlserver_v2_overlap_tests(void);
void register_ctrlserver_plugin_id_tests(void);
void register_ctrlserver_batch_tests(void);

static void test_new_command_numbers_are_frozen(void)
{
	g_assert_cmpint(CMD_GET_PLAYLIST_POS_FROM_PLAYQUEUE_POS, ==, 60);
	g_assert_cmpint(CMD_PLUGIN_LIST, ==, 61);
	g_assert_cmpint(CMD_PLUGIN_SET_ENABLED, ==, 62);
	g_assert_cmpint(CMD_PLUGIN_CONFIGURE, ==, 63);
	g_assert_cmpint(CMD_PLUGIN_ABOUT, ==, 64);
	g_assert_cmpint(CMD_OUTPUT_SELECT, ==, 65);
	g_assert_cmpint(CMD_CONFIG_GET, ==, 66);
	g_assert_cmpint(CMD_CONFIG_SET, ==, 67);
	g_assert_cmpint(CMD_VIS_FRAME, ==, 68);
	g_assert_cmpint(CMD_CLIENT_REGISTER, ==, 69);
	g_assert_cmpint(CMD_CLIENT_UNREGISTER, ==, 70);
	g_assert_cmpint(CMD_SHOW_ALL_WINDOWS, ==, 71);
	g_assert_cmpint(CMD_SHOW_SKINNED_WINDOWS, ==, 72);
	g_assert_cmpint(CMD_V2_HELLO, ==, 73);
	g_assert_cmpint(CMD_CONFIG_SNAPSHOT, ==, 86);
	g_assert_cmpint(CMD_PLUGIN_LIST_BATCH_IDENTITIES, ==, 87);
}

/* The vis-client category rides the existing plugin commands
 * additively (ADR 0006); the established categories keep their
 * numbers. */
static void test_plugin_categories_are_frozen(void)
{
	g_assert_cmpint(XMMS_CTRL_PLUGIN_INPUT, ==, 0);
	g_assert_cmpint(XMMS_CTRL_PLUGIN_OUTPUT, ==, 1);
	g_assert_cmpint(XMMS_CTRL_PLUGIN_GENERAL, ==, 2);
	g_assert_cmpint(XMMS_CTRL_PLUGIN_VIS, ==, 3);
	g_assert_cmpint(XMMS_CTRL_PLUGIN_EFFECT, ==, 4);
	g_assert_cmpint(XMMS_CTRL_PLUGIN_VIS_CLIENT, ==, 5);
}

static void test_new_payload_layout_is_frozen(void)
{
	g_assert_cmpuint(sizeof(XmmsCtrlPluginEntry), ==, 8);
	g_assert_cmpuint(sizeof(XmmsCtrlCategoryRequest), ==, 4);
	g_assert_cmpuint(sizeof(XmmsCtrlPluginState), ==, 8);
	g_assert_cmpuint(sizeof(XmmsCtrlPluginRef), ==, 4);
	g_assert_cmpuint(sizeof(XmmsCtrlOutputSelect), ==, 4);
	g_assert_cmpuint(sizeof(XmmsCtrlStatus), ==, 4);
	g_assert_cmpuint(sizeof(XmmsCtrlConfigReply), ==, 4);
	g_assert_cmpuint(sizeof(XmmsCtrlConfigSnapshotEntry), ==, 16);
	g_assert_cmpuint(sizeof(XmmsCtrlVisRequest), ==, 8);
	g_assert_cmpuint(sizeof(XmmsCtrlVisFrame), ==, 3080);
}

static void test_plugin_list_round_trip(void)
{
	guint32 count;
	XmmsCtrlPluginEntry entry;
	XmmsCtrlCategoryRequest request = { XMMS_CTRL_PLUGIN_VIS, 0 };
	XmmsCtrlPluginInfo *info;
	FakeBackend fake = { 0 };
	XmmsCtrlBackend backend;
	XmmsCtrlRegistry *registry;
	ServerPktHeader hdr;
	gpointer reply = NULL;
	guint32 offset;
	int sv[2];

	fake.plugins = g_ptr_array_new_with_free_func(xmms_ctrl_plugin_info_free);
	g_ptr_array_add(fake.plugins,
			xmms_ctrl_plugin_info_new(0, XMMS_CTRL_PLUGIN_VIS,
						  XMMS_CTRL_PLUGIN_ENABLED |
						  XMMS_CTRL_PLUGIN_CONFIGURABLE,
						  "libspectrum.so",
						  "Spectrum   [libspectrum.so]"));
	g_ptr_array_add(fake.plugins,
			xmms_ctrl_plugin_info_new(1, XMMS_CTRL_PLUGIN_VIS,
						  XMMS_CTRL_PLUGIN_ABOUTABLE,
						  "libscope.so",
						  "Scope   [libscope.so]"));
	backend = fake_backend(&fake);
	registry = xmms_ctrl_registry_new();

	open_pair(sv);
	send_request(sv[0], CMD_PLUGIN_LIST, &request, sizeof (request));
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, sv[1]), ==,
			XMMS_CTRL_SERVE_CLOSE);
	recv_reply(sv[0], &hdr, &reply);

	g_assert_cmpuint(fake.last_category, ==, XMMS_CTRL_PLUGIN_VIS);
	g_assert_cmpuint(hdr.data_length, >, sizeof (count));
	memcpy(&count, reply, sizeof (count));
	g_assert_cmpuint(count, ==, 2);

	offset = sizeof (count);
	memcpy(&entry, (gchar *) reply + offset, sizeof (entry));
	offset += sizeof (entry);
	g_assert_cmpuint(entry.index, ==, 0);
	g_assert_cmpuint(entry.category, ==, XMMS_CTRL_PLUGIN_VIS);
	g_assert_cmpuint(entry.flags, ==,
			 XMMS_CTRL_PLUGIN_ENABLED |
			 XMMS_CTRL_PLUGIN_CONFIGURABLE);
	info = fake.plugins->pdata[0];
	g_assert_cmpuint(entry.description_length, ==,
			 strlen(info->description) + 1);
	g_assert_cmpmem((gchar *) reply + offset, entry.description_length,
			info->description, strlen(info->description) + 1);
	offset += entry.description_length;

	memcpy(&entry, (gchar *) reply + offset, sizeof (entry));
	offset += sizeof (entry);
	g_assert_cmpuint(entry.index, ==, 1);
	g_assert_cmpuint(entry.flags, ==, XMMS_CTRL_PLUGIN_ABOUTABLE);
	info = fake.plugins->pdata[1];
	g_assert_cmpuint(entry.description_length, ==,
			 strlen(info->description) + 1);
	g_assert_cmpmem((gchar *) reply + offset, entry.description_length,
			info->description, strlen(info->description) + 1);
	offset += entry.description_length;
	g_assert_cmpuint(offset, ==, hdr.data_length);

	g_free(reply);
	close_pair(sv);
	xmms_ctrl_registry_free(registry);
	g_ptr_array_unref(fake.plugins);
}

static void test_config_get_round_trip(void)
{
	const gchar request[] = "xmms\0output_plugin";
	XmmsCtrlConfigReply config;
	FakeBackend fake = { 0 };
	XmmsCtrlBackend backend;
	XmmsCtrlRegistry *registry;
	ServerPktHeader hdr;
	gpointer reply = NULL;
	gchar *value;
	int sv[2];

	fake.stored_value = g_strdup("libALSA.so");
	backend = fake_backend(&fake);
	registry = xmms_ctrl_registry_new();

	open_pair(sv);
	send_request(sv[0], CMD_CONFIG_GET, request, sizeof (request));
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, sv[1]), ==,
			XMMS_CTRL_SERVE_CLOSE);
	recv_reply(sv[0], &hdr, &reply);

	g_assert_cmpstr(fake.enabled_section, ==, "xmms");
	g_assert_cmpstr(fake.enabled_key, ==, "output_plugin");
	g_assert_cmpuint(hdr.data_length, ==,
			 sizeof (config) + strlen("libALSA.so") + 1);
	memcpy(&config, reply, sizeof (config));
	g_assert_cmpuint(config.found, ==, 1);
	value = (gchar *) reply + sizeof (config);
	g_assert_cmpstr(value, ==, "libALSA.so");

	g_free(reply);
	close_pair(sv);
	xmms_ctrl_registry_free(registry);
	g_free(fake.stored_value);
}

static void test_config_get_missing_key_is_empty(void)
{
	const gchar request[] = "absent\0key";
	XmmsCtrlConfigReply config;
	FakeBackend fake = { 0 };
	XmmsCtrlBackend backend;
	XmmsCtrlRegistry *registry;
	ServerPktHeader hdr;
	gpointer reply = NULL;
	int sv[2];

	backend = fake_backend(&fake);
	registry = xmms_ctrl_registry_new();

	open_pair(sv);
	send_request(sv[0], CMD_CONFIG_GET, request, sizeof (request));
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, sv[1]), ==,
			XMMS_CTRL_SERVE_CLOSE);
	recv_reply(sv[0], &hdr, &reply);

	g_assert_cmpuint(hdr.data_length, ==, sizeof (config));
	memcpy(&config, reply, sizeof (config));
	g_assert_cmpuint(config.found, ==, 0);

	g_free(reply);
	close_pair(sv);
	xmms_ctrl_registry_free(registry);
}

static void test_config_set_routes_through_backend(void)
{
	const gchar request[] = "song_change\0cmd_line\0notify-send done";
	XmmsCtrlStatus status;
	FakeBackend fake = { 0 };
	XmmsCtrlBackend backend;
	XmmsCtrlRegistry *registry;
	ServerPktHeader hdr;
	gpointer reply = NULL;
	int sv[2];

	backend = fake_backend(&fake);
	registry = xmms_ctrl_registry_new();

	open_pair(sv);
	send_request(sv[0], CMD_CONFIG_SET, request, sizeof (request));
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, sv[1]), ==,
			XMMS_CTRL_SERVE_CLOSE);
	recv_reply(sv[0], &hdr, &reply);

	memcpy(&status, reply, sizeof (status));
	g_assert_cmpuint(status.ok, ==, 1);
	g_assert_true(fake.set_called);
	g_assert_cmpstr(fake.enabled_section, ==, "song_change");
	g_assert_cmpstr(fake.enabled_key, ==, "cmd_line");
	g_assert_cmpstr(fake.stored_value, ==, "notify-send done");

	g_free(reply);
	close_pair(sv);
	xmms_ctrl_registry_free(registry);
	g_free(fake.stored_value);
}

static void test_config_preset_route(void)
{
	const gchar set_request[] = "xmms\0eqpreset_extension\0eqp";
	const gchar get_request[] = "xmms\0eqpreset_extension";
	XmmsCtrlConfigReply config;
	XmmsCtrlStatus status;
	FakeBackend fake = { 0 };
	XmmsCtrlBackend backend = fake_backend(&fake);
	XmmsCtrlRegistry *registry = xmms_ctrl_registry_new();
	ServerPktHeader hdr;
	gpointer reply = NULL;
	int sv[2];

	open_pair(sv);
	send_request(sv[0], CMD_CONFIG_SET, set_request,
		     sizeof (set_request));
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, sv[1]), ==,
			XMMS_CTRL_SERVE_CLOSE);
	recv_reply(sv[0], &hdr, &reply);
	memcpy(&status, reply, sizeof (status));
	g_assert_cmpuint(status.ok, ==, 1);
	g_assert_cmpstr(fake.enabled_section, ==, "xmms");
	g_assert_cmpstr(fake.enabled_key, ==, "eqpreset_extension");
	g_assert_cmpstr(fake.stored_value, ==, "eqp");
	g_free(reply);
	close_pair(sv);

	reply = NULL;
	open_pair(sv);
	send_request(sv[0], CMD_CONFIG_GET, get_request,
		     sizeof (get_request));
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, sv[1]), ==,
			XMMS_CTRL_SERVE_CLOSE);
	recv_reply(sv[0], &hdr, &reply);
	memcpy(&config, reply, sizeof (config));
	g_assert_cmpuint(config.found, ==, 1);
	g_assert_cmpstr((gchar *) reply + sizeof (config), ==, "eqp");
	g_free(reply);
	close_pair(sv);
	xmms_ctrl_registry_free(registry);
	g_free(fake.enabled_section);
	g_free(fake.enabled_key);
	g_free(fake.stored_value);
}

static void test_plugin_enable_and_select(void)
{
	XmmsCtrlPluginState enable = { XMMS_CTRL_PLUGIN_VIS, 3, TRUE, 0 };
	XmmsCtrlOutputSelect select = { 2, 0 };
	XmmsCtrlStatus status;
	FakeBackend fake = { 0 };
	XmmsCtrlBackend backend;
	XmmsCtrlRegistry *registry;
	ServerPktHeader hdr;
	gpointer reply = NULL;
	int sv[2];

	fake_add_plugin(&fake, 3, XMMS_CTRL_PLUGIN_VIS, 0, "vis3.so",
			"Third   [vis3.so]");
	fake_add_plugin(&fake, 2, XMMS_CTRL_PLUGIN_OUTPUT, 0, "out2.so",
			"Output   [out2.so]");
	backend = fake_backend(&fake);
	registry = xmms_ctrl_registry_new();

	open_pair(sv);
	send_request(sv[0], CMD_PLUGIN_SET_ENABLED, &enable, sizeof (enable));
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, sv[1]), ==,
			XMMS_CTRL_SERVE_CLOSE);
	recv_reply(sv[0], &hdr, &reply);
	memcpy(&status, reply, sizeof (status));
	g_assert_cmpuint(status.ok, ==, 1);
	g_assert_true(fake.set_called);
	g_assert_cmpuint(fake.set_category, ==, XMMS_CTRL_PLUGIN_VIS);
	g_assert_cmpstr(fake.set_identity, ==, "vis3.so");
	g_assert_true(fake.set_enabled);
	g_free(reply);
	reply = NULL;

	send_request(sv[0], CMD_OUTPUT_SELECT, &select, sizeof (select));
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, sv[1]), ==,
			XMMS_CTRL_SERVE_CLOSE);
	recv_reply(sv[0], &hdr, &reply);
	memcpy(&status, reply, sizeof (status));
	g_assert_cmpuint(status.ok, ==, 1);
	g_assert_true(fake.select_called);
	g_assert_cmpstr(fake.output_identity, ==, "out2.so");
	g_free(reply);

	close_pair(sv);
	xmms_ctrl_registry_free(registry);
	g_free(fake.set_identity);
	g_free(fake.output_identity);
	g_ptr_array_unref(fake.plugins);
}

static void test_plugin_configure_and_about(void)
{
	XmmsCtrlPluginRef ref = { XMMS_CTRL_PLUGIN_GENERAL, 1 };
	XmmsCtrlStatus status;
	FakeBackend fake = { 0 };
	XmmsCtrlBackend backend;
	XmmsCtrlRegistry *registry;
	ServerPktHeader hdr;
	gpointer reply = NULL;
	int sv[2];

	fake_add_plugin(&fake, 1, XMMS_CTRL_PLUGIN_GENERAL, 0,
			"general1.so", "General   [general1.so]");
	backend = fake_backend(&fake);
	registry = xmms_ctrl_registry_new();

	open_pair(sv);
	send_request(sv[0], CMD_PLUGIN_CONFIGURE, &ref, sizeof (ref));
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, sv[1]), ==,
			XMMS_CTRL_SERVE_CLOSE);
	recv_reply(sv[0], &hdr, &reply);
	memcpy(&status, reply, sizeof (status));
	g_assert_cmpuint(status.ok, ==, 1);
	g_assert_true(fake.configure_called);
	g_assert_cmpuint(fake.set_category, ==, XMMS_CTRL_PLUGIN_GENERAL);
	g_assert_cmpstr(fake.configure_identity, ==, "general1.so");
	g_free(reply);
	reply = NULL;

	send_request(sv[0], CMD_PLUGIN_ABOUT, &ref, sizeof (ref));
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, sv[1]), ==,
			XMMS_CTRL_SERVE_CLOSE);
	recv_reply(sv[0], &hdr, &reply);
	memcpy(&status, reply, sizeof (status));
	g_assert_cmpuint(status.ok, ==, 1);
	g_assert_true(fake.about_called);
	g_assert_cmpstr(fake.about_identity, ==, "general1.so");
	g_free(reply);

	close_pair(sv);
	xmms_ctrl_registry_free(registry);
	g_free(fake.configure_identity);
	g_free(fake.about_identity);
	g_ptr_array_unref(fake.plugins);
}

static void test_existing_commands_are_not_extended(void)
{
	g_assert_false(xmms_ctrl_server_handles(CMD_PLAY));
	g_assert_false(xmms_ctrl_server_handles(CMD_GET_VERSION));
	g_assert_true(xmms_ctrl_server_handles(CMD_PLUGIN_LIST));
	g_assert_true(xmms_ctrl_server_handles(CMD_CLIENT_UNREGISTER));
	g_assert_true(xmms_ctrl_registration_command(CMD_CLIENT_REGISTER));
	g_assert_true(xmms_ctrl_registration_command(CMD_CLIENT_UNREGISTER));
	g_assert_false(xmms_ctrl_registration_command(CMD_PLUGIN_LIST));
}

/* The new category rides CMD_PLUGIN_LIST additively: same payload
 * layout, entries stamped with the requested category. */
static void test_vis_client_category_round_trip(void)
{
	guint32 count;
	XmmsCtrlPluginEntry entry;
	XmmsCtrlCategoryRequest request = { XMMS_CTRL_PLUGIN_VIS_CLIENT, 0 };
	FakeBackend fake = { 0 };
	XmmsCtrlBackend backend;
	XmmsCtrlRegistry *registry;
	ServerPktHeader hdr;
	gpointer reply = NULL;
	guint32 offset;
	int sv[2];

	fake.plugins = g_ptr_array_new_with_free_func(xmms_ctrl_plugin_info_free);
	g_ptr_array_add(fake.plugins,
			xmms_ctrl_plugin_info_new(0, XMMS_CTRL_PLUGIN_VIS_CLIENT,
						  0, "libopengl_spectrum_vis.so",
						  "Spectrum   [libopengl_spectrum_vis.so]"));
	backend = fake_backend(&fake);
	registry = xmms_ctrl_registry_new();

	open_pair(sv);
	send_request(sv[0], CMD_PLUGIN_LIST, &request, sizeof (request));
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, sv[1]), ==,
			XMMS_CTRL_SERVE_CLOSE);
	recv_reply(sv[0], &hdr, &reply);

	g_assert_cmpuint(fake.last_category, ==, XMMS_CTRL_PLUGIN_VIS_CLIENT);
	memcpy(&count, reply, sizeof (count));
	g_assert_cmpuint(count, ==, 1);
	offset = sizeof (count);
	memcpy(&entry, (gchar *) reply + offset, sizeof (entry));
	g_assert_cmpuint(entry.index, ==, 0);
	g_assert_cmpuint(entry.category, ==, XMMS_CTRL_PLUGIN_VIS_CLIENT);
	g_assert_cmpuint(entry.flags, ==, 0);

	g_free(reply);
	close_pair(sv);
	xmms_ctrl_registry_free(registry);
	g_ptr_array_unref(fake.plugins);
}

static volatile sig_atomic_t received_signal;

static void record_signal(int signo)
{
	received_signal = signo;
}

static void test_registry_signal_reaches_client(void)
{
	const char identity[] = "preferences";
	XmmsCtrlBackend backend = { 0 };
	XmmsCtrlRegistry *registry = xmms_ctrl_registry_new();
	ServerPktHeader hdr;
	gpointer reply = NULL;
	int sv[2];

	received_signal = 0;
	signal(SIGUSR1, record_signal);
	open_pair(sv);
	send_request(sv[0], CMD_CLIENT_REGISTER, identity, sizeof (identity));
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, sv[1]), ==,
			XMMS_CTRL_SERVE_KEEP_OPEN);
	recv_reply(sv[0], &hdr, &reply);
	g_free(reply);
	g_assert_true(xmms_ctrl_registry_signal(registry, "preferences",
						SIGUSR1));
	g_assert_cmpint(received_signal, ==, SIGUSR1);
	g_assert_false(xmms_ctrl_registry_signal(registry, "about",
						 SIGUSR1));
	close(sv[0]);
	xmms_ctrl_registry_free(registry);
	signal(SIGUSR1, SIG_DFL);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/ctrlserver/command-numbers",
			test_new_command_numbers_are_frozen);
	g_test_add_func("/ctrlserver/plugin-categories",
			test_plugin_categories_are_frozen);
	g_test_add_func("/ctrlserver/payload-layout",
			test_new_payload_layout_is_frozen);
	g_test_add_func("/ctrlserver/plugin-list",
			test_plugin_list_round_trip);
	g_test_add_func("/ctrlserver/vis-client-category",
			test_vis_client_category_round_trip);
	g_test_add_func("/ctrlserver/config-get",
			test_config_get_round_trip);
	g_test_add_func("/ctrlserver/config-get-missing",
			test_config_get_missing_key_is_empty);
	g_test_add_func("/ctrlserver/config-set",
			test_config_set_routes_through_backend);
	g_test_add_func("/ctrlserver/config-preset-route",
			test_config_preset_route);
	g_test_add_func("/ctrlserver/plugin-enable-select",
			test_plugin_enable_and_select);
	g_test_add_func("/ctrlserver/plugin-configure-about",
			test_plugin_configure_and_about);
	g_test_add_func("/ctrlserver/existing-commands",
			test_existing_commands_are_not_extended);
	g_test_add_func("/ctrlserver/registry-signal",
			test_registry_signal_reaches_client);
	register_ctrlserver_flow_tests();
	register_ctrlserver_order_tests();
	register_ctrlserver_wake_tests();
	register_ctrlserver_callback_tests();
	register_ctrlserver_v2_overlap_tests();
	register_ctrlserver_plugin_id_tests();
	register_ctrlserver_batch_tests();
	return g_test_run();
}
