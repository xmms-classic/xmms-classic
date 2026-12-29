#ifndef XMMS_PREFS_WINDOW_H
#define XMMS_PREFS_WINDOW_H

#include <gtk/gtk.h>

#include "prefs_client.h"

typedef struct PrefsWindow PrefsWindow;

PrefsWindow *prefs_window_new(PrefsClient *client);
void prefs_window_load_async(PrefsWindow *window,
			     PrefsClientResultFunc callback, gpointer data);
GtkWidget *prefs_window_widget(PrefsWindow *window);
void prefs_window_show_vis_page(PrefsWindow *window);
void prefs_window_show_about_page(PrefsWindow *window);
void prefs_window_show_page(PrefsWindow *window, const gchar *page);

#endif
