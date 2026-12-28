#ifndef XMMS_PREFS_EQUALIZER_H
#define XMMS_PREFS_EQUALIZER_H

#include <gtk/gtk.h>

#include "prefs_client.h"

typedef struct PrefsEqualizer PrefsEqualizer;

PrefsEqualizer *prefs_equalizer_new(PrefsClient *client);
GtkWidget *prefs_equalizer_page(PrefsEqualizer *equalizer);
void prefs_equalizer_read_async(PrefsEqualizer *equalizer,
				GCancellable *cancellable,
				PrefsClientResultFunc callback, gpointer data);
void prefs_equalizer_collect_keys(PrefsEqualizer *equalizer, GPtrArray *keys);
void prefs_equalizer_apply_snapshot(PrefsEqualizer *equalizer,
				    GHashTable *values);
void prefs_equalizer_write_async(PrefsEqualizer *equalizer,
				 GCancellable *cancellable,
				 PrefsClientResultFunc callback,
				 gpointer data);

#endif
