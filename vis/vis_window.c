#include "vis_window.h"

#include <epoxy/gl.h>

#include "libxmms/trace.h"
#include "vis_gl.h"
#include "vis_keep_awake.h"
#include "vis_window_icon.h"

struct VisWindow
{
	GtkWidget *window;
	GtkWidget *area;
	GtkWidget *picture;
	GtkWidget *content;
	GMainLoop *loop;
	gchar *icon_path;
	guint width;
	guint height;
	gboolean use_gl;
	gboolean in_render;
	gboolean mapped;
	gboolean suspended;
	gboolean visible;
	gboolean keep_awake_requested;
	gboolean (*render_cb)(gpointer data);
	gpointer render_data;
	void (*visible_cb)(gpointer data, gboolean mapped);
	gpointer visible_data;
	VisGlBuffer gl;
	VisKeepAwake *keep_awake;
};

static void install_background(void)
{
	GtkCssProvider *provider = gtk_css_provider_new();

#if GTK_MAJOR_VERSION > 4 || \
	(GTK_MAJOR_VERSION == 4 && GTK_MINOR_VERSION >= 12)
	gtk_css_provider_load_from_string(provider,
					  "picture { background-color: black; }"
					  "glarea { background-color: black; }");
#else
	gtk_css_provider_load_from_data(provider,
					"picture { background-color: black; }"
					"glarea { background-color: black; }",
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

static void update_keep_awake(VisWindow *window)
{
	gboolean active = window->keep_awake_requested && window->window &&
			  gtk_window_is_fullscreen(
				  GTK_WINDOW(window->window));

	vis_keep_awake_set_active(window->keep_awake, active);
}

static void fullscreen_changed(GObject *object, GParamSpec *pspec,
			       gpointer data)
{
	VisWindow *window = data;

	(void) object;
	(void) pspec;
	update_keep_awake(window);
	if (xmms_trace_enabled() && window->window)
	{
		gchar detail[32];

		g_snprintf(detail, sizeof (detail), "state=%d",
			   gtk_window_is_fullscreen(
				   GTK_WINDOW(window->window)));
		xmms_trace_stage("vis.fullscreen", detail);
	}
}


static void update_window_visibility(VisWindow *window)
{
	gboolean visible = window->mapped && !window->suspended;

	if (visible == window->visible)
		return;
	window->visible = visible;
	xmms_trace_stage(visible ? "vis.window-mapped" :
			 "vis.window-unmapped", NULL);
	if (window->visible_cb)
		window->visible_cb(window->visible_data, visible);
}

static void window_mapped(GtkWidget *widget, gpointer data)
{
	VisWindow *window = data;

	(void) widget;
	window->mapped = TRUE;
	update_window_visibility(window);
}

static void window_unmapped(GtkWidget *widget, gpointer data)
{
	VisWindow *window = data;

	(void) widget;
	window->mapped = FALSE;
	update_window_visibility(window);
}

#if GTK_MAJOR_VERSION > 4 || \
	(GTK_MAJOR_VERSION == 4 && GTK_MINOR_VERSION >= 12)
static void window_suspended_changed(GObject *object, GParamSpec *pspec,
				     gpointer data)
{
	VisWindow *window = data;

	(void) pspec;
	window->suspended = gtk_window_is_suspended(GTK_WINDOW(object));
	update_window_visibility(window);
}
#endif

static gboolean key_pressed(GtkEventControllerKey *controller, guint keyval,
			    guint keycode, GdkModifierType state, gpointer data)
{
	VisWindow *window = data;
	GtkWindow *gtk_window = GTK_WINDOW(window->window);
	gboolean fullscreen = gtk_window_is_fullscreen(gtk_window);
	GdkModifierType modifiers =
		state & gtk_accelerator_get_default_mod_mask();
	gboolean toggle = keyval == GDK_KEY_F11 ||
			  ((keyval == GDK_KEY_Return ||
			    keyval == GDK_KEY_KP_Enter) &&
			   modifiers == GDK_ALT_MASK);

	(void) controller;
	(void) keycode;
	if (keyval == GDK_KEY_Escape)
	{
		if (!fullscreen)
			return FALSE;
		gtk_window_unfullscreen(gtk_window);
		return TRUE;
	}
	if (!toggle)
		return FALSE;
	if (xmms_trace_enabled())
		xmms_trace_stage("vis.fullscreen",
				 fullscreen ? "requested=off"
					    : "requested=on");
	if (fullscreen)
		gtk_window_unfullscreen(gtk_window);
	else
		gtk_window_fullscreen(gtk_window);
	return TRUE;
}

static gboolean gl_render(GtkGLArea *area, GdkGLContext *context,
			  gpointer data)
{
	VisWindow *window = data;
	gboolean direct;

	(void) area;
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE);
	glDisable(GL_BLEND);
	glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	window->in_render = TRUE;
	direct = window->render_cb ? window->render_cb(window->render_data)
				   : FALSE;
	window->in_render = FALSE;
	if (!direct)
		vis_gl_draw(&window->gl, context);
	return TRUE;
}

static void gl_realize(GtkGLArea *area, gpointer data)
{
	VisWindow *window = data;

	(void) area;
	vis_gl_forget_context(&window->gl);
}

static void gl_unrealize(GtkGLArea *area, gpointer data)
{
	VisWindow *window = data;

	(void) area;
	if (!window->area || !vis_gl_realized(&window->gl))
		return;
	gtk_gl_area_make_current(GTK_GL_AREA(window->area));
	vis_gl_unrealize(&window->gl);
}

VisWindow *vis_window_new(GMainLoop *loop, const gchar *title,
			  guint width, guint height)
{
	VisWindow *window = g_new0(VisWindow, 1);
	GtkEventController *keys;

	window->loop = loop;
	window->width = width ? width : 320;
	window->height = height ? height : 240;
	window->keep_awake = vis_keep_awake_new();
	window->window = gtk_window_new();
#if GTK_MAJOR_VERSION > 4 || \
	(GTK_MAJOR_VERSION == 4 && GTK_MINOR_VERSION >= 12)
	window->suspended = gtk_window_is_suspended(GTK_WINDOW(window->window));
#endif
	window->area = gtk_gl_area_new();
	gtk_gl_area_set_has_depth_buffer(GTK_GL_AREA(window->area), TRUE);
	window->content = window->area;
	gtk_window_set_title(GTK_WINDOW(window->window), title ? title : "XMMS");
	gtk_window_set_default_size(GTK_WINDOW(window->window), window->width,
				    window->height);
	gtk_window_set_child(GTK_WINDOW(window->window), window->area);
	g_signal_connect(window->area, "render", G_CALLBACK(gl_render), window);
	g_signal_connect(window->area, "realize", G_CALLBACK(gl_realize),
			 window);
	g_signal_connect(window->area, "unrealize", G_CALLBACK(gl_unrealize),
			 window);
	g_signal_connect(window->window, "close-request",
			 G_CALLBACK(close_requested), loop);
	g_signal_connect(window->window, "map", G_CALLBACK(window_mapped),
			 window);
	g_signal_connect(window->window, "unmap",
			 G_CALLBACK(window_unmapped), window);
	g_signal_connect(window->window, "notify::fullscreened",
			 G_CALLBACK(fullscreen_changed), window);
#if GTK_MAJOR_VERSION > 4 || \
	(GTK_MAJOR_VERSION == 4 && GTK_MINOR_VERSION >= 12)
	g_signal_connect(window->window, "notify::suspended",
			 G_CALLBACK(window_suspended_changed), window);
#endif
	keys = gtk_event_controller_key_new();
	g_signal_connect(keys, "key-pressed", G_CALLBACK(key_pressed), window);
	gtk_widget_add_controller(window->window, keys);
	install_background();
	return window;
}

static void create_picture(VisWindow *window)
{
	window->picture = gtk_picture_new();
	gtk_picture_set_can_shrink(GTK_PICTURE(window->picture), TRUE);
	gtk_picture_set_content_fit(GTK_PICTURE(window->picture),
				    GTK_CONTENT_FIT_FILL);
	window->content = window->picture;
	gtk_window_set_child(GTK_WINDOW(window->window), window->picture);
	window->area = NULL;
}

void vis_window_set_icon(VisWindow *window, const gchar *app_id,
			 const gchar *icon_path)
{
	if (!window)
		return;
	g_free(window->icon_path);
	window->icon_path = g_strdup(icon_path);
	if (app_id && *app_id)
		gtk_window_set_icon_name(GTK_WINDOW(window->window), app_id);
}

void vis_window_show(VisWindow *window)
{
	GdkGLContext *context;
	const gchar *disable_gl;
	gboolean gl_disabled;

	if (!window)
		return;
	gtk_widget_realize(window->window);
	vis_window_icon_apply(window->window, window->icon_path);
	if (window->area)
		gtk_widget_realize(window->area);
	context = window->area
		? gtk_gl_area_get_context(GTK_GL_AREA(window->area))
		: NULL;
	disable_gl = g_getenv("XMMS_VIS_DISABLE_GL");
	gl_disabled = disable_gl && *disable_gl &&
		g_strcmp0(disable_gl, "0") != 0;
	if (gl_disabled || !context ||
	    gtk_gl_area_get_error(GTK_GL_AREA(window->area)) != NULL)
	{
		create_picture(window);
		window->use_gl = FALSE;
	}
	else
	{
		window->use_gl = TRUE;
	}
	gtk_window_present(GTK_WINDOW(window->window));
}

void vis_window_present(VisWindow *window)
{
	if (!window || !window->window)
		return;
	gtk_window_unminimize(GTK_WINDOW(window->window));
	gtk_window_present(GTK_WINDOW(window->window));
}

void vis_window_free(VisWindow *window)
{
	if (!window)
		return;
	if (window->window)
		gtk_window_destroy(GTK_WINDOW(window->window));
	vis_keep_awake_free(window->keep_awake);
	vis_gl_clear(&window->gl);
	g_free(window->icon_path);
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
	current_width = window->content
		? gtk_widget_get_width(window->content) : 0;
	current_height = window->content
		? gtk_widget_get_height(window->content) : 0;
	*width = current_width ? current_width : window->width;
	*height = current_height ? current_height : window->height;
}

guint vis_window_add_tick(VisWindow *window, GtkTickCallback callback,
			  gpointer data, GDestroyNotify destroy)
{
	if (!window || !window->content)
		return 0;
	return gtk_widget_add_tick_callback(window->content, callback, data,
					    destroy);
}

void vis_window_remove_tick(VisWindow *window, guint id)
{
	if (window && window->content && id)
		gtk_widget_remove_tick_callback(window->content, id);
}

void vis_window_clear(VisWindow *window)
{
	if (!window)
		return;
	if (window->use_gl)
	{
		vis_gl_clear(&window->gl);
		if (!window->in_render)
			vis_window_request_render(window);
		return;
	}
	if (window->picture)
		gtk_picture_set_paintable(GTK_PICTURE(window->picture), NULL);
}

gboolean vis_window_present_rgba(gpointer user_data, const guint8 *pixels,
				 guint width, guint height, guint stride)
{
	VisWindow *window = user_data;

	if (!window || !pixels || width == 0 || height == 0 ||
	    stride < width * 4)
		return FALSE;
	if (window->use_gl)
	{
		vis_gl_upload(&window->gl, pixels, width, height, stride);
		if (!window->in_render)
			vis_window_request_render(window);
		return TRUE;
	}
	else
	{
		GdkTexture *texture;
		GBytes *bytes;

		if (!window->picture)
			return FALSE;
		gint64 start = xmms_trace_enabled() ? g_get_monotonic_time() : 0;
		bytes = g_bytes_new(pixels, (gsize) stride * height);
		texture = gdk_memory_texture_new((int) width, (int) height,
						 GDK_MEMORY_R8G8B8A8, bytes,
						 stride);
		g_bytes_unref(bytes);
		if (!texture)
			return FALSE;
		gtk_picture_set_paintable(GTK_PICTURE(window->picture),
					  GDK_PAINTABLE(texture));
		g_object_unref(texture);
		if (xmms_trace_enabled())
		{
			gchar detail[64];

			g_snprintf(detail, sizeof (detail),
				   "waited_us=%" G_GINT64_FORMAT,
				   g_get_monotonic_time() - start);
			xmms_trace_stage("vis.texture", detail);
		}
		return TRUE;
	}
}

gboolean vis_window_has_gl(VisWindow *window)
{
	return window && window->use_gl && window->area &&
	       gtk_gl_area_get_context(GTK_GL_AREA(window->area)) != NULL &&
	       gtk_gl_area_get_error(GTK_GL_AREA(window->area)) == NULL;
}

gboolean vis_window_make_gl_current(VisWindow *window)
{
	if (!vis_window_has_gl(window))
		return FALSE;
	gtk_gl_area_make_current(GTK_GL_AREA(window->area));
	return TRUE;
}

void vis_window_set_renderer(VisWindow *window,
			     gboolean (*render)(gpointer data), gpointer data)
{
	if (!window)
		return;
	window->render_cb = render;
	window->render_data = data;
}

void vis_window_set_visible_callback(VisWindow *window,
				     void (*callback)(gpointer data,
						      gboolean mapped),
				     gpointer data)
{
	if (!window)
		return;
	window->visible_cb = callback;
	window->visible_data = data;
	if (callback)
		callback(data, window->visible);
}

void vis_window_request_render(VisWindow *window)
{
	if (!window || !window->use_gl || !window->area)
		return;
	gtk_gl_area_queue_render(GTK_GL_AREA(window->area));
}

void vis_window_request_keep_awake(VisWindow *window, gboolean enabled)
{
	if (!window)
		return;
	window->keep_awake_requested = enabled;
	update_keep_awake(window);
}

void vis_window_trace_size(VisWindow *window)
{
	static guint last_width, last_height;
	guint width, height;
	gchar detail[64];

	vis_window_get_size(window, &width, &height);
	if (width == last_width && height == last_height)
		return;
	last_width = width;
	last_height = height;
	g_snprintf(detail, sizeof (detail), "width=%u height=%u", width, height);
	xmms_trace_stage("vis.resize", detail);
}
