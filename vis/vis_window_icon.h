#ifndef VIS_WINDOW_ICON_H
#define VIS_WINDOW_ICON_H

#include <gtk/gtk.h>

void vis_window_icon_apply(GtkWidget *window, const gchar *icon_path);
void vis_window_icon_ensure_launcher(const gchar *app_id, const gchar *name,
				     const gchar *description,
				     const gchar *icon_path);

#endif
