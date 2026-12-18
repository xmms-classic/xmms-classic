/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2001  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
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

typedef struct
{
	GtkWidget *window;
	GtkEventController *parent_events;
	GtkWidget *area;
	cairo_surface_t *surface;
	gint num_items;
	gint *nx, *ny;
	gint *sx, *sy;
	gint barx, bary;
	gint active, base;
	void (*handler) (gint item);
}
PlaylistPopup;

static PlaylistPopup *popup = NULL;
static guint popup_poll_tag = 0;

gboolean playlist_popup_open(void)
{
	return popup != NULL;
}

static void playlist_popup_draw(PlaylistPopup * popup)
{
	cairo_t *cr;
	gint i;

	cr = cairo_create(popup->surface);
	skin_draw_pixmap(cr, SKIN_PLEDIT,
			 popup->barx, popup->bary, 0, 0, 3, popup->num_items * 18);
	for (i = 0; i < popup->num_items; i++)
	{
		if (i == popup->active)
			skin_draw_pixmap(cr, SKIN_PLEDIT,
					 popup->sx[i], popup->sy[i],
					 3, i * 18, 22, 18);
		else
			skin_draw_pixmap(cr, SKIN_PLEDIT,
					 popup->nx[i], popup->ny[i],
					 3, i * 18, 22, 18);
	}
	cairo_destroy(cr);

	/* GTK 4.22: queueing the draw on the toplevel window does not
	 * trigger a repaint of the child surface, so the popup would
	 * freeze after its first frame; the drawing area owns the
	 * pixels. */
	gtk_widget_queue_draw(popup->area);
}

static void playlist_popup_paint(GtkDrawingArea * area, cairo_t *cr,
				 gint width, gint height, gpointer data)
{
	widget_surface_paint(cr, popup->surface,
			     util_to_logical_scale(cfg.doublesize + 1));
}

void playlist_popup_destroy(void)
{
	if (popup)
	{
		if (popup_poll_tag)
		{
			g_source_remove(popup_poll_tag);
			popup_poll_tag = 0;
		}
		gtk_widget_remove_controller(playlistwin, popup->parent_events);
		gtk_window_destroy(GTK_WINDOW(popup->window));
		cairo_surface_destroy(popup->surface);
		g_free(popup->nx);
		g_free(popup->ny);
		g_free(popup->sx);
		g_free(popup->sy);
		if (popup->handler && popup->active != -1)
			popup->handler(popup->active + popup->base);
		g_free(popup);
		popup = NULL;
	}
}

static void playlist_popup_update(gdouble wx, gdouble wy)
{
	gint active;
	gint scale = cfg.doublesize + 1;

	if (!popup)
		return;

	wx /= util_to_logical_scale(scale);
	wy /= util_to_logical_scale(scale);

	if (wx >= 0 && wx < 25 && wy >= 0 && wy < popup->num_items * 18)
	{
		active = wy / 18;
		if (popup->active != active)
		{
			popup->active = active;
			playlist_popup_draw(popup);
		}
	}
	else if (popup->active != -1)
	{
		popup->active = -1;
		playlist_popup_draw(popup);
	}
}

static void playlist_popup_motion(GtkWidget * widget, WidgetEvent * event, gpointer callback_data)
{
	playlist_popup_update(event->x, event->y);
}

static gboolean playlist_popup_cancel(GtkWindow *window, gpointer data)
{
	(void) window;
	(void) data;
	popup->active = -1;
	playlist_popup_destroy();
	return TRUE;
}

static void playlist_popup_release(GtkWidget * widget, WidgetEvent * event, gpointer callback_data)
{
	playlist_popup_destroy();
}

