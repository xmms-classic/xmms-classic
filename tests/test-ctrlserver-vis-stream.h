#ifndef TEST_CTRLSERVER_VIS_STREAM_H
#define TEST_CTRLSERVER_VIS_STREAM_H

#include <errno.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include "libxmms/ctrlproto.h"
#include "../xmms/control_outbox.h"
#include "../xmms/vis_stream_hub.h"

typedef struct
{
	gint16 marker;
	guint64 serial;
	guint32 time_ms;
	guint64 playback_id;
	guint16 title_revision;
	gchar title[256];
	gboolean valid;
	gint calls;
	XmmsCtrlVisStreamRequest seen_request;
}
HubProvider;

static gboolean hub_provider_sample(gpointer data,
				    const XmmsCtrlVisStreamRequest *request,
				    XmmsCtrlVisStreamFrame *sample)
{
	HubProvider *provider = data;

	provider->calls++;
	provider->seen_request = *request;
	sample->playback_id = provider->playback_id;
	sample->serial = provider->serial;
	sample->time_ms = provider->time_ms;
	sample->frame.flags = provider->valid ?
		XMMS_CTRL_VIS_FRAME_VALID : 0;
	sample->frame.pcm[0][0] = provider->marker;
	sample->title_revision = provider->title_revision;
	g_strlcpy(sample->title, provider->title, sizeof (sample->title));
	return TRUE;
}

static gboolean read_v2_frame_timeout(gint fd, XmmsCtrlV2FrameHeader *hdr,
				      gpointer *data, guint32 *length,
				      gint timeout_ms)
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
			*length = hdr->length;
			xmms_ctrl_v2_reader_clear(&reader);
			return TRUE;
		}
		if (result == XMMS_CTRL_READ_ERROR)
			break;
	}
	xmms_ctrl_v2_reader_clear(&reader);
	return FALSE;
}

static gboolean read_stream_reply(gint fd, guint32 request_id,
				  XmmsCtrlVisStreamFrame *sample)
{
	XmmsCtrlV2FrameHeader hdr;
	gpointer data = NULL;
	guint32 length = 0;
	gboolean ok;

	if (!read_v2_frame_timeout(fd, &hdr, &data, &length, 2000))
		return FALSE;
	ok = hdr.type == XMMS_CTRL_V2_FRAME_REPLY &&
	     hdr.request_id == request_id &&
	     hdr.command == CMD_VIS_STREAM &&
	     xmms_ctrl_v2_vis_stream_frame_decode(data, length, sample);
	g_free(data);
	return ok;
}

static gboolean read_stream_event(gint fd, XmmsCtrlVisStreamFrame *sample,
				  XmmsCtrlV2FrameHeader *hdr, gint timeout_ms)
{
	gpointer data = NULL;
	guint32 length = 0;
	gboolean ok;

	if (!read_v2_frame_timeout(fd, hdr, &data, &length, timeout_ms))
		return FALSE;
	ok = hdr->type == XMMS_CTRL_V2_FRAME_EVENT &&
	     hdr->command == CMD_VIS_STREAM_FRAME &&
	     xmms_ctrl_v2_vis_stream_frame_decode(data, length, sample);
	g_free(data);
	return ok;
}

