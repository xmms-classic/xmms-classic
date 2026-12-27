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
#include "libxmms/trace_input.h"
#include "xmms.h"

struct _SkinnedWindow
{
	const SkinnedWindowSpec *spec;
	GtkWidget *window;
	GtkWidget *area;
};

static GList *skinnedwin_windows = NULL;

SkinnedWindow *skinnedwin_by_role(SkinnedRole role)
{
	GList *node = skinnedwin_windows;

	while (node)
	{
		SkinnedWindow *sw = node->data;

		if (sw->spec->role == role)
			return sw;
		node = node->next;
	}
	return NULL;
}

static gint sw_scale(SkinnedWindow * sw)
{
	gint scale = sw->spec->scale();

	return scale > 0 ? scale : 1;
}

static gint sw_skin_w(SkinnedWindow * sw)
{
	return sw->spec->skin_width();
}

static gint sw_skin_h(SkinnedWindow * sw)
{
	return *sw->spec->shaded ? sw->spec->shade_height : sw->spec->skin_height();
}

gint skinnedwin_device_w(SkinnedWindow * sw)
{
	return sw_skin_w(sw) * sw_scale(sw);
}

gint skinnedwin_device_h(SkinnedWindow * sw)
{
	return sw_skin_h(sw) * sw_scale(sw);
}

static void sw_paint_cb(GtkDrawingArea * area, cairo_t * cr, gint width,
			gint height, gpointer data)
{
	skinnedwin_paint(data, cr);
	xmms_trace_stage("input.paint", ((SkinnedWindow *) data)->spec->xclass);
}

static gboolean sw_configure_cb(GtkWidget * widget, WidgetEvent * event,
				gpointer data)
{
	skinnedwin_configure(data, event);
	return FALSE;
}

static void sw_set_class_hint(GtkWidget * window, const gchar * xclass)
{
	GdkSurface *surface;

	surface = gtk_native_get_surface(GTK_NATIVE(window));
	if (surface)
	{
		XClassHint class_hint = { (char *) xclass, "xmms" };

		XSetClassHint(GDK_DISPLAY_XDISPLAY(gdk_display_get_default()),
			      GDK_SURFACE_XID(surface), &class_hint);
	}
}

static void sw_create_shell(SkinnedWindow * sw)
{
	const SkinnedWindowSpec *spec = sw->spec;

	sw->window = gtk_window_new();
	sw->area = gtk_drawing_area_new();
	dock_window_list = dock_add_window(dock_window_list, sw->window);

	gtk_window_set_resizable(GTK_WINDOW(sw->window),
				 spec->resizable && cfg.show_wm_decorations);
	gtk_window_set_decorated(GTK_WINDOW(sw->window),
				 cfg.show_wm_decorations);
	gtk_window_set_title(GTK_WINDOW(sw->window), _(spec->title));
	if (mainwin && skinnedwin_chrome_transient(spec->role))
		gtk_window_set_transient_for(GTK_WINDOW(sw->window),
					     GTK_WINDOW(mainwin));

	if (spec->pos_x && spec->pos_y)
		dock_set_uposition(sw->window, *spec->pos_x, *spec->pos_y);

	util_set_default_window_size(GTK_WINDOW(sw->window),
				     skinnedwin_device_w(sw), skinnedwin_device_h(sw));

	gtk_widget_realize(sw->window);
	if (spec->xclass)
		sw_set_class_hint(sw->window, spec->xclass);
	util_set_cursor(sw->window);

	gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(sw->area),
				       sw_paint_cb, sw, NULL);
	gtk_window_set_child(GTK_WINDOW(sw->window), sw->area);
	widget_connect_configure(sw->area, sw_configure_cb, sw);

	if (spec->connect_events)
		spec->connect_events(sw, sw->window, sw->area);
	xmms_trace_watch(sw->window, spec->xclass);
	skinnedwin_queue_redraw(sw);
}

SkinnedWindow *skinnedwin_create(const SkinnedWindowSpec * spec)
{
	SkinnedWindow *sw;

	sw = g_new0(SkinnedWindow, 1);
	sw->spec = spec;

	*spec->surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32,
						    sw_skin_w(sw),
						    spec->skin_height());
	sw_create_shell(sw);

	skinnedwin_windows = g_list_append(skinnedwin_windows, sw);

	return sw;
}

void skinnedwin_recreate(SkinnedWindow * sw)
{
	gboolean was_visible;

	was_visible = gtk_widget_get_visible(sw->window);
	dock_window_list = dock_remove_window(dock_window_list, sw->window);
	gtk_window_destroy(GTK_WINDOW(sw->window));
	sw->window = NULL;
	sw->area = NULL;

	sw_create_shell(sw);
	if (was_visible)
		gtk_widget_set_visible(sw->window, TRUE);

	if (sw->spec->mask != SKINNED_MASK_NONE)
		skinnedwin_set_shape_mask(sw);
	if (skinnedwin_chrome_draw_on_recreate(sw->spec->role))
		skinnedwin_draw(sw, TRUE);
}

