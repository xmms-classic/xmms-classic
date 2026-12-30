/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef XMMS_CTRLPROTO_SUBSCRIPTION_H
#define XMMS_CTRLPROTO_SUBSCRIPTION_H

#include "ctrlproto.h"

#define XMMS_CTRL_SUBSCRIBE_PLAYBACK	(1u << 0)
#define XMMS_CTRL_SUBSCRIBE_POSITION	(1u << 1)
#define XMMS_CTRL_SUBSCRIBE_PLUGINS	(1u << 2)
#define XMMS_CTRL_SUBSCRIBE_MASK	(XMMS_CTRL_SUBSCRIBE_PLAYBACK | \
					 XMMS_CTRL_SUBSCRIBE_POSITION | \
					 XMMS_CTRL_SUBSCRIBE_PLUGINS)
#define XMMS_CTRL_PLAYBACK_TITLE_MAX	256
#define XMMS_CTRL_PLAYBACK_SNAPSHOT_SIZE	312
#define XMMS_CTRL_PLAYBACK_POSITION_SIZE	24
#define XMMS_CTRL_SUBSCRIBE_REQUEST_SIZE	8
#define XMMS_CTRL_SHUTDOWN_EVENT_SIZE	8
#define XMMS_CTRL_PLUGIN_STATE_MAGIC	0x584d5054u
#define XMMS_CTRL_PLUGIN_STATE_HEADER_SIZE	16
#define XMMS_CTRL_PLUGIN_STATE_ENTRY_SIZE	8

typedef struct
{
	guint32 interests;
	guint32 reserved;
}
XmmsCtrlSubscribeRequest;

typedef enum
{
	XMMS_CTRL_PLAYBACK_STOPPED = 0,
	XMMS_CTRL_PLAYBACK_PLAYING = 1,
	XMMS_CTRL_PLAYBACK_PAUSED = 2
}
XmmsCtrlPlaybackStateKind;

#define XMMS_CTRL_PLAYBACK_FLAG_REPEAT		(1u << 0)
#define XMMS_CTRL_PLAYBACK_FLAG_SHUFFLE		(1u << 1)
#define XMMS_CTRL_PLAYBACK_FLAG_ADVANCE		(1u << 2)

typedef struct
{
	guint64 revision;
	guint64 position_revision;
	guint64 playback_id;
	guint32 playlist_pos;
	guint32 playlist_length;
	guint32 state;
	guint32 time_ms;
	guint32 flags;
	guint32 volume_left;
	guint32 volume_right;
	guint32 reserved;
	gchar title[XMMS_CTRL_PLAYBACK_TITLE_MAX];
}
XmmsCtrlPlaybackSnapshot;

typedef struct
{
	guint64 revision;
	guint64 playback_id;
	guint32 time_ms;
	guint32 reserved;
}
XmmsCtrlPlaybackPosition;

typedef struct
{
	guint32 reason;
	guint32 reserved;
}
XmmsCtrlShutdownEvent;

#define XMMS_CTRL_SHUTDOWN_INTENTIONAL	1u

typedef struct
{
	guint16 category;
	guint16 flags;
	guint16 identity_length;
	guint16 reserved;
}
XmmsCtrlPluginStateEntry;

typedef struct
{
	guint16 category;
	guint16 flags;
	gchar *identity;
}
XmmsCtrlPluginStateItem;

typedef struct
{
	guint64 revision;
	GPtrArray *items;
}
XmmsCtrlPluginStateSnapshot;

void xmms_ctrl_v2_subscribe_request_encode(const XmmsCtrlSubscribeRequest *request,
					   guint8 out[XMMS_CTRL_SUBSCRIBE_REQUEST_SIZE]);
gboolean xmms_ctrl_v2_subscribe_request_decode(const guint8 *in, gsize length,
					       XmmsCtrlSubscribeRequest *request);
void xmms_ctrl_v2_playback_snapshot_encode(
	const XmmsCtrlPlaybackSnapshot *snapshot,
	guint8 out[XMMS_CTRL_PLAYBACK_SNAPSHOT_SIZE]);
gboolean xmms_ctrl_v2_playback_snapshot_decode(
	const guint8 *in, gsize length,
	XmmsCtrlPlaybackSnapshot *snapshot);
