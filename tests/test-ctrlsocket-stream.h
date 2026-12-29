#ifndef TEST_CTRLSOCKET_STREAM_H
#define TEST_CTRLSOCKET_STREAM_H

static VisStreamHub *test_stream_hub;
static gint test_stream_frames;

static gboolean test_stream_sample(
	gpointer data, const XmmsCtrlVisStreamRequest *request,
	XmmsCtrlVisStreamFrame *sample)
{
	(void) data;
	(void) request;
	test_stream_frames++;
	sample->playback_id = 1;
	sample->serial = (guint64) test_stream_frames;
	sample->time_ms = (guint32) (test_stream_frames * 10);
	sample->frame.flags = XMMS_CTRL_VIS_FRAME_VALID;
	sample->frame.pcm[0][0] = (gint16) test_stream_frames;
	return TRUE;
}

void ctrlsocket_backend_init(XmmsCtrlOutbox *outbox)
{
	(void) outbox;
	g_clear_pointer(&test_stream_hub, vis_stream_hub_free);
	test_stream_frames = 0;
	test_stream_hub = vis_stream_hub_new(test_stream_sample, NULL);
}
void ctrlsocket_backend_shutdown_notify(void) {}
void ctrlsocket_backend_client_closed(gint fd)
{
	vis_stream_hub_unsubscribe(test_stream_hub, fd);
}
gboolean ctrlsocket_vis_stream_subscribe(
	gint fd, guint32 request_id, const XmmsCtrlVisStreamRequest *request)
{
	return vis_stream_hub_subscribe(test_stream_hub, fd, request_id,
					request, g_get_monotonic_time());
}
gboolean ctrlsocket_vis_stream_is_active(gint fd)
{
	return vis_stream_hub_has_client(test_stream_hub, fd);
}
void ctrlsocket_vis_stream_tick(void)
{
	vis_stream_hub_tick(test_stream_hub, g_get_monotonic_time());
}
gint ctrlsocket_vis_stream_wait_ms(void)
{
	return vis_stream_hub_wait_ms(test_stream_hub, g_get_monotonic_time());
}
void ctrlsocket_backend_shutdown(void)
{
	g_clear_pointer(&test_stream_hub, vis_stream_hub_free);
}
void ctrlsocket_backend_reap(void) {}

static gboolean read_v2_frame_timeout(gint fd, XmmsCtrlV2FrameHeader *hdr,
				      gpointer *data, gint timeout_ms)
{
	XmmsCtrlV2Reader reader;
	gint64 deadline = g_get_monotonic_time() +
		(gint64) timeout_ms * G_TIME_SPAN_MILLISECOND;

	xmms_ctrl_v2_reader_init(&reader);
	while (g_get_monotonic_time() < deadline)
	{
		struct pollfd pfd = { fd, POLLIN, 0 };
		XmmsCtrlReadResult result;
		gint ready = poll(&pfd, 1, 20);

		if (ready <= 0)
			continue;
		result = xmms_ctrl_v2_reader_read_any(&reader, fd, hdr, data);
		if (result == XMMS_CTRL_READ_COMPLETE)
		{
			xmms_ctrl_v2_reader_clear(&reader);
			return TRUE;
		}
		if (result == XMMS_CTRL_READ_ERROR)
			break;
	}
	xmms_ctrl_v2_reader_clear(&reader);
	return FALSE;
}

static gboolean send_v2_stream_request(gint fd, guint32 request_id)
{
	XmmsCtrlVisStreamRequest request = {
		XMMS_CTRL_VIS_WANT_PCM, 1, 1, 0, 10, 0
	};
	guint8 payload[XMMS_CTRL_VIS_STREAM_REQUEST_SIZE];
	XmmsCtrlV2FrameHeader header = {
		XMMS_CTRL_PROTOCOL_VERSION_V2, XMMS_CTRL_V2_FRAME_REQUEST,
		0, request_id, CMD_VIS_STREAM, sizeof (payload)
	};
	GByteArray *frame = NULL;
	gint ok;

	xmms_ctrl_v2_vis_stream_request_encode(&request, payload);
	if (!xmms_ctrl_v2_frame_encode(&header, payload, sizeof (payload),
				       &frame))
		return FALSE;
	ok = xmms_ctrl_write_all(fd, frame->data, frame->len) ==
		(gint) frame->len;
	g_byte_array_free(frame, TRUE);
	return ok;
}