void skinnedwin_show(SkinnedWindow * sw, gboolean show)
{
	if (show)
		skinnedwin_real_show(sw);
	else
		skinnedwin_real_hide(sw);
}

void skinnedwin_real_show(SkinnedWindow * sw)
{
	const SkinnedWindowSpec *spec = sw->spec;
	SkinnedShowPlan plan = skinnedwin_chrome_show_plan(sw->spec->role,
							   cfg.show_wm_decorations);

	if (spec->before_show)
		spec->before_show(sw);
	if (plan.shape)
	{
		*spec->visible = TRUE;
		skinnedwin_set_shape_mask(sw);
	}

	if (!pposition_broken && spec->pos_x && spec->pos_y &&
	    cfg.show_wm_decorations)
		dock_set_uposition(sw->window, *spec->pos_x, *spec->pos_y);

	gtk_widget_set_visible(sw->window, TRUE);

	if (pposition_broken && spec->pos_x && spec->pos_y)
		dock_set_uposition(sw->window, *spec->pos_x, *spec->pos_y);

	if (plan.resize)
		util_set_default_window_size(GTK_WINDOW(sw->window),
					     skinnedwin_device_w(sw), skinnedwin_device_h(sw));

	if (plan.draw)
		skinnedwin_draw(sw, TRUE);
	if (plan.raise)
		skinnedwin_raise(sw);

	*spec->visible = TRUE;
	if (spec->shown)
		spec->shown(sw);
}

void skinnedwin_real_hide(SkinnedWindow * sw)
{
	const SkinnedWindowSpec *spec = sw->spec;

	if (spec->before_hide)
		spec->before_hide(sw);

	gtk_widget_set_visible(sw->window, FALSE);
	*spec->visible = FALSE;

	if (spec->hidden)
		spec->hidden(sw);
}

void skinnedwin_set_shade(SkinnedWindow * sw, gboolean shaded)
{
	const SkinnedWindowSpec *spec = sw->spec;
	gint new_h;

	if (*spec->shaded == shaded)
		return;

	*spec->shaded = shaded;
	new_h = (shaded ? spec->shade_height : spec->skin_height()) *
		sw_scale(sw);

	if (cfg.show_wm_decorations &&
	    skinnedwin_chrome_resize_shell_on_shade(sw->spec->role))
		util_set_default_window_size(GTK_WINDOW(sw->window),
					     skinnedwin_device_w(sw), new_h);
	else
		dock_shade(dock_window_list, sw->window, new_h);

	if (spec->apply_shade)
		spec->apply_shade(sw, shaded);

	skinnedwin_set_shape_mask(sw);
	skinnedwin_draw(sw, TRUE);
}

void skinnedwin_set_shape_mask(SkinnedWindow * sw)
{
	const SkinnedWindowSpec *spec = sw->spec;
	MaskIndex mask;

	if (spec->mask == SKINNED_MASK_NONE || cfg.show_wm_decorations)
		return;
	if (skinnedwin_chrome_shape_requires_visible(sw->spec->role) &&
	    !*spec->visible)
		return;

	mask = spec->mask == SKINNED_MASK_MAIN ? SKIN_MASK_MAIN :
		SKIN_MASK_EQ;
	dock_apply_shape_mask(sw->window,
			      skin_get_mask(mask, sw_scale(sw),
					    *spec->shaded));
}

void skinnedwin_record_position(SkinnedWindow * sw)
{
	const SkinnedWindowSpec *spec = sw->spec;

	if (!cfg.save_window_position ||
	    !gtk_widget_get_visible(sw->window))
		return;
	widget_surface_root_origin(sw->window, spec->pos_x, spec->pos_y);
}

void skinnedwin_configure(SkinnedWindow * sw, WidgetEvent * event)
{
	if (sw->spec->configure_hook)
		sw->spec->configure_hook(sw, event);
	else
		skinnedwin_record_position(sw);

	if (skinnedwin_chrome_shape_on_configure(sw->spec->role))
		skinnedwin_set_shape_mask(sw);
}

void skinnedwin_paint(SkinnedWindow * sw, cairo_t * cr)
{
	widget_surface_paint(cr, *sw->spec->surface,
			     util_to_logical_scale(sw_scale(sw)));
}

void skinnedwin_queue_redraw(SkinnedWindow * sw)
{
	xmms_trace_stage("input.draw", sw->spec->xclass);
	widget_queue_draw_area(sw->area, 0, 0, sw_skin_w(sw), sw_skin_h(sw),
			       sw_scale(sw));
}

