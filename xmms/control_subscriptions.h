#ifndef CONTROL_SUBSCRIPTIONS_H
#define CONTROL_SUBSCRIPTIONS_H

#include <glib.h>
#include "libxmms/ctrlproto.h"
#include "control_outbox.h"
#include "control_server.h"

typedef struct XmmsCtrlSubscriptions XmmsCtrlSubscriptions;
typedef gboolean (*XmmsCtrlPlaybackProvider)(
	gpointer user_data, XmmsCtrlPlaybackSnapshot *snapshot);
typedef GPtrArray *(*XmmsCtrlPluginProvider)(gpointer user_data);

XmmsCtrlSubscriptions *xmms_ctrl_subscriptions_new(XmmsCtrlOutbox *outbox);
void xmms_ctrl_subscriptions_free(XmmsCtrlSubscriptions *subscriptions);
void xmms_ctrl_subscriptions_set_provider(
	XmmsCtrlSubscriptions *subscriptions,
	XmmsCtrlPlaybackProvider provider, gpointer user_data);
void xmms_ctrl_subscriptions_set_plugin_provider(
	XmmsCtrlSubscriptions *subscriptions,
	XmmsCtrlPluginProvider provider, gpointer user_data);
gboolean xmms_ctrl_subscriptions_subscribe(
	XmmsCtrlSubscriptions *subscriptions, gint fd, guint32 interests,
	GByteArray **reply);
void xmms_ctrl_subscriptions_unsubscribe(
	XmmsCtrlSubscriptions *subscriptions, gint fd);
void xmms_ctrl_subscriptions_remove_fd(
	XmmsCtrlSubscriptions *subscriptions, gint fd);
gboolean xmms_ctrl_subscriptions_snapshot(
	XmmsCtrlSubscriptions *subscriptions, GByteArray **reply);
gboolean xmms_ctrl_subscriptions_plugin_snapshot(
	XmmsCtrlSubscriptions *subscriptions, GByteArray **reply);
void xmms_ctrl_subscriptions_publish_plugins(
	XmmsCtrlSubscriptions *subscriptions);
void xmms_ctrl_subscriptions_publish_playback(
	XmmsCtrlSubscriptions *subscriptions);
void xmms_ctrl_subscriptions_publish_position(
	XmmsCtrlSubscriptions *subscriptions, guint64 playback_id,
	guint32 time_ms);
void xmms_ctrl_subscriptions_publish_shutdown(
	XmmsCtrlSubscriptions *subscriptions, guint32 reason);

#endif
