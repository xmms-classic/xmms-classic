/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2002  Peter Alm, Mikael Alm, Olle Hallnas,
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
#include <gtk/gtk.h>
#include "libxmms/xmmsctrl.h"
#include "dock.h"
void action_play(void);
void action_pause(void);
void action_eject(void);
void action_prev(void);
void action_next(void);
void action_stop(void);

Button buttons[] =
{
	{21, 28, 9, 11, 20, 64, 0, 64, FALSE, FALSE, action_play},
	{33, 28, 9, 11, 30, 64, 10, 64, FALSE, FALSE, action_pause},
	{45, 28, 9, 11, 20, 75, 0, 75, FALSE, FALSE, action_eject},
	{21, 42, 9, 11, 20, 86, 0, 86, FALSE, FALSE, action_prev},
	{33, 42, 9, 11, 30, 86, 10, 86, FALSE, FALSE, action_next},
	{45, 42, 9, 11, 30, 75, 10, 75, FALSE, FALSE, action_stop},
};

GList *button_list;
gboolean volslider_dragging = FALSE;
int volslider_pos = 0;
gboolean seekslider_visible = FALSE, seekslider_dragging = FALSE;
int seekslider_pos = -1, seekslider_drag_offset = 0;
void action_play(void)
{
	xmms_remote_play(xmms_session);
}

void action_pause(void)
{
	xmms_remote_pause(xmms_session);
}

void action_eject(void)
{
	xmms_remote_eject(xmms_session);
}

void action_prev(void)
{
	xmms_remote_playlist_prev(xmms_session);
}

void action_next(void)
{
	xmms_remote_playlist_next(xmms_session);
}

void action_stop(void)
{
	xmms_remote_stop(xmms_session);
}

gboolean inside_region(int mx, int my, int x, int y, int w, int h)
{
	if ((mx >= x && mx < x + w) && (my >= y && my < y + h))
		return TRUE;
	return FALSE;
}

static void
blit(cairo_t *cr, GdkPixbuf *src, int sx, int sy, int dx, int dy, int w, int h)
{
	cairo_save(cr);
	cairo_rectangle(cr, dx, dy, w, h);
	cairo_clip(cr);
	cairo_translate(cr, dx - sx, dy - sy);
	gdk_cairo_set_source_pixbuf(cr, src, 0, 0);
	cairo_paint(cr);
	cairo_restore(cr);
}

static void
render_button(cairo_t *cr, Button *button)
{
	if (button->pressed)
		blit(cr, pixmap, button->pressed_x, button->pressed_y,
		     button->x, button->y, button->width, button->height);
	else
		blit(cr, pixmap, button->normal_x, button->normal_y,
		     button->x, button->y, button->width, button->height);
}

static void
render_volslider(cairo_t *cr)
{
	blit(cr, pixmap, 48, 65, VOLSLIDER_X, VOLSLIDER_Y,
	     VOLSLIDER_WIDTH, VOLSLIDER_HEIGHT);
	blit(cr, pixmap, 42, 65 + VOLSLIDER_HEIGHT - volslider_pos,
	     VOLSLIDER_X, VOLSLIDER_Y + VOLSLIDER_HEIGHT - volslider_pos,
	     VOLSLIDER_WIDTH, volslider_pos);
}

static void
render_seekslider(cairo_t *cr)
{
	int slider_x;

	if (seekslider_visible)
	{
		blit(cr, pixmap, 2, 114, 19, 12, 35, 14);
		if (seekslider_pos < SEEKSLIDER_MAX / 3)
			slider_x = 44;
		else if (seekslider_pos < (SEEKSLIDER_MAX * 2) / 3)
			slider_x = 47;
		else
			slider_x = 50;
		blit(cr, pixmap, slider_x, 112,
		     SEEKSLIDER_X + seekslider_pos, SEEKSLIDER_Y, 3,
		     SEEKSLIDER_HEIGHT);
	}
	else
		blit(cr, pixmap, 2, 100, 19, 12, 35, 14);
}

static void
render(cairo_t *cr)
{
	GList *node;

	cairo_set_source_rgb(cr, 0, 0, 0);
	cairo_paint(cr);

	if (xmms_running)
	{
		blit(cr, pixmap, 0, 0, 0, 0, 64, 64);
		for (node = button_list; node; node = g_list_next(node))
			render_button(cr, node->data);
		render_volslider(cr);
		render_seekslider(cr);
	}
	else
		blit(cr, launch_pixmap, 0, 0, 0, 0, 64, 64);
}

static void
draw_func(GtkDrawingArea *area, cairo_t *cr, int width, int height, gpointer data)
{
	render(cr);
	xmms_trace_stage("input.paint", GTK_WIDGET(area) == window_area ? "dock" : "icon");
}

void redraw_window(void)
{
	xmms_trace_stage("input.draw", "dock");
	xmms_trace_stage("input.draw", "icon");
	gtk_widget_queue_draw(window_area);
	gtk_widget_queue_draw(icon_area);
}

