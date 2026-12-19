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
	BACKEND_NONE,
	BACKEND_PORTAL_PENDING,
	BACKEND_PORTAL,
	BACKEND_SCREENSAVER,
	BACKEND_GNOME
} KeepAwakeBackend;

struct VisKeepAwake
{
	gboolean wanted;
	KeepAwakeBackend backend;
	GDBusConnection *bus;
	gchar *portal_request;
	gchar *portal_session;
	gchar *inhibit_path;
	guint portal_sub;
	guint portal_timeout;
	guint32 cookie;
	gboolean warned;
};

static guint portal_token_counter;

static const gchar *inhibit_reason(void)
{
	return _("XMMS visualization is fullscreen");
}

static void warn_unavailable(VisKeepAwake *keep_awake)
{
	if (keep_awake->warned)
		return;
	keep_awake->warned = TRUE;
	g_warning("xmms-vis: could not keep the screen awake; no desktop "
		  "idle-inhibit service is available");
}

static gboolean ensure_bus(VisKeepAwake *keep_awake)
{
	if (keep_awake->bus)
		return TRUE;
	keep_awake->bus = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, NULL);
	return keep_awake->bus != NULL;
}

static void release_bus(VisKeepAwake *keep_awake)
{
	g_clear_object(&keep_awake->bus);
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
}

static void clear_portal_request(VisKeepAwake *keep_awake)
{
	cancel_portal_watch(keep_awake);
	g_clear_pointer(&keep_awake->portal_request, g_free);
}

static void close_portal_session(VisKeepAwake *keep_awake)
{
	if (!keep_awake->portal_session)
		return;
	if (keep_awake->bus)
		g_dbus_connection_call_sync(
			keep_awake->bus, PORTAL_BUS,
			keep_awake->portal_session, PORTAL_SESSION_IFACE,
			"Close", NULL, NULL, G_DBUS_CALL_FLAGS_NONE, 1000,
			NULL, NULL);
	g_clear_pointer(&keep_awake->portal_session, g_free);
}

static gboolean try_screensaver_path(VisKeepAwake *keep_awake,
				     const gchar *path)
{
	GError *error = NULL;
	GVariant *reply;

	reply = g_dbus_connection_call_sync(
		keep_awake->bus, SCREENSAVER_BUS, path, SCREENSAVER_IFACE,
		"Inhibit",
		g_variant_new("(ss)", "xmms-vis", inhibit_reason()),
		G_VARIANT_TYPE("(u)"), G_DBUS_CALL_FLAGS_NONE, 1000, NULL,
		&error);
	if (!reply)
	{
		if (error)
			g_error_free(error);
		return FALSE;
	}
	g_variant_get(reply, "(u)", &keep_awake->cookie);
	g_variant_unref(reply);
	keep_awake->inhibit_path = g_strdup(path);
	return TRUE;
}

static gboolean try_screensaver(VisKeepAwake *keep_awake)
{
	if (try_screensaver_path(keep_awake, SCREENSAVER_PATH))
		return TRUE;
	return try_screensaver_path(keep_awake, SCREENSAVER_ALT_PATH);
}

static gboolean try_gnome_session(VisKeepAwake *keep_awake)
{
	const gchar *app_id = g_get_prgname();
	GError *error = NULL;
	GVariant *reply;

	reply = g_dbus_connection_call_sync(
		keep_awake->bus, SESSION_MANAGER_BUS, SESSION_MANAGER_PATH,
		SESSION_MANAGER_IFACE, "Inhibit",
		g_variant_new("(susu)", app_id && *app_id ? app_id :
						       "xmms-vis",
				(guint32) 0, inhibit_reason(),
				(guint32) SESSION_MANAGER_INHIBIT_IDLE),
		G_VARIANT_TYPE("(u)"), G_DBUS_CALL_FLAGS_NONE, 1000, NULL,
		&error);
	if (!reply)
	{
		if (error)
			g_error_free(error);
		return FALSE;
	}
	g_variant_get(reply, "(u)", &keep_awake->cookie);
	g_variant_unref(reply);
	return TRUE;
}

static void acquire_desktop_fallbacks(VisKeepAwake *keep_awake)
{
	if (!keep_awake->bus)
	{
		release_bus(keep_awake);
		warn_unavailable(keep_awake);
		return;
	}
	if (try_screensaver(keep_awake))
	{
		keep_awake->backend = BACKEND_SCREENSAVER;
		return;
	}
	if (try_gnome_session(keep_awake))
	{
		keep_awake->backend = BACKEND_GNOME;
		return;
	}
	release_bus(keep_awake);
	warn_unavailable(keep_awake);
}

