#ifndef VIS_MOCK_SERVICE_H
#define VIS_MOCK_SERVICE_H

#include <gio/gio.h>
#include <glib.h>

typedef enum
{
	VIS_MOCK_SCREENSAVER,
	VIS_MOCK_PORTAL,
	VIS_MOCK_PORTAL_NO_SESSION,
	VIS_MOCK_PORTAL_SILENT,
	VIS_MOCK_GNOME
} VisMockKind;

typedef struct
{
	VisMockKind kind;
	GMainContext *context;
	GMainLoop *loop;
	GDBusConnection *connection;
	GThread *thread;
	GMutex ready_lock;
	GCond ready_cond;
	gboolean ready;
	gboolean failed;
	gchar *error_text;
	gint inhibit_calls;
	gint uninhibit_calls;
	gint close_calls;
	gint response_sent;
	gint response_delay_ms;
	gint response_hold;
	gint last_cookie;
	gchar *portal_request_path;
	gchar *response_path;
	guint response_source;
	GDBusNodeInfo *request_info;
	guint request_reg_id;
} VisMockService;

void vis_mock_service_start(VisMockService *service, VisMockKind kind);
gboolean vis_mock_service_running(const VisMockService *service);
void vis_mock_service_stop(VisMockService *service);
gboolean vis_mock_pump_int(const gint *value, gint target);
void vis_mock_service_set_response_delay(VisMockService *service,
					guint milliseconds);
void vis_mock_service_hold_response(VisMockService *service,
				    gboolean hold);
void vis_mock_pump_main(guint milliseconds);

#endif
