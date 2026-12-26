#ifndef XMMS_PREFS_PLUGIN_H
#define XMMS_PREFS_PLUGIN_H

#include "prefs_client.h"
#include "prefplugin.h"

void prefs_plugin_init_async(PrefsClient *client, GCancellable *cancellable,
			     PrefsClientResultFunc callback, gpointer data);
const PrefPluginOps *prefs_plugin_ops(PrefPluginKind kind);

#endif
