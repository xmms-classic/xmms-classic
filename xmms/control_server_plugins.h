#ifndef XMMS_CONTROL_SERVER_PLUGINS_H
#define XMMS_CONTROL_SERVER_PLUGINS_H

#include "control_server.h"

GByteArray *xmms_ctrl_handle_plugin_list(const XmmsCtrlBackend *backend,
					 gconstpointer data, guint32 length);
GByteArray *xmms_ctrl_handle_plugin_list_identities(
	const XmmsCtrlBackend *backend, gconstpointer data, guint32 length);
GByteArray *xmms_ctrl_handle_plugin_list_batch_identities(
	const XmmsCtrlBackend *backend, gconstpointer data, guint32 length);
GByteArray *xmms_ctrl_handle_plugin_state(const XmmsCtrlBackend *backend,
					  gconstpointer data,
					  guint32 length);
GByteArray *xmms_ctrl_handle_plugin_identity_state(
	const XmmsCtrlBackend *backend, gconstpointer data, guint32 length);
GByteArray *xmms_ctrl_handle_plugin_ref(const XmmsCtrlBackend *backend,
					gconstpointer data, guint32 length,
					gboolean configure);
GByteArray *xmms_ctrl_handle_plugin_identity_ref(
	const XmmsCtrlBackend *backend, gconstpointer data, guint32 length,
	gboolean configure);
GByteArray *xmms_ctrl_handle_output_select(const XmmsCtrlBackend *backend,
					   gconstpointer data,
					   guint32 length);
GByteArray *xmms_ctrl_handle_output_select_identity(
	const XmmsCtrlBackend *backend, gconstpointer data, guint32 length);
GByteArray *xmms_ctrl_handle_vis_frame(const XmmsCtrlBackend *backend,
				       gconstpointer data, guint32 length);
XmmsCtrlServeResult xmms_ctrl_handle_plugin_snapshot(
	const XmmsCtrlBackend *backend, gconstpointer data, guint32 length,
	GByteArray **reply);

#endif
