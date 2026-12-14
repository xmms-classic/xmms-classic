#include "vis_window.h"

struct VisWindow
{
	GtkWidget *window;
	GtkWidget *picture;
	GMainLoop *loop;
	guint width;
	guint height;
};

static void install_background(void)
{
	GtkCssProvider *provider = gtk_css_provider_new();

#if GTK_MAJOR_VERSION > 4 || \
	(GTK_MAJOR_VERSION == 4 && GTK_MINOR_VERSION >= 12)
	gtk_css_provider_load_from_string(provider,
					  "picture { background-color: black; }");
#else
	gtk_css_provider_load_from_data(provider,
					"picture { background-color: black; }",
					-1);
#endif
	gtk_style_context_add_provider_for_display(
		gdk_display_get_default(), GTK_STYLE_PROVIDER(provider),
		GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
	g_object_unref(provider);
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
	window->picture = gtk_picture_new();
	gtk_window_set_title(GTK_WINDOW(window->window), title ? title : "XMMS Classic");
	gtk_window_set_default_size(GTK_WINDOW(window->window), window->width,
				    window->height);
	gtk_picture_set_can_shrink(GTK_PICTURE(window->picture), TRUE);
	gtk_picture_set_content_fit(GTK_PICTURE(window->picture),
				    GTK_CONTENT_FIT_FILL);
	gtk_window_set_child(GTK_WINDOW(window->window), window->picture);
	g_signal_connect(window->window, "close-request",
			 G_CALLBACK(close_requested), loop);
	keys = gtk_event_controller_key_new();
	g_signal_connect(keys, "key-pressed", G_CALLBACK(key_pressed), window);
	gtk_widget_add_controller(window->window, keys);
	install_background();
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

void vis_window_get_size(VisWindow *window, guint *width, guint *height)
{
	guint current_width;
	guint current_height;

	if (!window || !width || !height)
		return;
	current_width = gtk_widget_get_width(window->picture);
	current_height = gtk_widget_get_height(window->picture);
	*width = current_width ? current_width : window->width;
	*height = current_height ? current_height : window->height;
}

guint vis_window_add_tick(VisWindow *window, GtkTickCallback callback,
			  gpointer data, GDestroyNotify destroy)
{
	if (!window)
		return 0;
	return gtk_widget_add_tick_callback(window->picture, callback, data,
					    destroy);
}

void vis_window_remove_tick(VisWindow *window, guint id)
{
	if (window && id)
		gtk_widget_remove_tick_callback(window->picture, id);
}

void vis_window_clear(VisWindow *window)
{
	if (!window)
		return;
	gtk_picture_set_paintable(GTK_PICTURE(window->picture), NULL);
}

gboolean vis_window_present_rgba(gpointer user_data, const guint8 *pixels,
				 guint width, guint height, guint stride)
{
	VisWindow *window = user_data;
	GdkTexture *texture;
	GBytes *bytes;

	if (!window || !pixels || width == 0 || height == 0 ||
	    stride < width * 4)
		return FALSE;
	bytes = g_bytes_new(pixels, (gsize) stride * height);
	texture = gdk_memory_texture_new((int) width, (int) height,
					 GDK_MEMORY_R8G8B8A8, bytes, stride);
	g_bytes_unref(bytes);
	if (!texture)
		return FALSE;
	gtk_picture_set_paintable(GTK_PICTURE(window->picture),
				  GDK_PAINTABLE(texture));
	g_object_unref(texture);
	return TRUE;
}