static void release_inhibit(VisKeepAwake *keep_awake);

static void portal_response(GDBusConnection *connection,
			    const gchar *sender_name, const gchar *object_path,
			    const gchar *interface_name,
			    const gchar *signal_name, GVariant *parameters,
			    gpointer user_data)
{
	VisKeepAwake *keep_awake = user_data;
	GVariant *results = NULL;
	const gchar *session_handle = NULL;
	guint32 response = 1;

	(void) connection;
	(void) sender_name;
	(void) object_path;
	(void) interface_name;
	(void) signal_name;
	if (keep_awake->backend != BACKEND_PORTAL_PENDING)
		return;
	g_variant_get(parameters, "(u@a{sv})", &response, &results);
	if (response == 0)
		g_variant_lookup(results, "session_handle", "&s",
				 &session_handle);
	if (response == 0)
	{
		if (session_handle && *session_handle)
		{
			g_clear_pointer(&keep_awake->portal_session, g_free);
			keep_awake->portal_session =
				g_strdup(session_handle);
			clear_portal_request(keep_awake);
		}
		else
		{
			/* Some portals answer success without a session
			   handle; the request object is then the only
			   handle we can close on release. */
			cancel_portal_watch(keep_awake);
		}
		keep_awake->backend = BACKEND_PORTAL;
		if (!keep_awake->wanted)
			release_inhibit(keep_awake);
	}
	else
	{
		clear_portal_request(keep_awake);
		keep_awake->backend = BACKEND_NONE;
		if (keep_awake->wanted)
			acquire_desktop_fallbacks(keep_awake);
		else
			release_bus(keep_awake);
	}
	g_variant_unref(results);
}