void xmms_ctrl_v2_playback_position_encode(
	const XmmsCtrlPlaybackPosition *position,
	guint8 out[XMMS_CTRL_PLAYBACK_POSITION_SIZE]);
gboolean xmms_ctrl_v2_playback_position_decode(
	const guint8 *in, gsize length,
	XmmsCtrlPlaybackPosition *position);
void xmms_ctrl_v2_shutdown_event_encode(const XmmsCtrlShutdownEvent *event,
					guint8 out[XMMS_CTRL_SHUTDOWN_EVENT_SIZE]);
gboolean xmms_ctrl_v2_shutdown_event_decode(
	const guint8 *in, gsize length,
	XmmsCtrlShutdownEvent *event);

XmmsCtrlV2Outcome xmms_ctrl_v2_client_next_event(XmmsCtrlV2Client *client,
						 XmmsCtrlV2Reply *event,
						 gint timeout_ms);

void xmms_ctrl_plugin_state_header_encode(
	guint32 magic, guint32 count, guint64 revision,
	guint8 out[XMMS_CTRL_PLUGIN_STATE_HEADER_SIZE]);
gboolean xmms_ctrl_plugin_state_header_decode(
	const guint8 *in, gsize length, guint32 *magic, guint32 *count,
	guint64 *revision);
void xmms_ctrl_plugin_state_entry_encode(
	const XmmsCtrlPluginStateEntry *entry,
	guint8 out[XMMS_CTRL_PLUGIN_STATE_ENTRY_SIZE]);
gboolean xmms_ctrl_plugin_state_entry_decode(
	const guint8 *in, gsize length,
	XmmsCtrlPluginStateEntry *entry);
void xmms_ctrl_plugin_state_clear(XmmsCtrlPluginStateSnapshot *state);
void xmms_ctrl_plugin_state_items_init(XmmsCtrlPluginStateSnapshot *state);

typedef enum
{
	XMMS_CTRL_SUBSCRIPTION_EVENT_NONE = 0,
	XMMS_CTRL_SUBSCRIPTION_EVENT_SNAPSHOT,
	XMMS_CTRL_SUBSCRIPTION_EVENT_PLAYBACK,
	XMMS_CTRL_SUBSCRIPTION_EVENT_POSITION,
	XMMS_CTRL_SUBSCRIPTION_EVENT_PLUGIN_SNAPSHOT,
	XMMS_CTRL_SUBSCRIPTION_EVENT_PLUGIN_STATE,
	XMMS_CTRL_SUBSCRIPTION_EVENT_SHUTDOWN,
	XMMS_CTRL_SUBSCRIPTION_EVENT_LEGACY,
	XMMS_CTRL_SUBSCRIPTION_EVENT_UNSUPPORTED
}
XmmsCtrlSubscriptionEventKind;

typedef struct
{
	XmmsCtrlSubscriptionEventKind kind;
	gboolean resync;
	gboolean replaced;
	gboolean reconnected;
	guint32 shutdown_reason;
	XmmsCtrlV2HelloReply hello;
	XmmsCtrlPlaybackSnapshot snapshot;
	XmmsCtrlPlaybackPosition position;
	XmmsCtrlPluginStateSnapshot plugin;
}
XmmsCtrlSubscriptionEvent;

typedef struct XmmsCtrlSubscription XmmsCtrlSubscription;

/* Opens a persistent v2 subscription on session. next() reports legacy
 * or unsupported cores once so callers can use the v1 polling API. */
XmmsCtrlSubscription *xmms_ctrl_subscription_new(gint session,
						 guint32 interests);
void xmms_ctrl_subscription_free(XmmsCtrlSubscription *subscription);
gboolean xmms_ctrl_subscription_next(XmmsCtrlSubscription *subscription,
				     XmmsCtrlSubscriptionEvent *event,
				     gint timeout_ms);
void xmms_ctrl_subscription_event_clear(XmmsCtrlSubscriptionEvent *event);
gboolean xmms_ctrl_subscription_is_connected(
	const XmmsCtrlSubscription *subscription);
guint64 xmms_ctrl_subscription_generation(
	const XmmsCtrlSubscription *subscription);

#endif
