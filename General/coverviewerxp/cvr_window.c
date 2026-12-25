/*
 * CoverViewerXP plugin for XMMS Classic
 * Copyright (C) 2026 XMMS Classic contributors
 * Based on XMMS CoverViewerXP by Eric "Caligari" Villani (2003-2004)
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */
#include "cvr_ui.h"
#include "cvr_draw.h"
#include "cvr_dirty.h"
#include "cvr_frame.h"
#include "cvr_resize.h"
#include "cvr_scale.h"
#include "cvr_title.h"

#include "libxmms/xmmsctrl.h"
#include "xmms/widget.h"
#include "xmms/dock.h"
#include "xmms/skin.h"
#include "xmms/skinnedwin.h"
#include "xmms/vis.h"
#include "xmms/main.h"

static void draw_cb(GtkDrawingArea *area, cairo_t *cr, gint width,
		    gint height, gpointer data)
{
	CvrState *st = data;

	(void) area;
	if (st->cfg.skinned && skin)
		cvr_draw_paint_scaled(st, cr, width, height, cvr_window_lscale(st),
				      (gdouble) cvr_window_skin_scale(st));
	else
		cvr_draw_paint(st, cr, width, height);
}

static void window_maximize(CvrState *st)
{
	gint width, height, sw, sh;

	if (!st->window)
		return;
	width = gtk_widget_get_width(st->window);
	height = gtk_widget_get_height(st->window);
	cvr_skin_size_from_widget(width, height, cvr_window_lscale(st), &sw, &sh);
	cvr_frame_maximize(&st->frame_size, sw, sh);
	cvr_window_save_config(st);
	gtk_window_maximize(GTK_WINDOW(st->window));
	cvr_window_redraw(st);
}

static void window_restore(CvrState *st)
{
	gint width, height;

	if (!st->window)
		return;
	cvr_frame_restore(&st->frame_size, &width, &height);
	gtk_window_unmaximize(GTK_WINDOW(st->window));
	cvr_window_apply_skin_size(st, width, height);
	cvr_config_save(&st->cfg);
	cvr_window_redraw(st);
}

static void handle_hit(CvrState *st, CvrHit hit)
{
	switch (hit.kind)
	{
	case CVR_HIT_PREV:
		cvr_transport_prev(st);
		break;
	case CVR_HIT_PLAY:
		cvr_transport_play(st);
		break;
	case CVR_HIT_PAUSE:
		cvr_transport_pause(st);
		break;
	case CVR_HIT_STOP:
		cvr_transport_stop(st);
		break;
	case CVR_HIT_NEXT:
		cvr_transport_next(st);
		break;
	case CVR_HIT_LYRICS:
		cvr_window_toggle_lyrics(st);
		break;
	case CVR_HIT_INDEX:
		cvr_window_set_cover(st, hit.index);
		break;
	case CVR_HIT_EJECT:
		cvr_transport_eject(st);
		break;
	case CVR_HIT_SHUFFLE:
		cvr_transport_toggle_shuffle(st);
		break;
	case CVR_HIT_REPEAT:
		cvr_transport_toggle_repeat(st);
		break;
	case CVR_HIT_MAXIMIZE:
		window_maximize(st);
		break;
	case CVR_HIT_RESTORE:
		window_restore(st);
		break;
	case CVR_HIT_CLOSE:
		gtk_window_close(GTK_WINDOW(st->window));
		break;
	default:
		break;
	}
}

static void area_resize_cb(GtkDrawingArea *area, gint width, gint height,
			   gpointer data)
{
	CvrState *st = data;

	(void) area;
	if (!st || st->last_skin_id != (skin ? skin_get_id() : 0) ||
	    st->last_skin_scale != cvr_window_skin_scale(st))
		return;
	cvr_resize_area_resized(st, width, height);
}

static void press_cb(GtkWidget *widget, WidgetEvent *event, gpointer data)
{
	CvrState *st = data;
	gint sw, sh;
	gdouble sx, sy, lscale = cvr_window_lscale(st);
	CvrLayout layout;

	cvr_skin_size_from_widget(gtk_widget_get_width(widget),
				  gtk_widget_get_height(widget), lscale, &sw, &sh);
	cvr_skin_point_from_widget(event->x, event->y, lscale, &sx, &sy);
	cvr_layout_compute(st, sw, sh, &layout);
	if (event->button == 3)
	{
		cvr_menu_popup(st, event->x_root, event->y_root);
		return;
	}
	if (event->button != 1)
		return;
	gtk_widget_grab_focus(widget);
	{
		CvrHit hit = cvr_draw_hit(st, sx, sy, sw, sh);

		if (hit.kind == CVR_HIT_RESIZE && st->window)
		{
			cvr_resize_begin(st, sw, sh, event->x, event->y);
			return;
		}
		if (hit.kind != CVR_HIT_NONE)
		{
			/* Eject/shuffle/repeat act on release, not press. */
			if (hit.kind != CVR_HIT_EJECT &&
			    hit.kind != CVR_HIT_SHUFFLE &&
			    hit.kind != CVR_HIT_REPEAT)
				handle_hit(st, hit);
			return;
		}
	}
	if (event->n_press == 2 && cvr_frame_drag_zone((gint) sy, &layout))
		cvr_window_toggle_fullscreen(st);
	else if (cvr_frame_drag_zone((gint) sy, &layout) && st->window)
		dock_move_press(dock_window_list, st->window, event, FALSE);
}

