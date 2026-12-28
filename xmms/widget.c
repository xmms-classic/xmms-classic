/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2000  Peter Alm, Mikael Alm, Olle Hallnas, Thomas Nilsson and 4Front Technologies
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */
#include "xmms.h"

static WidgetDirtyNotify dirty_notify;
static WidgetAttachNotify attach_notify;
void widget_set_dirty_notify(WidgetDirtyNotify notify) { dirty_notify = notify; }
void widget_set_attach_notify(WidgetAttachNotify notify) { attach_notify = notify; }

int inside_widget(gint x, gint y, void *p)
{
	Widget *w = (Widget *) p;

	if (x >= w->x && x < w->x + w->width && y >= w->y && y < w->y + w->height && w->visible)
		return 1;
	return 0;
}

void show_widget(void *w)
{
	((Widget *) w)->visible = 1;
	draw_widget(w);
}

void hide_widget(void *w)
{
	((Widget *) w)->visible = 0;
}

void resize_widget(void *w, gint width, gint height)
{
	((Widget *) w)->width = width;
	((Widget *) w)->height = height;
	draw_widget(w);
}

void move_widget(void *w, gint x, gint y)
{
	((Widget *) w)->x = x;
	((Widget *) w)->y = y;
	draw_widget(w);
}

void draw_widget(void *p)
{
	Widget *w = (Widget *) p;
	lock_widget(w);
	w->redraw = TRUE;
	unlock_widget(w);
	if (w->dirty_notify)
		w->dirty_notify(p);
	else if (dirty_notify)
		dirty_notify(p);
}

void add_widget(GList ** list, void *w)
{
	(*list) = g_list_append(*list, w);
	pthread_mutex_init(&((Widget *) w)->mutex, NULL);
	if (attach_notify)
		attach_notify(list, w);
}

void handle_press_cb(GList * wlist, GtkWidget * widget, WidgetEvent * event)
{
	GList *wl;

	wl = wlist;
	while (wl)
	{
		if (((Widget *) wl->data)->button_press_cb)
			((Widget *) wl->data)->button_press_cb(widget, event, (Widget *) wl->data);
		wl = wl->next;
	}
}

void handle_release_cb(GList * wlist, GtkWidget * widget, WidgetEvent * event)
{
	GList *wl;

	wl = wlist;
	while (wl)
	{
		if (((Widget *) wl->data)->button_release_cb)
			((Widget *) wl->data)->button_release_cb(widget, event, (Widget *) wl->data);
		wl = wl->next;
	}
}

void handle_motion_cb(GList * wlist, GtkWidget * widget, WidgetEvent * event)
{
	GList *wl;

	wl = wlist;
	while (wl)
	{
		if (((Widget *) wl->data)->motion_cb)
			((Widget *) wl->data)->motion_cb(widget, event, (Widget *) wl->data);
		wl = wl->next;
	}
}

typedef struct
{
	WidgetEventCb press;
	WidgetEventCb release;
	WidgetCancelCb cancel;
	gpointer data;
}
WidgetClickAdapter;

typedef struct
{
	WidgetEventCb cb;
	gpointer data;
}
WidgetSimpleAdapter;

typedef struct
{
	WidgetEventCb focus_in;
	WidgetEventCb focus_out;
	gpointer data;
}
WidgetFocusAdapter;

typedef struct
{
	WidgetEventReturnCb cb;
	gpointer data;
}
WidgetReturnAdapter;

typedef struct
{
	WidgetCloseCb cb;
	gpointer data;
}
WidgetCloseAdapter;

static void widget_root_coords(GtkWidget * widget, gdouble x, gdouble y,
			       gdouble * rx, gdouble * ry)
{
	GtkNative *native = gtk_widget_get_native(widget);
	GdkSurface *surface = native ? gtk_native_get_surface(native) : NULL;
	GdkDisplay *display;
	Window child;
	int ix, iy, ox = 0, oy = 0;

	*rx = x;
	*ry = y;

	if (!surface || !GDK_IS_X11_SURFACE(surface))
		return;

	display = gdk_surface_get_display(surface);
	ix = (int) (x * gdk_surface_get_scale_factor(surface));
	iy = (int) (y * gdk_surface_get_scale_factor(surface));
	if (XTranslateCoordinates(GDK_DISPLAY_XDISPLAY(display),
				  GDK_SURFACE_XID(surface),
				  gdk_x11_display_get_xrootwindow(display),
				  ix, iy, &ox, &oy, &child))
	{
		*rx = ox;
		*ry = oy;
	}
}

