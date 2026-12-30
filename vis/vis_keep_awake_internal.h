#ifndef VIS_KEEP_AWAKE_INTERNAL_H
#define VIS_KEEP_AWAKE_INTERNAL_H

#include <gio/gio.h>
#include <glib.h>

#include "vis_keep_awake.h"

typedef enum
{
	BACKEND_NONE,
	BACKEND_PORTAL_CALL,
	BACKEND_PORTAL_PENDING,
	BACKEND_PORTAL,
	BACKEND_SCREENSAVER_CALL,
	BACKEND_SCREENSAVER,
	BACKEND_GNOME_CALL,
	BACKEND_GNOME
} KeepAwakeBackend;

struct VisKeepAwake
{
	gint refs;
	gboolean wanted;
	gboolean disposed;
	gboolean bus_pending;
	gboolean watch_ref;
	gboolean portal_request_closed;
	KeepAwakeBackend backend;
	GDBusConnection *bus;
	gchar *portal_request;
	gchar *portal_expected;
	gchar *portal_session;
	gchar *inhibit_path;
	guint portal_sub;
	guint portal_timeout;
	guint32 cookie;
	gboolean warned;
};

VisKeepAwake *vis_keep_awake_ref(VisKeepAwake *keep_awake);
void vis_keep_awake_unref(VisKeepAwake *keep_awake);
void vis_keep_awake_warn_unavailable(VisKeepAwake *keep_awake);
void vis_keep_awake_cancel_portal_watch(VisKeepAwake *keep_awake);
void vis_keep_awake_clear_portal_request(VisKeepAwake *keep_awake);
void vis_keep_awake_call_no_reply(VisKeepAwake *keep_awake,
				  const gchar *bus_name,
				  const gchar *object_path,
				  const gchar *interface,
				  const gchar *method,
				  GVariant *parameters);
void vis_keep_awake_close_portal_request(VisKeepAwake *keep_awake);
void vis_keep_awake_release_inhibit(VisKeepAwake *keep_awake);
void vis_keep_awake_acquire(VisKeepAwake *keep_awake);

#endif