static void test_vis_stream_wire_layout(void)
{
	XmmsCtrlVisStreamRequest request = {
		XMMS_CTRL_VIS_WANT_PCM | XMMS_CTRL_VIS_WANT_FREQ, 2, 1, 7, 20, 0
	};
	XmmsCtrlVisStreamRequest decoded_request = { 0 };
	XmmsCtrlVisStreamFrame sample;
	XmmsCtrlVisStreamFrame decoded;
	XmmsCtrlV2HelloRequest hello_request = { 2, 2,
		XMMS_CTRL_V2_CAP_PING | XMMS_CTRL_V2_CAP_VIS_STREAM, 0 };
	XmmsCtrlV2HelloReply hello;
	guint8 instance[XMMS_CTRL_INSTANCE_ID_SIZE] = { 1 };
	guint8 bytes[XMMS_CTRL_VIS_STREAM_REQUEST_SIZE];
	guint8 bad[XMMS_CTRL_VIS_STREAM_FRAME_BASE_SIZE + 4];
	GByteArray *encoded = NULL;
	gint i;

	g_assert_cmpuint(XMMS_CTRL_VIS_STREAM_REQUEST_SIZE, ==, 12);
	g_assert_cmpuint(XMMS_CTRL_VIS_STREAM_FRAME_BASE_SIZE, ==, 3104);
	g_assert_cmpuint(XMMS_CTRL_V2_CAP_VIS_STREAM, ==, 8);
	xmms_ctrl_v2_vis_stream_request_encode(&request, bytes);
	g_assert_true(xmms_ctrl_v2_vis_stream_request_decode(
		bytes, sizeof (bytes), &decoded_request));
	g_assert_cmpmem(&request, sizeof (request), &decoded_request,
			sizeof (decoded_request));
	g_assert_false(xmms_ctrl_v2_vis_stream_request_decode(
		bytes, sizeof (bytes) - 1, &decoded_request));

	memset(&sample, 0, sizeof (sample));
	sample.frame.wants = XMMS_CTRL_VIS_WANT_FREQ;
	sample.frame.freq_channels = 1;
	sample.frame.flags = XMMS_CTRL_VIS_FRAME_VALID;
	sample.playback_id = 77;
	sample.serial = 1234;
	sample.time_ms = 5678;
	sample.title_revision = 9;
	sample.stream_flags = XMMS_CTRL_VIS_STREAM_FLAG_TITLE;
	g_strlcpy(sample.title, "Deck the Halls", sizeof (sample.title));
	for (i = 0; i < XMMS_CTRL_VIS_PCM_SAMPLES; i++)
	{
		sample.frame.pcm[0][i] = (gint16) i;
		sample.frame.pcm[1][i] = (gint16) -i;
	}
	for (i = 0; i < XMMS_CTRL_VIS_FREQ_BINS; i++)
		sample.frame.freq[0][i] = (gint16) (i * 3);
	g_assert_true(xmms_ctrl_v2_vis_stream_frame_encode(&sample, &encoded));
	g_assert_cmpuint(encoded->len, ==,
			 XMMS_CTRL_VIS_STREAM_FRAME_BASE_SIZE +
			 strlen("Deck the Halls") + 1);
	g_assert_true(xmms_ctrl_v2_vis_stream_frame_decode(
		encoded->data, encoded->len, &decoded));
	g_assert_cmpuint(decoded.playback_id, ==, sample.playback_id);
	g_assert_cmpuint(decoded.serial, ==, sample.serial);
	g_assert_cmpuint(decoded.time_ms, ==, sample.time_ms);
	g_assert_cmpuint(decoded.title_revision, ==, 9);
	g_assert_cmpstr(decoded.title, ==, "Deck the Halls");
	g_assert_cmpuint(decoded.frame.flags, ==, XMMS_CTRL_VIS_FRAME_VALID);
	g_assert_cmpint(decoded.frame.pcm[0][17], ==, 17);
	g_assert_cmpint(decoded.frame.pcm[1][17], ==, -17);
	g_assert_cmpint(decoded.frame.freq[0][9], ==, 27);
	g_assert_false(xmms_ctrl_v2_vis_stream_frame_decode(
		encoded->data, encoded->len - 1, &decoded));
	memcpy(bad, encoded->data, XMMS_CTRL_VIS_STREAM_FRAME_BASE_SIZE);
	bad[XMMS_CTRL_VIS_STREAM_FRAME_BASE_SIZE] = 'x';
	bad[XMMS_CTRL_VIS_STREAM_FRAME_BASE_SIZE + 1] = '\0';
	g_assert_true(xmms_ctrl_v2_vis_stream_frame_decode(
		bad, XMMS_CTRL_VIS_STREAM_FRAME_BASE_SIZE + 2, &decoded));
	bad[XMMS_CTRL_VIS_STREAM_FRAME_BASE_SIZE + 1] = 'y';
	g_assert_false(xmms_ctrl_v2_vis_stream_frame_decode(
		bad, XMMS_CTRL_VIS_STREAM_FRAME_BASE_SIZE + 2, &decoded));
	memset(&decoded, 0, sizeof (decoded));
	g_assert_false(xmms_ctrl_v2_vis_stream_frame_decode(
		encoded->data, XMMS_CTRL_VIS_STREAM_FRAME_BASE_SIZE,
		&decoded));
	g_byte_array_free(encoded, TRUE);
	g_assert_true(xmms_ctrl_v2_negotiate(&hello_request,
					     XMMS_CTRL_V2_CAP_PING |
					     XMMS_CTRL_V2_CAP_VIS_STREAM,
					     instance, &hello));
	g_assert_true((hello.capabilities & XMMS_CTRL_V2_CAP_VIS_STREAM) != 0);
}

