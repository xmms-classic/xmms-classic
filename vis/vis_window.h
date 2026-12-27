#ifndef VIS_WINDOW_H
#define VIS_WINDOW_H

#include <gtk/gtk.h>

typedef struct VisWindow VisWindow;

VisWindow *vis_window_new(GMainLoop *loop, const gchar *title,
			  guint width, guint height);
void vis_window_set_icon(VisWindow *window, const gchar *app_id,
			 const gchar *icon_path);
void vis_window_style_install(void);
void vis_window_show(VisWindow *window);
void vis_window_present(VisWindow *window);
void vis_window_free(VisWindow *window);

guint vis_window_width(VisWindow *window);
guint vis_window_height(VisWindow *window);
void vis_window_trace_size(VisWindow *window);
void vis_window_get_size(VisWindow *window, guint *width, guint *height);

guint vis_window_add_tick(VisWindow *window, GtkTickCallback callback,
			  gpointer data, GDestroyNotify destroy);
void vis_window_remove_tick(VisWindow *window, guint id);

void vis_window_clear(VisWindow *window);
gboolean vis_window_present_rgba(gpointer user_data, const guint8 *pixels,
				 guint width, guint height, guint stride);

gboolean vis_window_has_gl(VisWindow *window);
gboolean vis_window_make_gl_current(VisWindow *window);
void vis_window_set_renderer(VisWindow *window,
			     gboolean (*render)(gpointer data), gpointer data);
void vis_window_set_visible_callback(VisWindow *window,
				     void (*callback)(gpointer data,
						      gboolean mapped),
				     gpointer data);
void vis_window_request_render(VisWindow *window);
void vis_window_request_keep_awake(VisWindow *window, gboolean enabled);

#endif
