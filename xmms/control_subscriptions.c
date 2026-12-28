#if defined(HAVE_CONFIG_H)
#include "config.h"
#endif

#include <string.h>

#include "control_subscriptions.h"

struct XmmsCtrlSubscriptions
{
	XmmsCtrlOutbox *outbox;
	GMutex lock;
	GHashTable *interests_by_fd;
	XmmsCtrlPlaybackProvider provider;
	gpointer provider_data;
	guint64 playback_revision;
	guint64 position_revision;
};

static gpointer fd_key(gint fd)
{
	return GINT_TO_POINTER(fd + 1);
}

XmmsCtrlSubscriptions *xmms_ctrl_subscriptions_new(XmmsCtrlOutbox *outbox)
{
	XmmsCtrlSubscriptions *subscriptions =
		g_new0(XmmsCtrlSubscriptions, 1);

	subscriptions->outbox = outbox;
	g_mutex_init(&subscriptions->lock);
	subscriptions->interests_by_fd = g_hash_table_new(g_direct_hash,
							  g_direct_equal);
	return subscriptions;
}

void xmms_ctrl_subscriptions_free(XmmsCtrlSubscriptions *subscriptions)
{
	if (!subscriptions)
		return;
	g_hash_table_destroy(subscriptions->interests_by_fd);
	g_mutex_clear(&subscriptions->lock);
	g_free(subscriptions);
}

void xmms_ctrl_subscriptions_set_provider(
	XmmsCtrlSubscriptions *subscriptions,
	XmmsCtrlPlaybackProvider provider, gpointer user_data)
{
	if (!subscriptions)
		return;
	g_mutex_lock(&subscriptions->lock);
	subscriptions->provider = provider;
	subscriptions->provider_data = user_data;
	g_mutex_unlock(&subscriptions->lock);
}

static gboolean provider_snapshot_locked(
	XmmsCtrlSubscriptions *subscriptions,
	XmmsCtrlPlaybackSnapshot *snapshot)
{
	memset(snapshot, 0, sizeof (*snapshot));
	if (subscriptions->provider &&
	    !subscriptions->provider(subscriptions->provider_data, snapshot))
		return FALSE;
	snapshot->revision = subscriptions->playback_revision;
	snapshot->position_revision = subscriptions->position_revision;
	return TRUE;
}

static GByteArray *encode_snapshot(const XmmsCtrlPlaybackSnapshot *snapshot)
{
	guint8 bytes[XMMS_CTRL_PLAYBACK_SNAPSHOT_SIZE];
	GByteArray *payload = g_byte_array_new();

	xmms_ctrl_v2_playback_snapshot_encode(snapshot, bytes);
	g_byte_array_append(payload, bytes, sizeof (bytes));
	return payload;
}

gboolean xmms_ctrl_subscriptions_subscribe(
	XmmsCtrlSubscriptions *subscriptions, gint fd, guint32 interests,
	GByteArray **reply)
{
	XmmsCtrlPlaybackSnapshot snapshot;
	gboolean ok = FALSE;

	if (reply)
		*reply = NULL;
	if (!subscriptions || fd < 0 || interests == 0 ||
	    (interests & ~XMMS_CTRL_SUBSCRIBE_MASK) != 0)
		return FALSE;
	g_mutex_lock(&subscriptions->lock);
	if (provider_snapshot_locked(subscriptions, &snapshot))
	{
		g_hash_table_replace(subscriptions->interests_by_fd,
				     fd_key(fd),
				     GUINT_TO_POINTER(interests));
		if (reply)
			*reply = encode_snapshot(&snapshot);
		ok = TRUE;
	}
	g_mutex_unlock(&subscriptions->lock);
	return ok;
}

void xmms_ctrl_subscriptions_unsubscribe(
	XmmsCtrlSubscriptions *subscriptions, gint fd)
{
	if (!subscriptions)
		return;
	g_mutex_lock(&subscriptions->lock);
	g_hash_table_remove(subscriptions->interests_by_fd, fd_key(fd));
	g_mutex_unlock(&subscriptions->lock);
}

void xmms_ctrl_subscriptions_remove_fd(
	XmmsCtrlSubscriptions *subscriptions, gint fd)
{
	xmms_ctrl_subscriptions_unsubscribe(subscriptions, fd);
}

gboolean xmms_ctrl_subscriptions_snapshot(
	XmmsCtrlSubscriptions *subscriptions, GByteArray **reply)
{
	XmmsCtrlPlaybackSnapshot snapshot;
	gboolean ok;

	if (reply)
		*reply = NULL;
	if (!subscriptions)
		return FALSE;
	g_mutex_lock(&subscriptions->lock);
	ok = provider_snapshot_locked(subscriptions, &snapshot);
	if (ok && reply)
		*reply = encode_snapshot(&snapshot);
	g_mutex_unlock(&subscriptions->lock);
	return ok;
}

