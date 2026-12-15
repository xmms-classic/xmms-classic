#ifndef XMMS_XMMSCTRL_INTERNAL_H
#define XMMS_XMMSCTRL_INTERNAL_H

#include <glib.h>

struct sockaddr_un;

gboolean xmms_ctrl_socket_is_abstract(void);
gsize xmms_ctrl_socket_address(gint session, struct sockaddr_un *addr);
gboolean xmms_ctrl_client_request(int session, guint32 cmd, const void *arg,
				  guint32 arg_length, gpointer *reply,
				  guint32 *reply_length);
void xmms_ctrl_client_send_guint32(int session, guint32 cmd, guint32 val);
void xmms_ctrl_client_send_boolean(int session, guint32 cmd, gboolean val);
void xmms_ctrl_client_send_gfloat(int session, guint32 cmd, float value);
void xmms_ctrl_client_send_string(int session, guint32 cmd, char * string);
gboolean xmms_ctrl_client_cmd(int session, guint32 cmd);
gboolean xmms_ctrl_client_get_gboolean(int session, int cmd);
gint xmms_ctrl_client_get_gint(int session, int cmd);
gint xmms_ctrl_client_get_gint_pos(int session, int cmd, guint32 pos);
gfloat xmms_ctrl_client_get_gfloat(int session, int cmd);
char *xmms_ctrl_client_get_string(int session, int cmd);
char *xmms_ctrl_client_get_string_pos(int session, int cmd, guint32 pos);

#endif
