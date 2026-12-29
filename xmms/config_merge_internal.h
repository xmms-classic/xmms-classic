#ifndef XMMS_CONFIG_MERGE_INTERNAL_H
#define XMMS_CONFIG_MERGE_INTERNAL_H

#include <glib.h>

#include "config_merge.h"

#define MERGE_LOCAL_PENDING G_MAXUINT64
#define MERGE_REMOVED_SENTINEL "\x1f<removed>"

struct ConfigMergeState
{
	GMutex lock;
	GHashTable *baseline;
	GHashTable *defaults;
	GHashTable *pending;
	GHashTable *rejected;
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

#endif
