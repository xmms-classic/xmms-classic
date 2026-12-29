#ifndef XMMS_PREFS_CONFIG_H
#define XMMS_PREFS_CONFIG_H

#include <glib.h>

#define XMMS_SNAP_MIN 0
#define XMMS_SNAP_MAX 1000
#define XMMS_PAUSE_MIN 0
#define XMMS_PAUSE_MAX 1000
#define XMMS_MOUSE_MIN 1
#define XMMS_MOUSE_MAX 100
#define XMMS_CONFIG_APPLY_MAX 64u
#define XMMS_CONFIG_APPLY_OK 0u
#define XMMS_CONFIG_APPLY_CONFLICT 1u

typedef struct
{
	const gchar *section;
	const gchar *key;
	const gchar *baseline;
	const gchar *value;
}
PrefsConfigEdit;

gboolean prefs_config_known(const gchar *section, const gchar *key);
gboolean prefs_config_get(const gchar *section, const gchar *key,
			  gchar **value);
gboolean prefs_config_set(const gchar *section, const gchar *key,
			  const gchar *value);
gboolean prefs_config_apply(const PrefsConfigEdit *edits, guint n_edits,
			    guint8 *statuses);
gboolean prefs_config_sync_value(const gchar *section, const gchar *key,
				 const gchar *value);
void prefs_config_save_baseline(void);
void prefs_config_flush(void);

#endif
