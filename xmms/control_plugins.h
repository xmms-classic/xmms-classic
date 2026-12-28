#ifndef XMMS_CONTROL_PLUGINS_H
#define XMMS_CONTROL_PLUGINS_H

#include "control_server.h"

GPtrArray *core_plugin_list(gpointer data, guint16 category);
gboolean core_plugin_set_enabled(gpointer data, guint16 category,
				 const gchar *identity, gboolean enabled);
gboolean core_plugin_configure(gpointer data, guint16 category,
			       const gchar *identity);
gboolean core_plugin_about(gpointer data, guint16 category,
			   const gchar *identity);
gboolean core_select_output(gpointer data, const gchar *identity);

#endif
