#ifndef XMMS_CONFIG_MERGE_H
#define XMMS_CONFIG_MERGE_H

#include <glib.h>

#include "libxmms/configfile.h"
#include "config_order.h"

typedef struct
{
	gchar *section;
	gchar *key;
}
ConfigMergeKey;

typedef struct
{
	gchar *section;
	gchar *key;
	gchar *baseline;
	gchar *desired;
	gboolean dirty;
	gboolean derived;
	ConfigEditOrder *order;
}
ConfigMergeChange;

typedef struct
{
	gchar *section;
	gchar *key;
	gchar *value;
}
ConfigMergeUpdate;

typedef struct ConfigMergeState ConfigMergeState;

typedef struct
{
	guint64 generation;
	GPtrArray *changes;
}
ConfigMergePlan;

typedef struct
{
	gchar *section;
	gchar *key;
	gchar *desired;
	gchar *saved;
	gboolean ordered;
}
ConfigMergeConflict;

typedef struct
{
	GPtrArray *updates;
	GPtrArray *conflicts;
	GHashTable *orders;
}
ConfigMergeResult;

gboolean config_merge_key_derived(const gchar *section, const gchar *key);
ConfigMergeKey *config_merge_key_new(const gchar *section, const gchar *key);
void config_merge_key_free(gpointer data);

ConfigMergeState *config_merge_state_new(void);
void config_merge_state_free(ConfigMergeState *state);
void config_merge_state_clear(ConfigMergeState *state);
void config_merge_state_reset_file(ConfigMergeState *state, ConfigFile *file);
ConfigMergePlan *config_merge_plan_capture(ConfigMergeState *state,
					   ConfigFile *desired,
					   const GPtrArray *removals);
void config_merge_plan_free(ConfigMergePlan *plan);
void config_merge_result_free(ConfigMergeResult *result);
void config_merge_conflict_free(gpointer data);
void config_merge_change_free(gpointer data);
void config_merge_update_free(gpointer data);
void config_merge_plan_apply(ConfigMergePlan *plan, ConfigFile *merged,
			     const gchar *journal_filename,
			     ConfigMergeResult **result);
void config_merge_state_commit(ConfigMergeState *state,
			       const ConfigMergePlan *plan,
			       const ConfigMergeResult *result);
void config_merge_state_note_external(ConfigMergeState *state,
				      const gchar *section, const gchar *key,
				      const gchar *value);
void config_merge_state_note_default(ConfigMergeState *state,
				     const gchar *section, const gchar *key,
				     const gchar *value);
void config_merge_state_note_local(ConfigMergeState *state,
				   const gchar *section, const gchar *key);
gboolean config_merge_state_note_update(ConfigMergeState *state,
					const gchar *section,
					const gchar *key,
					const gchar *value);
gboolean config_merge_state_update_get(ConfigMergeState *state,
				       const gchar *section,
				       const gchar *key,
				       gchar **value);
void config_merge_state_observe_order(ConfigMergeState *state,
				      const gchar *section, const gchar *key,
				      const ConfigEditOrder *order);
gboolean config_merge_state_order_stale(ConfigMergeState *state,
					const gchar *section, const gchar *key,
					const ConfigEditOrder *order);
ConfigEditOrder *config_merge_state_next_order(ConfigMergeState *state);
void config_merge_state_note_equalizer(ConfigMergeState *state, gfloat preamp,
				       const gfloat bands[10]);
ConfigEditOrder *config_merge_state_equalizer_order(ConfigMergeState *state,
						    gfloat preamp,
						    const gfloat bands[10],
						    gboolean need_order);
void config_merge_state_equalizer_complete(ConfigMergeState *state,
					   const ConfigEditOrder *order);
gboolean config_merge_state_has_baseline(ConfigMergeState *state,
					 const gchar *section,
					 const gchar *key);
gboolean config_merge_state_key_pending(ConfigMergeState *state,
					const gchar *section,
					const gchar *key);
gboolean config_merge_state_key_modified(ConfigMergeState *state,
					 const gchar *section,
					 const gchar *key,
					 const gchar *current);

#endif