static void test_vis_stream_hub_title_and_stale(void)
{
	HubProvider provider = { 11, 5, 500, 77, 2, "First", TRUE, 0, { 0 } };
	VisStreamHub *hub = vis_stream_hub_new(hub_provider_sample, &provider);
	XmmsCtrlVisStreamRequest request = {
		XMMS_CTRL_VIS_WANT_PCM | XMMS_CTRL_VIS_WANT_FREQ, 2, 1, 1, 20, 0
	};
	XmmsCtrlV2FrameHeader hdr;
	XmmsCtrlVisStreamFrame sample;
	gint sv[2];
	gint64 now = 1000000;

	open_pair(sv);
	g_assert_true(vis_stream_hub_subscribe(hub, sv[1], 42, &request, now));
	g_assert_true(read_stream_reply(sv[0], 42, &sample));
	g_assert_cmpint(sample.frame.pcm[0][0], ==, 11);
	g_assert_true((sample.stream_flags &
		       XMMS_CTRL_VIS_STREAM_FLAG_TITLE) != 0);
	g_assert_cmpstr(sample.title, ==, "First");
	g_assert_cmpuint(sample.title_revision, ==, 2);
	g_assert_cmpuint(provider.seen_request.title_revision, ==, 1);
	provider.marker = 12;
	provider.serial = 6;
	provider.time_ms = 510;
	g_assert_cmpint(vis_stream_hub_tick(hub, now + 10000), ==, 0);
	g_assert_cmpint(vis_stream_hub_tick(hub, now + 20000), ==, 1);
	g_assert_true(read_stream_event(sv[0], &sample, &hdr, 1000));
	g_assert_cmpint(sample.frame.pcm[0][0], ==, 12);
	g_assert_cmpuint(sample.title_revision, ==, 2);
	provider.title_revision = 3;
	g_strlcpy(provider.title, "Second", sizeof (provider.title));
	provider.serial = 7;
	provider.time_ms = 520;
	g_assert_cmpint(vis_stream_hub_tick(hub, now + 40000), ==, 1);
	g_assert_true(read_stream_event(sv[0], &sample, &hdr, 1000));
	g_assert_true((sample.stream_flags &
		       XMMS_CTRL_VIS_STREAM_FLAG_TITLE) != 0);
	g_assert_cmpstr(sample.title, ==, "Second");
	g_assert_cmpuint(sample.title_revision, ==, 3);
	provider.serial = 8;
	provider.time_ms = 530;
	g_assert_cmpint(vis_stream_hub_tick(hub, now + 60000), ==, 1);
	g_assert_true(read_stream_event(sv[0], &sample, &hdr, 1000));
	g_assert_false((sample.stream_flags &
			XMMS_CTRL_VIS_STREAM_FLAG_TITLE) != 0);
	g_assert_cmpuint(provider.seen_request.title_revision, ==, 3);
	provider.serial = 8;
	provider.time_ms = 400;
	g_assert_cmpint(vis_stream_hub_tick(hub, now + 80000), ==, 0);
	g_assert_cmpuint(vis_stream_hub_pending_bytes(hub), ==, 0);
	provider.serial = 7;
	provider.time_ms = 900;
	g_assert_cmpint(vis_stream_hub_tick(hub, now + 100000), ==, 0);
	provider.serial = 9;
	provider.time_ms = 950;
	g_assert_cmpint(vis_stream_hub_tick(hub, now + 120000), ==, 1);
	g_assert_true(read_stream_event(sv[0], &sample, &hdr, 1000));
	g_assert_cmpint(sample.frame.pcm[0][0], ==, 12);
	g_assert_cmpuint(sample.serial, ==, 9);
	vis_stream_hub_unsubscribe(hub, sv[1]);
	g_assert_cmpint(vis_stream_hub_tick(hub, now + 140000), ==, 0);
	g_assert_cmpuint(vis_stream_hub_pending_bytes(hub), ==, 0);
	{
		XmmsCtrlVisStreamRequest invalid = { 0, 1, 1, 0, 20, 0 };

		g_assert_false(vis_stream_hub_subscribe(hub, sv[1], 1,
							&invalid, now));
	}
	g_assert_cmpint(vis_stream_hub_wait_ms(hub, now), ==, -1);
	vis_stream_hub_free(hub);
	close_pair(sv);
}

