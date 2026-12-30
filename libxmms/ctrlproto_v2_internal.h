#ifndef XMMS_CTRLPROTO_V2_INTERNAL_H
#define XMMS_CTRLPROTO_V2_INTERNAL_H

#include <glib.h>

#include "ctrlproto.h"

gboolean xmms_ctrl_v2_recv_exact_timeout(gint fd, void *buffer, gsize count,
					  gint timeout_ms);
gboolean xmms_ctrl_v2_decode_plugin_state(
	const XmmsCtrlV2Reply *reply, XmmsCtrlPluginStateSnapshot *state);
gboolean xmms_ctrl_v2_request_plugin_snapshot(
	XmmsCtrlV2Client *client, gint timeout_ms,
	XmmsCtrlPluginStateSnapshot *state);
gboolean xmms_ctrl_v2_plugin_event(
	XmmsCtrlV2Client *client, const XmmsCtrlV2Reply *reply,
	gint timeout_ms, guint64 *revision, gboolean *have_snapshot,
	XmmsCtrlPluginStateSnapshot *state, gboolean *resync);

#define XMMS_CTRL_V2_FRAME_MAGIC "XM2F"
#define XMMS_CTRL_V2_FRAME_MAGIC_SIZE 4

static inline guint16 xmms_ctrl_v2_get_le16(const guint8 *p)
{
	return (guint16) p[0] | ((guint16) p[1] << 8);
}

static inline guint32 xmms_ctrl_v2_get_le32(const guint8 *p)
{
	return (guint32) p[0] | ((guint32) p[1] << 8) |
		((guint32) p[2] << 16) | ((guint32) p[3] << 24);
}

static inline guint64 xmms_ctrl_v2_get_le64(const guint8 *p)
{
	return (guint64) xmms_ctrl_v2_get_le32(p) |
		((guint64) xmms_ctrl_v2_get_le32(p + 4) << 32);
}

static inline void xmms_ctrl_v2_put_le16(guint8 *p, guint16 value)
{
	p[0] = (guint8) (value & 0xff);
	p[1] = (guint8) ((value >> 8) & 0xff);
}

static inline void xmms_ctrl_v2_put_le32(guint8 *p, guint32 value)
{
	p[0] = (guint8) (value & 0xff);
	p[1] = (guint8) ((value >> 8) & 0xff);
	p[2] = (guint8) ((value >> 16) & 0xff);
	p[3] = (guint8) ((value >> 24) & 0xff);
}

static inline void xmms_ctrl_v2_put_le64(guint8 *p, guint64 value)
{
	xmms_ctrl_v2_put_le32(p, (guint32) (value & 0xffffffffu));
	xmms_ctrl_v2_put_le32(p + 4, (guint32) (value >> 32));
}

#endif
