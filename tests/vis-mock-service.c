/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <string.h>

#include "vis-mock-service.h"

#define PORTAL_DESKTOP_BUS "org.freedesktop.portal.Desktop"
#define PORTAL_SESSION_PATH "/org/freedesktop/portal/desktop/session/mock/session"
#define PORTAL_INHIBIT_IDLE 8
#define SESSION_MANAGER_IDLE 8
#define WAIT_TIMEOUT_US (5 * G_TIME_SPAN_SECOND)
#define PUMP_SLEEP_US 2000

static void record_inhibit(VisMockService *service, guint32 cookie)
{
	g_atomic_int_set(&service->last_cookie, (gint) cookie);
	g_atomic_int_inc(&service->inhibit_calls);
}

static const GDBusInterfaceVTable mock_vtable;

static void record_uninhibit(VisMockService *service, guint32 cookie)
{
	g_atomic_int_set(&service->last_cookie, (gint) cookie);
	g_atomic_int_inc(&service->uninhibit_calls);
}

static gboolean pump_int(const gint *value, gint target)
{
	gint64 deadline = g_get_monotonic_time() + WAIT_TIMEOUT_US;

	while (g_atomic_int_get(value) != target)
	{
		if (g_get_monotonic_time() > deadline)
			return FALSE;
		while (g_main_context_iteration(NULL, FALSE))
			;
		g_usleep(PUMP_SLEEP_US);
	}
	while (g_main_context_iteration(NULL, FALSE))
		;
	return TRUE;
}

static void pump_main(guint milliseconds)
{
	gint64 deadline = g_get_monotonic_time() +
			  (gint64) milliseconds * G_TIME_SPAN_MILLISECOND;

	while (g_get_monotonic_time() < deadline)
	{
		while (g_main_context_iteration(NULL, FALSE))
			;
		g_usleep(PUMP_SLEEP_US);
	}
}

static gchar *portal_request_path_for(const gchar *sender,
				      const gchar *token)
{
	g_autofree gchar *clean =
		g_strdup(sender && sender[0] == ':' ? sender + 1 : sender);
	gchar *character;

	for (character = clean; *character; character++)
	{
		if (*character == '.')
			*character = '_';
	}
	return g_strdup_printf(
		"/org/freedesktop/portal/desktop/request/%s/%s", clean,
		token && *token ? token : "mock");
}

static gboolean emit_portal_response(gpointer data)
{
	VisMockService *service = data;
	GVariantDict results;
	GError *error = NULL;

	if (g_atomic_int_get(&service->response_hold))
		return G_SOURCE_CONTINUE;
	g_variant_dict_init(&results, NULL);
	if (service->kind != VIS_MOCK_PORTAL_NO_SESSION)
		g_variant_dict_insert(&results, "session_handle", "s",
				      PORTAL_SESSION_PATH);
	if (!g_dbus_connection_emit_signal(
		    service->connection, NULL, service->response_path,
		    "org.freedesktop.portal.Request", "Response",
		    g_variant_new("(u@a{sv})", 0u,
				  g_variant_dict_end(&results)),
		    &error))
	{
		g_warning("mock portal response failed: %s", error->message);
		g_error_free(error);
	}
	service->response_source = 0;
	g_atomic_int_set(&service->response_sent, 1);
	return G_SOURCE_REMOVE;
}

