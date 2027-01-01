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
#ifndef WIDGET_H
#define	WIDGET_H


typedef enum
{
	WIDGET_EVENT_PRESS,
	WIDGET_EVENT_RELEASE,
	WIDGET_EVENT_MOTION,
	WIDGET_EVENT_SCROLL,
	WIDGET_EVENT_KEY,
	WIDGET_EVENT_FOCUS_IN,
	WIDGET_EVENT_FOCUS_OUT,
	WIDGET_EVENT_CONFIGURE,
	WIDGET_EVENT_DELETE
}
WidgetEventType;

typedef struct _WidgetEvent
{
	WidgetEventType type;
	guint n_press;
	guint button;
	gdouble x, y;
	gdouble x_root, y_root;
	guint32 time;
	GdkModifierType state;
	guint keyval;
	GdkScrollDirection direction;
	gint width, height;
}
WidgetEvent;

typedef void (*WidgetEventCb) (GtkWidget * widget, WidgetEvent * event,
			       gpointer data);
typedef gboolean (*WidgetEventReturnCb) (GtkWidget * widget,
					 WidgetEvent * event, gpointer data);
typedef gboolean (*WidgetCloseCb) (GtkWidget * widget, gpointer data);
typedef void (*WidgetCancelCb) (GtkWidget *widget, gpointer data);

void widget_connect_click_full(GtkWidget *widget, WidgetEventCb press,
			       WidgetEventCb release, WidgetCancelCb cancel, gpointer data);
void widget_connect_click(GtkWidget * widget, WidgetEventCb press,
			  WidgetEventCb release, gpointer data);
void widget_connect_motion(GtkWidget * widget, WidgetEventCb cb, gpointer data);
void widget_connect_scroll(GtkWidget * widget, WidgetEventReturnCb cb,
			   gpointer data);
void widget_connect_key(GtkWidget * widget, WidgetEventReturnCb cb,
			gpointer data);
void widget_connect_focus(GtkWidget * widget, WidgetEventCb focus_in,
			  WidgetEventCb focus_out, gpointer data);
void widget_connect_configure(GtkWidget * area, WidgetEventReturnCb cb,
			      gpointer data);
void widget_connect_close(GtkWidget * widget, WidgetCloseCb cb, gpointer data);

void widget_event_update_pointer(GtkWidget * widget, WidgetEvent * event);

void widget_surface_root_origin(GtkWidget * widget, gint * x, gint * y);
gint widget_surface_scale_factor(GtkWidget * widget);
void widget_root_to_local(GtkWidget * widget, gdouble x_root, gdouble y_root,
			  gdouble * x, gdouble * y);

typedef void (*WidgetDirtyNotify) (void *widget);

typedef void (*WidgetVisibilityNotify) (void *widget);

typedef struct _Widget
{
	cairo_surface_t *parent;
	void *owner;
	WidgetDirtyNotify dirty_notify;
	WidgetVisibilityNotify visibility_cb;
	gboolean owner_visible;
	gint x, y, width, height, visible;
	void (*button_press_cb) (GtkWidget *, WidgetEvent *, gpointer);
	void (*button_release_cb) (GtkWidget *, WidgetEvent *, gpointer);
	void (*motion_cb) (GtkWidget *, WidgetEvent *, gpointer);
	void (*draw) (struct _Widget *);
	gboolean redraw;
	pthread_mutex_t mutex;
}
Widget;

typedef void (*WidgetAttachNotify) (GList ** list, void *widget);

void widget_set_dirty_notify(WidgetDirtyNotify notify);
void widget_set_attach_notify(WidgetAttachNotify notify);
void widget_list_set_owner_visible(GList * wlist, gboolean visible);

int inside_widget(gint x, gint y, void *w);
void show_widget(void *w);
void hide_widget(void *w);
void resize_widget(void *w, gint width, gint height);
void move_widget(void *w, gint x, gint y);
void draw_widget(void *w);
void add_widget(GList ** list, void *v);
void handle_press_cb(GList * wlist, GtkWidget * widget, WidgetEvent * event);
void handle_release_cb(GList * wlist, GtkWidget * widget, WidgetEvent * event);
void handle_motion_cb(GList * wlist, GtkWidget * widget, WidgetEvent * event);
void draw_widget_list(GList * wlist, gboolean * redraw, gboolean force);
void widget_list_change_surface(GList * wlist, cairo_surface_t * surface);
void clear_widget_list_redraw(GList * wlist);
void lock_widget(void *w);
void unlock_widget(void *w);
void lock_widget_list(GList * wlist);
void unlock_widget_list(GList * wlist);

void widget_surface_paint(cairo_t *cr, cairo_surface_t *surface, gdouble scale);
void widget_queue_draw_area(GtkWidget *area, gint x, gint y, gint width,
			    gint height, gint scale);

typedef void (*WidgetClearCb) (gint x, gint y, gint width, gint height);

cairo_surface_t *widget_surface_snapshot(cairo_surface_t *surface, gint x,
					 gint y, gint width, gint height);
void widget_surface_blit(cairo_surface_t *dest, cairo_surface_t *src, gint x,
			 gint y);

#endif
