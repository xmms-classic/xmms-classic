/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#if defined(HAVE_CONFIG_H)
#include "config.h"
#endif

#include <glib.h>
#include <string.h>
#include <unistd.h>

#include "ctrlproto.h"
#include "ctrlproto_v2_internal.h"
#include "xmmsctrl.h"

#define SUBSCRIBE_CAPS (XMMS_CTRL_V2_CAP_PING | \
			XMMS_CTRL_V2_CAP_SUBSCRIPTIONS | \
			XMMS_CTRL_V2_CAP_PLUGIN_STATE)
struct XmmsCtrlSubscription
{
	gint session;
	guint32 interests;
	XmmsCtrlV2Client *client;
	XmmsCtrlV2HelloReply hello;
	gboolean have_hello;
	gboolean connected;
	gboolean terminal;
	gboolean legacy_reported;
	guint64 generation;
	guint64 playback_revision;
	guint64 position_revision;
	guint64 playback_id;
	gboolean have_snapshot;
	XmmsCtrlPlaybackSnapshot snapshot;
	gboolean have_plugin_snapshot;
	guint64 plugin_revision;
	XmmsCtrlPluginStateSnapshot pending_plugin;
	gboolean has_pending_plugin;
};

static void subscription_close(XmmsCtrlSubscription *subscription)
{
	if (subscription->client)
		xmms_ctrl_v2_client_free(subscription->client);
	subscription->client = NULL;
	subscription->connected = FALSE;
}

static gboolean decode_reply_snapshot(XmmsCtrlV2Outcome outcome,
				      const XmmsCtrlV2Reply *reply,
				      XmmsCtrlPlaybackSnapshot *snapshot)
{
	if (outcome != XMMS_CTRL_V2_OUTCOME_OK || !reply->data ||
	    reply->header.length != XMMS_CTRL_PLAYBACK_SNAPSHOT_SIZE)
		return FALSE;
	return xmms_ctrl_v2_playback_snapshot_decode(reply->data,
						     reply->header.length,
						     snapshot);
}

static void apply_snapshot(XmmsCtrlSubscription *subscription,
			   const XmmsCtrlPlaybackSnapshot *snapshot)
{
	subscription->snapshot = *snapshot;
	subscription->have_snapshot = TRUE;
	subscription->playback_revision = snapshot->revision;
	subscription->position_revision = snapshot->position_revision;
	subscription->playback_id = snapshot->playback_id;
}

static gboolean subscription_subscribe(XmmsCtrlSubscription *subscription,
				      gint timeout_ms,
				      XmmsCtrlPlaybackSnapshot *snapshot)
{
	XmmsCtrlSubscribeRequest request = {
		subscription->interests, 0
	};
	XmmsCtrlV2Reply reply = { { 0 }, NULL };
	guint8 payload[XMMS_CTRL_SUBSCRIBE_REQUEST_SIZE];
	XmmsCtrlV2Outcome outcome;
	gboolean decoded;

	xmms_ctrl_v2_subscribe_request_encode(&request, payload);
	outcome = xmms_ctrl_v2_client_request(subscription->client,
					      CMD_SUBSCRIBE, payload,
					      sizeof (payload), &reply,
					      timeout_ms);
	decoded = decode_reply_snapshot(outcome, &reply, snapshot);
	g_free(reply.data);
	return decoded;
}

static gboolean subscription_request_snapshot(
	XmmsCtrlSubscription *subscription, gint timeout_ms,
	XmmsCtrlPlaybackSnapshot *snapshot)
{
	XmmsCtrlV2Reply reply = { { 0 }, NULL };
	XmmsCtrlV2Outcome outcome = xmms_ctrl_v2_client_request(
		subscription->client, CMD_PLAYBACK_SNAPSHOT, NULL, 0, &reply,
		timeout_ms);
	gboolean decoded = decode_reply_snapshot(outcome, &reply, snapshot);

	g_free(reply.data);
	return decoded;
}