static void release_cb(GtkWidget *widget, WidgetEvent *event, gpointer data)
{
	CvrState *st = data;
	gint sw, sh;
	gdouble sx, sy, lscale = cvr_window_lscale(st);
	CvrLayout layout;

	if (st->resizing)
	{
		cvr_resize_release(st, event->x, event->y);
		return;
	}
	if (st->window && dock_is_moving(st->window))
	{
		dock_move_release(st->window);
		cvr_window_save_config(st);
		return;
	}
	cvr_skin_size_from_widget(gtk_widget_get_width(widget),
				  gtk_widget_get_height(widget), lscale, &sw, &sh);
	cvr_skin_point_from_widget(event->x, event->y, lscale, &sx, &sy);
	cvr_layout_compute(st, sw, sh, &layout);
	if (event->button == 1)
	{
		CvrHit hit = cvr_draw_hit(st, sx, sy, sw, sh);

		if (hit.kind == CVR_HIT_EJECT || hit.kind == CVR_HIT_SHUFFLE ||
		    hit.kind == CVR_HIT_REPEAT)
		{
			handle_hit(st, hit);
			return;
		}
	}
	if (event->button == 1 && sy >= layout.cover_y &&
	    sy < layout.cover_y + layout.cover_h && sx >= layout.cover_x &&
	    sx < layout.cover_x + layout.cover_w && event->n_press == 1 &&
	    !st->cfg.slideshow)
		cvr_window_next_cover(st, 1);
}

static void motion_cb(GtkWidget *widget, WidgetEvent *event, gpointer data)
{
	CvrState *st = data;

	(void) widget;
	if (st->resizing)
		cvr_resize_motion(st, event->x, event->y);
	else if (st->window && dock_is_moving(st->window))
		dock_move_motion(st->window, event);
}

static void area_leave_cb(GtkEventControllerMotion *controller, gpointer data)
{
	(void) controller;
	cvr_resize_abort(data);
}

static void click_cancel_cb(GtkGesture *gesture, GdkEventSequence *sequence,
			    gpointer data)
{
	(void) gesture;
	(void) sequence;
	cvr_resize_abort(data);
}

static void click_unpaired_release_cb(GtkGestureClick *gesture, guint button,
				      GdkEventSequence *sequence,
				      gpointer data)
{
	(void) gesture;
	(void) sequence;
	if (button == 1)
		cvr_resize_abort(data);
}

static gboolean scroll_cb(GtkWidget *widget, WidgetEvent *event, gpointer data)
{
	CvrState *st = data;
	gint sw, sh;
	gdouble lscale = cvr_window_lscale(st), sx = event->x / lscale;
	CvrLayout layout;

	cvr_skin_size_from_widget(gtk_widget_get_width(widget),
				  gtk_widget_get_height(widget), lscale,
				  &sw, &sh);
	cvr_layout_compute(st, sw, sh, &layout);
	if (event->direction == GDK_SCROLL_UP)
	{
		if (layout.lyrics_w && sx >= layout.lyrics_x)
			cvr_window_scroll_lyrics(st, -1);
		else
			cvr_window_next_cover(st, -1);
	}
	else if (event->direction == GDK_SCROLL_DOWN)
	{
		if (layout.lyrics_w && sx >= layout.lyrics_x)
			cvr_window_scroll_lyrics(st, 1);
		else
			cvr_window_next_cover(st, 1);
	}
	return TRUE;
}

static gboolean key_cb(GtkWidget *widget, WidgetEvent *event, gpointer data)
{
	CvrState *st = data;

	(void) widget;
	switch (event->keyval)
	{
	case GDK_KEY_Escape:
		if (st->cfg.fullscreen)
			cvr_window_toggle_fullscreen(st);
		else if (st->window)
			gtk_widget_set_visible(st->window, FALSE);
		return TRUE;
	case GDK_KEY_space:
		if (st->session >= 0)
			xmms_remote_play_pause(st->session);
		return TRUE;
	case GDK_KEY_b:
	case GDK_KEY_B:
	case GDK_KEY_Right:
		cvr_window_next_cover(st, 1);
		return TRUE;
	case GDK_KEY_z:
	case GDK_KEY_Z:
	case GDK_KEY_Left:
		cvr_window_next_cover(st, -1);
		return TRUE;
	case GDK_KEY_l:
	case GDK_KEY_L:
		cvr_window_toggle_lyrics(st);
		return TRUE;
	case GDK_KEY_f:
	case GDK_KEY_F:
		cvr_window_toggle_fullscreen(st);
		return TRUE;
	case GDK_KEY_Page_Up:
		cvr_window_scroll_lyrics(st, -3);
		return TRUE;
	case GDK_KEY_Page_Down:
		cvr_window_scroll_lyrics(st, 3);
		return TRUE;
	default:
		return FALSE;
	}
}

