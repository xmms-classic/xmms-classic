#include "config_merge_internal.h"

#include <string.h>

void config_merge_state_commit(ConfigMergeState *state,
			       const ConfigMergePlan *plan,
			       const ConfigMergeResult *result)
{
	guint i;

	if (!state || !plan || !result)
		return;
	g_mutex_lock(&state->lock);
	for (i = 0; i < result->updates->len; i++)
	{
		ConfigMergeUpdate *update = g_ptr_array_index(result->updates,
							       i);
		gchar *identity = merge_identity(update->section, update->key);
		guint64 *pending = g_hash_table_lookup(state->pending,
						       identity);

		if (!pending || *pending != plan->generation)
		{
			g_free(identity);
			continue;
		}
		g_hash_table_remove(state->pending, identity);
		if (update->value)
			g_hash_table_replace(state->baseline, identity,
					     g_strdup(update->value));
		else
		{
			g_hash_table_remove(state->baseline, identity);
			g_free(identity);
		}
	}
	for (i = 0; i < result->conflicts->len; i++)
	{
		ConfigMergeConflict *conflict = g_ptr_array_index(
			result->conflicts, i);
		gchar *identity = merge_identity(conflict->section,
						 conflict->key);
		gchar *rejected_key = NULL;
		guint64 *pending = g_hash_table_lookup(state->pending,
						       identity);

		if (!pending || *pending != plan->generation)
		{
			g_free(identity);
			continue;
		}
		g_hash_table_remove(state->pending, identity);
		rejected_key = g_strdup(identity);
		if (conflict->saved)
			g_hash_table_replace(state->baseline, identity,
					     g_strdup(conflict->saved));
		else
		{
			g_hash_table_remove(state->baseline, identity);
			g_free(identity);
		}
		g_hash_table_replace(state->rejected, rejected_key,
				     g_strdup(rejected_value(conflict->desired)));
	}
	g_mutex_unlock(&state->lock);
}

void config_merge_state_note_external(ConfigMergeState *state,
				      const gchar *section, const gchar *key,
				      const gchar *value)
{
	gchar *identity;

	if (!state)
		return;
	identity = merge_identity(section, key);
	g_mutex_lock(&state->lock);
	g_hash_table_remove(state->rejected, identity);
	if (value)
		g_hash_table_replace(state->baseline, identity,
				     g_strdup(value));
	else
	{
		g_hash_table_remove(state->baseline, identity);
		g_free(identity);
	}
	g_mutex_unlock(&state->lock);
}

void config_merge_state_note_default(ConfigMergeState *state,
				     const gchar *section, const gchar *key,
				     const gchar *value)
{
	gchar *identity;

	if (!state)
		return;
	identity = merge_identity(section, key);
	g_mutex_lock(&state->lock);
	if (!g_hash_table_contains(state->baseline, identity))
		g_hash_table_replace(state->defaults, identity,
				     g_strdup(rejected_value(value)));
	else
		g_free(identity);
	g_mutex_unlock(&state->lock);
}

void config_merge_state_note_local(ConfigMergeState *state,
				   const gchar *section, const gchar *key)
{
	gchar *identity;

	if (!state)
		return;
	identity = merge_identity(section, key);
	g_mutex_lock(&state->lock);
	pending_mark_locked(state, identity, MERGE_LOCAL_PENDING);
	g_mutex_unlock(&state->lock);
	g_free(identity);
}

gboolean config_merge_state_has_baseline(ConfigMergeState *state,
					 const gchar *section,
					 const gchar *key)
{
	gchar *identity;
	gboolean present;

	if (!state)
		return FALSE;
	identity = merge_identity(section, key);
	g_mutex_lock(&state->lock);
	present = g_hash_table_contains(state->baseline, identity);
	g_mutex_unlock(&state->lock);
	g_free(identity);
	return present;
}

gboolean config_merge_state_key_pending(ConfigMergeState *state,
					const gchar *section,
					const gchar *key)
{
	gchar *identity;
	gboolean pending;

	if (!state)
		return FALSE;
	identity = merge_identity(section, key);
	g_mutex_lock(&state->lock);
	pending = g_hash_table_contains(state->pending, identity);
	g_mutex_unlock(&state->lock);
	g_free(identity);
	return pending;
}

gboolean config_merge_state_key_modified(ConfigMergeState *state,
					 const gchar *section,
					 const gchar *key,
					 const gchar *current)
{
	gchar *identity;
	const gchar *baseline;
	const gchar *rejected;
	gboolean modified = FALSE;

	if (!state)
		return FALSE;
	identity = merge_identity(section, key);
	g_mutex_lock(&state->lock);
	baseline = g_hash_table_lookup(state->baseline, identity);
	rejected = g_hash_table_lookup(state->rejected, identity);
	if (baseline && g_strcmp0(baseline, current) != 0 &&
	    g_strcmp0(rejected, rejected_value(current)) != 0)
		modified = TRUE;
	g_mutex_unlock(&state->lock);
	g_free(identity);
	return modified;
}
