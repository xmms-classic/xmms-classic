#include "config.h"

#include <gio/gio.h>
#include <glib.h>

#include "xmms/i18n.h"
#include "vis_keep_awake_internal.h"

#define PORTAL_BUS "org.freedesktop.portal.Desktop"
#define PORTAL_PATH "/org/freedesktop/portal/desktop"
#define PORTAL_INHIBIT_IFACE "org.freedesktop.portal.Inhibit"
#define PORTAL_REQUEST_IFACE "org.freedesktop.portal.Request"
#define PORTAL_SESSION_IFACE "org.freedesktop.portal.Session"
#define PORTAL_INHIBIT_IDLE 8
#define SCREENSAVER_BUS "org.freedesktop.ScreenSaver"
#define SCREENSAVER_IFACE "org.freedesktop.ScreenSaver"
#define SCREENSAVER_PATH "/ScreenSaver"
#define SCREENSAVER_ALT_PATH "/org/freedesktop/ScreenSaver"
#define SESSION_MANAGER_BUS "org.gnome.SessionManager"
#define SESSION_MANAGER_PATH "/org/gnome/SessionManager"
#define SESSION_MANAGER_IFACE "org.gnome.SessionManager"
#define SESSION_MANAGER_INHIBIT_IDLE 8
#define PORTAL_RESPONSE_TIMEOUT_SECONDS 3

static guint portal_token_counter;

static const gchar *inhibit_reason(void)
{
	return _("XMMS visualization is fullscreen");
}

static void gnome_call_cb(GObject *source, GAsyncResult *result,
			  gpointer data)
{
	VisKeepAwake *keep_awake = data;
	GVariant *reply;

	reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source),
					      result, NULL);
	if (keep_awake->backend != BACKEND_GNOME_CALL)
		goto done;
	if (!reply)
	{
		keep_awake->backend = BACKEND_NONE;
		if (keep_awake->wanted && !keep_awake->disposed)
			vis_keep_awake_warn_unavailable(keep_awake);
		goto done;
	}
	g_variant_get(reply, "(u)", &keep_awake->cookie);
	if (keep_awake->wanted && !keep_awake->disposed)
	{
		keep_awake->backend = BACKEND_GNOME;
		goto done;
	}
	vis_keep_awake_call_no_reply(
		keep_awake, SESSION_MANAGER_BUS, SESSION_MANAGER_PATH,
		SESSION_MANAGER_IFACE, "UnInhibit",
		g_variant_new("(u)", keep_awake->cookie));
	keep_awake->cookie = 0;
	keep_awake->backend = BACKEND_NONE;
done:
	if (reply)
		g_variant_unref(reply);
	vis_keep_awake_unref(keep_awake);
}

static void try_gnome(VisKeepAwake *keep_awake)
{
	const gchar *app_id = g_get_prgname();

	if (!keep_awake->wanted || keep_awake->disposed ||
	    !keep_awake->bus)
		return;
	keep_awake->backend = BACKEND_GNOME_CALL;
	g_dbus_connection_call(
		keep_awake->bus, SESSION_MANAGER_BUS, SESSION_MANAGER_PATH,
		SESSION_MANAGER_IFACE, "Inhibit",
		g_variant_new("(susu)",
			      app_id && *app_id ? app_id : "xmms-vis",
			      (guint32) 0, inhibit_reason(),
			      (guint32) SESSION_MANAGER_INHIBIT_IDLE),
		G_VARIANT_TYPE("(u)"), G_DBUS_CALL_FLAGS_NONE, 1000, NULL,
		gnome_call_cb, vis_keep_awake_ref(keep_awake));
}

static void try_screensaver(VisKeepAwake *keep_awake, const gchar *path);

static void screensaver_call_cb(GObject *source, GAsyncResult *result,
				gpointer data)
{
	VisKeepAwake *keep_awake = data;
	GVariant *reply;
	gboolean primary;

	reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source),
					      result, NULL);
	primary = g_strcmp0(keep_awake->inhibit_path,
			    SCREENSAVER_PATH) == 0;
	if (keep_awake->backend != BACKEND_SCREENSAVER_CALL)
		goto done;
	if (!reply)
	{
		if (keep_awake->wanted && !keep_awake->disposed)
		{
			if (primary)
				try_screensaver(keep_awake,
						SCREENSAVER_ALT_PATH);
			else
				try_gnome(keep_awake);
		}
		else
		{
			g_clear_pointer(&keep_awake->inhibit_path,
					g_free);
			keep_awake->backend = BACKEND_NONE;
		}
		goto done;
	}
	g_variant_get(reply, "(u)", &keep_awake->cookie);
	if (keep_awake->wanted && !keep_awake->disposed)
	{
		keep_awake->backend = BACKEND_SCREENSAVER;
		goto done;
	}
	vis_keep_awake_call_no_reply(
		keep_awake, SCREENSAVER_BUS, keep_awake->inhibit_path,
		SCREENSAVER_IFACE, "UnInhibit",
		g_variant_new("(u)", keep_awake->cookie));
	g_clear_pointer(&keep_awake->inhibit_path, g_free);
	keep_awake->cookie = 0;
	keep_awake->backend = BACKEND_NONE;
