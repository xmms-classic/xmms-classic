#include "config.h"

#include <glib.h>

#include "vis_keep_awake_internal.h"

VisKeepAwake *vis_keep_awake_ref(VisKeepAwake *keep_awake)
{
	keep_awake->refs++;
	return keep_awake;
}

void vis_keep_awake_unref(VisKeepAwake *keep_awake)
{
	if (--keep_awake->refs > 0)
		return;
	if (keep_awake->portal_timeout)
		g_source_remove(keep_awake->portal_timeout);
	if (keep_awake->portal_sub && keep_awake->bus)
		g_dbus_connection_signal_unsubscribe(keep_awake->bus,
						     keep_awake->portal_sub);
	g_clear_object(&keep_awake->bus);
	g_free(keep_awake->portal_request);
	g_free(keep_awake->portal_expected);
	g_free(keep_awake->portal_session);
	g_free(keep_awake->inhibit_path);
	g_free(keep_awake);
}

void vis_keep_awake_warn_unavailable(VisKeepAwake *keep_awake)
{
	if (keep_awake->warned)
		return;
	keep_awake->warned = TRUE;
	g_warning("xmms-vis: could not keep the screen awake; no desktop "
		  "idle-inhibit service is available");
}

void vis_keep_awake_cancel_portal_watch(VisKeepAwake *keep_awake)
{
	if (keep_awake->portal_timeout)
	{
		g_source_remove(keep_awake->portal_timeout);
		keep_awake->portal_timeout = 0;
	}
	if (keep_awake->portal_sub && keep_awake->bus)
		g_dbus_connection_signal_unsubscribe(keep_awake->bus,
						     keep_awake->portal_sub);
	keep_awake->portal_sub = 0;
	if (keep_awake->watch_ref)
	{
		keep_awake->watch_ref = FALSE;
		vis_keep_awake_unref(keep_awake);
	}
}

void vis_keep_awake_clear_portal_request(VisKeepAwake *keep_awake)
{
	vis_keep_awake_cancel_portal_watch(keep_awake);
	g_clear_pointer(&keep_awake->portal_request, g_free);
	g_clear_pointer(&keep_awake->portal_expected, g_free);
	keep_awake->portal_request_closed = FALSE;
}

static void ignore_reply(GObject *source, GAsyncResult *result, gpointer data)
{
	VisKeepAwake *keep_awake = data;
	GVariant *reply;

	reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source),
					      result, NULL);
	if (reply)
		g_variant_unref(reply);
	vis_keep_awake_unref(keep_awake);
}

void vis_keep_awake_call_no_reply(VisKeepAwake *keep_awake,
				  const gchar *bus_name,
				  const gchar *object_path,
				  const gchar *interface,
				  const gchar *method,
				  GVariant *parameters)
{
	if (!keep_awake->bus)
		return;
	g_dbus_connection_call(keep_awake->bus, bus_name, object_path,
			       interface, method, parameters, NULL,
			       G_DBUS_CALL_FLAGS_NONE, 1000, NULL,
			       ignore_reply,
			       vis_keep_awake_ref(keep_awake));
}

void vis_keep_awake_close_portal_request(VisKeepAwake *keep_awake)
{
	if (!keep_awake->bus || !keep_awake->portal_request ||
	    keep_awake->portal_request_closed)
		return;
	keep_awake->portal_request_closed = TRUE;
	vis_keep_awake_call_no_reply(keep_awake,
				     "org.freedesktop.portal.Desktop",
				     keep_awake->portal_request,
				     "org.freedesktop.portal.Request",
				     "Close", NULL);
}

void vis_keep_awake_release_inhibit(VisKeepAwake *keep_awake)
{
	if (keep_awake->backend != BACKEND_PORTAL &&
	    keep_awake->backend != BACKEND_SCREENSAVER &&
	    keep_awake->backend != BACKEND_GNOME)
		return;
	switch (keep_awake->backend)
	{
	case BACKEND_PORTAL:
		if (keep_awake->portal_session)
		{
			vis_keep_awake_call_no_reply(
				keep_awake,
				"org.freedesktop.portal.Desktop",
				keep_awake->portal_session,
				"org.freedesktop.portal.Session", "Close",
				NULL);
			g_clear_pointer(&keep_awake->portal_session,
					g_free);
		}
		if (keep_awake->portal_request)
		{
			vis_keep_awake_close_portal_request(keep_awake);
			g_clear_pointer(&keep_awake->portal_request,
					g_free);
		}
		vis_keep_awake_cancel_portal_watch(keep_awake);
		g_clear_pointer(&keep_awake->portal_expected, g_free);
		keep_awake->portal_request_closed = FALSE;
		keep_awake->backend = BACKEND_NONE;
		break;
	case BACKEND_SCREENSAVER:
		if (keep_awake->inhibit_path)
			vis_keep_awake_call_no_reply(
				keep_awake,
				"org.freedesktop.ScreenSaver",
				keep_awake->inhibit_path,
				"org.freedesktop.ScreenSaver",
				"UnInhibit",
				g_variant_new("(u)", keep_awake->cookie));
		g_clear_pointer(&keep_awake->inhibit_path, g_free);
		keep_awake->cookie = 0;
		keep_awake->backend = BACKEND_NONE;
		break;
	case BACKEND_GNOME:
		vis_keep_awake_call_no_reply(
			keep_awake, "org.gnome.SessionManager",
			"/org/gnome/SessionManager",
			"org.gnome.SessionManager", "UnInhibit",
			g_variant_new("(u)", keep_awake->cookie));
		keep_awake->cookie = 0;
		keep_awake->backend = BACKEND_NONE;
		break;
	default:
		break;
	}
}

VisKeepAwake *vis_keep_awake_new(void)
{
	VisKeepAwake *keep_awake = g_new0(VisKeepAwake, 1);

	keep_awake->refs = 1;
	return keep_awake;
}

void vis_keep_awake_set_active(VisKeepAwake *keep_awake, gboolean active)
{
	if (!keep_awake || keep_awake->disposed)
		return;
	if (keep_awake->wanted == active)
	{
		if (active && keep_awake->backend == BACKEND_NONE)
			vis_keep_awake_acquire(keep_awake);
		return;
	}
	keep_awake->wanted = active;
	if (!active)
		vis_keep_awake_release_inhibit(keep_awake);
	else if (keep_awake->backend == BACKEND_NONE)
		vis_keep_awake_acquire(keep_awake);
}

void vis_keep_awake_free(VisKeepAwake *keep_awake)
{
	if (!keep_awake || keep_awake->disposed)
		return;
	keep_awake->disposed = TRUE;
	keep_awake->wanted = FALSE;
	if (keep_awake->backend == BACKEND_PORTAL_PENDING)
		vis_keep_awake_close_portal_request(keep_awake);
	else
		vis_keep_awake_release_inhibit(keep_awake);
	vis_keep_awake_unref(keep_awake);
}
