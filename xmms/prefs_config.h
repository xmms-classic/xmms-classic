#ifndef XMMS_PREFS_CONFIG_H
#define XMMS_PREFS_CONFIG_H

#include <glib.h>

#define XMMS_SNAP_MIN 0
#define XMMS_SNAP_MAX 1000
#define XMMS_PAUSE_MIN 0
#define XMMS_PAUSE_MAX 1000
#define XMMS_MOUSE_MIN 1
#define XMMS_MOUSE_MAX 100

gboolean prefs_config_known(const gchar *section, const gchar *key);
gboolean prefs_config_get(const gchar *section, const gchar *key,
			  gchar **value);
gboolean prefs_config_set(const gchar *section, const gchar *key,
			  const gchar *value);
void prefs_config_flush(void);

#endif