static void handle_portal_inhibit(VisMockService *service,
				  GVariant *parameters,
				  GDBusMethodInvocation *invocation)
{
	GVariant *options = NULL;
	const gchar *parent = NULL;
	const gchar *token = NULL;
	guint32 flags = 0;
	gchar *request_path;
	GSource *source;

	g_variant_get(parameters, "(&su@a{sv})", &parent, &flags, &options);
	(void) parent;
	g_assert_cmpuint(flags, ==, PORTAL_INHIBIT_IDLE);
	if (!g_variant_lookup(options, "handle_token", "&s", &token))
		token = NULL;
	request_path = portal_request_path_for(
		g_dbus_method_invocation_get_sender(invocation), token);
	if (g_strcmp0(service->portal_request_path, request_path) != 0)
	{
		if (service->request_reg_id)
			g_dbus_connection_unregister_object(
				service->connection, service->request_reg_id);
		service->request_reg_id = g_dbus_connection_register_object(
			service->connection, request_path,
			service->request_info->interfaces[0], &mock_vtable,
			service, NULL, NULL);
		g_assert_cmpuint(service->request_reg_id, !=, 0);
	}
	g_variant_unref(options);
	g_free(service->portal_request_path);
	service->portal_request_path = request_path;
	record_inhibit(service, 1);
	if (service->kind != VIS_MOCK_PORTAL_SILENT)
	{
		guint delay = (guint) g_atomic_int_get(
			&service->response_delay_ms);

		g_free(service->response_path);
		service->response_path = g_strdup(request_path);
		if (delay == 0)
			delay = 10;
		source = g_timeout_source_new(delay);
		g_source_set_callback(source, emit_portal_response, service,
				      NULL);
		g_source_attach(source, service->context);
		g_source_unref(source);
	}
	g_dbus_method_invocation_return_value(
		invocation, g_variant_new("(o)", request_path));
}

static void mock_method_call(GDBusConnection *connection, const gchar *sender,
			     const gchar *object_path,
			     const gchar *interface_name,
			     const gchar *method_name, GVariant *parameters,
			     GDBusMethodInvocation *invocation,
			     gpointer user_data)
{
	VisMockService *service = user_data;
	const gchar *app = NULL;
	const gchar *reason = NULL;
	guint32 xid = 0;
	guint32 flags = 0;
	guint32 cookie = 0;

	(void) connection;
	(void) sender;
	(void) object_path;
	(void) interface_name;
	if (service->kind != VIS_MOCK_SCREENSAVER &&
	    service->kind != VIS_MOCK_GNOME)
	{
		if (g_strcmp0(method_name, "Inhibit") == 0)
		{
			handle_portal_inhibit(service, parameters,
					      invocation);
			return;
		}
		g_atomic_int_inc(&service->close_calls);
		g_dbus_method_invocation_return_value(
			invocation, g_variant_new("()"));
		return;
	}
	if (g_strcmp0(method_name, "Inhibit") == 0)
	{
		if (service->kind == VIS_MOCK_SCREENSAVER)
		{
			g_variant_get(parameters, "(&s&s)", &app, &reason);
			g_assert_cmpstr(app, ==, "xmms-vis");
			g_assert_nonnull(reason);
			record_inhibit(service, 42);
			g_dbus_method_invocation_return_value(
				invocation, g_variant_new("(u)", 42u));
		}
		else
		{
			g_variant_get(parameters, "(&su&su)", &app, &xid,
				      &reason, &flags);
			g_assert_nonnull(app);
			g_assert_cmpstr(app, !=, "");
			g_assert_nonnull(reason);
			g_assert_cmpuint(flags, ==, SESSION_MANAGER_IDLE);
			record_inhibit(service, 77);
			g_dbus_method_invocation_return_value(
				invocation, g_variant_new("(u)", 77u));
		}
		return;
	}
	g_variant_get(parameters, "(u)", &cookie);
	record_uninhibit(service, cookie);
	g_dbus_method_invocation_return_value(invocation, g_variant_new("()"));
}

static const GDBusInterfaceVTable mock_vtable = {
	mock_method_call, NULL, NULL, { 0 }
};

static void mock_service_fail(VisMockService *service, const GError *error)
{
	g_mutex_lock(&service->ready_lock);
	if (!service->error_text)
		service->error_text = g_strdup(error ? error->message :
						       "setup failed");
	service->failed = TRUE;
	service->ready = TRUE;
	g_cond_broadcast(&service->ready_cond);
	g_mutex_unlock(&service->ready_lock);
}

