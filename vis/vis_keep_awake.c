#include "config.h"

#include <gio/gio.h>
#include <glib.h>

#include "xmms/i18n.h"
#include "vis_keep_awake.h"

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

typedef enum
{
	BACKEND_NONE, BACKEND_PORTAL_CALL, BACKEND_PORTAL_PENDING, BACKEND_PORTAL,
	BACKEND_SCREENSAVER_CALL, BACKEND_SCREENSAVER, BACKEND_GNOME_CALL, BACKEND_GNOME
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

static guint portal_token_counter;

static VisKeepAwake *keep_awake_ref(VisKeepAwake *keep_awake)
{
	keep_awake->refs++;
	return keep_awake;
}

static void keep_awake_unref(VisKeepAwake *keep_awake)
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

static void warn_unavailable(VisKeepAwake *keep_awake)
{
	if (keep_awake->warned)
		return;
	keep_awake->warned = TRUE;
	g_warning("xmms-vis: could not keep the screen awake; no desktop idle-inhibit service is available");
}

static void cancel_portal_watch(VisKeepAwake *keep_awake)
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
		keep_awake_unref(keep_awake);
	}
}

static void clear_portal_request(VisKeepAwake *keep_awake)
{
	cancel_portal_watch(keep_awake);
	g_clear_pointer(&keep_awake->portal_request, g_free);
	g_clear_pointer(&keep_awake->portal_expected, g_free);
	keep_awake->portal_request_closed = FALSE;
}

static void ignore_reply(GObject *source, GAsyncResult *result, gpointer data)
{
	VisKeepAwake *keep_awake = data;
	GVariant *reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, NULL);
	if (reply)
		g_variant_unref(reply);
	keep_awake_unref(keep_awake);
}

static void call_no_reply(VisKeepAwake *keep_awake, const gchar *bus_name,
			  const gchar *object_path, const gchar *interface,
			  const gchar *method, GVariant *parameters)
{
	if (!keep_awake->bus)
		return;
	g_dbus_connection_call(keep_awake->bus, bus_name, object_path, interface,
			       method, parameters, NULL, G_DBUS_CALL_FLAGS_NONE,
			       1000, NULL, ignore_reply, keep_awake_ref(keep_awake));
}

static void close_portal_request(VisKeepAwake *keep_awake)
{
	if (!keep_awake->bus || !keep_awake->portal_request || keep_awake->portal_request_closed)
		return;
	keep_awake->portal_request_closed = TRUE;
	call_no_reply(keep_awake, PORTAL_BUS, keep_awake->portal_request,
		      PORTAL_REQUEST_IFACE, "Close", NULL);
}

static void release_inhibit(VisKeepAwake *keep_awake)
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
			call_no_reply(keep_awake, PORTAL_BUS, keep_awake->portal_session, PORTAL_SESSION_IFACE, "Close", NULL);
			g_clear_pointer(&keep_awake->portal_session, g_free);
		}
		if (keep_awake->portal_request)
		{
			close_portal_request(keep_awake);
			g_clear_pointer(&keep_awake->portal_request, g_free);
		}
		cancel_portal_watch(keep_awake);
		g_clear_pointer(&keep_awake->portal_expected, g_free);
		keep_awake->portal_request_closed = FALSE;
		keep_awake->backend = BACKEND_NONE;
		break;
	case BACKEND_SCREENSAVER:
		if (keep_awake->inhibit_path)
			call_no_reply(keep_awake, SCREENSAVER_BUS, keep_awake->inhibit_path, SCREENSAVER_IFACE, "UnInhibit", g_variant_new("(u)", keep_awake->cookie));
		g_clear_pointer(&keep_awake->inhibit_path, g_free);
		keep_awake->cookie = 0;
		keep_awake->backend = BACKEND_NONE;
		break;
	case BACKEND_GNOME:
		call_no_reply(keep_awake, SESSION_MANAGER_BUS, SESSION_MANAGER_PATH, SESSION_MANAGER_IFACE, "UnInhibit", g_variant_new("(u)", keep_awake->cookie));
		keep_awake->cookie = 0;
		keep_awake->backend = BACKEND_NONE;
		break;
	default:
		break;
	}
}

static void gnome_call_cb(GObject *source, GAsyncResult *result, gpointer data)
{
	VisKeepAwake *keep_awake = data;
	GVariant *reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, NULL);
	if (keep_awake->backend != BACKEND_GNOME_CALL)
		goto done;
	if (!reply)
	{
		keep_awake->backend = BACKEND_NONE;
		if (keep_awake->wanted && !keep_awake->disposed)
			warn_unavailable(keep_awake);
		goto done;
	}
	g_variant_get(reply, "(u)", &keep_awake->cookie);
	if (keep_awake->wanted && !keep_awake->disposed)
	{
		keep_awake->backend = BACKEND_GNOME;
		goto done;
	}
	call_no_reply(keep_awake, SESSION_MANAGER_BUS, SESSION_MANAGER_PATH,
		      SESSION_MANAGER_IFACE, "UnInhibit", g_variant_new("(u)", keep_awake->cookie));
	keep_awake->cookie = 0;
	keep_awake->backend = BACKEND_NONE;