static gboolean open_stream_client(gint *fd_out, guint32 request_id,
				   XmmsCtrlVisStreamFrame *sample)
{
	XmmsCtrlV2HelloReply reply = { 0 };
	XmmsCtrlV2FrameHeader hdr;
	gpointer data = NULL;
	gint fd = client_connect();
	gboolean ok;

	if (xmms_ctrl_v2_handshake(fd, 2, 2,
				   XMMS_CTRL_V2_CAP_PING |
				   XMMS_CTRL_V2_CAP_VIS_STREAM,
				   &reply, 2000) !=
	    XMMS_CTRL_V2_HANDSHAKE_OK)
	{
		close(fd);
		return FALSE;
	}
	ok = send_v2_stream_request(fd, request_id) &&
	     read_v2_frame_timeout(fd, &hdr, &data, 2000) &&
	     hdr.type == XMMS_CTRL_V2_FRAME_REPLY &&
	     hdr.request_id == request_id &&
	     hdr.command == CMD_VIS_STREAM &&
	     xmms_ctrl_v2_vis_stream_frame_decode(data, hdr.length, sample);
	g_free(data);
	if (!ok)
	{
		close(fd);
		return FALSE;
	}
	*fd_out = fd;
	return TRUE;
}

static void wait_until_stream_pending(void)
{
	gint64 deadline = g_get_monotonic_time() + 2 * G_TIME_SPAN_SECOND;

	while (vis_stream_hub_pending_bytes(test_stream_hub) == 0 &&
	       g_get_monotonic_time() < deadline)
	{
		vis_stream_hub_tick(test_stream_hub, g_get_monotonic_time());
		g_usleep(1000);
	}
	g_assert_cmpuint(vis_stream_hub_pending_bytes(test_stream_hub), >, 0);
}

static void test_vis_stream_isolation(void)
{
	XmmsCtrlVisStreamFrame sample;
	gint stream_fd;
	gint control_fd;
	gint stalled_calls;
	gint i;
	gboolean opened;

	reset_counters();
	socket_up();
	opened = open_stream_client(&stream_fd, 71, &sample);
	g_assert_true(opened);
	g_assert_cmpint(sample.frame.pcm[0][0], ==, 1);
	wait_until_stream_pending();
	stalled_calls = test_stream_frames;
	for (i = 0; i < 100; i++)
		vis_stream_hub_tick(test_stream_hub,
				    g_get_monotonic_time() + i * 100000);
	g_assert_cmpint(test_stream_frames, ==, stalled_calls);

	control_fd = client_connect();
	send_request(control_fd, CMD_GET_PLAYLIST_POS, NULL, 0);
	g_assert_cmpint(expect_position_reply(control_fd), ==, TEST_POSITION);
	close(control_fd);
	close(stream_fd);
	socket_down();
}

static void test_vis_stream_rejects_mixed_commands(void)
{
	XmmsCtrlVisStreamFrame sample;
	XmmsCtrlV2FrameHeader hdr;
	gpointer data = NULL;
	gint stream_fd;
	gint request_id = 99;
	gint64 deadline;
	gboolean opened;

	reset_counters();
	socket_up();
	opened = open_stream_client(&stream_fd, 72, &sample);
	g_assert_true(opened);
	g_assert_true(xmms_ctrl_v2_send_ping(stream_fd, request_id));

	deadline = g_get_monotonic_time() + 2 * G_TIME_SPAN_SECOND;
	while (vis_stream_hub_client_count(test_stream_hub) > 0 &&
	       g_get_monotonic_time() < deadline)
	{
		if (read_v2_frame_timeout(stream_fd, &hdr, &data, 50))
		{
			g_assert_false(hdr.type == XMMS_CTRL_V2_FRAME_REPLY &&
				       hdr.command == CMD_PING);
			g_free(data);
			data = NULL;
		}
	}
	g_assert_cmpuint(vis_stream_hub_client_count(test_stream_hub), ==, 0);
	g_free(data);
	close(stream_fd);
	socket_down();
}

#endif