done:
	if (reply)
		g_variant_unref(reply);
	vis_keep_awake_unref(keep_awake);
}

static void try_screensaver(VisKeepAwake *keep_awake, const gchar *path)
{
	if (!keep_awake->wanted || keep_awake->disposed ||
	    !keep_awake->bus)
		return;
	g_free(keep_awake->inhibit_path);
	keep_awake->inhibit_path = g_strdup(path);
	keep_awake->backend = BACKEND_SCREENSAVER_CALL;
	g_dbus_connection_call(
		keep_awake->bus, SCREENSAVER_BUS, path, SCREENSAVER_IFACE,
		"Inhibit",
		g_variant_new("(ss)", "xmms-vis", inhibit_reason()),
		G_VARIANT_TYPE("(u)"), G_DBUS_CALL_FLAGS_NONE, 1000, NULL,
		screensaver_call_cb, vis_keep_awake_ref(keep_awake));
}

static void portal_response(GDBusConnection *connection,
			    const gchar *sender_name, const gchar *object_path,
			    const gchar *interface_name,
			    const gchar *signal_name, GVariant *parameters,
			    gpointer user_data)
{
	VisKeepAwake *keep_awake = vis_keep_awake_ref(user_data);
	GVariant *results = NULL;
	const gchar *session_handle = NULL;
	guint32 response = 1;

	(void) connection;
	(void) sender_name;
	(void) object_path;
	(void) interface_name;
	(void) signal_name;
	if (keep_awake->backend != BACKEND_PORTAL_PENDING)
	{
		vis_keep_awake_unref(keep_awake);
		return;
	}
	g_variant_get(parameters, "(u@a{sv})", &response, &results);
	if (response == 0)
		g_variant_lookup(results, "session_handle", "&s",
				 &session_handle);
	if (response == 0)
	{
		if (session_handle && *session_handle)
		{
			g_free(keep_awake->portal_session);
			keep_awake->portal_session =
				g_strdup(session_handle);
			vis_keep_awake_clear_portal_request(keep_awake);
		}
		else
		{
			/* Some portals answer success without a session
			   handle; the request object is then the only
			   handle we can close on release. */
			vis_keep_awake_cancel_portal_watch(keep_awake);
		}
		keep_awake->backend = BACKEND_PORTAL;
		if (keep_awake->disposed || !keep_awake->wanted)
			vis_keep_awake_release_inhibit(keep_awake);
	}
	else
	{
		vis_keep_awake_clear_portal_request(keep_awake);
		keep_awake->backend = BACKEND_NONE;
		if (keep_awake->wanted && !keep_awake->disposed)
			try_screensaver(keep_awake, SCREENSAVER_PATH);
	}
	g_variant_unref(results);
	vis_keep_awake_unref(keep_awake);
}

static void subscribe_portal(VisKeepAwake *keep_awake, const gchar *path)
{
	if (!keep_awake->watch_ref)
	{
		keep_awake->watch_ref = TRUE;
		vis_keep_awake_ref(keep_awake);
	}
	if (keep_awake->portal_sub && keep_awake->bus)
		g_dbus_connection_signal_unsubscribe(keep_awake->bus,
						     keep_awake->portal_sub);
	keep_awake->portal_sub = g_dbus_connection_signal_subscribe(
		keep_awake->bus, PORTAL_BUS, PORTAL_REQUEST_IFACE,
		"Response", path, NULL, G_DBUS_SIGNAL_FLAGS_NONE,
		portal_response, keep_awake, NULL);
}

static gchar *portal_request_path(GDBusConnection *bus, const gchar *token)
{
	const gchar *unique = g_dbus_connection_get_unique_name(bus);
	g_autofree gchar *sender = NULL;
	gchar *character;

	if (!unique)
		return NULL;
	sender = g_strdup(unique[0] == ':' ? unique + 1 : unique);
	for (character = sender; *character; character++)
	{
		if (*character == '.')
			*character = '_';
	}
	return g_strdup_printf(
		"/org/freedesktop/portal/desktop/request/%s/%s", sender,
		token);
}

static gboolean portal_timeout_cb(gpointer data);

