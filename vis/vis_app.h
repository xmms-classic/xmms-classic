/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef VIS_APP_H
#define VIS_APP_H

#include <gtk/gtk.h>

#include "libxmms/ctrlproto.h"
#include "libxmms/visclient.h"
#include "libxmms/xmmsctrl.h"
#include "vis_host.h"
#include "vis_window.h"

typedef struct
{
	VisHostPlugin *plugin;
	XmmsVisClientHost host;
	gchar *pending_title;
	VisWindow *window;
	GMainLoop *loop;
	guint tick_id;
	guint refresh_ms;
	GThread *poller;
	gint session_id;
	gint visible;
	gint64 presentation_time;
	gint64 last_clock_time;
	GMutex lock;
	GMutex present_lock;
	GCond present_cond;
	XmmsCtrlVisFrame pending;
	gboolean has_pending;
	gint poller_stop;
	gint core_lost;
	gboolean initialized;
	XmmsCtrlVisFrame ready;
	gboolean has_ready;
	XmmsCtrlVisFrame last;
	gboolean has_last;
	gboolean gl_mode;
	gboolean gl_direct;
}
VisApp;

gboolean vis_render_frame(GtkWidget *widget, GdkFrameClock *clock,
			  gpointer data);
gboolean vis_render_gl(gpointer data);
gpointer vis_render_poller_thread(gpointer data);
gint64 vis_render_frame_time(gpointer data);
void vis_render_visibility_changed(gpointer data, gboolean mapped);
void vis_render_stop_poller(VisApp *app);

#endif
