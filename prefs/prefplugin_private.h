#ifndef XMMS_PREFPLUGIN_PRIVATE_H
#define XMMS_PREFPLUGIN_PRIVATE_H

#include "prefplugin.h"

struct PrefPluginPage
{
	const PrefPluginOps *ops;
	GtkWidget *frame;
	GtkWidget *scroller;
	GtkWidget *list;
	GtkWidget *dropdown;
	GtkWidget *configure;
	GtkWidget *about;
	GtkWidget *hint;
	GtkWidget *status;
	gint selected, baseline;
	gboolean updating, visible, poll_enabled, poll_in_flight;
	guint poll_interval_ms, poll_source;
	GCancellable *life_cancel;
	GCancellable *poll_cancel;
	void (*selection_changed)(PrefPluginPage *page, gpointer data);
	gpointer selection_data;
};

void prefplugin_page_update_status(PrefPluginPage *page);
void prefplugin_page_poll_stop(PrefPluginPage *page);
void prefplugin_page_start_reload(PrefPluginPage *page);
void prefplugin_page_start_set_enabled(PrefPluginPage *page, gint index,
				       gboolean enabled);
void prefplugin_page_start_configure(PrefPluginPage *page, gint index);
void prefplugin_page_start_about(PrefPluginPage *page, gint index);

#endif
