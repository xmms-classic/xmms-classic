#include "wmx-fake-server.h"
#include "wmx-fake-server-internal.h"

#include <errno.h>
#include <poll.h>
#include <string.h>
#include <unistd.h>

#include "../libxmms/ctrlproto.h"

static gboolean read_v2_request(WmxFakeServer *server, gint fd,
				XmmsCtrlV2Reader *reader,
				XmmsCtrlV2FrameHeader *header, gpointer *data)
{
	for (;;)
	{
		struct pollfd pfd = { fd, POLLIN, 0 };
		gint ready;

		if (g_atomic_int_get(&server->stop))
			return FALSE;
		ready = poll(&pfd, 1, 100);
		if (ready < 0 && errno == EINTR)
			continue;
		if (ready < 0)
			return FALSE;
		if (ready == 0)
			continue;
		switch (xmms_ctrl_v2_reader_read(reader, fd, header, data))
		{
		case XMMS_CTRL_READ_COMPLETE:
			return TRUE;
		case XMMS_CTRL_READ_ERROR:
			return FALSE;
		default:
			break;
		}
	}
}

static void send_v2_snapshot_reply(WmxFakeServer *server, gint fd,
				   guint32 request_id, guint32 command)
{
	XmmsCtrlPlaybackSnapshot snapshot;
	XmmsCtrlV2FrameHeader frame = {
		XMMS_CTRL_PROTOCOL_VERSION_V2, XMMS_CTRL_V2_FRAME_REPLY,
		0, request_id, command, XMMS_CTRL_PLAYBACK_SNAPSHOT_SIZE
	};
	guint8 payload[XMMS_CTRL_PLAYBACK_SNAPSHOT_SIZE];

	memset(&snapshot, 0, sizeof (snapshot));
	g_mutex_lock(&server->lock);
	snapshot.revision = server->revision;
	snapshot.position_revision = server->position_revision;
	snapshot.playback_id = server->playback_id;
	snapshot.playlist_pos = (guint32) server->playlist_pos;
	snapshot.playlist_length = (guint32) server->playlist_length;
	snapshot.state = server->playing ? XMMS_CTRL_PLAYBACK_PLAYING :
		XMMS_CTRL_PLAYBACK_STOPPED;
	snapshot.time_ms = (guint32) server->output_time;
	snapshot.volume_left = (guint32) server->volume_left;
	snapshot.volume_right = (guint32) server->volume_right;
	g_strlcpy(snapshot.title, server->title, sizeof (snapshot.title));
	g_mutex_unlock(&server->lock);
	xmms_ctrl_v2_playback_snapshot_encode(&snapshot, payload);
	xmms_ctrl_v2_send_frame(fd, &frame, payload, sizeof (payload));
}

void wmx_fake_subscription_loop(WmxFakeServer *server, gint fd,
			      const ClientPktHeader *first_header,
			      gpointer first_data, gsize first_length)
{
	XmmsCtrlV2HelloRequest request;
	XmmsCtrlV2HelloReply hello;
	XmmsCtrlV2FrameHeader frame = {
		XMMS_CTRL_PROTOCOL_VERSION_V2, XMMS_CTRL_V2_FRAME_REPLY,
		0, 0, CMD_V2_HELLO, XMMS_CTRL_V2_HELLO_REPLY_SIZE
	};
	XmmsCtrlV2Reader reader;
	XmmsCtrlV2FrameHeader header;
	gpointer data = NULL;
	guint8 payload[XMMS_CTRL_V2_HELLO_REPLY_SIZE];
	guint8 hello_payload[XMMS_CTRL_V2_HELLO_REPLY_SIZE];

	(void) first_header;
	if (!first_data ||
	    !xmms_ctrl_v2_probe_decode(first_data, (guint32) first_length,
				       &request))
		return;
	if (!xmms_ctrl_v2_negotiate(&request,
				    XMMS_CTRL_V2_CAP_PING |
				    XMMS_CTRL_V2_CAP_SUBSCRIPTIONS,
				    server->instance_id, &hello))
		return;
	xmms_ctrl_v2_hello_reply_encode(&hello, hello_payload);
	if (!xmms_ctrl_v2_send_frame(fd, &frame, hello_payload,
				     sizeof (hello_payload)))
		return;
	xmms_ctrl_v2_reader_init(&reader);
	while (!g_atomic_int_get(&server->stop))
	{
		if (!read_v2_request(server, fd, &reader, &header, &data))
			break;
		if (header.command == CMD_SUBSCRIBE)
		{
			g_mutex_lock(&server->lock);
			server->subscribe_count++;
			server->subscription_fd = fd;
			g_mutex_unlock(&server->lock);
			send_v2_snapshot_reply(server, fd, header.request_id,
					       header.command);
		}
		else if (header.command == CMD_PLAYBACK_SNAPSHOT)
			send_v2_snapshot_reply(server, fd, header.request_id,
					       header.command);
		else if (header.command == CMD_SYNC)
		{
			XmmsCtrlV2FrameHeader reply = {
				XMMS_CTRL_PROTOCOL_VERSION_V2,
				XMMS_CTRL_V2_FRAME_REPLY, 0,
				header.request_id, CMD_SYNC, 0
			};

			xmms_ctrl_v2_send_frame(fd, &reply, NULL, 0);
		}
		g_free(data);
		data = NULL;
		if (server->subscribe_count > 0 &&
		    header.command == CMD_SUBSCRIBE)
			break;
	}
	xmms_ctrl_v2_reader_clear(&reader);
	if (g_atomic_int_get(&server->stop))
		return;
	for (;;)
	{
		WmxFakePosition *position = NULL;
		guint8 position_payload[XMMS_CTRL_PLAYBACK_POSITION_SIZE];

		g_mutex_lock(&server->lock);
		while (!g_atomic_int_get(&server->stop) &&
		       g_queue_is_empty(&server->positions))
			g_cond_wait(&server->cond, &server->lock);
		if (g_atomic_int_get(&server->stop))
		{
			g_mutex_unlock(&server->lock);
			break;
		}
		position = g_queue_pop_head(&server->positions);
		g_mutex_unlock(&server->lock);
		{
			XmmsCtrlPlaybackPosition update = {
				position->revision, position->playback_id,
				position->time_ms, 0
			};
			XmmsCtrlV2FrameHeader event = {
				XMMS_CTRL_PROTOCOL_VERSION_V2,
				XMMS_CTRL_V2_FRAME_EVENT, 0, 0,
				CMD_PLAYBACK_POSITION,
				XMMS_CTRL_PLAYBACK_POSITION_SIZE
			};

			xmms_ctrl_v2_playback_position_encode(&update,
							      position_payload);
			if (!xmms_ctrl_v2_send_frame(fd, &event,
						    position_payload,
						    sizeof (position_payload)))
			{
				g_free(position);
				break;
			}
		}
		g_free(position);
	}
}