static gboolean playlist_popup_poll(gpointer data)
{
	GdkSurface *surface;
	GdkSeat *seat;
	GdkDevice *pointer;
	GdkModifierType mask;
	gdouble x, y;

	if (!popup)
	{
		popup_poll_tag = 0;
		return FALSE;
	}

	surface = gtk_native_get_surface(GTK_NATIVE(popup->window));
	seat = surface ? gdk_display_get_default_seat(gdk_surface_get_display(surface)) : NULL;
	pointer = seat ? gdk_seat_get_pointer(seat) : NULL;
	if (!surface || !pointer ||
	    !gdk_surface_get_device_position(surface, pointer, &x, &y, &mask))
		return TRUE;

	if (!(mask & GDK_BUTTON1_MASK))
	{
		playlist_popup_destroy();
		return FALSE;
	}

	playlist_popup_update(x, y);
	return TRUE;
}

void playlist_popup(gint x, gint y, gint num_items, gint * nx, gint * ny, gint * sx, gint * sy,
		    gint barx, gint bary, gint base, void (*handler) (gint item))
{
	gint scale = cfg.doublesize + 1;

	if (popup)
		playlist_popup_destroy();
	popup = g_malloc0(sizeof (PlaylistPopup));
	popup->num_items = num_items;
	popup->nx = g_malloc0(sizeof (gint) * num_items);
	memcpy(popup->nx, nx, sizeof (gint) * num_items);
	popup->ny = g_malloc0(sizeof (gint) * num_items);
	memcpy(popup->ny, ny, sizeof (gint) * num_items);
	popup->sx = g_malloc0(sizeof (gint) * num_items);
	memcpy(popup->sx, sx, sizeof (gint) * num_items);
	popup->sy = g_malloc0(sizeof (gint) * num_items);
	memcpy(popup->sy, sy, sizeof (gint) * num_items);
	popup->barx = barx;
	popup->bary = bary;
	popup->handler = handler;
	popup->active = num_items - 1;
	popup->base = base;
	popup->window = gtk_window_new();
	gtk_window_set_decorated(GTK_WINDOW(popup->window), FALSE);
	gtk_window_set_transient_for(GTK_WINDOW(popup->window),
				     GTK_WINDOW(playlistwin));
	gtk_window_set_resizable(GTK_WINDOW(popup->window), FALSE);
	gtk_widget_realize(popup->window);
	{
		GdkSurface *surface =
			gtk_native_get_surface(GTK_NATIVE(popup->window));

		if (surface)
		{
			gdk_x11_surface_set_skip_taskbar_hint(surface, TRUE);
			gdk_x11_surface_set_skip_pager_hint(surface, TRUE);
		}
	}

	popup->surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 25,
						    num_items * 18);
	util_set_default_window_size(GTK_WINDOW(popup->window), 25 * scale,
				      num_items * 18 * scale);
	popup->area = gtk_drawing_area_new();
	gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(popup->area),
				       playlist_popup_paint, NULL, NULL);
	gtk_widget_set_size_request(popup->area,
				    util_to_logical(25 * scale),
				    util_to_logical(num_items * 18 * scale));
	gtk_window_set_child(GTK_WINDOW(popup->window), popup->area);
	/* The playlist owns the initial press while the popup can take focus. */
	g_signal_connect(popup->window, "close-request",
			 G_CALLBACK(playlist_popup_cancel), NULL);
	popup->parent_events = util_menu_install_dismissal(playlistwin, popup->window);
	util_menu_install_dismissal(popup->window, popup->window);
	widget_connect_motion(popup->window, playlist_popup_motion, NULL);
	widget_connect_click(popup->window, NULL, playlist_popup_release, NULL);
	util_set_cursor(popup->window);
	util_show_popup_window_at(popup->window, x - scale, y - scale);
	{
		GdkSurface *surface =
			gtk_native_get_surface(GTK_NATIVE(popup->window));

		if (surface)
			XRaiseWindow(GDK_DISPLAY_XDISPLAY(gdk_display_get_default()),
				     GDK_SURFACE_XID(surface));
	}
	playlist_popup_draw(popup);
	popup_poll_tag = g_timeout_add(10, playlist_popup_poll, NULL);
}
