#include "frame_poll.h"

#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include "libxmms/xmmsctrl.h"
#include "libxmms/trace.h"

#define FRAME_POLL_TIMEOUT_MS 1000
#define STREAM_CAPS (XMMS_CTRL_V2_CAP_PING | XMMS_CTRL_V2_CAP_VIS_STREAM)

struct VisFrameStream
{
	gint session;
	XmmsCtrlVisRequest request;
	gboolean want_title;
	guint refresh_ms;
	XmmsCtrlV2Client *client;
	XmmsCtrlV2HelloReply hello;
	gboolean have_hello;
	gboolean connected;
	gboolean terminal;
	VisFrameStreamEventKind terminal_kind;
	gboolean terminal_reported;
	guint64 generation;
	gboolean have_last;
	guint64 last_serial;
	guint64 last_playback_id;
	guint32 last_time_ms;
};

gboolean vis_frame_poll(gint session, guint16 wants, guint16 pcm_channels,
			guint16 freq_channels, XmmsCtrlVisFrame *frame)
{
	XmmsCtrlVisRequest request = { wants, pcm_channels, freq_channels, 0 };

	return vis_frame_poll_title(session, &request, frame, NULL);
}

gboolean vis_frame_poll_title(gint session, XmmsCtrlVisRequest *request,
			      XmmsCtrlVisFrame *frame, gchar **changed)
{
	ServerPktHeader header;
	struct timeval timeout = {
		FRAME_POLL_TIMEOUT_MS / 1000,
		(FRAME_POLL_TIMEOUT_MS % 1000) * 1000
	};
	gint64 started = xmms_trace_enabled() ? g_get_monotonic_time() : 0;
	gpointer reply = NULL;
	gint fd;
	gboolean ok = FALSE;

	if (changed)
		*changed = NULL;
	if (!frame || !request)
		return FALSE;
	fd = xmms_connect_to_session_timeout(session, FRAME_POLL_TIMEOUT_MS);
	if (fd == -1)
		return FALSE;
	if (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout,
		       sizeof (timeout)) < 0 ||
	    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout,
		       sizeof (timeout)) < 0)
	{
		close(fd);
		return FALSE;
	}
	if (xmms_ctrl_send_request(fd, CMD_VIS_FRAME, request,
				   sizeof (*request)) &&
	    xmms_ctrl_recv_reply(fd, &header, &reply) &&
	    (header.data_length == sizeof (*frame) ||
	     (request->title_revision && changed &&
	      header.data_length == sizeof (XmmsCtrlVisTitleFrame))))
	{
		if (header.data_length == sizeof (XmmsCtrlVisTitleFrame))
		{
			XmmsCtrlVisTitleFrame *update = reply;

			update->title[sizeof (update->title) - 1] = '\0';
			*changed = g_utf8_make_valid(update->title, -1);
			request->title_revision = update->title_revision;
		}
		memcpy(frame, reply, sizeof (*frame));
		ok = TRUE;
	}
	g_free(reply);
	close(fd);
	/* One stage per successful poll round trip: connect, request and
	 * reply are the client-side socket wait. */
	if (ok)
		xmms_trace_stage_waited("vis.client.socket-wait", started);
	return ok;
}

static void stream_close(VisFrameStream *stream)
{
	if (stream->client)
		xmms_ctrl_v2_client_free(stream->client);
	stream->client = NULL;
	stream->connected = FALSE;
}

static void stream_reset_freshness(VisFrameStream *stream)
{
	stream->have_last = FALSE;
	stream->last_serial = 0;
	stream->last_playback_id = 0;
	stream->last_time_ms = 0;
}

VisFrameStream *vis_frame_stream_new(gint session,
				     const XmmsCtrlVisRequest *request,
				     guint refresh_ms)
{
	VisFrameStream *stream;

	if (session < 0 || !request || !request->wants ||
	    (request->wants & ~(XMMS_CTRL_VIS_WANT_PCM |
				XMMS_CTRL_VIS_WANT_FREQ)) != 0)
		return NULL;
	stream = g_new0(VisFrameStream, 1);
	stream->session = session;
	stream->request = *request;
	stream->want_title = request->title_revision != 0;
	stream->refresh_ms = CLAMP(refresh_ms,
				   XMMS_CTRL_VIS_STREAM_MIN_REFRESH_MS,
				   XMMS_CTRL_VIS_STREAM_MAX_REFRESH_MS);
	stream->terminal_kind = VIS_FRAME_STREAM_NONE;
	return stream;
}

