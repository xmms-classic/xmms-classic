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
#include "skinnedwin_internal.h"

typedef struct
{
	GList **list;
	SkinnedWindow *sw;
}
SkinnedWidgetList;

static GList *widget_lists;
static void sw_widget_dirty(void *widget);

static void sw_attach_widget(GList ** list, void *widget)
{
	Widget *w = widget;
	GList *node;

	for (node = widget_lists; node; node = node->next)
	{
		SkinnedWidgetList *entry = node->data;

		if (entry->list == list)
		{
			w->owner = entry->sw;
			w->dirty_notify = sw_widget_dirty;
			return;
		}
	}
}

static void sw_register_widget_list(SkinnedWindow * sw)
{
	GList *node;
	SkinnedWidgetList *entry;

	for (node = widget_lists; node; node = node->next)
	{
		entry = node->data;
		if (entry->list == sw->spec->widgets)
		{
			entry->sw = sw;
			return;
		}
	}
	entry = g_new0(SkinnedWidgetList, 1);
	entry->list = sw->spec->widgets;
	entry->sw = sw;
	widget_lists = g_list_append(widget_lists, entry);
}

static gboolean sw_window_visible(SkinnedWindow * sw)
{
	return sw->window && sw->area && gtk_widget_get_visible(sw->window);
}

static gboolean sw_has_dirty(SkinnedWindow * sw)
{
	GList *wlist = *sw->spec->widgets;
	GList *node;
	gboolean dirty = FALSE;

	lock_widget_list(wlist);
	for (node = wlist; node; node = node->next)
	{
		Widget *w = node->data;

		if (w->redraw && w->visible)
		{
			dirty = TRUE;
			break;
		}
	}
	unlock_widget_list(wlist);
	return dirty;
}

static gboolean sw_tick_cb(GtkWidget * widget, GdkFrameClock * clock,
			   gpointer data)
{
	SkinnedWindow *sw = data;

	(void) widget;
	(void) clock;
	if (!sw_window_visible(sw) || !gtk_widget_get_mapped(sw->area))
	{
		sw->tick_id = 0;
		return G_SOURCE_REMOVE;
	}
	sw->tick_again = FALSE;
	skinnedwin_draw(sw, sw->force_pending);
	if (sw->force_pending || sw->tick_again)
		return G_SOURCE_CONTINUE;
	sw->tick_id = 0;
	return G_SOURCE_REMOVE;
}

static void sw_schedule_tick(SkinnedWindow * sw)
{
	if (!sw_window_visible(sw) || !gtk_widget_get_mapped(sw->area))
		return;
	if (sw->tick_id || (!sw->force_pending && !sw_has_dirty(sw)))
		return;
	sw->tick_id = gtk_widget_add_tick_callback(sw->area, sw_tick_cb, sw,
						   NULL);
}

static void sw_widget_dirty(void *widget)
{
	Widget *w = widget;
	SkinnedWindow *sw = w->owner;

	if (!w->visible || !w->owner_visible || !sw || !sw->area)
		return;
	if (sw->tick_id)
		sw->tick_again = TRUE;
	else
		sw_schedule_tick(sw);
}

static void sw_map_cb(GtkWidget * widget, gpointer data)
{
	SkinnedWindow *sw = data;

	(void) widget;
	sw->force_pending = FALSE;
	sw->tick_again = FALSE;
	widget_list_set_owner_visible(*sw->spec->widgets, TRUE);
	skinnedwin_draw(sw, TRUE);
}

static void sw_unmap_cb(GtkWidget * widget, gpointer data)
{
	SkinnedWindow *sw = data;

	(void) widget;
	widget_list_set_owner_visible(*sw->spec->widgets, FALSE);
	if (sw->tick_id && sw->area)
		gtk_widget_remove_tick_callback(sw->area, sw->tick_id);
	sw->tick_id = 0;
	sw->tick_again = FALSE;
}

void skinnedwin_paint_init(SkinnedWindow * sw)
{
	sw_register_widget_list(sw);
	widget_set_attach_notify(sw_attach_widget);
	g_signal_connect(sw->window, "map", G_CALLBACK(sw_map_cb), sw);
	g_signal_connect(sw->window, "unmap", G_CALLBACK(sw_unmap_cb), sw);
}

void skinnedwin_paint_reset(SkinnedWindow * sw)
{
	widget_list_set_owner_visible(*sw->spec->widgets, FALSE);
	if (sw->tick_id && sw->area)
		gtk_widget_remove_tick_callback(sw->area, sw->tick_id);
	sw->tick_id = 0;
	sw->tick_again = FALSE;
	sw->force_pending = FALSE;
}

void skinnedwin_paint(SkinnedWindow * sw, cairo_t * cr)
{
	widget_surface_paint(cr, *sw->spec->surface,
			     util_to_logical_scale(sw_scale(sw)));
}

void skinnedwin_queue_redraw(SkinnedWindow * sw)
{
	if (!sw_window_visible(sw))
		return;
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

	if (!sw_window_visible(sw))
	{
		if (force)
			sw->force_pending = TRUE;
		return;
	}

	XMMS_TRACE_WAIT("skin.lock", lock_widget_list(wlist));
	if (force)
	{
		cairo_t *cr = cairo_create(*spec->surface);

		sw->force_pending = FALSE;
		if (spec->paint_bg)
			spec->paint_bg(sw, cr);
		cairo_destroy(cr);
		draw_widget_list(wlist, &redraw, TRUE);
		clear_widget_list_redraw(wlist);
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
