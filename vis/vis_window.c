#include "vis_window.h"

#include <string.h>

struct VisWindow
{
	GtkWidget *window;
	GtkWidget *area;
	GMainLoop *loop;
	cairo_surface_t *surface;
	guint width;
	guint height;
	guint surface_width;
	guint surface_height;
};

static void draw_frame(GtkDrawingArea *area, cairo_t *cr, int width,
		       int height, gpointer data)
{
	VisWindow *window = data;

	(void) area;
	cairo_set_source_rgb(cr, 0.0, 0.0, 0.0);
	cairo_paint(cr);
	if (!window->surface || window->surface_width == 0 ||
	    window->surface_height == 0)
		return;
	cairo_save(cr);
	cairo_scale(cr, (double) width / window->surface_width,
		    (double) height / window->surface_height);
	{
		cairo_pattern_t *pattern =
			cairo_pattern_create_for_surface(window->surface);

		cairo_pattern_set_filter(pattern, CAIRO_FILTER_NEAREST);
		cairo_set_source(cr, pattern);
		cairo_paint(cr);
		cairo_pattern_destroy(pattern);
	}
	cairo_restore(cr);
}

static gboolean close_requested(GtkWindow *widget, gpointer data)
{
	(void) widget;
	g_main_loop_quit(data);
	return TRUE;
}

static gboolean key_pressed(GtkEventControllerKey *controller, guint keyval,
			    guint keycode, GdkModifierType state, gpointer data)
{
	VisWindow *window = data;
	GtkWindow *gtk_window = GTK_WINDOW(window->window);
	gboolean fullscreen = gtk_window_is_fullscreen(gtk_window);

	(void) controller;
	(void) keycode;
	(void) state;
	if (keyval != GDK_KEY_F11 && keyval != GDK_KEY_Escape)
		return FALSE;
	if (keyval == GDK_KEY_Escape && !fullscreen)
		return FALSE;
	if (fullscreen)
		gtk_window_unfullscreen(gtk_window);
	else
		gtk_window_fullscreen(gtk_window);
	return TRUE;
}

VisWindow *vis_window_new(GMainLoop *loop, const gchar *title,
			  guint width, guint height)
{
	VisWindow *window = g_new0(VisWindow, 1);
	GtkEventController *keys;

	window->loop = loop;
	window->width = width ? width : 320;
	window->height = height ? height : 240;
	window->window = gtk_window_new();
	window->area = gtk_drawing_area_new();
	gtk_window_set_title(GTK_WINDOW(window->window), title ? title : "XMMS");
	gtk_window_set_default_size(GTK_WINDOW(window->window), window->width,
				    window->height);
	gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(window->area),
				       draw_frame, window, NULL);
	gtk_window_set_child(GTK_WINDOW(window->window), window->area);
	g_signal_connect(window->window, "close-request",
			 G_CALLBACK(close_requested), loop);
	keys = gtk_event_controller_key_new();
	g_signal_connect(keys, "key-pressed", G_CALLBACK(key_pressed), window);
	gtk_widget_add_controller(window->window, keys);
	return window;
}

void vis_window_show(VisWindow *window)
{
	if (!window)
		return;
	gtk_widget_realize(window->window);
	gtk_window_present(GTK_WINDOW(window->window));
}

void vis_window_free(VisWindow *window)
{
	if (!window)
		return;
	if (window->surface)
		cairo_surface_destroy(window->surface);
	if (window->window)
		gtk_window_destroy(GTK_WINDOW(window->window));
	g_free(window);
}

guint vis_window_width(VisWindow *window)
{
	return window ? window->width : 0;
}

guint vis_window_height(VisWindow *window)
{
	return window ? window->height : 0;
}

guint vis_window_add_tick(VisWindow *window, GtkTickCallback callback,
			  gpointer data, GDestroyNotify destroy)
{
	if (!window)
		return 0;
	return gtk_widget_add_tick_callback(window->area, callback, data,
					    destroy);
}

void vis_window_remove_tick(VisWindow *window, guint id)
{
	if (window && id)
		gtk_widget_remove_tick_callback(window->area, id);
}

void vis_window_clear(VisWindow *window)
{
	if (!window)
		return;
	if (window->surface)
	{
		cairo_surface_destroy(window->surface);
		window->surface = NULL;
	}
	gtk_widget_queue_draw(window->area);
}

gboolean vis_window_present_rgba(gpointer user_data, const guint8 *pixels,
				 guint width, guint height, guint stride)
{
	VisWindow *window = user_data;
	cairo_surface_t *surface;
	guint32 *destination;
	guint32 destination_stride;
	guint x;
	guint y;

	if (!window || !pixels || width == 0 || height == 0 ||
	    stride < width * 4)
		return FALSE;
	surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, width, height);
	if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS)
	{
		cairo_surface_destroy(surface);
		return FALSE;
	}
	destination = (guint32 *) cairo_image_surface_get_data(surface);
	destination_stride = cairo_image_surface_get_stride(surface) / 4;
	for (y = 0; y < height; y++)
	{
		const guint8 *source = pixels + y * stride;

		for (x = 0; x < width; x++)
		{
			guint8 red = source[x * 4];
			guint8 green = source[x * 4 + 1];
			guint8 blue = source[x * 4 + 2];
			guint8 alpha = source[x * 4 + 3];
			guint8 premultiplied_red =
				(guint8) ((red * alpha + 127) / 255);
			guint8 premultiplied_green =
				(guint8) ((green * alpha + 127) / 255);
			guint8 premultiplied_blue =
				(guint8) ((blue * alpha + 127) / 255);

			destination[y * destination_stride + x] =
				((guint32) alpha << 24) |
				((guint32) premultiplied_red << 16) |
				((guint32) premultiplied_green << 8) |
				premultiplied_blue;
		}
	}
	cairo_surface_mark_dirty(surface);
	if (window->surface)
		cairo_surface_destroy(window->surface);
	window->surface = surface;
	window->surface_width = width;
	window->surface_height = height;
	gtk_widget_queue_draw(window->area);
	return TRUE;
}
