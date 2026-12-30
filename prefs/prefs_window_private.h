#ifndef XMMS_PREFS_WINDOW_PRIVATE_H
#define XMMS_PREFS_WINDOW_PRIVATE_H

#include "prefs_window.h"

#include "prefs_equalizer.h"
#include "prefs_options.h"
#include "prefs_plugin.h"
#include "prefs_plugin_watch.h"
#include "prefs_vis.h"
#include "prefplugin.h"

struct PrefsWindow
{
	PrefsClient *client;
	GtkWidget *window;
	GtkWidget *stack;
	GtkWidget *sidebar;
	GtkWidget *ok;
	GtkWidget *apply;
	PrefPluginPage *input_page;
	PrefPluginPage *effect_page;
	PrefPluginPage *general_page;
	PrefPluginPage *output_page;
	PrefsVisPage *vis_page;
	PrefsOptions *options;
	PrefsEqualizer *equalizer;
	PrefsPluginWatch *plugin_watch;
	GCancellable *load_cancel;
	GCancellable *apply_cancel;
	gboolean loading;
	gboolean loaded;
	gboolean applying;
	gboolean plugin_watch_subscribed;
	gboolean destroyed;
};

void prefs_window_show_error(const gchar *heading, const GError *error);
void prefs_window_set_content_sensitive(PrefsWindow *window,
					gboolean sensitive);
void prefs_window_start_apply(PrefsWindow *window, gboolean close_after);

#endif