void button_press_cb(GtkGestureClick *gesture, gint n_press, gdouble x, gdouble y, gpointer data)
{
	XMMS_TRACE_CALLBACK("dock.press");
	GList *node;
	Button *btn;
	guint button;
	int pos;
	char *cmd;
	GdkEvent *event;

	event = gtk_gesture_get_last_event(GTK_GESTURE(gesture), NULL);
	button = event ? gdk_button_event_get_button(event) : 1;

	if (xmms_running)
	{
		if (button == 2)
		{
			if(xmms_remote_is_pl_win(xmms_session))
				xmms_remote_pl_win_toggle(xmms_session, 0);
			else
				xmms_remote_pl_win_toggle(xmms_session, 1);
		}
		else if (button == 3)
		{
			if(xmms_remote_is_main_win(xmms_session))
				xmms_remote_main_win_toggle(xmms_session, 0);
			else
				xmms_remote_main_win_toggle(xmms_session, 1);
		}
		else if (button == 4 || button == 5)
		{
			if (button == 4)
				volslider_pos += 3;
			else
				volslider_pos -= 3;
			if (volslider_pos < 0)
				volslider_pos = 0;
			if (volslider_pos > VOLSLIDER_HEIGHT)
				volslider_pos = VOLSLIDER_HEIGHT;
			xmms_remote_set_main_volume(xmms_session, (volslider_pos * 100) / VOLSLIDER_HEIGHT);
			redraw_window();
		}
	}

	if (button != 1)
		return;
	if (xmms_running)
	{
		for (node = button_list; node; node = g_list_next(node))
		{
			btn = node->data;
			if (inside_region(x, y, btn->x, btn->y, btn->width, btn->height))
			{
				btn->focus = TRUE;
				btn->pressed = TRUE;
				redraw_window();
			}
		}
		if (inside_region(x, y, VOLSLIDER_X, VOLSLIDER_Y, VOLSLIDER_WIDTH, VOLSLIDER_HEIGHT))
		{
			volslider_pos = VOLSLIDER_HEIGHT - (y - VOLSLIDER_Y);
			xmms_remote_set_main_volume(xmms_session, (volslider_pos * 100) / VOLSLIDER_HEIGHT);
			redraw_window();
			volslider_dragging = TRUE;
		}
		if (inside_region(x, y, SEEKSLIDER_X, SEEKSLIDER_Y, SEEKSLIDER_WIDTH, SEEKSLIDER_HEIGHT) && seekslider_visible)
		{
			pos = x - SEEKSLIDER_X;

			if (pos >= seekslider_pos &&
			    pos < seekslider_pos + SEEKSLIDER_KNOB_WIDTH)
				seekslider_drag_offset = pos - seekslider_pos;
			else
			{
				seekslider_drag_offset = 1;
				seekslider_pos = pos - seekslider_drag_offset;
				if (seekslider_pos < 0)
					seekslider_pos = 0;
				if (seekslider_pos > SEEKSLIDER_MAX)
					seekslider_pos = SEEKSLIDER_MAX;
			}
			redraw_window();
			seekslider_dragging = TRUE;
		}
	}
	else if ((!single_click && n_press == 2) ||
		 (single_click && n_press == 1))
	{
		cmd = g_strconcat(xmms_cmd, " &", NULL);
		system(cmd);
		g_free(cmd);
	}
}

void button_release_cb(GtkGestureClick *gesture, gint button, gdouble x, gdouble y, gpointer data)
{
	XMMS_TRACE_CALLBACK("dock.release");
	GList *node;
	Button *btn;
	int len;

	if (button != 1)
		return;

	for (node = button_list; node; node = g_list_next(node))
	{
		btn = node->data;
		if (btn->pressed)
		{
			btn->focus = FALSE;
			btn->pressed = FALSE;
			redraw_window();
			if (btn->callback)
				btn->callback();
		}
	}
	volslider_dragging = FALSE;
	if (seekslider_dragging)
	{
		len = xmms_remote_get_playlist_time(xmms_session, xmms_remote_get_playlist_pos(xmms_session));
		xmms_remote_jump_to_time(xmms_session, (seekslider_pos * len) / SEEKSLIDER_MAX);
		seekslider_dragging = FALSE;
	}

}

void motion_notify_cb(GtkEventControllerMotion *controller, gdouble x, gdouble y, gpointer data)
{
	XMMS_TRACE_CALLBACK("dock.motion");
	GList *node;
	Button *btn;
	gboolean inside;

	for (node = button_list; node; node = g_list_next(node))
	{
		btn = node->data;
		if (btn->focus)
		{
			inside = inside_region(x, y,
					       btn->x, btn->y,
					       btn->width, btn->height);
			if ((inside && !btn->pressed) ||
			    (!inside && btn->pressed))
			{
				btn->pressed = inside;
				redraw_window();
			}
		}
	}
	if (volslider_dragging)
	{
		volslider_pos = VOLSLIDER_HEIGHT - (y - VOLSLIDER_Y);
		if (volslider_pos < 0)
			volslider_pos = 0;
		if (volslider_pos > VOLSLIDER_HEIGHT)
			volslider_pos = VOLSLIDER_HEIGHT;
		xmms_remote_set_main_volume(xmms_session, (volslider_pos * 100) / VOLSLIDER_HEIGHT);
		redraw_window();
	}
	if (seekslider_dragging)
	{
		seekslider_pos =
			x - SEEKSLIDER_X - seekslider_drag_offset;
		if (seekslider_pos < 0)
			seekslider_pos = 0;
		if (seekslider_pos > SEEKSLIDER_MAX)
			seekslider_pos = SEEKSLIDER_MAX;
		redraw_window();
	}

}