static void widget_fill_event(WidgetEvent * event, GtkWidget * widget,
			      GdkEvent * gev, WidgetEventType type)
{
	*event = (WidgetEvent) { .type = type, .direction = GDK_SCROLL_SMOOTH };
	if (gev)
	{
		event->time = gdk_event_get_time(gev);
		event->state = gdk_event_get_modifier_state(gev);
		gdk_event_get_position(gev, &event->x, &event->y);
		if (type != WIDGET_EVENT_MOTION)
			widget_root_coords(widget, event->x, event->y,
					   &event->x_root, &event->y_root);
	}
}

static void widget_click(GtkGestureClick *gesture, gint n_press, gdouble x,
			 gdouble y, WidgetClickAdapter *adapter, WidgetEventType type)
{
	GtkEventController *controller = GTK_EVENT_CONTROLLER(gesture);
	GtkWidget *widget = gtk_event_controller_get_widget(controller);
	WidgetEventCb cb = type == WIDGET_EVENT_PRESS ? adapter->press : adapter->release;
	WidgetEvent event;

	if (!cb) return;
	widget_fill_event(&event, widget, gtk_event_controller_get_current_event(controller), type);
	event.x = x; event.y = y;
	widget_root_coords(widget, x, y, &event.x_root, &event.y_root);
	event.n_press = n_press;
	event.button = gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(gesture));
	cb(widget, &event, adapter->data);
}
static void widget_click_pressed(GtkGestureClick *g, gint n, gdouble x, gdouble y, gpointer d)
{ widget_click(g, n, x, y, d, WIDGET_EVENT_PRESS); }
static void widget_click_released(GtkGestureClick *g, gint n, gdouble x, gdouble y, gpointer d)
{ widget_click(g, n, x, y, d, WIDGET_EVENT_RELEASE); }

void widget_connect_click(GtkWidget * widget, WidgetEventCb press,
			  WidgetEventCb release, gpointer data)
{
	widget_connect_click_full(widget, press, release, NULL, data);
}

static void widget_click_cancel(GtkGesture *gesture, GdkEventSequence *sequence,
				WidgetClickAdapter *adapter)
{
	GtkWidget *widget = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(gesture));

	(void) sequence;
	adapter->cancel(widget, adapter->data);
}

static void widget_unpaired_release(GtkGestureClick *gesture, gdouble x, gdouble y,
				    guint button, GdkEventSequence *sequence,
				    WidgetClickAdapter *adapter)
{
	(void) x;
	(void) y;
	if (button == 1)
		widget_click_cancel(GTK_GESTURE(gesture), sequence, adapter);
}

void widget_connect_click_full(GtkWidget *widget, WidgetEventCb press,
			       WidgetEventCb release, WidgetCancelCb cancel, gpointer data)
{
	WidgetClickAdapter *adapter;
	GtkGesture *gesture;

	if (!press && !release && !cancel)
		return;

	adapter = g_new0(WidgetClickAdapter, 1);
	adapter->press = press;
	adapter->release = release;
	adapter->cancel = cancel;
	adapter->data = data;

	gesture = gtk_gesture_click_new();
	gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(gesture), 0);
	g_object_set_data_full(G_OBJECT(gesture), "xmms-widget-adapter",
			       adapter, g_free);
	if (press)
		g_signal_connect(gesture, "pressed",
				 G_CALLBACK(widget_click_pressed), adapter);
	if (release)
		g_signal_connect(gesture, "released",
				 G_CALLBACK(widget_click_released), adapter);
	if (cancel)
	{
		g_signal_connect(gesture, "cancel", G_CALLBACK(widget_click_cancel), adapter);
		g_signal_connect(gesture, "unpaired-release",
				 G_CALLBACK(widget_unpaired_release), adapter);
	}
	gtk_widget_add_controller(widget, GTK_EVENT_CONTROLLER(gesture));
}

