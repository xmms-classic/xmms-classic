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
#include <gdk/x11/gdkx.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/extensions/shape.h>

#include <locale.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "xmms/i18n.h"
#include "config.h"
#include "libxmms/xmmsctrl.h"
#include "libxmms/xmms_paths.h"
#include "xmms-dock-master.xpm"

#include "getopt.h"

typedef struct
{
	int x, y, width, height, pressed_x, pressed_y, normal_x, normal_y;
	gboolean focus, pressed;
	void (*callback) (void);
}
Button;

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

#define NUM_BUTTONS 6

GList *button_list;

#define VOLSLIDER_X		11
#define VOLSLIDER_Y		12
#define	VOLSLIDER_WIDTH		6
#define	VOLSLIDER_HEIGHT	40

#define SEEKSLIDER_X		21
#define SEEKSLIDER_Y		16
#define SEEKSLIDER_WIDTH	30
#define SEEKSLIDER_HEIGHT	7
#define SEEKSLIDER_KNOB_WIDTH	3
#define SEEKSLIDER_MAX		(SEEKSLIDER_WIDTH - SEEKSLIDER_KNOB_WIDTH)

gboolean volslider_dragging = FALSE;
int volslider_pos = 0;
gboolean seekslider_visible = FALSE, seekslider_dragging = FALSE;
int seekslider_pos = -1, seekslider_drag_offset = 0;
int timeout_tag = 0;

void init(void);

GtkWidget *window, *icon_win;
GtkWidget *window_area, *icon_area;
GdkPixbuf *pixmap, *launch_pixmap;

int xmms_session = 0;
char *xmms_cmd = "xmms";
gboolean xmms_running = FALSE;

gboolean has_geometry = FALSE, single_click = FALSE, song_title = FALSE;
char *icon_name = NULL;
int win_x, win_y;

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

static Display *
widget_display(GtkWidget *w)
{
	return GDK_SURFACE_XDISPLAY(gtk_native_get_surface(GTK_NATIVE(w)));
}

static Window
widget_xid(GtkWidget *w)
{
	return GDK_SURFACE_XID(gtk_native_get_surface(GTK_NATIVE(w)));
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
}

void redraw_window(void)
{
	gtk_widget_queue_draw(window_area);
	gtk_widget_queue_draw(icon_area);
}