void vis_frame_stream_free(VisFrameStream *stream)
{
	if (!stream)
		return;
	stream_close(stream);
	g_free(stream);
}

gboolean vis_frame_stream_is_connected(const VisFrameStream *stream)
{
	return stream && stream->connected;
}

static gboolean sample_is_stale(const VisFrameStream *stream,
				const XmmsCtrlVisStreamFrame *sample)
{
	if (!stream->have_last || !sample->serial)
		return FALSE;
	if (stream->last_serial &&
	    sample->serial < stream->last_serial)
		return TRUE;
	if (sample->serial == stream->last_serial &&
	    sample->playback_id == stream->last_playback_id &&
	    sample->time_ms < stream->last_time_ms)
		return TRUE;
	return FALSE;
}

static gboolean accept_sample(VisFrameStream *stream,
			      const XmmsCtrlVisStreamFrame *sample,
			      gboolean reconnected, gboolean replaced,
			      VisFrameStreamEvent *event)
{
	if (sample_is_stale(stream, sample))
		return FALSE;
	if (sample->serial)
	{
		stream->have_last = TRUE;
		stream->last_serial = sample->serial;
		stream->last_playback_id = sample->playback_id;
		stream->last_time_ms = sample->time_ms;
	}
	memset(event, 0, sizeof (*event));
	event->kind = VIS_FRAME_STREAM_FRAME;
	event->reconnected = reconnected;
	event->replaced = replaced;
	event->generation = stream->generation;
	event->playback_id = sample->playback_id;
	event->serial = sample->serial;
	event->time_ms = sample->time_ms;
	event->title_revision = stream->request.title_revision;
	event->frame = sample->frame;
	if ((sample->stream_flags & XMMS_CTRL_VIS_STREAM_FLAG_TITLE) &&
	    stream->want_title)
	{
		gchar *valid = g_utf8_make_valid(sample->title, -1);

		g_strlcpy(event->title, valid, sizeof (event->title));
		g_free(valid);
		event->has_title = TRUE;
		event->title_revision = sample->title_revision;
		stream->request.title_revision = sample->title_revision;
	}
	return TRUE;
}

static gint stream_connect(VisFrameStream *stream, gint timeout_ms,
			   VisFrameStreamEvent *event)
{
	XmmsCtrlV2HelloReply hello = { 0 };
	XmmsCtrlV2HelloReply previous = stream->hello;
	gboolean had_hello = stream->have_hello;
	gboolean reconnected = had_hello;
	gboolean replaced = FALSE;
	XmmsCtrlVisStreamRequest request;
	XmmsCtrlV2Reply reply = { { 0 }, NULL };
	XmmsCtrlVisStreamFrame sample;
	guint8 payload[XMMS_CTRL_VIS_STREAM_REQUEST_SIZE];
	XmmsCtrlV2Outcome outcome;
	gint connect_timeout = timeout_ms > 0 ?
		MIN(timeout_ms, FRAME_POLL_TIMEOUT_MS) :
		FRAME_POLL_TIMEOUT_MS;
	gint fd = xmms_connect_to_session_timeout(stream->session,
						  connect_timeout);
	gint result;

	if (fd < 0)
		return 0;
	result = xmms_ctrl_v2_handshake(fd, 2, 2, STREAM_CAPS, &hello,
					connect_timeout);
	if (result == XMMS_CTRL_V2_HANDSHAKE_LEGACY)
	{
		close(fd);
		return 2;
	}
	if (result != XMMS_CTRL_V2_HANDSHAKE_OK ||
	    !(hello.capabilities & XMMS_CTRL_V2_CAP_VIS_STREAM))
	{
		close(fd);
		return result == XMMS_CTRL_V2_HANDSHAKE_UNSUPPORTED ||
		       result == XMMS_CTRL_V2_HANDSHAKE_OK ? 3 : 0;
	}
	if (had_hello &&
	    memcmp(previous.instance_id, hello.instance_id,
		   XMMS_CTRL_INSTANCE_ID_SIZE) != 0)
	{
		stream->generation++;
		replaced = TRUE;
		stream_reset_freshness(stream);
		if (stream->want_title)
			stream->request.title_revision = 1;
	}
	else if (!had_hello)
		stream->generation = 1;
	stream->client = xmms_ctrl_v2_client_new(fd);
	memset(&request, 0, sizeof (request));
	request.wants = stream->request.wants;
	request.pcm_channels = stream->request.pcm_channels;
	request.freq_channels = stream->request.freq_channels;
	request.title_revision = stream->request.title_revision;
	request.refresh_ms = stream->refresh_ms;
	xmms_ctrl_v2_vis_stream_request_encode(&request, payload);
	outcome = xmms_ctrl_v2_client_request(stream->client, CMD_VIS_STREAM,
					      payload, sizeof (payload),
					      &reply, connect_timeout);
	if (outcome != XMMS_CTRL_V2_OUTCOME_OK || !reply.data ||
	    reply.header.type != XMMS_CTRL_V2_FRAME_REPLY ||
	    reply.header.command != CMD_VIS_STREAM ||
	    !xmms_ctrl_v2_vis_stream_frame_decode(reply.data,
						  reply.header.length,
						  &sample))
	{
		g_free(reply.data);
		stream_close(stream);
		if (outcome == XMMS_CTRL_V2_OUTCOME_REJECTED)
			return 3;
		return 0;
	}
	g_free(reply.data);
	stream->hello = hello;
	stream->have_hello = TRUE;
	stream->connected = TRUE;
	if (xmms_trace_enabled())
	{
		gchar detail[96];

		g_snprintf(detail, sizeof (detail),
			   "generation=%" G_GUINT64_FORMAT " replaced=%d reconnected=%d",
			   stream->generation, replaced ? 1 : 0,
			   reconnected ? 1 : 0);
		xmms_trace_stage("vis.stream-connected", detail);
	}
	if (accept_sample(stream, &sample, reconnected, replaced, event))
		return 1;
	return 4;
}

