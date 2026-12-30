#ifndef CONTROL_BACKEND_H
#define CONTROL_BACKEND_H

#include "control_server.h"
#include "controlsocket_internal.h"

#include "control_outbox.h"

const XmmsCtrlBackend *ctrlsocket_backend(void);
void ctrlsocket_backend_init(XmmsCtrlOutbox *outbox);
void ctrlsocket_backend_shutdown(void);
void ctrlsocket_backend_shutdown_notify(void);
void ctrlsocket_backend_client_closed(gint fd);
void ctrlsocket_backend_plugins_changed(void);
gboolean ctrlsocket_vis_stream_subscribe(
	gint fd, guint32 request_id, const XmmsCtrlVisStreamRequest *request);
gboolean ctrlsocket_vis_stream_is_active(gint fd);
void ctrlsocket_vis_stream_tick(void);
gint ctrlsocket_vis_stream_wait_ms(void);
void ctrlsocket_backend_reap(void);
gboolean ctrlsocket_client_registered(const gchar *identity);
gboolean ctrlsocket_client_signal(const gchar *identity, gint signo);
gboolean ctrlsocket_client_present(const gchar *identity, const gchar *page);
gboolean ctrlsocket_client_inband(const gchar *identity);
void ctrlsocket_registration_replied(gint fd);
XmmsCtrlServeResult ctrlsocket_handle_registration(PacketNode *pkt,
						   GByteArray **reply);
XmmsCtrlServeResult ctrlsocket_run_extended(PacketNode *pkt,
					    GByteArray **reply);

#endif
