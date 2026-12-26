#ifndef XMMS_PREFS_OPTIONS_PRIVATE_H
#define XMMS_PREFS_OPTIONS_PRIVATE_H

#include <gtk/gtk.h>

#include "prefs_client.h"
#include "prefs_options.h"

struct option_info
{
	GtkWidget *button;
	const gchar *key;
};

struct PrefsOptions
{
	PrefsClient *client;
	GtkWidget *options_page;
	GtkWidget *fonts_page;
	GtkWidget *title_page;
	GtkWidget *snap_entry;
	GtkWidget *pause_entry;
	GtkWidget *mouse_spin;
	GtkWidget *playlist_font_entry;
	GtkWidget *mainwin_font_entry;
	GtkWidget *title_entry;
	GList *option_list;
	gboolean is_opening;
};

#endif