/* Returns 1 on snapshot, 2 on legacy, 3 on unsupported, 0 on error. */
static gint subscription_connect(XmmsCtrlSubscription *subscription,
				 gint timeout_ms,
				 XmmsCtrlPlaybackSnapshot *snapshot,
				 XmmsCtrlPluginStateSnapshot *plugin,
				 gboolean *has_plugin,
				 gboolean *reconnected, gboolean *replaced)
{
	XmmsCtrlV2HelloReply hello = { 0 };
	XmmsCtrlV2HelloReply previous = subscription->hello;
	gboolean had_hello = subscription->have_hello;
	gint fd;
	gint result;

	*reconnected = FALSE;
	*replaced = FALSE;
	*has_plugin = FALSE;
	memset(plugin, 0, sizeof (*plugin));
	fd = xmms_connect_to_session_timeout(subscription->session,
					     timeout_ms);
	if (fd < 0)
		return 0;
	result = xmms_ctrl_v2_handshake(fd, 2, 2, SUBSCRIBE_CAPS, &hello,
					timeout_ms);
	if (result == XMMS_CTRL_V2_HANDSHAKE_LEGACY)
	{
		close(fd);
		return 2;
	}
	if (result == XMMS_CTRL_V2_HANDSHAKE_UNSUPPORTED)
	{
		close(fd);
		return 3;
	}
	if (result != XMMS_CTRL_V2_HANDSHAKE_OK ||
	    !(hello.capabilities & XMMS_CTRL_V2_CAP_SUBSCRIPTIONS) ||
	    ((subscription->interests & XMMS_CTRL_SUBSCRIBE_PLUGINS) &&
	     !(hello.capabilities & XMMS_CTRL_V2_CAP_PLUGIN_STATE)))
	{
		close(fd);
		return result == XMMS_CTRL_V2_HANDSHAKE_OK ? 3 : 0;
	}
	subscription->client = xmms_ctrl_v2_client_new(fd);
	if (!subscription_subscribe(subscription, timeout_ms, snapshot))
	{
		subscription_close(subscription);
		return 0;
	}
	if (subscription->interests & XMMS_CTRL_SUBSCRIBE_PLUGINS)
	{
		if (!xmms_ctrl_v2_request_plugin_snapshot(
			    subscription->client, timeout_ms, plugin))
		{
			subscription_close(subscription);
			return 0;
		}
		subscription->have_plugin_snapshot = TRUE;
		subscription->plugin_revision = plugin->revision;
		*has_plugin = TRUE;
	}
	subscription->connected = TRUE;
	if (!had_hello)
	{
		subscription->hello = hello;
		subscription->have_hello = TRUE;
		subscription->generation = 1;
	}
	else if (memcmp(previous.instance_id, hello.instance_id,
			XMMS_CTRL_INSTANCE_ID_SIZE) != 0)
	{
		subscription->hello = hello;
		subscription->generation++;
		*replaced = TRUE;
		*reconnected = TRUE;
	}
	else
	{
		subscription->hello = hello;
		*reconnected = TRUE;
	}
	apply_snapshot(subscription, snapshot);
	return 1;
}

static void fill_snapshot_event(XmmsCtrlSubscription *subscription,
				XmmsCtrlSubscriptionEvent *event,
				const XmmsCtrlPlaybackSnapshot *snapshot,
				XmmsCtrlSubscriptionEventKind kind)
{
	memset(event, 0, sizeof (*event));
	event->kind = kind;
	event->hello = subscription->hello;
	event->snapshot = *snapshot;
}

XmmsCtrlSubscription *xmms_ctrl_subscription_new(gint session,
						 guint32 interests)
{
	XmmsCtrlSubscription *subscription;

	if (session < 0 || interests == 0 ||
	    (interests & ~XMMS_CTRL_SUBSCRIBE_MASK) != 0)
		return NULL;
	subscription = g_new0(XmmsCtrlSubscription, 1);
	subscription->session = session;
	subscription->interests = interests;
	return subscription;
}

void xmms_ctrl_subscription_free(XmmsCtrlSubscription *subscription)
{
	if (!subscription)
		return;
	subscription_close(subscription);
	xmms_ctrl_plugin_state_clear(&subscription->pending_plugin);
	g_free(subscription);
}

gboolean xmms_ctrl_subscription_is_connected(
	const XmmsCtrlSubscription *subscription)
{
	return subscription && subscription->connected;
}