void button_press_cb(GtkGestureClick *gesture, gint n_press, gdouble x, gdouble y, gpointer data)
{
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

static void update_tooltip(void)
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

static void
apply_shape(GtkWidget *w, GdkPixbuf *src)
{
	Display *dpy;
	Window xid;
	XImage *image;
	Pixmap shape;
	GC gc;
	char *bits;
	const guchar *pixels;
	int width, height, bytes_per_line, x, y;
	int n_channels, rowstride;
	gboolean has_alpha, msb_first;

	width = gdk_pixbuf_get_width(src);
	height = gdk_pixbuf_get_height(src);
	bytes_per_line = ((width + 31) / 32) * 4;
	bits = calloc(bytes_per_line, height);
	if (!bits)
		return;

	dpy = widget_display(w);
	xid = widget_xid(w);
	msb_first = (XBitmapBitOrder(dpy) == MSBFirst);

	pixels = gdk_pixbuf_get_pixels(src);
	n_channels = gdk_pixbuf_get_n_channels(src);
	rowstride = gdk_pixbuf_get_rowstride(src);
	has_alpha = gdk_pixbuf_get_has_alpha(src);

	for (y = 0; y < height; y++)
	{
		for (x = 0; x < width; x++)
		{
			int opaque = 1;

			if (has_alpha)
				opaque = pixels[y * rowstride + x * n_channels +
						 n_channels - 1] >= 128;
			if (opaque)
			{
				unsigned char *p = (unsigned char *) bits +
					y * bytes_per_line + x / 8;
				if (msb_first)
					*p |= 1 << (7 - (x % 8));
				else
					*p |= 1 << (x % 8);
			}
		}
	}

	image = XCreateImage(dpy, DefaultVisual(dpy, DefaultScreen(dpy)), 1,
			     ZPixmap, 0, bits, width, height, 32,
			     bytes_per_line);
	if (!image)
	{
		free(bits);
		return;
	}
	image->bitmap_bit_order = XBitmapBitOrder(dpy);

	shape = XCreatePixmap(dpy, xid, width, height, 1);
	gc = XCreateGC(dpy, shape, 0, NULL);
	XPutImage(dpy, shape, gc, image, 0, 0, 0, 0, width, height);
	XShapeCombineMask(dpy, xid, ShapeBounding, 0, 0, shape, ShapeSet);

	XFreeGC(dpy, gc);
	XFreePixmap(dpy, shape);
	XDestroyImage(image);
}

static void
set_window_hints(GtkWidget *w, gboolean position)
{
	XSizeHints hints;
	long supplied;
	Display *dpy;
	Window xid;

	dpy = widget_display(w);
	xid = widget_xid(w);
	if (!XGetWMNormalHints(dpy, xid, &hints, &supplied))
		memset(&hints, 0, sizeof(hints));
	if (position)
	{
		hints.flags |= PPosition;
		hints.x = 0;
		hints.y = 0;
	}
	hints.flags |= PWinGravity;
	hints.win_gravity = NorthWestGravity;
	XSetWMNormalHints(dpy, xid, &hints);
}

static void
set_class_hint(GtkWidget *w)
{
	XClassHint class_hint;

	class_hint.res_name = "wmxmms";
	class_hint.res_class = "Wmxmms";
	XSetClassHint(widget_display(w), widget_xid(w), &class_hint);
}

static gboolean window_hints_set = FALSE;

int timeout_func(gpointer data)
{
	int new_pos, pos;
	gboolean playing, running;

	if (!window_hints_set && gtk_widget_get_mapped(window))
	{
		set_class_hint(window);
		set_class_hint(icon_win);
		set_window_hints(icon_win, TRUE);
		set_window_hints(window, has_geometry);
		window_hints_set = TRUE;
	}

	running = xmms_remote_is_running(xmms_session);

	if (running)
	{
		if (!xmms_running)
		{
			apply_shape(icon_win, pixmap);
			apply_shape(window, pixmap);
			xmms_running = running;
			redraw_window();
		}
		if (!volslider_dragging)
		{
			int vl, vr;
			xmms_remote_get_volume(xmms_session, &vl, &vr);

			new_pos = ((vl > vr ? vl : vr) * 40) / 100;

			if (new_pos < 0)
				new_pos = 0;
			if (new_pos > VOLSLIDER_HEIGHT)
				new_pos = VOLSLIDER_HEIGHT;

			if (volslider_pos != new_pos)
			{
				volslider_pos = new_pos;
				redraw_window();
			}
		}

		update_tooltip();

		playing = xmms_remote_is_playing(xmms_session);
		if (!playing && seekslider_visible)
		{
			seekslider_visible = FALSE;
			seekslider_dragging = FALSE;
			seekslider_pos = -1;
			redraw_window();
		}
		else if (playing)
		{
			int len, p = xmms_remote_get_playlist_pos(xmms_session);
			len = xmms_remote_get_playlist_time(xmms_session, p);
			if (len == -1)
			{
				seekslider_visible = FALSE;
				seekslider_dragging = FALSE;
				seekslider_pos = -1;
				redraw_window();
			}
			else if (!seekslider_dragging)
			{
				seekslider_visible = TRUE;
				pos = xmms_remote_get_output_time(xmms_session);
				if (len != 0)
					new_pos = (pos * SEEKSLIDER_MAX) / len;
				else
					new_pos = 0;
				if (new_pos < 0)
					new_pos = 0;
				if (new_pos > SEEKSLIDER_MAX)
					new_pos = SEEKSLIDER_MAX;
				if (seekslider_pos != new_pos)
				{
					seekslider_pos = new_pos;
					redraw_window();
				}
			}
		}
	}
	else
	{
		if (xmms_running)
		{
			if (song_title)
			{
				gtk_widget_set_tooltip_text(window_area, NULL);
				gtk_widget_set_tooltip_text(icon_area, NULL);
			}
			apply_shape(icon_win, launch_pixmap);
			apply_shape(window, launch_pixmap);
			xmms_running = FALSE;
			redraw_window();
		}
	}

	return TRUE;
}

gboolean drag_data_received(GtkDropTarget *target, const GValue *value, gdouble x, gdouble y, gpointer data)
{
	GSList *files, *node;
	gboolean added = FALSE;

	if (G_VALUE_HOLDS(value, GDK_TYPE_FILE_LIST))
	{
		files = gdk_file_list_get_files(g_value_get_boxed(value));
		for (node = files; node; node = g_slist_next(node))
		{
			char *uri = g_file_get_uri(node->data);
			if (!added)
			{
				xmms_remote_playlist_clear(xmms_session);
				added = TRUE;
			}
			xmms_remote_playlist_add_url_string(xmms_session, uri);
			g_free(uri);
		}
	}
	else if (G_VALUE_HOLDS(value, G_TYPE_STRING))
	{
		char *text = (char *) g_value_get_string(value);

		if (text)
		{
			xmms_remote_playlist_clear(xmms_session);
			xmms_remote_playlist_add_url_string(xmms_session, text);
			added = TRUE;
		}
	}

	if (added)
		xmms_remote_play(xmms_session);
	return added;
}

static void
setup_window(GtkWidget *win)
{
	GType drop_types[] = { GDK_TYPE_FILE_LIST, G_TYPE_STRING };
	GtkWidget *area;
	GtkGesture *click;
	GtkEventController *motion;
	GtkEventController *scroll;
	GtkDropTarget *drop;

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

void init(void)
{
	XWMHints hints;
	GdkPixbuf *icon;
	gsize i;
	int w, h;

	for (i = 0; i < NUM_BUTTONS; i++)
		button_list = g_list_append(button_list, &buttons[i]);

	window = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(window), "wmxmms");
	gtk_window_set_default_size(GTK_WINDOW(window), 64, 64);
	setup_window(window);

	icon_win = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(icon_win), "wmxmms");
	gtk_window_set_default_size(GTK_WINDOW(icon_win), 64, 64);
	setup_window(icon_win);

	gtk_widget_realize(window);
	gtk_widget_realize(icon_win);

	hints.initial_state = WithdrawnState;
	hints.flags = StateHint;
	XSetWMHints(widget_display(window), widget_xid(window), &hints);

	if (!icon_name)
		icon_name = g_strdup_printf("%s/wmxmms.xpm", XMMS_DATA_DIR);
	icon = gdk_pixbuf_new_from_file(icon_name, NULL);
	if (!icon)
	{
		printf(_("ERROR: Couldn't find %s\n"), icon_name);
		g_free(icon_name);
		exit(1);
	}
	g_free(icon_name);

	w = gdk_pixbuf_get_width(icon);
	h = gdk_pixbuf_get_height(icon);
	if (w > 64)
		w = 64;
	if (h > 64)
		h = 64;

	launch_pixmap = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, 64, 64);
	gdk_pixbuf_fill(launch_pixmap, 0);
	if (gdk_pixbuf_get_has_alpha(icon))
	{
		gdk_pixbuf_copy_area(icon, 0, 0, w, h, launch_pixmap,
				     32 - (w / 2), 32 - (h / 2));
	}
	else
	{
		GdkPixbuf *icon_rgba = gdk_pixbuf_add_alpha(icon, FALSE, 0, 0, 0);
		gdk_pixbuf_copy_area(icon_rgba, 0, 0, w, h, launch_pixmap,
				     32 - (w / 2), 32 - (h / 2));
		g_object_unref(icon_rgba);
	}
	g_object_unref(icon);

	{
		const char *sheet[G_N_ELEMENTS(xmms_dock_master_xpm) + 1];

		for (i = 0; i < G_N_ELEMENTS(xmms_dock_master_xpm); i++)
			sheet[i] = xmms_dock_master_xpm[i];
		sheet[G_N_ELEMENTS(xmms_dock_master_xpm)] = NULL;
		pixmap = gdk_pixbuf_new_from_xpm_data(sheet);
	}

	apply_shape(window, launch_pixmap);
	apply_shape(icon_win, launch_pixmap);

	XReparentWindow(widget_display(icon_win), widget_xid(icon_win),
			DefaultRootWindow(widget_display(icon_win)), 0, 0);

	if (has_geometry)
		XMoveWindow(widget_display(window), widget_xid(window), win_x, win_y);

	gtk_widget_set_visible(icon_win, TRUE);
	gtk_widget_set_visible(window, TRUE);

	timeout_tag = g_timeout_add(100, timeout_func, NULL);

}