void skinnedwin_draw(SkinnedWindow * sw, gboolean force)
{
	const SkinnedWindowSpec *spec = sw->spec;
	GList *wl, *wlist = *spec->widgets;
	Widget *w;
	gboolean redraw = FALSE;

	if (skinnedwin_chrome_draw_requires_visible(sw->spec->role) &&
	    !*spec->visible)
		return;

	XMMS_TRACE_WAIT("skin.lock", lock_widget_list(wlist));
	if (force)
	{
		cairo_t *cr = cairo_create(*spec->surface);

		if (spec->paint_bg)
			spec->paint_bg(sw, cr);
		cairo_destroy(cr);
		draw_widget_list(wlist, &redraw, TRUE);
	}
	else
		draw_widget_list(wlist, &redraw, FALSE);

	if (force || redraw)
	{
		xmms_trace_stage("input.draw", spec->xclass);
		if (force)
			widget_queue_draw_area(sw->area, 0, 0, sw_skin_w(sw),
					       sw_skin_h(sw), sw_scale(sw));
		else
		{
			wl = wlist;
			while (wl)
			{
				w = (Widget *) wl->data;
				if (w->redraw && w->visible)
				{
					widget_queue_draw_area(sw->area,
							       w->x, w->y,
							       w->width, w->height,
							       sw_scale(sw));
					w->redraw = FALSE;
				}
				wl = wl->next;
			}
		}
	}
	unlock_widget_list(wlist);
}

void skinnedwin_raise(SkinnedWindow * sw)
{
	GdkSurface *surface;

	if (skinnedwin_chrome_raise_requires_visible(sw->spec->role) &&
	    !*sw->spec->visible)
		return;

	if (skinnedwin_chrome_present_on_raise(sw->spec->role))
	{
		gtk_window_present(GTK_WINDOW(sw->window));
		return;
	}

	surface = gtk_native_get_surface(GTK_NATIVE(sw->window));
	if (surface)
		XRaiseWindow(GDK_DISPLAY_XDISPLAY(gdk_display_get_default()),
			     GDK_SURFACE_XID(surface));
}

gint skinnedwin_skin_width(SkinnedWindow * sw)
{
	return sw_skin_w(sw);
}

gint skinnedwin_skin_height(SkinnedWindow * sw)
{
	return sw_skin_h(sw);
}

void skinnedwin_apply_scale(SkinnedWindow * sw)
{
	if (sw->spec->apply_scale)
		sw->spec->apply_scale(sw);
}

void skinnedwin_resize_surface(SkinnedWindow * sw, gint skin_w, gint skin_h)
{
	cairo_surface_t *old = *sw->spec->surface;

	*sw->spec->surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32,
							skin_w, skin_h);
	if (old)
		cairo_surface_destroy(old);
	widget_list_change_surface(*sw->spec->widgets, *sw->spec->surface);
}

static void sw_set_scale_shell(SkinnedWindow * sw, gint scale_minus_one,
			       gboolean move_docked)
{
	gint scale = scale_minus_one + 1;

	if (scale < 1)
		scale = 1;
	if (move_docked)
		dock_resize(dock_window_list, sw->window, sw_skin_w(sw) * scale,
			    sw_skin_h(sw) * scale);
	else
		dock_resize_widget(sw->window, sw_skin_w(sw) * scale,
				   sw_skin_h(sw) * scale);
	util_set_default_window_size(GTK_WINDOW(sw->window),
				     sw_skin_w(sw) * scale,
				     sw_skin_h(sw) * scale);
	skinnedwin_set_shape_mask(sw);
	skinnedwin_draw(sw, TRUE);
}

void skinnedwin_set_scale(SkinnedWindow * sw, gint scale_minus_one)
{
	sw_set_scale_shell(sw, scale_minus_one, TRUE);
}

void skinnedwin_resize_scale(SkinnedWindow * sw, gint scale_minus_one)
{
	sw_set_scale_shell(sw, scale_minus_one, FALSE);
}

static gboolean sw_xevent(GdkDisplay * display, gpointer xevent_data,
			  gpointer data)
{
	XEvent *xevent = xevent_data;
	GList *node;

	(void) display;
	(void) data;

	if (xevent->type != ConfigureNotify)
		return FALSE;

	node = skinnedwin_windows;
	while (node)
	{
		SkinnedWindow *sw = node->data;
		GdkSurface *surface;

		if (!sw->window)
		{
			node = node->next;
			continue;
		}
		surface = gtk_native_get_surface(GTK_NATIVE(sw->window));
		if (surface &&
		    GDK_SURFACE_XID(surface) == xevent->xconfigure.window)
			skinnedwin_record_position(sw);
		node = node->next;
	}

	return FALSE;
}

void skinnedwin_xevent_init(void)
{
	static gboolean installed = FALSE;
	GdkDisplay *display = gdk_display_get_default();

	if (installed || !display || !GDK_IS_X11_DISPLAY(display))
		return;
	installed = TRUE;
	g_signal_connect(display, "xevent", G_CALLBACK(sw_xevent), NULL);
}

GtkWidget *skinnedwin_window(SkinnedWindow * sw)
{
	return sw->window;
}

void dock_resize_widget(GtkWidget *widget, gint new_w, gint new_h)
{
	gint old_w, old_h;

	dock_get_widget_size(widget, &old_w, &old_h);
	dock_window_resize(widget, new_w, new_h, old_w, old_h);
}