done:
	if (reply)
		g_variant_unref(reply);
	keep_awake_unref(keep_awake);
}

static void try_gnome(VisKeepAwake *keep_awake)
{
	const gchar *app_id = g_get_prgname();
	if (!keep_awake->wanted || keep_awake->disposed || !keep_awake->bus)
		return;
	keep_awake->backend = BACKEND_GNOME_CALL;
	g_dbus_connection_call(
		keep_awake->bus, SESSION_MANAGER_BUS, SESSION_MANAGER_PATH,
		SESSION_MANAGER_IFACE, "Inhibit",
		g_variant_new("(susu)", app_id && *app_id ? app_id : "xmms-vis", (guint32) 0,
			      _("XMMS visualization is fullscreen"), (guint32) SESSION_MANAGER_INHIBIT_IDLE),
		G_VARIANT_TYPE("(u)"), G_DBUS_CALL_FLAGS_NONE, 1000, NULL,
		gnome_call_cb, keep_awake_ref(keep_awake));
}

static void try_screensaver(VisKeepAwake *keep_awake, const gchar *path);

static void screensaver_call_cb(GObject *source, GAsyncResult *result,
				gpointer data)
{
	VisKeepAwake *keep_awake = data;
	GVariant *reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, NULL);
	gboolean primary = g_strcmp0(keep_awake->inhibit_path, SCREENSAVER_PATH) == 0;
	if (keep_awake->backend != BACKEND_SCREENSAVER_CALL)
		goto done;
	if (!reply)
	{
		if (keep_awake->wanted && !keep_awake->disposed)
		{
			if (primary)
				try_screensaver(keep_awake, SCREENSAVER_ALT_PATH);
			else
				try_gnome(keep_awake);
		}
		else
		{
			g_clear_pointer(&keep_awake->inhibit_path, g_free);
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
	call_no_reply(keep_awake, SCREENSAVER_BUS, keep_awake->inhibit_path,
		      SCREENSAVER_IFACE, "UnInhibit", g_variant_new("(u)", keep_awake->cookie));
	g_clear_pointer(&keep_awake->inhibit_path, g_free);
	keep_awake->cookie = 0;
	keep_awake->backend = BACKEND_NONE;
done:
	if (reply)
		g_variant_unref(reply);
	keep_awake_unref(keep_awake);
}

static void try_screensaver(VisKeepAwake *keep_awake, const gchar *path)
{
	if (!keep_awake->wanted || keep_awake->disposed || !keep_awake->bus)
		return;
	g_free(keep_awake->inhibit_path);
	keep_awake->inhibit_path = g_strdup(path);
	keep_awake->backend = BACKEND_SCREENSAVER_CALL;
	g_dbus_connection_call(
		keep_awake->bus, SCREENSAVER_BUS, path, SCREENSAVER_IFACE, "Inhibit",
		g_variant_new("(ss)", "xmms-vis", _("XMMS visualization is fullscreen")),
		G_VARIANT_TYPE("(u)"), G_DBUS_CALL_FLAGS_NONE, 1000, NULL,
		screensaver_call_cb, keep_awake_ref(keep_awake));
}
static void portal_response(GDBusConnection *connection, const gchar *sender_name,
			    const gchar *object_path, const gchar *interface_name,
			    const gchar *signal_name, GVariant *parameters, gpointer user_data)
{
	VisKeepAwake *keep_awake = keep_awake_ref(user_data);
	GVariant *results = NULL;
	const gchar *session_handle = NULL;
	guint32 response = 1;
	(void) connection; (void) sender_name; (void) object_path;
	(void) interface_name; (void) signal_name;
	if (keep_awake->backend != BACKEND_PORTAL_PENDING) {
		keep_awake_unref(keep_awake);
		return;
	}
	g_variant_get(parameters, "(u@a{sv})", &response, &results);
	if (response == 0)
		g_variant_lookup(results, "session_handle", "&s", &session_handle);
	if (response == 0)
	{
		if (session_handle && *session_handle)
		{
			g_free(keep_awake->portal_session);
			keep_awake->portal_session = g_strdup(session_handle);
			clear_portal_request(keep_awake);
		}
		else
			cancel_portal_watch(keep_awake);
		keep_awake->backend = BACKEND_PORTAL;
		if (keep_awake->disposed || !keep_awake->wanted)
			release_inhibit(keep_awake);
	}
	else
	{
		clear_portal_request(keep_awake);
		keep_awake->backend = BACKEND_NONE;
		if (keep_awake->wanted && !keep_awake->disposed)
			try_screensaver(keep_awake, SCREENSAVER_PATH);
	}
	g_variant_unref(results);
	keep_awake_unref(keep_awake);
}
static void subscribe_portal(VisKeepAwake *keep_awake, const gchar *path)
{
	if (!keep_awake->watch_ref)
	{
		keep_awake->watch_ref = TRUE;
		keep_awake_ref(keep_awake);
	}
	if (keep_awake->portal_sub && keep_awake->bus)
		g_dbus_connection_signal_unsubscribe(keep_awake->bus,
						     keep_awake->portal_sub);
	keep_awake->portal_sub = g_dbus_connection_signal_subscribe(
		keep_awake->bus, PORTAL_BUS, PORTAL_REQUEST_IFACE, "Response",
		path, NULL, G_DBUS_SIGNAL_FLAGS_NONE, portal_response,
		keep_awake, NULL);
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
		if (*character == '.')
			*character = '_';
	return g_strdup_printf("/org/freedesktop/portal/desktop/request/%s/%s", sender, token);
}

static void portal_call_cb(GObject *source, GAsyncResult *result, gpointer data);
static gboolean portal_timeout_cb(gpointer data);

static void try_portal(VisKeepAwake *keep_awake)
{
	g_autofree gchar *token = g_strdup_printf("xmms_vis_%u", ++portal_token_counter);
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
	g_variant_dict_insert(&options, "reason", "s", _("XMMS visualization is fullscreen"));
	keep_awake->backend = BACKEND_PORTAL_CALL;
	g_dbus_connection_call(
		keep_awake->bus, PORTAL_BUS, PORTAL_PATH, PORTAL_INHIBIT_IFACE, "Inhibit",
		g_variant_new("(su@a{sv})", "", (guint32) PORTAL_INHIBIT_IDLE,
			      g_variant_dict_end(&options)),
		G_VARIANT_TYPE("(o)"), G_DBUS_CALL_FLAGS_NONE, 1500, NULL,
		portal_call_cb, keep_awake_ref(keep_awake));
}

static void portal_call_cb(GObject *source, GAsyncResult *result, gpointer data)
{
	VisKeepAwake *keep_awake = data;
	GVariant *reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, NULL);
	const gchar *handle = NULL;
	if (keep_awake->backend == BACKEND_PORTAL_CALL && reply)
		g_variant_get(reply, "(&o)", &handle);
	if (keep_awake->backend != BACKEND_PORTAL_CALL || !reply || !handle || !*handle)
	{
		if (reply)
			g_variant_unref(reply);
		if (keep_awake->backend == BACKEND_PORTAL_CALL)
		{
			keep_awake->backend = BACKEND_NONE;
			clear_portal_request(keep_awake);
			if (keep_awake->wanted && !keep_awake->disposed)
				try_screensaver(keep_awake, SCREENSAVER_PATH);
		}
		keep_awake_unref(keep_awake);
		return;
	}
	if (g_strcmp0(handle, keep_awake->portal_expected) != 0)
		subscribe_portal(keep_awake, handle);
	g_clear_pointer(&keep_awake->portal_expected, g_free);
	keep_awake->portal_request = g_strdup(handle);
	keep_awake->backend = BACKEND_PORTAL_PENDING;
	keep_awake->portal_timeout = g_timeout_add_seconds(PORTAL_RESPONSE_TIMEOUT_SECONDS, portal_timeout_cb, keep_awake);
	if (keep_awake->disposed)
		close_portal_request(keep_awake);
	g_variant_unref(reply);
	keep_awake_unref(keep_awake);
}