static gboolean close_cb(GtkWindow *window, gpointer data)
{
	CvrState *st = data;

	(void) window;
	if (st->closing)
		return FALSE;
	cvr_request_disable();
	return TRUE;
}

/* The player maps after plugin startup and preferences can replace its window. */
static gboolean sync_player_parent(GtkWindow *window)
{
	if (!mainwin || !gtk_widget_get_mapped(mainwin))
		return FALSE;
	if (gtk_window_get_transient_for(window) != GTK_WINDOW(mainwin))
		gtk_window_set_transient_for(window, GTK_WINDOW(mainwin));
	return TRUE;
}

static void cover_active(GtkWindow *window, GParamSpec *spec, gpointer data)
{
	(void) spec;
	(void) data;
	if (gtk_window_is_active(window) && sync_player_parent(window))
		skinnedwin_raise(main_sw);
}

static gboolean window_tick(gpointer data)
{
	CvrState *st = data;

	if (!st->closing)
		sync_player_parent(GTK_WINDOW(st->window));
	return cvr_window_tick(st);
}

void cvr_window_create(CvrState *st)
{
	GtkEventController *motion_controller;
	GtkGesture *click_guard;

	if (st->window)
	{
		gtk_window_present(GTK_WINDOW(st->window));
		return;
	}
	st->window = gtk_window_new();
	g_signal_connect(st->window, "notify::is-active", G_CALLBACK(cover_active), NULL);
	st->area = gtk_drawing_area_new();
	gtk_window_set_title(GTK_WINDOW(st->window), "CoverViewerXP");
	gtk_window_set_decorated(GTK_WINDOW(st->window), FALSE);
	cvr_window_apply_default_size(st);
	gtk_widget_set_hexpand(st->area, TRUE);
	gtk_widget_set_vexpand(st->area, TRUE);
	gtk_widget_set_focusable(st->area, TRUE);
	gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(st->area), draw_cb,
				       st, NULL);
	gtk_window_set_child(GTK_WINDOW(st->window), st->area);
	dock_window_list = dock_add_window(dock_window_list, st->window);
	if (st->cfg.window_x >= 0 && st->cfg.window_y >= 0)
		dock_set_uposition(st->window, st->cfg.window_x, st->cfg.window_y);
	g_signal_connect(st->window, "close-request", G_CALLBACK(close_cb), st);
	g_signal_connect(st->area, "resize",
			 G_CALLBACK(area_resize_cb), st);
	widget_connect_click(st->area, press_cb, release_cb, st);
	widget_connect_motion(st->area, motion_cb, st);
	motion_controller = gtk_event_controller_motion_new();
	g_signal_connect(motion_controller, "leave",
			 G_CALLBACK(area_leave_cb), st);
	gtk_widget_add_controller(st->area, motion_controller);

	click_guard = gtk_gesture_click_new();
	gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click_guard), 0);
	g_signal_connect(click_guard, "cancel",
			 G_CALLBACK(click_cancel_cb), st);
	g_signal_connect(click_guard, "unpaired-release",
			 G_CALLBACK(click_unpaired_release_cb), st);
	gtk_widget_add_controller(st->area, GTK_EVENT_CONTROLLER(click_guard));
	widget_connect_scroll(st->area, scroll_cb, st);
	widget_connect_key(st->area, key_cb, st);
	if (st->cfg.fullscreen)
		gtk_window_fullscreen(GTK_WINDOW(st->window));
	gtk_window_present(GTK_WINDOW(st->window));
	st->last_skin_id = skin ? skin_get_id() : 0;
	st->tick_tag = g_timeout_add(250, window_tick, st);
}

void cvr_window_destroy(CvrState *st)
{
	if (!st)
		return;
	st->closing = TRUE;
	cvr_resize_cancel(st);
	if (st->tick_tag)
	{
		g_source_remove(st->tick_tag);
		st->tick_tag = 0;
	}
	cvr_window_save_config(st);
	if (st->settings_window)
		gtk_window_destroy(GTK_WINDOW(st->settings_window));
	if (st->manager_window)
		gtk_window_destroy(GTK_WINDOW(st->manager_window));
	if (st->about_window)
		gtk_window_destroy(GTK_WINDOW(st->about_window));
	if (st->editor_window)
		gtk_window_destroy(GTK_WINDOW(st->editor_window));
	if (st->area)
		g_signal_handlers_disconnect_by_func(st->area,
						     G_CALLBACK(area_resize_cb), st);
	if (st->window)
	{
		dock_window_list = g_list_remove(dock_window_list, st->window);
		gtk_window_destroy(GTK_WINDOW(st->window));
		st->window = NULL;
		st->area = NULL;
	}
}