static void portal_call_cb(GObject *source, GAsyncResult *result,
			   gpointer data)
{
	VisKeepAwake *keep_awake = data;
	GVariant *reply;
	const gchar *handle = NULL;

	reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source),
					      result, NULL);
	if (keep_awake->backend == BACKEND_PORTAL_CALL && reply)
		g_variant_get(reply, "(&o)", &handle);
	if (keep_awake->backend != BACKEND_PORTAL_CALL || !reply ||
	    !handle || !*handle)
	{
		if (reply)
			g_variant_unref(reply);
		if (keep_awake->backend == BACKEND_PORTAL_CALL)
		{
			keep_awake->backend = BACKEND_NONE;
			vis_keep_awake_clear_portal_request(keep_awake);
			if (keep_awake->wanted && !keep_awake->disposed)
				try_screensaver(keep_awake,
						SCREENSAVER_PATH);
		}
		vis_keep_awake_unref(keep_awake);
		return;
	}
	if (g_strcmp0(handle, keep_awake->portal_expected) != 0)
		subscribe_portal(keep_awake, handle);
	g_clear_pointer(&keep_awake->portal_expected, g_free);
	keep_awake->portal_request = g_strdup(handle);
	keep_awake->backend = BACKEND_PORTAL_PENDING;
	keep_awake->portal_timeout = g_timeout_add_seconds(
		PORTAL_RESPONSE_TIMEOUT_SECONDS, portal_timeout_cb,
		keep_awake);
	if (keep_awake->disposed)
		vis_keep_awake_close_portal_request(keep_awake);
	g_variant_unref(reply);
	vis_keep_awake_unref(keep_awake);
}

static void try_portal(VisKeepAwake *keep_awake)
{
	g_autofree gchar *token = g_strdup_printf(
		"xmms_vis_%u", ++portal_token_counter);
	GVariantDict options;
	gchar *path = portal_request_path(keep_awake->bus, token);

	if (!path)
	{
		try_screensaver(keep_awake, SCREENSAVER_PATH);
		return;
	}
	keep_awake->portal_expected = path;
	subscribe_portal(keep_awake, path);
	g_variant_dict_init(&options, NULL);
	g_variant_dict_insert(&options, "handle_token", "s", token);
	g_variant_dict_insert(&options, "reason", "s", inhibit_reason());
	keep_awake->backend = BACKEND_PORTAL_CALL;
	g_dbus_connection_call(
		keep_awake->bus, PORTAL_BUS, PORTAL_PATH,
		PORTAL_INHIBIT_IFACE, "Inhibit",
		g_variant_new("(su@a{sv})", "",
			      (guint32) PORTAL_INHIBIT_IDLE,
			      g_variant_dict_end(&options)),
		G_VARIANT_TYPE("(o)"), G_DBUS_CALL_FLAGS_NONE, 1500, NULL,
		portal_call_cb, vis_keep_awake_ref(keep_awake));
}

static gboolean portal_timeout_cb(gpointer data)
{
	VisKeepAwake *keep_awake = vis_keep_awake_ref(data);

	if (keep_awake->backend != BACKEND_PORTAL_PENDING)
	{
		vis_keep_awake_unref(keep_awake);
		return G_SOURCE_REMOVE;
	}
	keep_awake->portal_timeout = 0;
	vis_keep_awake_close_portal_request(keep_awake);
	vis_keep_awake_clear_portal_request(keep_awake);
	keep_awake->backend = BACKEND_NONE;
	if (!keep_awake->disposed)
	{
		g_warning("xmms-vis: the idle-inhibit portal did not answer; "
			  "trying desktop services");
		if (keep_awake->wanted)
			try_screensaver(keep_awake, SCREENSAVER_PATH);
	}
	vis_keep_awake_unref(keep_awake);
	return G_SOURCE_REMOVE;
}

static void bus_ready(GObject *source, GAsyncResult *result, gpointer data)
{
	VisKeepAwake *keep_awake = data;

	(void) source;
	keep_awake->bus_pending = FALSE;
	keep_awake->bus = g_bus_get_finish(result, NULL);
	if (!keep_awake->bus)
	{
		if (keep_awake->wanted && !keep_awake->disposed)
			vis_keep_awake_warn_unavailable(keep_awake);
		vis_keep_awake_unref(keep_awake);
		return;
	}
	if (keep_awake->wanted && !keep_awake->disposed &&
	    keep_awake->backend == BACKEND_NONE)
		try_portal(keep_awake);
	vis_keep_awake_unref(keep_awake);
}

void vis_keep_awake_acquire(VisKeepAwake *keep_awake)
{
	if (!keep_awake->wanted || keep_awake->disposed ||
	    keep_awake->backend != BACKEND_NONE || keep_awake->bus_pending)
		return;
	if (keep_awake->bus)
	{
		try_portal(keep_awake);
		return;
	}
	keep_awake->bus_pending = TRUE;
	g_bus_get(G_BUS_TYPE_SESSION, NULL, bus_ready,
		  vis_keep_awake_ref(keep_awake));
}
