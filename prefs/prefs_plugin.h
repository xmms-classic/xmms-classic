#ifndef XMMS_PREFS_PLUGIN_H
#define XMMS_PREFS_PLUGIN_H

#include "prefs_client.h"
#include "prefplugin.h"

gboolean prefs_plugin_init(PrefsClient *client);
gboolean prefs_plugin_refresh(PrefPluginKind kind);
const PrefPluginOps *prefs_plugin_ops(PrefPluginKind kind);

#endif
