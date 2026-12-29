/*  XMMS - Cross-platform multimedia player
 *
 *  Legacy visualization frame request adapter and v2 vis stream hub.
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "vis_frame_request.h"

#include <errno.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "vis_frame.h"

#define VIS_STREAM_RETRY_MS 10

typedef struct
{
	gint fd;
	guint32 request_id;
	XmmsCtrlVisStreamRequest request;
	guint16 refresh_ms;
	gint64 next_due_us;
	GByteArray *reply;
	gsize reply_offset;
	GByteArray *frame;
	gsize frame_offset;
	GByteArray *next_frame;
	gboolean have_last;
	guint64 last_serial;
	guint64 last_playback_id;
	guint32 last_time_ms;
}
VisStreamClient;

struct VisStreamHub
{
	GMutex lock;
	GHashTable *clients;
	VisStreamSampleFunc sample;
	gpointer sample_data;
};

gboolean vis_frame_serve_request_serial(gint time_ms,
					const XmmsCtrlVisRequest *request,
					XmmsCtrlVisFrame *frame,
					guint64 *serial)
{
	VisFormatRequest formats;

	if (serial)
		*serial = 0;
	if (!request || !frame)
		return FALSE;
	formats.pcm = (request->wants & XMMS_CTRL_VIS_WANT_PCM) != 0;
	formats.freq = (request->wants & XMMS_CTRL_VIS_WANT_FREQ) != 0;
	formats.pcm_channels = CLAMP(request->pcm_channels, 1, 2);
	formats.freq_channels = CLAMP(request->freq_channels, 1, 2);
	if (!formats.pcm && !formats.freq)
	{
		frame->pcm_channels = 0;
		frame->freq_channels = 0;
		frame->flags = 0;
		return FALSE;
	}
	frame->pcm_channels = formats.pcm ? formats.pcm_channels : 0;
	frame->freq_channels = formats.freq ? formats.freq_channels : 0;
	if (!vis_frame_read_prepared_serial(time_ms, &formats, frame->pcm,
					    frame->freq, serial))
	{
		vis_frame_request_formats(&formats);
		frame->flags = 0;
		if (serial)
			*serial = 0;
		return FALSE;
	}
	frame->flags = XMMS_CTRL_VIS_FRAME_VALID;
	return TRUE;
}

gboolean vis_frame_serve_request(gint time_ms,
				 const XmmsCtrlVisRequest *request,
				 XmmsCtrlVisFrame *frame)
{
	return vis_frame_serve_request_serial(time_ms, request, frame, NULL);
}

static gpointer fd_key(gint fd)
{
	return GINT_TO_POINTER(fd + 1);
}

static void stream_client_free(gpointer data)
{
	VisStreamClient *client = data;

	if (!client)
		return;
	if (client->reply)
		g_byte_array_free(client->reply, TRUE);
	if (client->frame)
		g_byte_array_free(client->frame, TRUE);
	if (client->next_frame)
		g_byte_array_free(client->next_frame, TRUE);
	g_free(client);
}

static gboolean valid_request(const XmmsCtrlVisStreamRequest *request)
{
	if (!request || !request->wants ||
	    (request->wants & ~(XMMS_CTRL_VIS_WANT_PCM |
				XMMS_CTRL_VIS_WANT_FREQ)) != 0)
		return FALSE;
	return TRUE;
}

static XmmsCtrlVisStreamRequest normalize_request(
	const XmmsCtrlVisStreamRequest *request)
{
	XmmsCtrlVisStreamRequest normalized = *request;

	normalized.pcm_channels = CLAMP(request->pcm_channels, 1, 2);
	normalized.freq_channels = CLAMP(request->freq_channels, 1, 2);
	normalized.refresh_ms = request->refresh_ms ?
		CLAMP(request->refresh_ms, XMMS_CTRL_VIS_STREAM_MIN_REFRESH_MS,
		      XMMS_CTRL_VIS_STREAM_MAX_REFRESH_MS) :
		XMMS_CTRL_VIS_STREAM_DEFAULT_REFRESH_MS;
	normalized.reserved = 0;
	return normalized;
}

static gboolean build_sample(VisStreamHub *hub,
			     XmmsCtrlVisStreamRequest *request,
			     XmmsCtrlVisStreamFrame *sample)
{
	memset(sample, 0, sizeof (*sample));
	if (hub->sample &&
	    !hub->sample(hub->sample_data, request, sample))
	{
		memset(sample, 0, sizeof (*sample));
	}
	sample->frame.wants = request->wants;
	sample->frame.pcm_channels =
		(request->wants & XMMS_CTRL_VIS_WANT_PCM) ?
		request->pcm_channels : 0;
	sample->frame.freq_channels =
		(request->wants & XMMS_CTRL_VIS_WANT_FREQ) ?
		request->freq_channels : 0;
	if (request->title_revision &&
	    sample->title_revision != request->title_revision)
	{
		sample->stream_flags = XMMS_CTRL_VIS_STREAM_FLAG_TITLE;
		request->title_revision = sample->title_revision;
	}
	else
	{
		sample->stream_flags = 0;
		sample->title[0] = '\0';
		if (!request->title_revision)
			sample->title_revision = 0;
		else
			sample->title_revision = request->title_revision;
	}
	sample->title[XMMS_CTRL_VIS_STREAM_TITLE_MAX - 1] = '\0';
	return TRUE;
}

static GByteArray *wrap_v2_frame(guint8 type, guint32 request_id,
				 guint32 command,
				 const XmmsCtrlVisStreamFrame *sample)
{
	XmmsCtrlV2FrameHeader header = {
		XMMS_CTRL_PROTOCOL_VERSION_V2, type, 0, request_id, command, 0
	};
	GByteArray *payload = NULL;
	GByteArray *frame = NULL;

	if (!xmms_ctrl_v2_vis_stream_frame_encode(sample, &payload))
		return NULL;
	header.length = payload->len;
	if (!xmms_ctrl_v2_frame_encode(&header, payload->data, payload->len,
				       &frame))
	{
		g_byte_array_free(payload, TRUE);
		return NULL;
	}
	g_byte_array_free(payload, TRUE);
	return frame;
}

static gint send_buffer(gint fd, GByteArray *buffer, gsize *offset)
{
	ssize_t sent;

	if (!buffer || *offset >= buffer->len)
		return 1;
	do
	{
		sent = send(fd, buffer->data + *offset,
			    buffer->len - *offset,
			    MSG_DONTWAIT | MSG_NOSIGNAL);
	}
	while (sent < 0 && errno == EINTR);
	if (sent > 0)
	{
		*offset += (gsize) sent;
		return *offset >= buffer->len ? 1 : 2;
	}
	if (sent < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
		return 0;
	return -1;
}

static gboolean flush_client(VisStreamClient *client)
{
	gboolean progress = TRUE;

	while (progress)
	{
		gint result;

		progress = FALSE;
		if (client->reply)
		{
			result = send_buffer(client->fd, client->reply,
					     &client->reply_offset);
			if (result < 0)
				return FALSE;
			if (result == 1)
			{
				g_byte_array_free(client->reply, TRUE);
				client->reply = NULL;
				client->reply_offset = 0;
				progress = TRUE;
				continue;
			}
			if (result == 0)
				return TRUE;
			continue;
		}
		if (!client->frame && client->next_frame)
		{
			client->frame = client->next_frame;
			client->next_frame = NULL;
			client->frame_offset = 0;
			progress = TRUE;
			continue;
		}
		if (!client->frame)
			break;
		result = send_buffer(client->fd, client->frame,
				     &client->frame_offset);
		if (result < 0)
			return FALSE;
		if (result == 1)
		{
			g_byte_array_free(client->frame, TRUE);
			client->frame = NULL;
			client->frame_offset = 0;
			progress = TRUE;
		}
		else if (result == 0)
			return TRUE;
	}
	return TRUE;
}

static void queue_latest_frame(VisStreamClient *client, GByteArray *frame)
{
	if (!client->frame || client->frame_offset == 0)
	{
		if (client->frame)
			g_byte_array_free(client->frame, TRUE);
		client->frame = frame;
		client->frame_offset = 0;
		return;
	}
	if (client->next_frame)
		g_byte_array_free(client->next_frame, TRUE);
	client->next_frame = frame;
}

static gboolean sample_is_stale(const VisStreamClient *client,
				const XmmsCtrlVisStreamFrame *sample)
{
	if (!client->have_last || !sample->serial)
		return FALSE;
	if (client->last_serial &&
	    sample->serial < client->last_serial)
		return TRUE;
	if (sample->serial == client->last_serial &&
	    sample->playback_id == client->last_playback_id &&
	    sample->time_ms < client->last_time_ms)
		return TRUE;
	return FALSE;
}

static void note_sample(VisStreamClient *client,
			const XmmsCtrlVisStreamFrame *sample)
{
	if (!sample->serial)
		return;
	client->have_last = TRUE;
	client->last_serial = sample->serial;
	client->last_playback_id = sample->playback_id;
	client->last_time_ms = sample->time_ms;
}

VisStreamHub *vis_stream_hub_new(VisStreamSampleFunc sample, gpointer user_data)
{
	VisStreamHub *hub = g_new0(VisStreamHub, 1);

	g_mutex_init(&hub->lock);
	hub->clients = g_hash_table_new_full(g_direct_hash, g_direct_equal, NULL,
					     stream_client_free);
	hub->sample = sample;
	hub->sample_data = user_data;
	return hub;
}

void vis_stream_hub_free(VisStreamHub *hub)
{
	if (!hub)
		return;
	g_hash_table_destroy(hub->clients);
	g_mutex_clear(&hub->lock);
	g_free(hub);
}

gboolean vis_stream_hub_subscribe(VisStreamHub *hub, gint fd,
				  guint32 request_id,
				  const XmmsCtrlVisStreamRequest *request,
				  gint64 now_us)
{
	XmmsCtrlVisStreamRequest normalized;
	XmmsCtrlVisStreamFrame sample;
	VisStreamClient *client;
	GByteArray *reply;
	gboolean ok;

	if (!hub || fd < 0 || !valid_request(request))
		return FALSE;
	normalized = normalize_request(request);
	g_mutex_lock(&hub->lock);
	if (!g_hash_table_lookup(hub->clients, fd_key(fd)) &&
	    g_hash_table_size(hub->clients) >= VIS_STREAM_MAX_CLIENTS)
	{
		g_mutex_unlock(&hub->lock);
		return FALSE;
	}
	build_sample(hub, &normalized, &sample);
	reply = wrap_v2_frame(XMMS_CTRL_V2_FRAME_REPLY, request_id,
			      CMD_VIS_STREAM, &sample);
	if (!reply)
	{
		g_mutex_unlock(&hub->lock);
		return FALSE;
	}
	client = g_new0(VisStreamClient, 1);
	client->fd = fd;
	client->request_id = request_id;
	client->request = normalized;
	client->refresh_ms = normalized.refresh_ms;
	client->next_due_us = now_us + (gint64) client->refresh_ms * 1000;
	client->reply = reply;
	note_sample(client, &sample);
	ok = flush_client(client);
	if (!ok)
	{
		stream_client_free(client);
		g_mutex_unlock(&hub->lock);
		return FALSE;
	}
	g_hash_table_replace(hub->clients, fd_key(fd), client);
	g_mutex_unlock(&hub->lock);
	return TRUE;
}

void vis_stream_hub_unsubscribe(VisStreamHub *hub, gint fd)
{
	if (!hub)
		return;
	g_mutex_lock(&hub->lock);
	g_hash_table_remove(hub->clients, fd_key(fd));
	g_mutex_unlock(&hub->lock);
}

gint vis_stream_hub_tick(VisStreamHub *hub, gint64 now_us)
{
	GHashTableIter iter;
	gpointer key;
	gpointer value;
	gint events = 0;

	if (!hub)
		return 0;
	g_mutex_lock(&hub->lock);
	g_hash_table_iter_init(&iter, hub->clients);
	while (g_hash_table_iter_next(&iter, &key, &value))
	{
		VisStreamClient *client = value;
		XmmsCtrlVisStreamRequest request;
		XmmsCtrlVisStreamFrame sample;
		GByteArray *frame;

		if (!flush_client(client))
		{
			g_hash_table_iter_remove(&iter);
			events++;
			continue;
		}
		if (now_us < client->next_due_us)
			continue;
		request = client->request;
		build_sample(hub, &request, &sample);
		client->next_due_us = now_us +
			(gint64) client->refresh_ms * 1000;
		if (sample_is_stale(client, &sample))
			continue;
		frame = wrap_v2_frame(XMMS_CTRL_V2_FRAME_EVENT, 0,
				      CMD_VIS_STREAM_FRAME, &sample);
		if (!frame)
			continue;
		client->request.title_revision = request.title_revision;
		note_sample(client, &sample);
		queue_latest_frame(client, frame);
		if (!flush_client(client))
		{
			g_hash_table_iter_remove(&iter);
		}
		events++;
	}
	g_mutex_unlock(&hub->lock);
	return events;
}

gint vis_stream_hub_wait_ms(VisStreamHub *hub, gint64 now_us)
{
	GHashTableIter iter;
	gpointer value;
	gint best = -1;

	if (!hub)
		return -1;
	g_mutex_lock(&hub->lock);
	g_hash_table_iter_init(&iter, hub->clients);
	while (g_hash_table_iter_next(&iter, NULL, &value))
	{
		VisStreamClient *client = value;
		gint wait_ms;

		if (client->reply || client->frame || client->next_frame)
			wait_ms = VIS_STREAM_RETRY_MS;
		else
		{
			gint64 left = client->next_due_us - now_us;

			wait_ms = left <= 0 ? 0 :
				(gint) ((left + 999) / 1000);
		}
		if (best < 0 || wait_ms < best)
			best = wait_ms;
	}
	g_mutex_unlock(&hub->lock);
	return best;
}

gsize vis_stream_hub_pending_bytes(VisStreamHub *hub)
{
	GHashTableIter iter;
	gpointer value;
	gsize total = 0;

	if (!hub)
		return 0;
	g_mutex_lock(&hub->lock);
	g_hash_table_iter_init(&iter, hub->clients);
	while (g_hash_table_iter_next(&iter, NULL, &value))
	{
		VisStreamClient *client = value;

		if (client->reply)
			total += client->reply->len - client->reply_offset;
		if (client->frame)
			total += client->frame->len - client->frame_offset;
		if (client->next_frame)
			total += client->next_frame->len;
	}
	g_mutex_unlock(&hub->lock);
	return total;
}