void display_usage(char *cmd)
{
	printf(_(
		"Usage: %s [options]\n\n"
		"Options:\n"
		"--------\n\n"
		"-h, --help		Display this text and exit.\n"
		"-g, --geometry		Set the geometry (for example +20+20)\n"
		"-s, --session		Set the xmms session to use (Default: 0)\n"
		"-c, --command		Command to launch xmms (Default: xmms)\n"
		"-i, --icon		Set the icon to use when xmms is not running\n"
		"-n, --single		Only a single click is needed to start xmms\n"
		"-t, --title		Display song title when mouse is in window\n"
		"-v, --version		Display version information and exit\n\n"),
	       cmd);
}

static struct option lopt[] =
{
	{"help", 0, NULL, 'h'},
	{"geometry", 1, NULL, 'g'},
	{"session", 1, NULL, 's'},
	{"command", 1, NULL, 'c'},
	{"icon", 1, NULL, 'i'},
	{"single", 0, NULL, 'n'},
	{"title", 0, NULL, 't'},
	{"version", 0, NULL, 'v'},
	{NULL, 0, NULL, 0}
};

int main(int argc, char **argv)
{
	GMainLoop *loop;
	int c;

	setlocale(LC_ALL, "");
#ifdef ENABLE_NLS
	bindtextdomain(PACKAGE, XMMS_LOCALE_DIR);
	textdomain(PACKAGE);
#endif

	gdk_set_allowed_backends("x11");

	gtk_init();

	while ((c = getopt_long(argc, argv, "hg:s:c:i:ntv", lopt, NULL)) != -1)
	{
		switch (c)
		{
			case 'h':
				display_usage(argv[0]);
				exit(0);
				break;
			case 'g':
				XParseGeometry(optarg, &win_x, &win_y,
					       NULL, NULL);
				has_geometry = TRUE;
				break;
			case 's':
				xmms_session = atoi(optarg);
				break;
			case 'c':
				xmms_cmd = g_strdup(optarg);
				break;
			case 'i':
				icon_name = g_strdup(optarg);
				break;
			case 'n':
				single_click = TRUE;
				break;
			case 't':
				song_title = TRUE;
				break;
			case 'v':
				printf("wmxmms %s\n", VERSION);
				exit(0);
				break;
		}
	}

	init();
	loop = g_main_loop_new(NULL, FALSE);
	g_main_loop_run(loop);
	g_main_loop_unref(loop);
	return 0;
}
