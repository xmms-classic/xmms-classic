/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef XMMS_PREFS_PLUGIN_WATCH_H
#define XMMS_PREFS_PLUGIN_WATCH_H

#include <glib.h>

#include "libxmms/ctrlproto_subscription.h"

typedef struct PrefsPluginWatch PrefsPluginWatch;
typedef void (*PrefsPluginWatchStateFunc)(const XmmsCtrlPluginStateSnapshot *state,
					  gboolean resync, gpointer data);
typedef void (*PrefsPluginWatchModeFunc)(gboolean subscribed, gpointer data);

PrefsPluginWatch *prefs_plugin_watch_new(
	gint session, PrefsPluginWatchStateFunc state,
	PrefsPluginWatchModeFunc mode, gpointer data);
void prefs_plugin_watch_free(PrefsPluginWatch *watch);

#endif
