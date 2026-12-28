#ifndef CONTROL_OUTBOX_H
#define CONTROL_OUTBOX_H

#include <glib.h>
#include <poll.h>

#define XMMS_CTRL_MAX_PENDING_BYTES	(256u * 1024u)
#define XMMS_CTRL_MAX_PENDING_TOTAL	(1024u * 1024u)
#define XMMS_CTRL_FLUSH_TIMEOUT_MS	2000

typedef struct XmmsCtrlOutbox XmmsCtrlOutbox;

XmmsCtrlOutbox *xmms_ctrl_outbox_new(void);
XmmsCtrlOutbox *xmms_ctrl_outbox_new_with_limits(gsize max_pending,
						 gsize max_total);
XmmsCtrlOutbox *xmms_ctrl_outbox_new_with_timeout(gsize max_pending,
						  gsize max_total,
						  gint64 timeout_ms);
void xmms_ctrl_outbox_free(XmmsCtrlOutbox *outbox);
void xmms_ctrl_outbox_discard_fd(XmmsCtrlOutbox *outbox, gint fd);

gint xmms_ctrl_outbox_expire(XmmsCtrlOutbox *outbox);
gint64 xmms_ctrl_outbox_next_deadline(XmmsCtrlOutbox *outbox);
guint xmms_ctrl_outbox_pending_count(XmmsCtrlOutbox *outbox);
gsize xmms_ctrl_outbox_pending_bytes(XmmsCtrlOutbox *outbox);

/* keep_open writes via a duplicate and leaves the caller's fd open. */
gboolean xmms_ctrl_outbox_queue_reply(XmmsCtrlOutbox *outbox, gint fd,
				      const void *data, guint32 length,
				      gboolean then_ack, gboolean keep_open);
gboolean xmms_ctrl_outbox_queue_ack(XmmsCtrlOutbox *outbox, gint fd,
				    gboolean keep_open);
gboolean xmms_ctrl_outbox_queue_frame(XmmsCtrlOutbox *outbox, gint fd,
				      const void *data, gsize length,
				      gboolean keep_open);

guint xmms_ctrl_outbox_prepare_poll(XmmsCtrlOutbox *outbox,
				    struct pollfd *pfds, guint offset,
				    guint max);
gint xmms_ctrl_outbox_process_poll(XmmsCtrlOutbox *outbox,
				   const struct pollfd *pfds, guint count);

#endif