void scroll_cb(GtkEventControllerScroll *controller, gdouble dx, gdouble dy, gpointer data)
{
	XMMS_TRACE_CALLBACK("dock.scroll");
	if (!xmms_running || dy == 0)
		return;

	if (dy < 0)
		volslider_pos += 3;
	else
		volslider_pos -= 3;
	if (volslider_pos < 0)
		volslider_pos = 0;
	if (volslider_pos > VOLSLIDER_HEIGHT)
		volslider_pos = VOLSLIDER_HEIGHT;
	xmms_remote_set_main_volume(xmms_session, (volslider_pos * 100) / VOLSLIDER_HEIGHT);
	redraw_window();
}

gboolean destroy_cb(GtkWindow *win, gpointer data)
{
	exit(0);
	return TRUE;
}

void update_tooltip(void)
{
	static int pl_pos = -1;
	static char *filename;
	int new_pos;

	if (!song_title)
		return;

	new_pos = xmms_remote_get_playlist_pos(xmms_session);

	if (new_pos == 0)
	{
		char *current = xmms_remote_get_playlist_file(xmms_session, 0);
		if (!filename && current)
		{
			filename = current;
			new_pos = -1;
		}
		else if (filename && !current)
		{
			g_free(filename);
			filename = NULL;
			new_pos = -1;
		}
		else if (filename && current && strcmp(filename, current))
		{
			g_free(filename);
			filename = current;
			new_pos = -1;
		}
	}

	if (pl_pos != new_pos)
	{
		char *tip = NULL;
		char *title =
			xmms_remote_get_playlist_title(xmms_session, new_pos);
		if (title)
		{
			tip = g_strdup_printf("%d. %s", new_pos+1, title);
			g_free(title);
		}
		gtk_widget_set_tooltip_text(window_area, tip);
		gtk_widget_set_tooltip_text(icon_area, tip);
		g_free(tip);
		pl_pos = new_pos;
	}
}
void update_tooltip_snapshot(gint pos, const gchar *title)
{
	static gint shown_pos = -2;
	static gchar *shown_title;
	gchar *tip = NULL;
	const gchar *safe_title = title ? title : "";

	if (!song_title)
		return;
	if (pos == shown_pos && g_strcmp0(safe_title, shown_title) == 0)
		return;
	if (safe_title[0])
		tip = g_strdup_printf("%d. %s", pos + 1, safe_title);
	gtk_widget_set_tooltip_text(window_area, tip);
	gtk_widget_set_tooltip_text(icon_area, tip);
	g_free(tip);
	g_free(shown_title);
	shown_title = g_strdup(safe_title);
	shown_pos = pos;
}

void
setup_window(GtkWidget *win)
{
	GType drop_types[] = { GDK_TYPE_FILE_LIST, G_TYPE_STRING };
	GtkWidget *area;
	GtkGesture *click;
	GtkEventController *motion;
	GtkEventController *scroll;
	GtkDropTarget *drop;

	xmms_trace_watch(win, win == window ? "dock" : "icon");
	area = gtk_drawing_area_new();
	gtk_widget_set_size_request(area, 64, 64);
	gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(area), draw_func, NULL, NULL);
	gtk_window_set_child(GTK_WINDOW(win), area);
	if (win == window)
		window_area = area;
	else
		icon_area = area;

	click = gtk_gesture_click_new();
	gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click), 0);
	g_signal_connect(click, "pressed", G_CALLBACK(button_press_cb), NULL);
	g_signal_connect(click, "released", G_CALLBACK(button_release_cb), NULL);
	gtk_widget_add_controller(area, GTK_EVENT_CONTROLLER(click));

	motion = gtk_event_controller_motion_new();
	g_signal_connect(motion, "motion", G_CALLBACK(motion_notify_cb), NULL);
	gtk_widget_add_controller(area, GTK_EVENT_CONTROLLER(motion));

	scroll = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_VERTICAL);
	g_signal_connect(scroll, "scroll", G_CALLBACK(scroll_cb), NULL);
	gtk_widget_add_controller(area, GTK_EVENT_CONTROLLER(scroll));

	drop = gtk_drop_target_new(G_TYPE_STRING, GDK_ACTION_COPY);
	gtk_drop_target_set_gtypes(drop, drop_types, G_N_ELEMENTS(drop_types));
	g_signal_connect(drop, "drop", G_CALLBACK(drag_data_received), NULL);
	gtk_widget_add_controller(area, GTK_EVENT_CONTROLLER(drop));

	g_signal_connect(win, "close-request", G_CALLBACK(destroy_cb), NULL);
}
