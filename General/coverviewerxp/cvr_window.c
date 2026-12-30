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
#include "libxmms/trace_input.h"
#include "cvr_ui.h"
#include "cvr_draw.h"
#include "cvr_dirty.h"
#include "cvr_frame.h"
#include "cvr_notify.h"
#include "cvr_resize.h"
#include "cvr_scale.h"
#include "cvr_title.h"

#include "xmms/widget.h"
#include "xmms/dock.h"
#include "xmms/skin.h"
#include "xmms/local_actions.h"
#include "xmms/main.h"
#include "xmms/window_placement.h"

extern gboolean xmms_quitting;

static void draw_cb(GtkDrawingArea *area, cairo_t *cr, gint width,
		    gint height, gpointer data)
{
	CvrState *st = data;

	(void) area;
	cvr_draw_paint_scaled(st, cr, width, height, cvr_window_lscale(st),
			      (gdouble) cvr_window_skin_scale(st));
	xmms_trace_stage("input.paint", "cover");
}

static void window_maximize(CvrState *st)
{
	gint width, height, sw, sh;

	if (!st->window)
		return;
	window_placement_cancel_pending();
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
	window_placement_cancel_pending();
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
		local_action_playlist_prev();
		break;
	case CVR_HIT_PLAY:
		local_action_play();
		break;
	case CVR_HIT_PAUSE:
		local_action_pause();
		break;
	case CVR_HIT_STOP:
		local_action_stop();
		break;
	case CVR_HIT_NEXT:
		local_action_playlist_next();
		break;
	case CVR_HIT_LYRICS:
		cvr_window_toggle_lyrics(st);
		break;
	case CVR_HIT_INDEX:
		cvr_window_set_cover(st, hit.index);
		break;
	case CVR_HIT_EJECT:
		local_action_eject();
		break;
	case CVR_HIT_SHUFFLE:
		local_action_toggle_shuffle();
		break;
	case CVR_HIT_REPEAT:
		local_action_toggle_repeat();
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
		cvr_menu_popup(st, event->x, event->y);
		return;
	}
	if (event->button != 1)
		return;
	gtk_widget_grab_focus(widget);
	{
		CvrHit hit = cvr_draw_hit(st, sx, sy, sw, sh);

		if (hit.kind == CVR_HIT_RESIZE && st->window)
		{
			window_placement_cancel_pending();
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
	{
		window_placement_cancel_pending();
		dock_move_press(dock_window_list, st->window, event, FALSE);
	}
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
		XMMS_TRACE_WAIT("cover.save", cvr_window_commit_move(st));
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
	XMMS_TRACE_CALLBACK("cover.motion");
	CvrState *st = data;

	(void) widget;
	if (st->resizing)
		cvr_resize_motion(st, event->x, event->y);
	else if (st->window && dock_is_moving(st->window))
	{
		XMMS_TRACE_WAIT("cover.move", dock_move_motion(st->window, event));
	}
}

static void area_leave_cb(GtkEventControllerMotion *controller, gpointer data)
{
	(void) controller;
	cvr_resize_abort(data);
}

static void click_cancel_cb(GtkWidget *widget, gpointer data)
{
	CvrState *st = data;

	(void) widget;
	if (st->window)
		dock_move_release(st->window);
	cvr_resize_abort(st);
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
		else
			cvr_request_disable();
		return TRUE;
	case GDK_KEY_space:
		local_action_play_pause();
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

void cvr_window_create(CvrState *st)
{
	GtkEventController *motion_controller;

	st->window = gtk_window_new();
	xmms_trace_watch(st->window, "cover");
	st->area = gtk_drawing_area_new();
	gtk_window_set_title(GTK_WINDOW(st->window), "CoverViewerXP");
	gtk_window_set_decorated(GTK_WINDOW(st->window), FALSE);
	if (cfg.cover_size_override)
	{
		st->cfg.window_width = cfg.cover_override_width;
		st->cfg.window_height = cfg.cover_override_height;
	}
	cvr_window_apply_default_size(st);
	gtk_widget_set_hexpand(st->area, TRUE);
	gtk_widget_set_vexpand(st->area, TRUE);
	gtk_widget_set_focusable(st->area, TRUE);
	gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(st->area), draw_cb,
				       st, NULL);
	gtk_window_set_child(GTK_WINDOW(st->window), st->area);
	mainwin_register_panel(st->window);
	if (cfg.save_window_position && cfg.cover_display_valid)
	{
		WindowPositionMeta *meta =
			&cfg.position_meta[WINDOW_RECOVERY_ROLE_COVER];

		st->cfg.has_recovery = meta->recovery_present;
		if (meta->recovery_present)
		{
			st->cfg.recovery_x = meta->recovery_x;
			st->cfg.recovery_y = meta->recovery_y;
		}
	}
	if (cfg.cover_position_override)
		dock_set_uposition(st->window, cfg.cover_override_x,
				   cfg.cover_override_y);
	else if (cfg.cover_display_valid)
		dock_set_uposition(st->window, cfg.cover_display_x,
				   cfg.cover_display_y);
	else if (st->cfg.geometry_valid)
		dock_set_uposition(st->window, st->cfg.window_x,
				   st->cfg.window_y);
	g_signal_connect(st->window, "close-request", G_CALLBACK(close_cb), st);
	g_signal_connect(st->area, "resize",
			 G_CALLBACK(area_resize_cb), st);
	widget_connect_click_full(st->area, press_cb, release_cb, click_cancel_cb, st);
	widget_connect_motion(st->area, motion_cb, st);
	motion_controller = gtk_event_controller_motion_new();
	g_signal_connect(motion_controller, "leave",
			 G_CALLBACK(area_leave_cb), st);
	gtk_widget_add_controller(st->area, motion_controller);

	widget_connect_scroll(st->area, scroll_cb, st);
	widget_connect_key(st->area, key_cb, st);
	gtk_window_present(GTK_WINDOW(st->window));
	st->last_skin_id = skin ? skin_get_id() : 0;
	st->tick_tag = g_timeout_add(250, cvr_window_tick, st);
	cvr_notify_connect(st);
}

void cvr_window_destroy(CvrState *st)
{
	if (!st)
		return;
	st->closing = TRUE;
	cvr_notify_disconnect(st);
	cvr_resize_cancel(st);
	if (st->tick_tag)
	{
		g_source_remove(st->tick_tag);
		st->tick_tag = 0;
	}
	if (!xmms_quitting)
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
		mainwin_unregister_panel(st->window);
		gtk_window_destroy(GTK_WINDOW(st->window));
		st->window = NULL;
		st->area = NULL;
	}
}
