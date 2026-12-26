#include "trace_input.h"
#include <gdk/x11/gdkx.h>

typedef struct
{
	const gchar *role;
	guint32 server_ms;
	gint64 local_us;
} InputWatch;

typedef struct
{
	gint64 queued;
	gchar detail[128];
} Dispatch;

static guint sequence, pending;

static gboolean dispatch_probe(gpointer data)
{
	Dispatch *probe = data;
	gint64 wait = g_get_monotonic_time() - probe->queued;
	gchar detail[192];

	g_snprintf(detail, sizeof detail, "%s waited_us=%" G_GINT64_FORMAT,
		   probe->detail, wait);
	pending--;
	xmms_trace_stage("input.dispatch", detail);
	return G_SOURCE_REMOVE;
}

static gboolean capture(GtkEventControllerLegacy *controller, GdkEvent *event,
			gpointer data)
{
	InputWatch *watch = data;
	const gchar *kind;
	guint32 stamp = gdk_event_get_time(event);
	gint64 now = g_get_monotonic_time(), age = -1;
	Dispatch *probe;

	(void) controller;
	switch (gdk_event_get_event_type(event))
	{
	case GDK_KEY_PRESS: kind = "key"; break;
	case GDK_BUTTON_PRESS: kind = "press"; break;
	case GDK_BUTTON_RELEASE: kind = "release"; break;
	case GDK_MOTION_NOTIFY: kind = "motion"; break;
	case GDK_SCROLL: kind = "scroll"; break;
	default: return FALSE;
	}
	if (stamp && watch->server_ms)
	{
		guint32 estimated = watch->server_ms + (now - watch->local_us) / 1000;

		age = MAX(0, (gint32) (estimated - stamp)) * (gint64) 1000;
	}
	probe = g_new(Dispatch, 1);
	g_snprintf(probe->detail, sizeof probe->detail,
		   "role=%s kind=%s id=%u pending=%u age_us=%" G_GINT64_FORMAT,
		   watch->role, kind, ++sequence, ++pending, age);
	xmms_trace_stage("input.arrive", probe->detail);
	probe->queued = g_get_monotonic_time();
	g_idle_add_full(G_PRIORITY_DEFAULT_IDLE, dispatch_probe, probe, g_free);
	return FALSE;
}

static void calibrate(GtkWidget *widget, gpointer data)
{
	InputWatch *watch = data;
	GdkSurface *surface = gtk_native_get_surface(gtk_widget_get_native(widget));

	if (surface && GDK_IS_X11_SURFACE(surface))
	{
		watch->server_ms = gdk_x11_get_server_time(surface);
		watch->local_us = g_get_monotonic_time();
	}
	xmms_trace_stage("input.mapped", watch->role);
}

void xmms_trace_watch(GtkWidget *widget, const gchar *role)
{
	GtkEventController *controller;
	InputWatch *watch;

	if (!xmms_trace_enabled() || g_object_get_data(G_OBJECT(widget), "input-watch"))
		return;
	watch = g_new0(InputWatch, 1);
	watch->role = role;
	g_object_set_data_full(G_OBJECT(widget), "input-watch", watch, g_free);
	g_signal_connect(widget, "map", G_CALLBACK(calibrate), watch);
	controller = gtk_event_controller_legacy_new();
	gtk_event_controller_set_propagation_phase(controller, GTK_PHASE_CAPTURE);
	g_signal_connect(controller, "event", G_CALLBACK(capture), watch);
	gtk_widget_add_controller(widget, controller);
}

static void first_frame(GdkFrameClock *clock, gpointer data)
{
	g_signal_handlers_disconnect_by_func(clock, first_frame, data);
	xmms_trace_stage("input.after-paint", data);
}

static void mapped(GtkWidget *widget, gpointer data)
{
	GdkFrameClock *clock = gtk_widget_get_frame_clock(widget);

	if (clock)
		g_signal_connect(clock, "after-paint", G_CALLBACK(first_frame), data);
}

void xmms_trace_popup(GtkWidget *widget, const gchar *role)
{
	if (!xmms_trace_enabled())
		return;
	xmms_trace_watch(widget, role);
	g_signal_connect(widget, "map", G_CALLBACK(mapped), (gpointer) role);
	xmms_trace_stage("input.present-request", role);
}
