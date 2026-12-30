#ifndef XMMS_PREFS_PLUGIN_H
#define XMMS_PREFS_PLUGIN_H

#include "prefs_client.h"
#include "prefplugin.h"
#include "libxmms/ctrlproto_subscription.h"

void prefs_plugin_init_async(PrefsClient *client, GCancellable *cancellable,
			     PrefsClientResultFunc callback, gpointer data);
gboolean prefs_plugin_apply_state(const XmmsCtrlPluginStateSnapshot *state);
const PrefPluginOps *prefs_plugin_ops(PrefPluginKind kind);

#endif
