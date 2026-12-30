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
	gchar *serialize_error;
	gchar *sync_payload;
	gsize sync_length;
	guint64 sequence;
}
ConfigSnapshot;

void config_save_note_local(const gchar *section, const gchar *key);
gboolean config_save_note_update(const gchar *section, const gchar *key,
				 const gchar *value);
gboolean config_save_get_update(const gchar *section, const gchar *key,
				gchar **value);
void config_save_observe_order(const gchar *section, const gchar *key,
			       const ConfigEditOrder *order);
gboolean config_save_order_stale(const gchar *section, const gchar *key,
				 const ConfigEditOrder *order);
void config_save_note_startup_error(const gchar *error);
void config_snapshot_fill(ConfigFile *cfgfile, ConfigSnapshot *snapshot,
			  gboolean live);
void config_snapshot_free(gpointer data);
gchar *config_snapshot_serialize(gpointer data, gsize *length);
gboolean config_snapshot_post_write(gpointer data, const gchar *filename,
				    gpointer snapshot_data, gboolean ok,
				    gchar **error);
gchar *config_snapshot_error_detail(gpointer data);
void config_snapshot_record_reconciliation(const ConfigEqSnapshot *eq);
void config_reconciliation_apply(void);
void config_reconciliation_clear(void);

#endif
