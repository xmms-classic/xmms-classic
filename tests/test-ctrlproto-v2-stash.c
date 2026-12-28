#include <errno.h>
#include <glib.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "../libxmms/ctrlproto.h"

static void stash_open_pair(gint sv[2])
{
	gint rc = socketpair(AF_UNIX, SOCK_STREAM, 0, sv);

	g_assert_cmpint(rc, ==, 0);
}

static void stash_send_reply(gint fd, guint32 request_id, guint32 command,
			     guint16 flags, const void *payload,
			     guint32 length)
{
	XmmsCtrlV2FrameHeader header = {
		XMMS_CTRL_PROTOCOL_VERSION_V2, XMMS_CTRL_V2_FRAME_REPLY,
		flags, request_id, command, length
	};

	g_assert_true(xmms_ctrl_v2_send_frame(fd, &header, payload, length));
}

static void send_event(gint fd, guint32 command, gpointer payload,
		       guint32 length)
{
	XmmsCtrlV2FrameHeader header = {
		XMMS_CTRL_PROTOCOL_VERSION_V2, XMMS_CTRL_V2_FRAME_EVENT,
		0, 0, command, length
	};

	g_assert_true(xmms_ctrl_v2_send_frame(fd, &header, payload, length));
}

static void test_client_bounds_event_stash(void)
{
	XmmsCtrlV2Reply reply = { { 0 }, NULL };
	XmmsCtrlV2Client *client;
	gint sv[2];
	guint32 id = 0;
	gint version = 0x09a3;
	guint32 payload[2] = { 0, 0 };
	guint count = 0;
	guint i;

	stash_open_pair(sv);
	client = xmms_ctrl_v2_client_new(sv[0]);
	g_assert_true(xmms_ctrl_v2_client_send_request(
		client, CMD_GET_VERSION, NULL, 0, &id));
	for (i = 0; i < 100; i++)
	{
		payload[0] = i;
		send_event(sv[1], CMD_PLAYBACK_POSITION, payload,
			   sizeof (payload));
	}
	stash_send_reply(sv[1], id, CMD_GET_VERSION, 0, &version, sizeof (version));
	g_assert_cmpint(xmms_ctrl_v2_client_wait_reply(
		client, id, CMD_GET_VERSION, &reply, 1000), ==,
		XMMS_CTRL_V2_OUTCOME_OK);
	g_assert_cmpint(*(gint *) reply.data, ==, version);
	g_free(reply.data);
	reply.data = NULL;
	while (xmms_ctrl_v2_client_next_event(client, &reply, 0) ==
	       XMMS_CTRL_V2_OUTCOME_OK)
	{
		count++;
		g_assert_cmpuint(reply.header.command, ==,
				 CMD_PLAYBACK_POSITION);
		g_assert_cmpuint(((guint32 *) reply.data)[0], ==,
				 100 - XMMS_CTRL_V2_MAX_STASHED_EVENTS +
				 count - 1);
		g_free(reply.data);
		reply.data = NULL;
	}
	g_assert_cmpuint(count, ==, XMMS_CTRL_V2_MAX_STASHED_EVENTS);
	xmms_ctrl_v2_client_free(client);
	close(sv[1]);

	stash_open_pair(sv);
	client = xmms_ctrl_v2_client_new(sv[0]);
	g_assert_true(xmms_ctrl_v2_client_send_request(
		client, CMD_GET_VERSION, NULL, 0, &id));
	for (i = 0; i < 100; i++)
	{
		payload[0] = i;
		send_event(sv[1], CMD_PLAYBACK_STATE, payload,
			   sizeof (payload));
	}
	stash_send_reply(sv[1], id, CMD_GET_VERSION, 0, &version, sizeof (version));
	g_assert_cmpint(xmms_ctrl_v2_client_wait_reply(
		client, id, CMD_GET_VERSION, &reply, 1000), ==,
		XMMS_CTRL_V2_OUTCOME_OK);
	g_free(reply.data);
	reply.data = NULL;
	count = 0;
	while (xmms_ctrl_v2_client_next_event(client, &reply, 0) ==
	       XMMS_CTRL_V2_OUTCOME_OK)
	{
		count++;
		g_assert_cmpuint(reply.header.command, ==, CMD_PLAYBACK_STATE);
		g_assert_cmpuint(((guint32 *) reply.data)[0], ==, 99);
		g_free(reply.data);
		reply.data = NULL;
	}
	g_assert_cmpuint(count, ==, 1);
	xmms_ctrl_v2_client_free(client);
	close(sv[1]);
}

void register_ctrlproto_v2_stash_tests(void);
void register_ctrlproto_v2_stash_tests(void)
{
	g_test_add_func("/ctrlproto/v2-client-bounds-event-stash",
			test_client_bounds_event_stash);
}
