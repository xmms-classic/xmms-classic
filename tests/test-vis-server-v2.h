#ifndef TEST_VIS_SERVER_V2_H
#define TEST_VIS_SERVER_V2_H

#include "test-vis-server.h"

static gboolean send_v2(gint fd, guint8 type, guint32 request_id,
			guint32 command, const void *payload, guint32 length)
{
	XmmsCtrlV2FrameHeader header = {
		XMMS_CTRL_PROTOCOL_VERSION_V2, type, 0, request_id, command,
		length
	};

	return xmms_ctrl_v2_send_frame(fd, &header, payload, length);
}

static void fill_stream_sample(TestVisServer *server,
			       XmmsCtrlVisRequest *vis,
			       XmmsCtrlVisStreamFrame *sample)
{
	memset(sample, 0, sizeof (*sample));
	fill_frame(server, &sample->frame, vis);
	g_mutex_lock(&server->lock);
	sample->playback_id = 77;
	sample->serial = server->stream_serial;
	sample->time_ms = server->stream_time_ms;
	if (!server->manual_clock)
	{
		server->stream_serial++;
		server->stream_time_ms += 10;
	}
	sample->title_revision = server->title_revision;
	if (vis->title_revision &&
	    vis->title_revision != server->title_revision)
	{
		sample->stream_flags = XMMS_CTRL_VIS_STREAM_FLAG_TITLE;
		g_strlcpy(sample->title, server->stream_title,
			  sizeof (sample->title));
	}
	g_mutex_unlock(&server->lock);
	if (sample->stream_flags & XMMS_CTRL_VIS_STREAM_FLAG_TITLE)
		vis->title_revision = sample->title_revision;
}

static gboolean send_stream_sample(TestVisServer *server, gint fd,
				   guint8 type, guint32 request_id,
				   guint32 command, XmmsCtrlVisRequest *vis)
{
	XmmsCtrlVisStreamFrame sample;
	GByteArray *encoded = NULL;
	gboolean sent = FALSE;

	fill_stream_sample(server, vis, &sample);
	if (xmms_ctrl_v2_vis_stream_frame_encode(&sample, &encoded))
	{
		sent = send_v2(fd, type, request_id, command, encoded->data,
			       encoded->len);
		g_byte_array_free(encoded, TRUE);
	}
	return sent;
}

static void handle_v2_stream(TestVisServer *server, gint fd)
{
	XmmsCtrlV2Reader reader;
	XmmsCtrlVisRequest vis = { 0 };
	gboolean subscribed = FALSE;
	gboolean failed = FALSE;
	guint16 refresh_ms = 50;
	gint64 next_due = 0;

	xmms_ctrl_v2_reader_init(&reader);
	while (!g_atomic_int_get(&server->stop) && !failed)
	{
		gint wait_ms = 20;
		gboolean hold;
		gboolean drop;

		if (subscribed && next_due > 0)
			wait_ms = (gint) MAX(0, (next_due -
				g_get_monotonic_time()) / 1000);
		wait_ms = MIN(wait_ms, 50);
		if (wait_for_fd_timeout(fd, wait_ms) > 0)
		{
			for (;;)
			{
				XmmsCtrlV2FrameHeader v2;
				gpointer payload = NULL;
				XmmsCtrlReadResult result =
					xmms_ctrl_v2_reader_read_any(
						&reader, fd, &v2, &payload);

				if (result == XMMS_CTRL_READ_INCOMPLETE)
					break;
				if (result == XMMS_CTRL_READ_ERROR)
				{
					failed = TRUE;
					break;
				}
				if (v2.command == CMD_PING)
					send_v2(fd, XMMS_CTRL_V2_FRAME_REPLY,
						v2.request_id, CMD_PING, NULL, 0);
				else if (v2.command == CMD_VIS_STREAM)
				{
					XmmsCtrlVisStreamRequest stream;

					if (xmms_ctrl_v2_vis_stream_request_decode(
						    payload, v2.length, &stream))
					{
						vis.wants = stream.wants;
						vis.pcm_channels = stream.pcm_channels;
						vis.freq_channels = stream.freq_channels;
						vis.title_revision = stream.title_revision;
						refresh_ms = MAX(stream.refresh_ms, 10);
						g_mutex_lock(&server->lock);
						server->requests++;
						server->wants = vis.wants;
						server->pcm_channels = vis.pcm_channels;
						server->freq_channels = vis.freq_channels;
						server->holding = server->hold;
						server->drop_stream = FALSE;
						g_mutex_unlock(&server->lock);
						subscribed = TRUE;
						send_stream_sample(server, fd,
							XMMS_CTRL_V2_FRAME_REPLY,
							v2.request_id,
							CMD_VIS_STREAM, &vis);
						next_due = g_get_monotonic_time() +
							(gint64) refresh_ms * 1000;
					}
				}
				g_free(payload);
			}
		}
		if (failed)
			break;
		g_mutex_lock(&server->lock);
		hold = server->hold;
		drop = server->drop_stream;
		if (drop)
			server->drop_stream = FALSE;
		if (subscribed)
			server->holding = hold;
		g_mutex_unlock(&server->lock);
		if (drop)
			break;
		if (!subscribed || hold)
			continue;
		if (g_get_monotonic_time() >= next_due)
		{
			g_mutex_lock(&server->lock);
			server->requests++;
			g_mutex_unlock(&server->lock);
			if (!send_stream_sample(server, fd,
						XMMS_CTRL_V2_FRAME_EVENT, 0,
						CMD_VIS_STREAM_FRAME, &vis))
				break;
			next_due = g_get_monotonic_time() +
				(gint64) refresh_ms * 1000;
		}
	}
	xmms_ctrl_v2_reader_clear(&reader);
	close(fd);
}

#endif
