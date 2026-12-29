#ifndef XMMS_CONFIG_SAVE_H
#define XMMS_CONFIG_SAVE_H

#include <glib.h>

#include "libxmms/configfile.h"
#include "config_eq.h"
#include "config_merge.h"

typedef struct
{
	gchar *filename;
	ConfigFile *cfgfile;
	GPtrArray *removals;
	ConfigEqSnapshot eq;
	ConfigMergePlan *plan;
	ConfigMergeResult *result;
	gchar *sync_payload;
	gsize sync_length;
}
ConfigSnapshot;

typedef struct
{
	gchar *message;
	gboolean eq;
	gfloat preamp;
	gfloat bands[CONFIG_EQ_BANDS];
}
ConfigConflictNotice;

void config_save_note_local(const gchar *section, const gchar *key);
gchar **config_save_take_conflicts(void);
gboolean config_save_has_conflicts(void);
void config_snapshot_fill(ConfigFile *cfgfile, ConfigSnapshot *snapshot,
			  gboolean live);
void config_snapshot_free(gpointer data);
gchar *config_snapshot_serialize(gpointer data, gsize *length);
gboolean config_snapshot_post_write(gpointer data, const gchar *filename,
				    gpointer snapshot_data, gboolean ok,
				    gchar **error);
gchar *config_snapshot_error_detail(gpointer data);
void config_snapshot_record_conflicts(const ConfigMergeResult *result,
				      const ConfigEqSnapshot *eq);
GPtrArray *config_conflicts_take_messages(void);
gboolean config_conflicts_pending(void);

#endif