static gboolean portal_response_timeout(gpointer data)
{
	VisKeepAwake *keep_awake = data;

	if (keep_awake->backend != BACKEND_PORTAL_PENDING)
		return G_SOURCE_REMOVE;
	keep_awake->portal_timeout = 0;
	clear_portal_request(keep_awake);
	keep_awake->backend = BACKEND_NONE;
	g_warning("xmms-vis: the idle-inhibit portal did not answer; "
		  "trying desktop services");
	if (keep_awake->wanted)
		acquire_desktop_fallbacks(keep_awake);
	else
		release_bus(keep_awake);
	return G_SOURCE_REMOVE;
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

static gboolean try_portal(VisKeepAwake *keep_awake)
{
	g_autofree gchar *token = g_strdup_printf(
		"xmms_vis_%u", ++portal_token_counter);
	gchar *request_path;
	GVariantDict options;
	GVariant *reply;
	GError *error = NULL;
	const gchar *handle = NULL;

	request_path = portal_request_path(keep_awake->bus, token);
	if (!request_path)
		return FALSE;
	keep_awake->portal_sub = g_dbus_connection_signal_subscribe(
		keep_awake->bus, PORTAL_BUS, PORTAL_REQUEST_IFACE,
		"Response", request_path, NULL, G_DBUS_SIGNAL_FLAGS_NONE,
		portal_response, keep_awake, NULL);
	g_variant_dict_init(&options, NULL);
	g_variant_dict_insert(&options, "handle_token", "s", token);
	g_variant_dict_insert(&options, "reason", "s", inhibit_reason());
	reply = g_dbus_connection_call_sync(
		keep_awake->bus, PORTAL_BUS, PORTAL_PATH,
		PORTAL_INHIBIT_IFACE, "Inhibit",
		g_variant_new("(su@a{sv})", "",
			      (guint32) PORTAL_INHIBIT_IDLE,
			      g_variant_dict_end(&options)),
		G_VARIANT_TYPE("(o)"), G_DBUS_CALL_FLAGS_NONE, 1500, NULL,
		&error);
	if (!reply)
	{
		if (error)
			g_error_free(error);
		clear_portal_request(keep_awake);
		g_free(request_path);
		return FALSE;
	}
	g_variant_get(reply, "(&o)", &handle);
	if (!handle || !*handle)
	{
		g_variant_unref(reply);
		clear_portal_request(keep_awake);
		g_free(request_path);
		return FALSE;
	}
	if (g_strcmp0(handle, request_path) != 0)
	{
		clear_portal_request(keep_awake);
		g_free(request_path);
		request_path = g_strdup(handle);
		keep_awake->portal_sub = g_dbus_connection_signal_subscribe(
			keep_awake->bus, PORTAL_BUS,
			PORTAL_REQUEST_IFACE, "Response", request_path,
			NULL, G_DBUS_SIGNAL_FLAGS_NONE, portal_response,
			keep_awake, NULL);
	}
	g_variant_unref(reply);
	keep_awake->portal_request = request_path;
	keep_awake->backend = BACKEND_PORTAL_PENDING;
	keep_awake->portal_timeout = g_timeout_add_seconds(
		PORTAL_RESPONSE_TIMEOUT_SECONDS, portal_response_timeout,
		keep_awake);
	return TRUE;
}

static void acquire(VisKeepAwake *keep_awake)
{
	if (!ensure_bus(keep_awake))
	{
		warn_unavailable(keep_awake);
		return;
	}
	if (try_portal(keep_awake))
		return;
	if (try_screensaver(keep_awake))
	{
		keep_awake->backend = BACKEND_SCREENSAVER;
		return;
	}
	if (try_gnome_session(keep_awake))
	{
		keep_awake->backend = BACKEND_GNOME;
		return;
	}
	release_bus(keep_awake);
	warn_unavailable(keep_awake);
}

static void release_inhibit(VisKeepAwake *keep_awake)
{
	switch (keep_awake->backend)
	{
	case BACKEND_NONE:
		release_bus(keep_awake);
		break;
	case BACKEND_PORTAL_PENDING:
		break;
	case BACKEND_PORTAL:
		close_portal_session(keep_awake);
		if (keep_awake->bus && keep_awake->portal_request)
			g_dbus_connection_call_sync(
				keep_awake->bus, PORTAL_BUS,
				keep_awake->portal_request,
				PORTAL_REQUEST_IFACE, "Close", NULL, NULL,
				G_DBUS_CALL_FLAGS_NONE, 1000, NULL, NULL);
		g_clear_pointer(&keep_awake->portal_request, g_free);
		keep_awake->backend = BACKEND_NONE;
		release_bus(keep_awake);
		break;
	case BACKEND_SCREENSAVER:
		if (keep_awake->bus && keep_awake->inhibit_path)
			g_dbus_connection_call_sync(
				keep_awake->bus, SCREENSAVER_BUS,
				keep_awake->inhibit_path, SCREENSAVER_IFACE,
				"UnInhibit",
				g_variant_new("(u)", keep_awake->cookie),
				NULL, G_DBUS_CALL_FLAGS_NONE, 1000, NULL,
				NULL);
		g_clear_pointer(&keep_awake->inhibit_path, g_free);
		keep_awake->cookie = 0;
		keep_awake->backend = BACKEND_NONE;
		release_bus(keep_awake);
		break;
	case BACKEND_GNOME:
		if (keep_awake->bus)
			g_dbus_connection_call_sync(
				keep_awake->bus, SESSION_MANAGER_BUS,
				SESSION_MANAGER_PATH, SESSION_MANAGER_IFACE,
				"UnInhibit",
				g_variant_new("(u)", keep_awake->cookie),
				NULL, G_DBUS_CALL_FLAGS_NONE, 1000, NULL,
				NULL);
		keep_awake->cookie = 0;
		keep_awake->backend = BACKEND_NONE;
		release_bus(keep_awake);
		break;
	}
}

VisKeepAwake *vis_keep_awake_new(void)
{
	return g_new0(VisKeepAwake, 1);
}

void vis_keep_awake_set_active(VisKeepAwake *keep_awake, gboolean active)
{
	if (!keep_awake)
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
	if (!keep_awake)
		return;
	if (keep_awake->backend == BACKEND_PORTAL_PENDING)
	{
		if (keep_awake->bus && keep_awake->portal_request)
			g_dbus_connection_call_sync(
				keep_awake->bus, PORTAL_BUS,
				keep_awake->portal_request,
				PORTAL_REQUEST_IFACE, "Close", NULL, NULL,
				G_DBUS_CALL_FLAGS_NONE, 500, NULL, NULL);
		clear_portal_request(keep_awake);
		keep_awake->backend = BACKEND_NONE;
		release_bus(keep_awake);
	}
	else
	{
		keep_awake->wanted = FALSE;
		release_inhibit(keep_awake);
	}
	close_portal_session(keep_awake);
	g_free(keep_awake);
}