static gint remaining_ms(gint64 deadline)
{
	gint64 left;

	if (deadline < 0)
		return -1;
	left = deadline - g_get_monotonic_time();
	if (left <= 0)
		return 0;
	return (gint) ((left + 999) / 1000);
}

gboolean vis_frame_stream_next(VisFrameStream *stream,
			       VisFrameStreamEvent *event, gint timeout_ms)
{
	gint64 started = xmms_trace_enabled() ? g_get_monotonic_time() : 0;
	gint64 deadline = timeout_ms < 0 ? -1 :
		g_get_monotonic_time() + (gint64) timeout_ms * 1000;

	if (event)
		memset(event, 0, sizeof (*event));
	if (!stream || !event)
		return FALSE;
	for (;;)
	{
		if (!stream->connected)
		{
			gint result;

			if (stream->terminal)
			{
				if (stream->terminal_reported)
					return FALSE;
				stream->terminal_reported = TRUE;
				event->kind = stream->terminal_kind;
				return TRUE;
			}
			result = stream_connect(stream, remaining_ms(deadline),
						event);
			if (result == 1)
			{
				if (started)
					xmms_trace_stage_waited(
						"vis.client.socket-wait",
						started);
				return TRUE;
			}
			if (result == 2 || result == 3)
			{
				stream->terminal = TRUE;
				stream->terminal_reported = TRUE;
				stream->terminal_kind = result == 2 ?
					VIS_FRAME_STREAM_LEGACY :
					VIS_FRAME_STREAM_UNSUPPORTED;
				event->kind = stream->terminal_kind;
				return TRUE;
			}
			if (result == 4)
				continue;
			return FALSE;
		}
		{
			XmmsCtrlV2Reply reply = { { 0 }, NULL };
			XmmsCtrlV2Outcome outcome =
				xmms_ctrl_v2_client_next_event(
					stream->client, &reply,
					remaining_ms(deadline));
			XmmsCtrlVisStreamFrame sample;
			gboolean accepted;

			if (outcome == XMMS_CTRL_V2_OUTCOME_DISCONNECTED)
			{
				stream_close(stream);
				g_free(reply.data);
				if (remaining_ms(deadline) == 0)
					return FALSE;
				continue;
			}
			if (outcome != XMMS_CTRL_V2_OUTCOME_OK)
			{
				g_free(reply.data);
				return FALSE;
			}
			if (reply.header.type == XMMS_CTRL_V2_FRAME_EVENT &&
			    reply.header.command == CMD_VIS_STREAM_FRAME &&
			    xmms_ctrl_v2_vis_stream_frame_decode(
				    reply.data, reply.header.length, &sample))
			{
				accepted = accept_sample(stream, &sample, FALSE,
							 FALSE, event);
				g_free(reply.data);
				if (accepted)
				{
					if (started)
						xmms_trace_stage_waited(
							"vis.client.socket-wait",
							started);
					return TRUE;
				}
				if (remaining_ms(deadline) == 0)
					return FALSE;
				continue;
			}
			g_free(reply.data);
			if (remaining_ms(deadline) == 0)
				return FALSE;
		}
	}
}
