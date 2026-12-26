#ifndef CONTROL_BACKEND_H
#define CONTROL_BACKEND_H

#include "control_server.h"
#include "controlsocket_internal.h"

const XmmsCtrlBackend *ctrlsocket_backend(void);
void ctrlsocket_backend_init(void);
void ctrlsocket_backend_shutdown(void);
void ctrlsocket_backend_reap(void);
gboolean ctrlsocket_client_registered(const gchar *identity);
gboolean ctrlsocket_client_signal(const gchar *identity, gint signo);
XmmsCtrlServeResult ctrlsocket_handle_registration(PacketNode *pkt,
						   GByteArray **reply);
XmmsCtrlServeResult ctrlsocket_run_extended(PacketNode *pkt,
					    GByteArray **reply);

#endif
