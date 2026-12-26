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

#include "dock.h"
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
	XMMS_TRACE_CALLBACK("dock.poll");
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

	XMMS_TRACE_WAIT("dock.ipc.is_running",
			running = xmms_remote_is_running(xmms_session));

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
			XMMS_TRACE_WAIT("dock.ipc.get_volume",
					xmms_remote_get_volume(xmms_session, &vl, &vr));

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

		XMMS_TRACE_WAIT("dock.ipc.is_playing",
				playing = xmms_remote_is_playing(xmms_session));
		if (!playing && seekslider_visible)
		{
			seekslider_visible = FALSE;
			seekslider_dragging = FALSE;
			seekslider_pos = -1;
			redraw_window();
		}
		else if (playing)
		{
			int len, p;
			XMMS_TRACE_WAIT("dock.ipc.get_playlist_pos",
					p = xmms_remote_get_playlist_pos(xmms_session));
			XMMS_TRACE_WAIT("dock.ipc.get_playlist_time",
					len = xmms_remote_get_playlist_time(xmms_session, p));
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
				XMMS_TRACE_WAIT("dock.ipc.get_output_time",
						pos = xmms_remote_get_output_time(xmms_session));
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
				XMMS_TRACE_WAIT("dock.ipc.playlist_clear",
						xmms_remote_playlist_clear(xmms_session));
				added = TRUE;
			}
			XMMS_TRACE_WAIT("dock.ipc.playlist_add_url_string",
					xmms_remote_playlist_add_url_string(xmms_session, uri));
			g_free(uri);
		}
	}
	else if (G_VALUE_HOLDS(value, G_TYPE_STRING))
	{
		char *text = (char *) g_value_get_string(value);

		if (text)
		{
			XMMS_TRACE_WAIT("dock.ipc.playlist_clear",
					xmms_remote_playlist_clear(xmms_session));
			XMMS_TRACE_WAIT("dock.ipc.playlist_add_url_string",
					xmms_remote_playlist_add_url_string(xmms_session, text));
			added = TRUE;
		}
	}

	if (added)
		XMMS_TRACE_WAIT("dock.ipc.play",
				xmms_remote_play(xmms_session));
	return added;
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