static void test_vis_stream_hub_dedup_and_idle(void)
{
	HubProvider provider = { 21, 10, 500, 77, 2, "Start", TRUE, 0, { 0 } };
	VisStreamHub *hub = vis_stream_hub_new(hub_provider_sample, &provider);
	XmmsCtrlVisStreamRequest request = {
		XMMS_CTRL_VIS_WANT_FREQ, 1, 1, 1, 20, 0
	};
	XmmsCtrlVisStreamFrame sample;
	XmmsCtrlV2FrameHeader hdr;
	gint sv[2];
	gint64 now = 3000000;

	open_pair(sv);
	g_assert_true(vis_stream_hub_subscribe(hub, sv[1], 9, &request, now));
	g_assert_true(read_stream_reply(sv[0], 9, &sample));
	g_assert_cmpuint(sample.serial, ==, 10);
	g_assert_true((sample.stream_flags &
		       XMMS_CTRL_VIS_STREAM_FLAG_TITLE) != 0);
	provider.time_ms = 520;
	g_assert_cmpint(vis_stream_hub_tick(hub, now + 20000), ==, 0);
	g_assert_false(read_stream_event(sv[0], &sample, &hdr, 100));
	provider.title_revision = 3;
	g_strlcpy(provider.title, "Updated", sizeof (provider.title));
	g_assert_cmpint(vis_stream_hub_tick(hub, now + 40000), ==, 1);
	g_assert_true(read_stream_event(sv[0], &sample, &hdr, 1000));
	g_assert_true((sample.stream_flags &
		       XMMS_CTRL_VIS_STREAM_FLAG_TITLE) != 0);
	g_assert_cmpstr(sample.title, ==, "Updated");
	provider.serial = 0;
	provider.valid = FALSE;
	provider.time_ms = 0;
	g_assert_cmpint(vis_stream_hub_tick(hub, now + 60000), ==, 1);
	g_assert_true(read_stream_event(sv[0], &sample, &hdr, 1000));
	g_assert_cmpuint(sample.serial, ==, 0);
	g_assert_cmpuint(sample.frame.flags, ==, 0);
	g_assert_cmpint(vis_stream_hub_tick(hub, now + 80000), ==, 0);
	g_assert_false(read_stream_event(sv[0], &sample, &hdr, 100));
	provider.serial = 11;
	provider.valid = TRUE;
	provider.time_ms = 600;
	g_assert_cmpint(vis_stream_hub_tick(hub, now + 100000), ==, 1);
	g_assert_true(read_stream_event(sv[0], &sample, &hdr, 1000));
	g_assert_cmpuint(sample.serial, ==, 11);
	g_assert_cmpuint(sample.frame.flags, ==, XMMS_CTRL_VIS_FRAME_VALID);
	vis_stream_hub_unsubscribe(hub, sv[1]);
	vis_stream_hub_free(hub);
	close_pair(sv);
}

