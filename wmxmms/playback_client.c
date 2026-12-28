#include "playback_client.h"

#include <string.h>

struct WmxPlaybackClient
{
	gint session;
	XmmsCtrlSubscription *subscription;
	gboolean fallback;
	gboolean connected;
	WmxPlaybackState state;
};

WmxPlaybackClient *wmx_playback_client_new(gint session)
{
	WmxPlaybackClient *client = g_new0(WmxPlaybackClient, 1);

	client->session = session;
	return client;
}

void wmx_playback_client_free(WmxPlaybackClient *client)
{
	if (!client)
		return;
	xmms_ctrl_subscription_free(client->subscription);
	g_free(client);
}

static void apply_snapshot(WmxPlaybackClient *client,
			   const XmmsCtrlPlaybackSnapshot *snapshot,
			   gboolean replaced)
{
	WmxPlaybackState *state = &client->state;

	state->playing = snapshot->state == XMMS_CTRL_PLAYBACK_PLAYING ||
			 snapshot->state == XMMS_CTRL_PLAYBACK_PAUSED;
	state->paused = snapshot->state == XMMS_CTRL_PLAYBACK_PAUSED;
	state->volume_left = (gint) snapshot->volume_left;
	state->volume_right = (gint) snapshot->volume_right;
	state->playlist_pos = (gint) snapshot->playlist_pos;
	state->playlist_length = (gint) snapshot->playlist_length;
	state->time_ms = (gint) snapshot->time_ms;
	state->playback_id = snapshot->playback_id;
	state->generation = xmms_ctrl_subscription_generation(
		client->subscription);
	g_strlcpy(state->title, snapshot->title, sizeof (state->title));
	if (replaced)
		state->replaced = TRUE;
}

static gboolean apply_event(WmxPlaybackClient *client,
			    const XmmsCtrlSubscriptionEvent *event)
{
	switch (event->kind)
	{
	case XMMS_CTRL_SUBSCRIPTION_EVENT_SNAPSHOT:
		apply_snapshot(client, &event->snapshot, event->replaced);
		return TRUE;
	case XMMS_CTRL_SUBSCRIPTION_EVENT_PLAYBACK:
		apply_snapshot(client, &event->snapshot, FALSE);
		return TRUE;
	case XMMS_CTRL_SUBSCRIPTION_EVENT_POSITION:
		client->state.time_ms = (gint) event->position.time_ms;
		client->state.playback_id = event->position.playback_id;
		return TRUE;
	case XMMS_CTRL_SUBSCRIPTION_EVENT_SHUTDOWN:
		client->state.shutdown = TRUE;
		client->connected = FALSE;
		return FALSE;
	case XMMS_CTRL_SUBSCRIPTION_EVENT_LEGACY:
	case XMMS_CTRL_SUBSCRIPTION_EVENT_UNSUPPORTED:
		client->fallback = TRUE;
		client->connected = FALSE;
		xmms_ctrl_subscription_free(client->subscription);
		client->subscription = NULL;
		return FALSE;
	case XMMS_CTRL_SUBSCRIPTION_EVENT_NONE:
	default:
		return FALSE;
	}
}

WmxPlaybackMode wmx_playback_client_update(WmxPlaybackClient *client,
					   gint timeout_ms,
					   WmxPlaybackState *state)
{
	XmmsCtrlSubscriptionEvent event;
	gboolean got_event = FALSE;
	gboolean shutdown = FALSE;

	if (state)
		memset(state, 0, sizeof (*state));
	if (!client)
		return WMX_PLAYBACK_MODE_FALLBACK;
	client->state.replaced = FALSE;
	client->state.shutdown = FALSE;
	if (client->fallback)
		goto fallback;
	if (!client->subscription)
	{
		client->subscription = xmms_ctrl_subscription_new(
			client->session,
			XMMS_CTRL_SUBSCRIBE_PLAYBACK |
			XMMS_CTRL_SUBSCRIBE_POSITION);
		if (!client->subscription)
		{
			client->fallback = TRUE;
			goto fallback;
		}
	}
	for (;;)
	{
		gint wait_ms = got_event ? 0 : timeout_ms;

		if (!xmms_ctrl_subscription_next(client->subscription,
						 &event, wait_ms))
			break;
		got_event = TRUE;
		if (!apply_event(client, &event))
		{
			if (client->state.shutdown)
				shutdown = TRUE;
			break;
		}
	}
	client->connected = client->subscription &&
		xmms_ctrl_subscription_is_connected(client->subscription);
	if (!client->connected || shutdown)
		goto fallback;
	if (state)
		*state = client->state;
	return WMX_PLAYBACK_MODE_SUBSCRIBED;

fallback:
	if (state)
		*state = client->state;
	return WMX_PLAYBACK_MODE_FALLBACK;
}
