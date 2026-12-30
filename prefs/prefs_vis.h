#ifndef XMMS_PREFS_VIS_H
#define XMMS_PREFS_VIS_H

#include "prefplugin.h"

typedef struct PrefsVisPage PrefsVisPage;

PrefsVisPage *prefs_vis_page_new(const PrefPluginOps *vis_ops,
				 const PrefPluginOps *client_ops);
GtkWidget *prefs_vis_page_widget(PrefsVisPage *page);
void prefs_vis_page_set_visible(PrefsVisPage *page, gboolean visible);
void prefs_vis_page_set_poll_enabled(PrefsVisPage *page, gboolean enabled);
void prefs_vis_page_refresh(PrefsVisPage *page);

#endif