static void widget_motion_motion(GtkEventControllerMotion * motion,
				 gdouble x, gdouble y, gpointer data)
{
	WidgetSimpleAdapter *adapter = data;
	GtkEventController *controller = GTK_EVENT_CONTROLLER(motion);
	GtkWidget *widget = gtk_event_controller_get_widget(controller);
	GdkDisplay *display = gtk_widget_get_display(widget);
	Window root, child;
	int rx, ry, wx, wy;
	unsigned int mask;
	WidgetEvent event;

	widget_fill_event(&event, widget, gtk_event_controller_get_current_event(controller),
			  WIDGET_EVENT_MOTION);
	event.x = x;
	event.y = y;
	/* Queued local coordinates may predate the last window move. */
	if ((event.state & GDK_BUTTON1_MASK) && GDK_IS_X11_DISPLAY(display) &&
	    XQueryPointer(GDK_DISPLAY_XDISPLAY(display),
			  gdk_x11_display_get_xrootwindow(display),
			  &root, &child, &rx, &ry, &wx, &wy, &mask))
	{
		event.x_root = rx;
		event.y_root = ry;
	}
	else
		widget_root_coords(widget, x, y, &event.x_root, &event.y_root);
	adapter->cb(widget, &event, adapter->data);
}

void widget_connect_motion(GtkWidget * widget, WidgetEventCb cb, gpointer data)
{
	WidgetSimpleAdapter *adapter;
	GtkEventController *controller;

	if (!cb)
		return;

	adapter = g_new0(WidgetSimpleAdapter, 1);
	adapter->cb = cb;
	adapter->data = data;

	controller = gtk_event_controller_motion_new();
	g_object_set_data_full(G_OBJECT(controller), "xmms-widget-adapter",
			       adapter, g_free);
	g_signal_connect(controller, "motion",
			 G_CALLBACK(widget_motion_motion), adapter);
	gtk_widget_add_controller(widget, controller);
}

static gboolean widget_scroll_scroll(GtkEventControllerScroll * scroll,
				     gdouble dx, gdouble dy, gpointer data)
{
	WidgetReturnAdapter *adapter = data;
	GtkWidget *widget;
	GdkEvent *gev;
	WidgetEvent event;

	if (!adapter->cb)
		return FALSE;

	widget = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(scroll));
	gev = gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(scroll));
	widget_fill_event(&event, widget, gev, WIDGET_EVENT_SCROLL);

	if (gev)
		event.direction = gdk_scroll_event_get_direction(gev);
	else if (dx < 0)
		event.direction = GDK_SCROLL_LEFT;
	else if (dx > 0)
		event.direction = GDK_SCROLL_RIGHT;
	else if (dy < 0)
		event.direction = GDK_SCROLL_UP;
	else if (dy > 0)
		event.direction = GDK_SCROLL_DOWN;

	return adapter->cb(widget, &event, adapter->data);
}

void widget_connect_scroll(GtkWidget * widget, WidgetEventReturnCb cb,
			   gpointer data)
{
	WidgetReturnAdapter *adapter;
	GtkEventController *controller;

	if (!cb)
		return;

	adapter = g_new0(WidgetReturnAdapter, 1);
	adapter->cb = cb;
	adapter->data = data;

	controller = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_BOTH_AXES);
	g_object_set_data_full(G_OBJECT(controller), "xmms-widget-adapter",
			       adapter, g_free);
	g_signal_connect(controller, "scroll",
			 G_CALLBACK(widget_scroll_scroll), adapter);
	gtk_widget_add_controller(widget, controller);
}

static gboolean widget_key_pressed(GtkEventControllerKey * key, guint keyval,
				   guint keycode, GdkModifierType state,
				   gpointer data)
{
	WidgetReturnAdapter *adapter = data;
	GtkWidget *widget;
	WidgetEvent event;

	if (!adapter->cb)
		return FALSE;

	(void) keycode;
	widget = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(key));
	widget_fill_event(&event, widget,
			  gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(key)),
			  WIDGET_EVENT_KEY);
	event.keyval = keyval;
	event.state = state;

	return adapter->cb(widget, &event, adapter->data);
}

