#include <string.h>
#include "../libxmms/ctrlproto.h"

static void test_batch_wire_layout(void)
{
	const guint8 category_bytes[4] = { 0x03, 0x00, 0x01, 0x00 };
	const guint8 identity_bytes[12] = {
		0x02, 0x00, 0x03, 0x00, 0x05, 0x00,
		0x06, 0x00, 0x07, 0x00, 0x00, 0x00
	};
	const guint8 snapshot_entry_bytes[16] = {
		0x08, 0x00, 0x00, 0x00, 0x09, 0x00, 0x00, 0x00,
		0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
	};
	XmmsCtrlCategoryRequest category;
	XmmsCtrlPluginIdentityEntry identity;
	XmmsCtrlConfigSnapshotEntry snapshot_entry;
	XmmsCtrlPluginIdentityState state;
	XmmsCtrlPluginIdentityRef ref;
	guint8 encoded[16];
	guint8 header[8];
	guint32 magic;
	guint32 count;
	gboolean ok;

	xmms_ctrl_category_request_encode(
		&(XmmsCtrlCategoryRequest) { XMMS_CTRL_PLUGIN_VIS, 1 },
		encoded);
	g_assert_cmpmem(encoded, 4, category_bytes, 4);
	ok = xmms_ctrl_category_request_decode(category_bytes, 4, &category);
	g_assert_true(ok);
	g_assert_cmpuint(category.category, ==, 3);
	g_assert_cmpuint(category.reserved, ==, 1);
	ok = xmms_ctrl_category_request_decode(category_bytes, 3, &category);
	g_assert_false(ok);

	memset(&identity, 0, sizeof (identity));
	identity.index = 2;
	identity.category = 3;
	identity.flags = 5;
	identity.identity_length = 6;
	identity.description_length = 7;
	xmms_ctrl_plugin_identity_entry_encode(&identity, encoded);
	g_assert_cmpmem(encoded, 12, identity_bytes, 12);
	ok = xmms_ctrl_plugin_identity_entry_decode(identity_bytes, 12,
						      &identity);
	g_assert_true(ok);
	g_assert_cmpuint(identity.index, ==, 2);
	g_assert_cmpuint(identity.category, ==, 3);
	g_assert_cmpuint(identity.flags, ==, 5);
	g_assert_cmpuint(identity.identity_length, ==, 6);
	g_assert_cmpuint(identity.description_length, ==, 7);
	g_assert_cmpuint(identity.reserved, ==, 0);
	ok = xmms_ctrl_plugin_identity_entry_decode(identity_bytes, 11,
						      &identity);
	g_assert_false(ok);

	memset(&snapshot_entry, 0, sizeof (snapshot_entry));
	snapshot_entry.key_length = 8;
	snapshot_entry.value_length = 9;
	snapshot_entry.found = 1;
	xmms_ctrl_config_snapshot_entry_encode(&snapshot_entry, encoded);
	g_assert_cmpmem(encoded, 16, snapshot_entry_bytes, 16);
	ok = xmms_ctrl_config_snapshot_entry_decode(snapshot_entry_bytes, 16,
							&snapshot_entry);
	g_assert_true(ok);
	g_assert_cmpuint(snapshot_entry.key_length, ==, 8);
	g_assert_cmpuint(snapshot_entry.value_length, ==, 9);
	g_assert_cmpuint(snapshot_entry.found, ==, 1);
	g_assert_cmpuint(snapshot_entry.reserved, ==, 0);

	xmms_ctrl_config_snapshot_header_encode(
		XMMS_CTRL_CONFIG_SNAPSHOT_MAGIC, 0x12345678u, header);
	g_assert_cmpmem(header, 8, "SCMX\x78\x56\x34\x12", 8);
	ok = xmms_ctrl_config_snapshot_header_decode(header, 8, &magic,
						      &count);
	g_assert_true(ok);
	g_assert_cmpuint(magic, ==, XMMS_CTRL_CONFIG_SNAPSHOT_MAGIC);
	g_assert_cmpuint(count, ==, 0x12345678u);
	ok = xmms_ctrl_config_snapshot_header_decode(header, 7, &magic,
						      &count);
	g_assert_false(ok);

	state.category = 4;
	state.enabled = 1;
	xmms_ctrl_plugin_identity_state_encode(&state, encoded);
	g_assert_cmpmem(encoded, 4, "\x04\x00\x01\x00", 4);
	ok = xmms_ctrl_plugin_identity_state_decode(encoded, 4, &state);
	g_assert_true(ok);
	g_assert_cmpuint(state.category, ==, 4);
	g_assert_cmpuint(state.enabled, ==, 1);

	ref.category = 2;
	ref.reserved = 0;
	xmms_ctrl_plugin_identity_ref_encode(&ref, encoded);
	g_assert_cmpmem(encoded, 4, "\x02\x00\x00\x00", 4);
	ok = xmms_ctrl_plugin_identity_ref_decode(encoded, 4, &ref);
	g_assert_true(ok);
	g_assert_cmpuint(ref.category, ==, 2);
	g_assert_cmpuint(ref.reserved, ==, 0);

	g_assert_true(xmms_ctrl_v1_request_command(CMD_PLUGIN_LIST));
	g_assert_true(xmms_ctrl_v1_request_command(CMD_CONFIG_SNAPSHOT));
	g_assert_false(xmms_ctrl_v1_request_command(CMD_SYNC));
	g_assert_false(xmms_ctrl_v1_request_command(CMD_SUBSCRIBE));
	g_assert_false(xmms_ctrl_v1_request_command(CMD_UNSUBSCRIBE));
	g_assert_false(xmms_ctrl_v1_request_command(CMD_PLAYBACK_SNAPSHOT));
	g_assert_false(xmms_ctrl_v1_request_command(CMD_PLAYBACK_STATE));
	g_assert_false(xmms_ctrl_v1_request_command(CMD_PLAYBACK_POSITION));
	g_assert_false(xmms_ctrl_v1_request_command(CMD_SHUTDOWN_EVENT));
	g_assert_false(xmms_ctrl_v1_request_command(CMD_PLUGIN_STATE_SNAPSHOT));
	g_assert_true(xmms_ctrl_v2_request_command(CMD_SYNC));
	g_assert_true(xmms_ctrl_v2_request_command(CMD_SUBSCRIBE));
	g_assert_true(xmms_ctrl_v2_request_command(CMD_PLAYBACK_SNAPSHOT));
	g_assert_true(xmms_ctrl_v2_request_command(CMD_PLUGIN_STATE_SNAPSHOT));
	g_assert_true(xmms_ctrl_v2_request_command(CMD_CONFIG_SNAPSHOT));
	g_assert_false(xmms_ctrl_v2_request_command(CMD_PLAYBACK_STATE));
	g_assert_false(xmms_ctrl_v2_request_command(CMD_PLAYBACK_POSITION));
	g_assert_false(xmms_ctrl_v2_request_command(CMD_SHUTDOWN_EVENT));
	g_assert_false(xmms_ctrl_v2_request_command(CMD_V2_HELLO));
}

void register_ctrlproto_wire_tests(void);
void register_ctrlproto_wire_tests(void)
{
	g_test_add_func("/ctrlproto/batch-wire-layout", test_batch_wire_layout);
}