static void test_vis_stream_hub_stalled_and_control(void)
{
	HubProvider provider = { 1, 1, 100, 77, 0, "", TRUE, 0, { 0 } };
	VisStreamHub *hub = vis_stream_hub_new(hub_provider_sample, &provider);
	XmmsCtrlVisStreamRequest request = {
		XMMS_CTRL_VIS_WANT_FREQ, 1, 1, 0, 10, 0
	};
	XmmsCtrlOutbox *outbox = xmms_ctrl_outbox_new();
	XmmsCtrlVisStreamFrame sample;
	XmmsCtrlV2FrameHeader hdr;
	gint stream_sv[2];
	gint ctl_sv[2];
	gint small = 4096;
	gint64 now = 2000000;
	gboolean found_latest = FALSE;
	gint i;

	open_pair(stream_sv);
	open_pair(ctl_sv);
	gint set_rc = setsockopt(stream_sv[1], SOL_SOCKET, SO_SNDBUF,
				 &small, sizeof (small));

	g_assert_cmpint(set_rc, ==, 0);
	set_rc = setsockopt(stream_sv[0], SOL_SOCKET, SO_RCVBUF,
			    &small, sizeof (small));
	g_assert_cmpint(set_rc, ==, 0);
	g_assert_true(vis_stream_hub_subscribe(hub, stream_sv[1], 7,
					       &request, now));
	g_assert_true(read_stream_reply(stream_sv[0], 7, &sample));
	for (i = 0; i < 200; i++)
	{
		provider.marker = (gint16) (i + 2);
		provider.serial = (guint64) (i + 2);
		provider.time_ms = (guint32) (200 + i * 10);
		g_assert_cmpint(vis_stream_hub_tick(
			hub, now + (i + 1) * 10000), >=, 0);
	}
	g_assert_cmpuint(vis_stream_hub_pending_bytes(hub), <=,
			 2 * XMMS_CTRL_VIS_STREAM_FRAME_BASE_SIZE);
	g_assert_cmpint(provider.calls, >=, 1);
	g_assert_cmpint(provider.calls, <=, 8);
	g_assert_true(xmms_ctrl_outbox_queue_reply(outbox, ctl_sv[1],
						   "ok", 2, FALSE, FALSE));
	{
		struct pollfd pfd;
		guint prepared;
		gint polled;
		gint processed;

		prepared = xmms_ctrl_outbox_prepare_poll(outbox, &pfd, 0, 1);
		g_assert_cmpuint(prepared, ==, 1);
		polled = poll(&pfd, 1, 1000);
		g_assert_cmpint(polled, >, 0);
		processed = xmms_ctrl_outbox_process_poll(outbox, &pfd, 1);
		g_assert_cmpint(processed, >, 0);
	}
	{
		ServerPktHeader header;
		gpointer payload = NULL;
		struct timeval tv = { 1, 0 };
		gint set_rc = setsockopt(ctl_sv[0], SOL_SOCKET, SO_RCVTIMEO,
					 &tv, sizeof (tv));

		g_assert_cmpint(set_rc, ==, 0);
		g_assert_true(xmms_ctrl_recv_reply(ctl_sv[0], &header,
						   &payload));
		g_assert_cmpuint(header.data_length, ==, 2);
		g_assert_cmpmem(payload, 2, "ok", 2);
		g_free(payload);
	}
	g_assert_cmpuint(xmms_ctrl_outbox_pending_count(outbox), ==, 0);
	provider.marker = 500;
	provider.serial = 500;
	provider.time_ms = 9000;
	g_assert_cmpint(vis_stream_hub_tick(hub, now + 3000000), >=, 0);
	{
		gint64 deadline = g_get_monotonic_time() + 3 * G_TIME_SPAN_SECOND;

		while (g_get_monotonic_time() < deadline && !found_latest)
		{
			vis_stream_hub_tick(hub, now +
					    (gint64) i * 10000);
			if (read_stream_event(stream_sv[0], &sample, &hdr,
					      20) &&
			    sample.frame.pcm[0][0] == 500)
				found_latest = TRUE;
			i++;
		}
	}
	g_assert_true(found_latest);
	g_assert_cmpuint(vis_stream_hub_pending_bytes(hub), <=,
			 2 * XMMS_CTRL_VIS_STREAM_FRAME_BASE_SIZE);
	vis_stream_hub_free(hub);
	xmms_ctrl_outbox_free(outbox);
	close(stream_sv[0]);
	close(stream_sv[1]);
	close(ctl_sv[0]);
}

#endif