static gboolean request_name(VisMockService *service, const gchar *name)
{
	GError *error = NULL;
	GVariant *reply;

	reply = g_dbus_connection_call_sync(
		service->connection, "org.freedesktop.DBus",
		"/org/freedesktop/DBus", "org.freedesktop.DBus", "RequestName",
		g_variant_new("(su)", name, 0u), G_VARIANT_TYPE("(u)"),
		G_DBUS_CALL_FLAGS_NONE, 2000, NULL, &error);
	if (!reply)
	{
		mock_service_fail(service, error);
		g_clear_error(&error);
		return FALSE;
	}
	g_variant_unref(reply);
	return TRUE;
}

static gboolean register_mock_object(VisMockService *service,
				     const gchar *path, const gchar *interface,
				     GDBusNodeInfo **info_out)
{
	GError *error = NULL;
	gchar *xml;
	GDBusNodeInfo *info;

	if (g_strcmp0(interface, "org.freedesktop.portal.Inhibit") == 0)
		xml = g_strdup_printf(
			"<node><interface name='%s'>"
			"<method name='Inhibit'>"
			"<arg type='s' direction='in'/>"
			"<arg type='u' direction='in'/>"
			"<arg type='a{sv}' direction='in'/>"
			"<arg type='o' direction='out'/>"
			"</method></interface></node>",
			interface);
	else if (g_strcmp0(interface,
			    "org.freedesktop.portal.Session") == 0)
		xml = g_strdup_printf(
			"<node><interface name='%s'>"
			"<method name='Close'/>"
			"</interface></node>",
			interface);
	else if (g_strcmp0(interface, "org.gnome.SessionManager") == 0)
		xml = g_strdup_printf(
			"<node><interface name='%s'>"
			"<method name='Inhibit'>"
			"<arg type='s' direction='in'/>"
			"<arg type='u' direction='in'/>"
			"<arg type='s' direction='in'/>"
			"<arg type='u' direction='in'/>"
			"<arg type='u' direction='out'/>"
			"</method>"
			"<method name='UnInhibit'>"
			"<arg type='u' direction='in'/>"
			"</method></interface></node>",
			interface);
	else
		xml = g_strdup_printf(
			"<node><interface name='%s'>"
			"<method name='Inhibit'>"
			"<arg type='s' direction='in'/>"
			"<arg type='s' direction='in'/>"
			"<arg type='u' direction='out'/>"
			"</method>"
			"<method name='UnInhibit'>"
			"<arg type='u' direction='in'/>"
			"</method></interface></node>",
			interface);
	info = g_dbus_node_info_new_for_xml(xml, &error);
	g_free(xml);
	if (!info)
	{
		mock_service_fail(service, error);
		g_clear_error(&error);
		return FALSE;
	}
	if (!g_dbus_connection_register_object(service->connection, path,
					       info->interfaces[0],
					       &mock_vtable, service, NULL,
					       &error))
	{
		g_dbus_node_info_unref(info);
		mock_service_fail(service, error);
		g_clear_error(&error);
		return FALSE;
	}
	*info_out = info;
	return TRUE;
}