void widget_connect_key(GtkWidget * widget, WidgetEventReturnCb cb,
			gpointer data)
{
	WidgetReturnAdapter *adapter;
	GtkEventController *controller;

	if (!cb)
		return;

	adapter = g_new0(WidgetReturnAdapter, 1);
	adapter->cb = cb;
	adapter->data = data;

	controller = gtk_event_controller_key_new();
	g_object_set_data_full(G_OBJECT(controller), "xmms-widget-adapter",
			       adapter, g_free);
	g_signal_connect(controller, "key-pressed",
			 G_CALLBACK(widget_key_pressed), adapter);
	gtk_widget_add_controller(widget, controller);
}

static void widget_focus_enter(GtkEventControllerFocus * focus, gpointer data)
{
	WidgetFocusAdapter *adapter = data;
	GtkWidget *widget;
	WidgetEvent event;

	if (!adapter->focus_in)
		return;

	widget = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(focus));
	widget_fill_event(&event, widget,
			  gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(focus)),
			  WIDGET_EVENT_FOCUS_IN);
	adapter->focus_in(widget, &event, adapter->data);
}

static void widget_focus_leave(GtkEventControllerFocus * focus, gpointer data)
{
	WidgetFocusAdapter *adapter = data;
	GtkWidget *widget;
	WidgetEvent event;

	if (!adapter->focus_out)
		return;

	widget = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(focus));
	widget_fill_event(&event, widget,
			  gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(focus)),
			  WIDGET_EVENT_FOCUS_OUT);
	adapter->focus_out(widget, &event, adapter->data);
}

void widget_connect_focus(GtkWidget * widget, WidgetEventCb focus_in,
			  WidgetEventCb focus_out, gpointer data)
{
	WidgetFocusAdapter *adapter;
	GtkEventController *controller;

	if (!focus_in && !focus_out)
		return;

	adapter = g_new0(WidgetFocusAdapter, 1);
	adapter->focus_in = focus_in;
	adapter->focus_out = focus_out;
	adapter->data = data;

	controller = gtk_event_controller_focus_new();
	g_object_set_data_full(G_OBJECT(controller), "xmms-widget-adapter",
			       adapter, g_free);
	if (focus_in)
		g_signal_connect(controller, "enter",
				 G_CALLBACK(widget_focus_enter), adapter);
	if (focus_out)
		g_signal_connect(controller, "leave",
				 G_CALLBACK(widget_focus_leave), adapter);
	gtk_widget_add_controller(widget, controller);
}

static void widget_configure_resize(GtkDrawingArea * area, gint width,
				    gint height, gpointer data)
{
	WidgetReturnAdapter *adapter = data;
	GtkWidget *widget;
	GtkRoot *root;
	WidgetEvent event;

	if (!adapter->cb)
		return;

	widget = GTK_WIDGET(area);
	root = gtk_widget_get_root(widget);
	if (root)
		widget = GTK_WIDGET(root);

	widget_fill_event(&event, widget, NULL, WIDGET_EVENT_CONFIGURE);
	event.width = width;
	event.height = height;

	adapter->cb(widget, &event, adapter->data);
}

void widget_connect_configure(GtkWidget * area, WidgetEventReturnCb cb,
			      gpointer data)
{
	WidgetReturnAdapter *adapter;

	if (!cb)
		return;

	adapter = g_new0(WidgetReturnAdapter, 1);
	adapter->cb = cb;
	adapter->data = data;

	g_object_set_data_full(G_OBJECT(area), "xmms-widget-configure-adapter",
			       adapter, g_free);
	g_signal_connect(area, "resize", G_CALLBACK(widget_configure_resize),
			 adapter);
}

static gboolean widget_close_request(GtkWindow * window, gpointer data)
{
	WidgetCloseAdapter *adapter = data;

	if (!adapter->cb)
		return FALSE;

	return adapter->cb(GTK_WIDGET(window), adapter->data);
}

void widget_connect_close(GtkWidget * widget, WidgetCloseCb cb, gpointer data)
{
	WidgetCloseAdapter *adapter;

	if (!cb)
		return;

	adapter = g_new0(WidgetCloseAdapter, 1);
	adapter->cb = cb;
	adapter->data = data;

	g_object_set_data_full(G_OBJECT(widget), "xmms-widget-close-adapter",
			       adapter, g_free);
	g_signal_connect(widget, "close-request",
			 G_CALLBACK(widget_close_request), adapter);
}

