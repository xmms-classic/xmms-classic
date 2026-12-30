/*  XMMS - Cross-platform multimedia player
 *
 *  Control-socket commands for control clients. This layer is
 *  display-server independent; the core supplies a backend and the
 *  tests supply a fake over a socket pair.
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef CONTROL_SERVER_H
#define CONTROL_SERVER_H

#include <glib.h>
#include "libxmms/ctrlproto.h"
#include "libxmms/ctrlproto_client.h"
#include "control_outbox.h"

typedef struct
{
	guint16 index;
	guint16 category;
	guint16 flags;
	gchar *identity;
	gchar *description;
}
XmmsCtrlPluginInfo;

typedef struct
{
	const gchar *section;
	const gchar *key;
	const gchar *baseline;
	const gchar *value;
}
XmmsCtrlConfigEdit;

typedef struct
{
	gpointer user_data;

	/* Returned array and its contents are released by the caller. */
	GPtrArray *(*list_plugins)(gpointer user_data, guint16 category);
	gboolean (*set_plugin_enabled)(gpointer user_data, guint16 category,
				       const gchar *identity, gboolean enabled);
	gboolean (*plugin_configure)(gpointer user_data, guint16 category,
				     const gchar *identity);
	gboolean (*plugin_about)(gpointer user_data, guint16 category,
				 const gchar *identity);
	gboolean (*select_output)(gpointer user_data, const gchar *identity);
	gboolean (*config_get)(gpointer user_data, const gchar *section,
			       const gchar *key, gchar **value);
	gboolean (*config_set)(gpointer user_data, const gchar *section,
			       const gchar *key, const gchar *value);
	gboolean (*config_apply)(gpointer user_data,
				 const XmmsCtrlConfigEdit *edits,
				 guint n_edits, guint8 *statuses);
	gboolean (*vis_frame)(gpointer user_data,
			      const XmmsCtrlVisRequest *request,
			      XmmsCtrlVisFrame *frame);
	guint16 (*vis_title)(guint16 revision, gchar *dest, gsize size);
	gboolean (*subscribe)(gpointer user_data, gint fd,
			      guint32 interests, GByteArray **reply);
	gboolean (*unsubscribe)(gpointer user_data, gint fd);
	gboolean (*playback_snapshot)(gpointer user_data,
				      GByteArray **reply);
	gboolean (*plugin_state_snapshot)(gpointer user_data,
					  GByteArray **reply);
}
XmmsCtrlBackend;

typedef struct XmmsCtrlRegistry XmmsCtrlRegistry;

XmmsCtrlPluginInfo *xmms_ctrl_plugin_info_new(guint16 index, guint16 category,
					      guint16 flags,
					      const gchar *identity,
					      const gchar *description);
void xmms_ctrl_plugin_info_free(gpointer info);

XmmsCtrlRegistry *xmms_ctrl_registry_new(void);
void xmms_ctrl_registry_free(XmmsCtrlRegistry *registry);
void xmms_ctrl_registry_set_outbox(XmmsCtrlRegistry *registry,
				   XmmsCtrlOutbox *outbox);
gboolean xmms_ctrl_registry_holds(XmmsCtrlRegistry *registry,
				  const gchar *identity);
gboolean xmms_ctrl_registry_register_deferred(XmmsCtrlRegistry *registry,
					      gint fd,
					      const gchar *identity,
					      guint32 capabilities);
void xmms_ctrl_registry_publish(XmmsCtrlRegistry *registry, gint fd);
gboolean xmms_ctrl_registry_publish_and_reply(XmmsCtrlRegistry *registry,
					      gint fd, const void *data,
					      guint32 length);
gboolean xmms_ctrl_registry_capabilities(XmmsCtrlRegistry *registry,
					 const gchar *identity,
					 guint32 *capabilities);
gboolean xmms_ctrl_registry_signal(XmmsCtrlRegistry *registry,
				   const gchar *identity, gint signo);
gboolean xmms_ctrl_registry_send(XmmsCtrlRegistry *registry,
				 const gchar *identity,
				 guint32 required_capabilities,
				 const void *frame, gsize length);
gboolean xmms_ctrl_registry_send_event(XmmsCtrlRegistry *registry,
				       const gchar *identity, guint32 command,
				       const void *payload, guint32 length);
gboolean xmms_ctrl_registry_show_client(XmmsCtrlRegistry *registry,
					gconstpointer data, guint32 length);
guint xmms_ctrl_registry_broadcast(XmmsCtrlRegistry *registry,
				   guint32 required_capabilities,
				   const void *frame, gsize length);
void xmms_ctrl_registry_reap(XmmsCtrlRegistry *registry);

gboolean xmms_ctrl_server_handles(guint16 command);
gboolean xmms_ctrl_registration_command(guint16 command);

typedef enum
{
	XMMS_CTRL_SERVE_ERROR = -1,
	XMMS_CTRL_SERVE_CLOSE = 0,
	XMMS_CTRL_SERVE_KEEP_OPEN = 1
}
XmmsCtrlServeResult;

XmmsCtrlServeResult xmms_ctrl_process_packet(const XmmsCtrlBackend *backend,
					     XmmsCtrlRegistry *registry,
					     gint fd, guint16 command,
					     gconstpointer data,
					     guint32 length,
					     GByteArray **reply);
XmmsCtrlServeResult xmms_ctrl_handle_packet(const XmmsCtrlBackend *backend,
					    XmmsCtrlRegistry *registry,
					    gint fd, guint16 command,
					    gconstpointer data,
					    guint32 length);
XmmsCtrlServeResult xmms_ctrl_serve_one_timeout(const XmmsCtrlBackend *backend,
						XmmsCtrlRegistry *registry,
						gint fd, gint timeout_ms);

static inline XmmsCtrlServeResult
xmms_ctrl_serve_one(const XmmsCtrlBackend *backend,
		    XmmsCtrlRegistry *registry, gint fd)
{
	return xmms_ctrl_serve_one_timeout(backend, registry, fd,
					   XMMS_CTRL_REQUEST_TIMEOUT_MS);
}

#endif