guint64 xmms_ctrl_subscription_generation(
	const XmmsCtrlSubscription *subscription)
{
	return subscription ? subscription->generation : 0;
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

static gboolean handle_event(XmmsCtrlSubscription *subscription,
			     const XmmsCtrlV2Reply *reply, gint64 deadline,
			     XmmsCtrlSubscriptionEvent *event)
{
	if (reply->header.type != XMMS_CTRL_V2_FRAME_EVENT)
		return FALSE;
	switch (reply->header.command)
	{
	case CMD_SHUTDOWN_EVENT:
	{
		XmmsCtrlShutdownEvent shutdown;

		if (!reply->data ||
		    !xmms_ctrl_v2_shutdown_event_decode(
			    reply->data, reply->header.length, &shutdown))
			return FALSE;
		memset(event, 0, sizeof (*event));
		event->kind = XMMS_CTRL_SUBSCRIPTION_EVENT_SHUTDOWN;
		event->shutdown_reason = shutdown.reason;
		event->hello = subscription->hello;
		subscription->terminal = TRUE;
		subscription_close(subscription);
		return TRUE;
	}
	case CMD_PLAYBACK_STATE:
	{
		XmmsCtrlPlaybackSnapshot snapshot;

		if (!xmms_ctrl_v2_playback_snapshot_decode(
			    reply->data, reply->header.length, &snapshot))
			return FALSE;
		if (subscription->have_snapshot &&
		    snapshot.revision <= subscription->playback_revision)
			return FALSE;
		if (subscription->have_snapshot &&
		    snapshot.revision != subscription->playback_revision + 1)
		{
			if (!subscription_request_snapshot(
				    subscription, remaining_ms(deadline),
				    &snapshot))
			{
				if (!xmms_ctrl_v2_client_is_open(
					    subscription->client))
				{
					subscription_close(subscription);
				}
				return FALSE;
			}
			apply_snapshot(subscription, &snapshot);
			fill_snapshot_event(subscription, event, &snapshot,
					    XMMS_CTRL_SUBSCRIPTION_EVENT_SNAPSHOT);
			event->resync = TRUE;
			return TRUE;
		}
		apply_snapshot(subscription, &snapshot);
		fill_snapshot_event(subscription, event, &snapshot,
				    XMMS_CTRL_SUBSCRIPTION_EVENT_PLAYBACK);
		return TRUE;
	}
	case CMD_PLAYBACK_POSITION:
	{
		XmmsCtrlPlaybackPosition position;

		if (!xmms_ctrl_v2_playback_position_decode(
			    reply->data, reply->header.length, &position))
			return FALSE;
		if (position.revision <= subscription->position_revision)
			return FALSE;
		if ((subscription->have_snapshot &&
		     position.playback_id != subscription->playback_id) ||
		    position.revision != subscription->position_revision + 1)
		{
			XmmsCtrlPlaybackSnapshot snapshot;

			if (!subscription_request_snapshot(
				    subscription, remaining_ms(deadline),
				    &snapshot))
			{
				if (!xmms_ctrl_v2_client_is_open(
					    subscription->client))
				{
					subscription_close(subscription);
				}
				return FALSE;
			}
			apply_snapshot(subscription, &snapshot);
			fill_snapshot_event(subscription, event, &snapshot,
					    XMMS_CTRL_SUBSCRIPTION_EVENT_SNAPSHOT);
			event->resync = TRUE;
			return TRUE;
		}
		subscription->position_revision = position.revision;
		subscription->snapshot.time_ms = position.time_ms;
		memset(event, 0, sizeof (*event));
		event->kind = XMMS_CTRL_SUBSCRIPTION_EVENT_POSITION;
		event->hello = subscription->hello;
		event->position = position;
		event->snapshot = subscription->snapshot;
		return TRUE;
	}
	case CMD_PLUGIN_STATE:
	{
		XmmsCtrlPluginStateSnapshot state;
		gboolean resync = FALSE;

		if (!xmms_ctrl_v2_plugin_event(
			    subscription->client, reply,
			    remaining_ms(deadline),
			    &subscription->plugin_revision,
			    &subscription->have_plugin_snapshot, &state,
			    &resync))
		{
			if (!xmms_ctrl_v2_client_is_open(
				    subscription->client))
				subscription_close(subscription);
			return FALSE;
		}
		memset(event, 0, sizeof (*event));
		event->kind = resync ?
			XMMS_CTRL_SUBSCRIPTION_EVENT_PLUGIN_SNAPSHOT :
			XMMS_CTRL_SUBSCRIPTION_EVENT_PLUGIN_STATE;
		event->hello = subscription->hello;
		event->plugin = state;
		event->resync = resync;
		return TRUE;
	}
	default:
		return FALSE;
	}
}

gboolean xmms_ctrl_subscription_next(XmmsCtrlSubscription *subscription,
				     XmmsCtrlSubscriptionEvent *event,
				     gint timeout_ms)
{
	gint64 deadline;
	XmmsCtrlPlaybackSnapshot snapshot;
	XmmsCtrlPluginStateSnapshot plugin;
	gboolean has_plugin = FALSE;
	gboolean reconnected = FALSE;
	gboolean replaced = FALSE;
	gint result;

	if (event)
		memset(event, 0, sizeof (*event));
	if (!subscription || !event)
		return FALSE;
	if (subscription->terminal)
		return FALSE;
	deadline = timeout_ms < 0 ? -1 :
		g_get_monotonic_time() + (gint64) timeout_ms * 1000;
	for (;;)
	{
		if (subscription->has_pending_plugin)
		{
			memset(event, 0, sizeof (*event));
			event->kind =
				XMMS_CTRL_SUBSCRIPTION_EVENT_PLUGIN_SNAPSHOT;
			event->hello = subscription->hello;
			event->plugin = subscription->pending_plugin;
			memset(&subscription->pending_plugin, 0,
			       sizeof (subscription->pending_plugin));
			subscription->has_pending_plugin = FALSE;
			return TRUE;
		}
		if (!subscription->connected)
		{
			result = subscription_connect(subscription,
						      remaining_ms(deadline),
						      &snapshot, &plugin,
						      &has_plugin,
						      &reconnected, &replaced);
			if (result == 2 || result == 3)
			{
				subscription->terminal = TRUE;
				event->kind = result == 2 ?
					XMMS_CTRL_SUBSCRIPTION_EVENT_LEGACY :
					XMMS_CTRL_SUBSCRIPTION_EVENT_UNSUPPORTED;
				return TRUE;
			}
			if (result == 1)
			{
				if (has_plugin &&
				    (subscription->interests &
				     (XMMS_CTRL_SUBSCRIBE_PLAYBACK |
				      XMMS_CTRL_SUBSCRIBE_POSITION)) == 0)
				{
					memset(event, 0, sizeof (*event));
					event->kind =
						XMMS_CTRL_SUBSCRIPTION_EVENT_PLUGIN_SNAPSHOT;
					event->hello = subscription->hello;
					event->plugin = plugin;
					event->resync =
						reconnected || replaced;
					event->reconnected = reconnected;
					event->replaced = replaced;
					return TRUE;
				}
				if (has_plugin)
				{
					subscription->pending_plugin = plugin;
					subscription->has_pending_plugin =
						TRUE;
				}
				fill_snapshot_event(subscription, event,
						    &snapshot,
						    XMMS_CTRL_SUBSCRIPTION_EVENT_SNAPSHOT);
				event->resync = reconnected;
				event->reconnected = reconnected;
				event->replaced = replaced;
				return TRUE;
			}
			if (remaining_ms(deadline) == 0)
				return FALSE;
			g_usleep(20000);
			continue;
		}
		{
			XmmsCtrlV2Reply reply = { { 0 }, NULL };
			XmmsCtrlV2Outcome outcome =
				xmms_ctrl_v2_client_next_event(
					subscription->client, &reply,
					remaining_ms(deadline));

			if (outcome == XMMS_CTRL_V2_OUTCOME_DISCONNECTED)
			{
				subscription_close(subscription);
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
			if (handle_event(subscription, &reply, deadline,
					 event))
			{
				g_free(reply.data);
				return TRUE;
			}
			g_free(reply.data);
		}
	}
}