static void queue_event_locked(XmmsCtrlSubscriptions *subscriptions, gint fd,
			       guint32 command, const guint8 *payload,
			       guint32 length)
{
	XmmsCtrlV2FrameHeader header = {
		XMMS_CTRL_PROTOCOL_VERSION_V2, XMMS_CTRL_V2_FRAME_EVENT,
		0, 0, command, length
	};
	GByteArray *frame = NULL;

	if (!xmms_ctrl_v2_frame_encode(&header, payload, length, &frame))
		return;
	xmms_ctrl_outbox_queue_frame(subscriptions->outbox, fd,
				     frame->data, frame->len, TRUE);
	g_byte_array_free(frame, TRUE);
}

static void broadcast_locked(XmmsCtrlSubscriptions *subscriptions,
			     guint32 interest, guint32 command,
			     const guint8 *payload, guint32 length)
{
	GHashTableIter iter;
	gpointer key, value;

	g_hash_table_iter_init(&iter, subscriptions->interests_by_fd);
	while (g_hash_table_iter_next(&iter, &key, &value))
	{
		guint32 interests = GPOINTER_TO_UINT(value);

		if (!(interests & interest))
			continue;
		queue_event_locked(subscriptions,
				   GPOINTER_TO_INT(key) - 1,
				   command, payload, length);
	}
}

void xmms_ctrl_subscriptions_publish_playback(
	XmmsCtrlSubscriptions *subscriptions)
{
	XmmsCtrlPlaybackSnapshot snapshot;
	guint8 payload[XMMS_CTRL_PLAYBACK_SNAPSHOT_SIZE];

	if (!subscriptions)
		return;
	g_mutex_lock(&subscriptions->lock);
	subscriptions->playback_revision++;
	if (subscriptions->playback_revision == 0)
		subscriptions->playback_revision = 1;
	if (provider_snapshot_locked(subscriptions, &snapshot))
	{
		xmms_ctrl_v2_playback_snapshot_encode(&snapshot, payload);
		broadcast_locked(subscriptions, XMMS_CTRL_SUBSCRIBE_PLAYBACK,
				 CMD_PLAYBACK_STATE, payload,
				 sizeof (payload));
	}
	g_mutex_unlock(&subscriptions->lock);
}

void xmms_ctrl_subscriptions_publish_position(
	XmmsCtrlSubscriptions *subscriptions, guint64 playback_id,
	guint32 time_ms)
{
	XmmsCtrlPlaybackPosition position;
	guint8 payload[XMMS_CTRL_PLAYBACK_POSITION_SIZE];

	if (!subscriptions)
		return;
	g_mutex_lock(&subscriptions->lock);
	subscriptions->position_revision++;
	if (subscriptions->position_revision == 0)
		subscriptions->position_revision = 1;
	position.revision = subscriptions->position_revision;
	position.playback_id = playback_id;
	position.time_ms = time_ms;
	position.reserved = 0;
	xmms_ctrl_v2_playback_position_encode(&position, payload);
	broadcast_locked(subscriptions, XMMS_CTRL_SUBSCRIBE_POSITION,
			 CMD_PLAYBACK_POSITION, payload, sizeof (payload));
	g_mutex_unlock(&subscriptions->lock);
}

void xmms_ctrl_subscriptions_publish_shutdown(
	XmmsCtrlSubscriptions *subscriptions, guint32 reason)
{
	XmmsCtrlShutdownEvent shutdown = { reason, 0 };
	guint8 payload[XMMS_CTRL_SHUTDOWN_EVENT_SIZE];

	if (!subscriptions)
		return;
	xmms_ctrl_v2_shutdown_event_encode(&shutdown, payload);
	g_mutex_lock(&subscriptions->lock);
	broadcast_locked(subscriptions, XMMS_CTRL_SUBSCRIBE_MASK,
			 CMD_SHUTDOWN_EVENT, payload, sizeof (payload));
	g_mutex_unlock(&subscriptions->lock);
}

guint xmms_ctrl_subscriptions_count(
	XmmsCtrlSubscriptions *subscriptions)
{
	guint count;

	if (!subscriptions)
		return 0;
	g_mutex_lock(&subscriptions->lock);
	count = g_hash_table_size(subscriptions->interests_by_fd);
	g_mutex_unlock(&subscriptions->lock);
	return count;
}