void widget_event_update_pointer(GtkWidget * widget, WidgetEvent * event)
{
	GtkNative *native = gtk_widget_get_native(widget);
	GdkSurface *surface = native ? gtk_native_get_surface(native) : NULL;
	GdkSeat *seat;
	GdkDevice *pointer;
	GdkModifierType mask;
	gdouble x, y;

	if (!surface)
		return;
	seat = gdk_display_get_default_seat(gdk_surface_get_display(surface));
	if (!seat)
		return;
	pointer = gdk_seat_get_pointer(seat);
	if (!pointer)
		return;
	if (!gdk_surface_get_device_position(surface, pointer, &x, &y, &mask))
		return;

	event->x = x;
	event->y = y;
	widget_root_coords(widget, x, y, &event->x_root, &event->y_root);
}

void widget_surface_root_origin(GtkWidget * widget, gint * x, gint * y)
{
	gdouble rx, ry;

	widget_root_coords(widget, 0, 0, &rx, &ry);
	*x = (gint) rx;
	*y = (gint) ry;
}

void draw_widget_list(GList * wlist, gboolean * redraw, gboolean force)
{

	GList *wl;
	Widget *w;

	*redraw = FALSE;
	wl = wlist;
	while (wl)
	{
		w = (Widget *) wl->data;
		if ((w->redraw || force) && w->visible && w->draw)
		{
			w->draw(w);
			*redraw = TRUE;
		}
		wl = wl->next;
	}
}

void widget_list_change_surface(GList * wlist, cairo_surface_t * surface)
{
	GList *wl;

	wl = wlist;
	while (wl)
	{
		((Widget *) wl->data)->parent = surface;
		wl = wl->next;
	}
}

void clear_widget_list_redraw(GList * wlist)
{

	GList *wl;
	Widget *w;

	wl = wlist;
	while (wl)
	{
		w = (Widget *) wl->data;
		w->redraw = FALSE;
		wl = wl->next;
	}
}

void lock_widget(void *w)
{
	pthread_mutex_lock(&((Widget *) w)->mutex);
}

void unlock_widget(void *w)
{
	pthread_mutex_unlock(&((Widget *) w)->mutex);
}

void lock_widget_list(GList * wlist)
{
	GList *wl;

	wl = wlist;
	while (wl)
	{
		lock_widget(wl->data);
		wl = wl->next;
	}
}

void unlock_widget_list(GList * wlist)
{
	GList *wl;

	wl = wlist;
	while (wl)
	{
		unlock_widget(wl->data);
		wl = wl->next;
	}
}

void widget_surface_paint(cairo_t *cr, cairo_surface_t *surface, gdouble scale)
{
	if (!surface || scale <= 0)
		return;

	cairo_surface_flush(surface);

	cairo_save(cr);
	cairo_scale(cr, scale, scale);
	cairo_set_source_surface(cr, surface, 0, 0);
	cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_NEAREST);
	cairo_paint(cr);
	cairo_restore(cr);
}

void widget_queue_draw_area(GtkWidget *area, gint x, gint y, gint width,
			    gint height, gint scale)
{
	(void) x;
	(void) y;
	(void) width;
	(void) height;
	(void) scale;

	if (area)
		gtk_widget_queue_draw(area);
}

cairo_surface_t *widget_surface_snapshot(cairo_surface_t *surface, gint x,
					 gint y, gint width, gint height)
{
	cairo_surface_t *snapshot;
	cairo_t *cr;

	if (!surface || width <= 0 || height <= 0)
		return NULL;

	snapshot = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, width, height);
	cr = cairo_create(snapshot);
	cairo_set_source_surface(cr, surface, -x, -y);
	cairo_paint(cr);
	cairo_destroy(cr);

	return snapshot;
}

void widget_surface_blit(cairo_surface_t *dest, cairo_surface_t *src, gint x,
			 gint y)
{
	cairo_t *cr;

	if (!dest || !src)
		return;

	cr = cairo_create(dest);
	cairo_set_source_surface(cr, src, x, y);
	cairo_paint(cr);
	cairo_destroy(cr);
}
