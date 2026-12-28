#ifndef XMMS_PREFS_OPTIONS_H
#define XMMS_PREFS_OPTIONS_H

#include <gtk/gtk.h>

#include "prefs_client.h"

typedef struct PrefsOptions PrefsOptions;

PrefsOptions *prefs_options_new(PrefsClient *client);
GtkWidget *prefs_options_options_page(PrefsOptions *options);
GtkWidget *prefs_options_fonts_page(PrefsOptions *options);
GtkWidget *prefs_options_title_page(PrefsOptions *options);
void prefs_options_read_async(PrefsOptions *options, GCancellable *cancellable,
			      PrefsClientResultFunc callback, gpointer data);
void prefs_options_collect_keys(PrefsOptions *options, GPtrArray *keys);
void prefs_options_set_opening(PrefsOptions *options, gboolean opening);
gboolean prefs_options_apply_snapshot(PrefsOptions *options,
				      GHashTable *values, GError **error);
void prefs_options_collect_changes(PrefsOptions *options,
				   GPtrArray *changes);
gboolean prefs_options_apply_conflicts(PrefsOptions *options,
				       GPtrArray *results);

#endif
