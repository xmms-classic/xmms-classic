#ifndef XMMS_CONFIG_MERGE_INTERNAL_H
#define XMMS_CONFIG_MERGE_INTERNAL_H

#include <glib.h>

#include "config_merge.h"
#include "config_eq_curve.h"

#define MERGE_LOCAL_PENDING G_MAXUINT64
#define MERGE_REMOVED_SENTINEL "\x1f<removed>"

typedef struct
{
	ConfigEditOrder *order;
	gchar *desired;
	gboolean desired_known;
}
MergeLocalOrder;

struct ConfigMergeState
{
	GMutex lock;
	GHashTable *baseline;
	GHashTable *defaults;
	GHashTable *pending;
	GHashTable *rejected;
	GHashTable *local_orders;
	GHashTable *sparse;
	GHashTable *orders;
	ConfigEditOrder *curve_order;
	gboolean curve_desired_valid;
	gfloat curve_preamp;
	gfloat curve_bands[CONFIG_EQ_BANDS];
	guint64 clock;
	guint64 generation;
};

static inline gchar *merge_identity(const gchar *section, const gchar *key)
{
	return g_strdup_printf("%s\x1f%s", section, key);
}

static inline const gchar *rejected_value(const gchar *desired)
{
	return desired ? desired : MERGE_REMOVED_SENTINEL;
}

static inline void pending_mark_locked(ConfigMergeState *state,
				       const gchar *identity,
				       guint64 generation)
{
	guint64 *stored = g_new(guint64, 1);

	*stored = generation;
	g_hash_table_replace(state->pending, g_strdup(identity), stored);
}

ConfigEditOrder *merge_state_next_order_locked(ConfigMergeState *state);
void merge_state_observe_order_locked(ConfigMergeState *state,
				      const gchar *identity,
				      const ConfigEditOrder *order);
void merge_local_order_free(gpointer data);

#endif
