#include <string.h>
#include "../libxmms/ctrlproto.h"

static void test_v2_subscription_wire(void)
{
	XmmsCtrlPlaybackSnapshot snapshot = { 0 };
	XmmsCtrlPlaybackSnapshot decoded;
	XmmsCtrlPlaybackPosition position = { 7, 99, 1234, 0 };
	XmmsCtrlPlaybackPosition decoded_position;
	XmmsCtrlSubscribeRequest request = { XMMS_CTRL_SUBSCRIBE_PLAYBACK |
					     XMMS_CTRL_SUBSCRIBE_POSITION, 0 };
	XmmsCtrlSubscribeRequest decoded_request;
	XmmsCtrlShutdownEvent shutdown = {
		XMMS_CTRL_SHUTDOWN_INTENTIONAL, 0
	};
	XmmsCtrlShutdownEvent decoded_shutdown;
	guint8 snapshot_bytes[XMMS_CTRL_PLAYBACK_SNAPSHOT_SIZE];
	guint8 position_bytes[XMMS_CTRL_PLAYBACK_POSITION_SIZE];
	guint8 subscribe_bytes[XMMS_CTRL_SUBSCRIBE_REQUEST_SIZE];
	guint8 shutdown_bytes[XMMS_CTRL_SHUTDOWN_EVENT_SIZE];

	g_assert_cmpuint(XMMS_CTRL_V2_CAP_SUBSCRIPTIONS, ==, 4);
	g_assert_cmpuint(CMD_SYNC, ==, 79);
	g_assert_cmpuint(CMD_SUBSCRIBE, ==, 80);
	g_assert_cmpuint(CMD_UNSUBSCRIBE, ==, 81);
	g_assert_cmpuint(CMD_PLAYBACK_SNAPSHOT, ==, 82);
	g_assert_cmpuint(CMD_PLAYBACK_STATE, ==, 83);
	g_assert_cmpuint(CMD_PLAYBACK_POSITION, ==, 84);
	g_assert_cmpuint(CMD_SHUTDOWN_EVENT, ==, 85);
	g_assert_cmpuint(XMMS_CTRL_PLAYBACK_SNAPSHOT_SIZE, ==, 312);
	g_assert_cmpuint(XMMS_CTRL_PLAYBACK_POSITION_SIZE, ==, 24);

	snapshot.revision = 0x0102030405060708u;
	snapshot.position_revision = 0x1112131415161718u;
	snapshot.playback_id = 42;
	snapshot.playlist_pos = 3;
	snapshot.playlist_length = 9;
	snapshot.state = XMMS_CTRL_PLAYBACK_PLAYING;
	snapshot.time_ms = 1500;
	snapshot.flags = XMMS_CTRL_PLAYBACK_FLAG_REPEAT;
	snapshot.volume_left = 80;
	snapshot.volume_right = 70;
	g_strlcpy(snapshot.title, "Northern Lights", sizeof (snapshot.title));
	xmms_ctrl_v2_playback_snapshot_encode(&snapshot, snapshot_bytes);
	g_assert_cmpmem(snapshot_bytes, 8, "\x08\x07\x06\x05\x04\x03\x02\x01", 8);
	g_assert_cmpuint(snapshot_bytes[16], ==, 42);
	g_assert_cmpmem(snapshot_bytes + 56, 15, "Northern Lights", 15);
	g_assert_cmpuint(snapshot_bytes[56 + 15], ==, 0);
	g_assert_true(xmms_ctrl_v2_playback_snapshot_decode(
		snapshot_bytes, sizeof (snapshot_bytes), &decoded));
	g_assert_cmpuint(decoded.revision, ==, snapshot.revision);
	g_assert_cmpuint(decoded.position_revision, ==,
			 snapshot.position_revision);
	g_assert_cmpuint(decoded.playback_id, ==, 42);
	g_assert_cmpuint(decoded.playlist_pos, ==, 3);
	g_assert_cmpuint(decoded.playlist_length, ==, 9);
	g_assert_cmpuint(decoded.state, ==, XMMS_CTRL_PLAYBACK_PLAYING);
	g_assert_cmpuint(decoded.time_ms, ==, 1500);
	g_assert_cmpuint(decoded.flags, ==, XMMS_CTRL_PLAYBACK_FLAG_REPEAT);
	g_assert_cmpuint(decoded.volume_left, ==, 80);
	g_assert_cmpuint(decoded.volume_right, ==, 70);
	g_assert_cmpstr(decoded.title, ==, "Northern Lights");
	g_assert_false(xmms_ctrl_v2_playback_snapshot_decode(
		snapshot_bytes, sizeof (snapshot_bytes) - 1, &decoded));
	memset(snapshot_bytes + 56, 'x',
	       XMMS_CTRL_PLAYBACK_TITLE_MAX);
	g_assert_false(xmms_ctrl_v2_playback_snapshot_decode(
		snapshot_bytes, sizeof (snapshot_bytes), &decoded));

	xmms_ctrl_v2_subscribe_request_encode(&request, subscribe_bytes);
	g_assert_cmpuint(subscribe_bytes[0], ==, 3);
	g_assert_true(xmms_ctrl_v2_subscribe_request_decode(
		subscribe_bytes, sizeof (subscribe_bytes), &decoded_request));
	g_assert_cmpuint(decoded_request.interests, ==, 3);
	g_assert_false(xmms_ctrl_v2_subscribe_request_decode(
		subscribe_bytes, sizeof (subscribe_bytes) - 1,
		&decoded_request));

	xmms_ctrl_v2_playback_position_encode(&position, position_bytes);
	g_assert_true(xmms_ctrl_v2_playback_position_decode(
		position_bytes, sizeof (position_bytes), &decoded_position));
	g_assert_cmpuint(decoded_position.revision, ==, 7);
	g_assert_cmpuint(decoded_position.playback_id, ==, 99);
	g_assert_cmpuint(decoded_position.time_ms, ==, 1234);
	g_assert_false(xmms_ctrl_v2_playback_position_decode(
		position_bytes, 23, &decoded_position));

	xmms_ctrl_v2_shutdown_event_encode(&shutdown, shutdown_bytes);
	g_assert_true(xmms_ctrl_v2_shutdown_event_decode(
		shutdown_bytes, sizeof (shutdown_bytes), &decoded_shutdown));
	g_assert_cmpuint(decoded_shutdown.reason, ==,
			 XMMS_CTRL_SHUTDOWN_INTENTIONAL);
	g_assert_false(xmms_ctrl_v2_shutdown_event_decode(
		shutdown_bytes, 7, &decoded_shutdown));
}

void register_ctrlproto_v2_subscription_tests(void);
void register_ctrlproto_v2_subscription_tests(void)
{
	g_test_add_func("/ctrlproto/v2-subscription-wire",
			test_v2_subscription_wire);
}