static gpointer mock_service_thread(gpointer data)
{
	VisMockService *service = data;
	GError *error = NULL;
	GDBusNodeInfo *info = NULL;
	GDBusNodeInfo *session_info = NULL;

	service->context = g_main_context_new();
	g_main_context_push_thread_default(service->context);
	service->connection = g_dbus_connection_new_for_address_sync(
		g_getenv("DBUS_SESSION_BUS_ADDRESS"),
		G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT |
			G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION,
		NULL, NULL, &error);
	if (!service->connection)
	{
		mock_service_fail(service, error);
		g_clear_error(&error);
		goto done;
	}
	if (service->kind == VIS_MOCK_SCREENSAVER)
	{
		if (!request_name(service, "org.freedesktop.ScreenSaver") ||
		    !register_mock_object(service, "/ScreenSaver",
					  "org.freedesktop.ScreenSaver",
					  &info))
			goto done;
	}
	else if (service->kind == VIS_MOCK_GNOME)
	{
		if (!request_name(service, "org.gnome.SessionManager") ||
		    !register_mock_object(service,
					  "/org/gnome/SessionManager",
					  "org.gnome.SessionManager",
					  &info))
			goto done;
	}
	else
	{
		if (!request_name(service, PORTAL_DESKTOP_BUS) ||
		    !register_mock_object(service,
					  "/org/freedesktop/portal/desktop",
					  "org.freedesktop.portal.Inhibit",
					  &info) ||
		    !register_mock_object(service, PORTAL_SESSION_PATH,
					  "org.freedesktop.portal.Session",
					  &session_info))
			goto done;
		service->request_info = g_dbus_node_info_new_for_xml(
			"<node><interface name='org.freedesktop.portal.Request'>"
			"<method name='Close'/>"
			"</interface></node>",
			NULL);
		g_assert_nonnull(service->request_info);
	}
	service->loop = g_main_loop_new(service->context, FALSE);
	g_mutex_lock(&service->ready_lock);
	service->ready = TRUE;
	g_cond_broadcast(&service->ready_cond);
	g_mutex_unlock(&service->ready_lock);
	g_main_loop_run(service->loop);
	g_main_loop_unref(service->loop);
	service->loop = NULL;
done:
	if (info)
		g_dbus_node_info_unref(info);
	if (session_info)
		g_dbus_node_info_unref(session_info);
	g_clear_pointer(&service->request_info, g_dbus_node_info_unref);
	if (service->connection)
	{
		g_dbus_connection_close_sync(service->connection, NULL, NULL);
		g_clear_object(&service->connection);
	}
	if (!service->ready)
		mock_service_fail(service, NULL);
	g_main_context_pop_thread_default(service->context);
	g_main_context_unref(service->context);
	service->context = NULL;
	return NULL;
}

void vis_mock_service_start(VisMockService *service, VisMockKind kind)
{
	memset(service, 0, sizeof (*service));
	service->kind = kind;
	g_mutex_init(&service->ready_lock);
	g_cond_init(&service->ready_cond);
	service->thread = g_thread_new("mock-vis-service",
				       mock_service_thread, service);
	g_mutex_lock(&service->ready_lock);
	while (!service->ready)
		g_cond_wait(&service->ready_cond, &service->ready_lock);
	g_mutex_unlock(&service->ready_lock);
	if (service->failed)
	{
		g_test_message("mock service failed: %s",
			       service->error_text ? service->error_text :
						     "unknown");
		g_thread_join(service->thread);
		g_free(service->error_text);
		service->error_text = NULL;
		g_mutex_clear(&service->ready_lock);
		g_cond_clear(&service->ready_cond);
		service->thread = NULL;
	}
}

gboolean vis_mock_service_running(const VisMockService *service)
{
	return service->thread != NULL && !service->failed;
}

void vis_mock_service_stop(VisMockService *service)
{
	if (!service->thread)
		return;
	g_main_loop_quit(service->loop);
	g_thread_join(service->thread);
	if (service->response_source)
	{
		g_source_remove(service->response_source);
		service->response_source = 0;
	}
	service->thread = NULL;
	g_free(service->error_text);
	service->error_text = NULL;
	g_free(service->portal_request_path);
	service->portal_request_path = NULL;
	g_free(service->response_path);
	service->response_path = NULL;
	g_mutex_clear(&service->ready_lock);
	g_cond_clear(&service->ready_cond);
}

gboolean vis_mock_pump_int(const gint *value, gint target)
{
	return pump_int(value, target);
}

void vis_mock_service_set_response_delay(VisMockService *service,
					 guint milliseconds)
{
	g_atomic_int_set(&service->response_delay_ms, (gint) milliseconds);
}

void vis_mock_service_hold_response(VisMockService *service, gboolean hold)
{
	g_atomic_int_set(&service->response_hold, hold ? 1 : 0);
}

void vis_mock_pump_main(guint milliseconds)
{
	pump_main(milliseconds);
}