static gboolean portal_timeout_cb(gpointer data)
{
	VisKeepAwake *keep_awake = keep_awake_ref(data);
	if (keep_awake->backend != BACKEND_PORTAL_PENDING) {
		keep_awake_unref(keep_awake);
		return G_SOURCE_REMOVE;
	}
	keep_awake->portal_timeout = 0;
	close_portal_request(keep_awake);
	clear_portal_request(keep_awake);
	keep_awake->backend = BACKEND_NONE;
	if (!keep_awake->disposed) {
		g_warning("xmms-vis: the idle-inhibit portal did not answer; trying desktop services");
		if (keep_awake->wanted)
			try_screensaver(keep_awake, SCREENSAVER_PATH);
	}
	keep_awake_unref(keep_awake);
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
			warn_unavailable(keep_awake);
		keep_awake_unref(keep_awake);
		return;
	}
	if (keep_awake->wanted && !keep_awake->disposed &&
	    keep_awake->backend == BACKEND_NONE)
		try_portal(keep_awake);
	keep_awake_unref(keep_awake);
}

static void acquire(VisKeepAwake *keep_awake)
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
	g_bus_get(G_BUS_TYPE_SESSION, NULL, bus_ready, keep_awake_ref(keep_awake));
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
			acquire(keep_awake);
		return;
	}
	keep_awake->wanted = active;
	if (!active)
		release_inhibit(keep_awake);
	else if (keep_awake->backend == BACKEND_NONE)
		acquire(keep_awake);
}

void vis_keep_awake_free(VisKeepAwake *keep_awake)
{
	if (!keep_awake || keep_awake->disposed)
		return;
	keep_awake->disposed = TRUE;
	keep_awake->wanted = FALSE;
	if (keep_awake->backend == BACKEND_PORTAL_PENDING)
		close_portal_request(keep_awake);
	else
		release_inhibit(keep_awake);
	keep_awake_unref(keep_awake);
}
