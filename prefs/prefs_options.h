#ifndef XMMS_PREFS_OPTIONS_H
#define XMMS_PREFS_OPTIONS_H

#include <gtk/gtk.h>

#include "prefs_client.h"

typedef struct PrefsOptions PrefsOptions;

PrefsOptions *prefs_options_new(PrefsClient *client);
GtkWidget *prefs_options_options_page(PrefsOptions *options);
GtkWidget *prefs_options_fonts_page(PrefsOptions *options);
GtkWidget *prefs_options_title_page(PrefsOptions *options);
gboolean prefs_options_read(PrefsOptions *options);
gboolean prefs_options_write(PrefsOptions *options);

#endif
