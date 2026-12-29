#include "config_merge.h"

#include <string.h>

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

static gchar *merge_identity(const gchar *section, const gchar *key)
{
	return g_strdup_printf("%s\x1f%s", section, key);
}

static const gchar *rejected_value(const gchar *desired)
{
	return desired ? desired : MERGE_REMOVED_SENTINEL;
}

void config_merge_conflict_free(gpointer data)
{
	ConfigMergeConflict *conflict = data;

	if (!conflict)
		return;
	g_free(conflict->section);
	g_free(conflict->key);
	g_free(conflict->desired);
	g_free(conflict->saved);
	g_free(conflict);
}

ConfigMergeState *config_merge_state_new(void)
{
	ConfigMergeState *state = g_new0(ConfigMergeState, 1);

	g_mutex_init(&state->lock);
	state->baseline = g_hash_table_new_full(g_str_hash, g_str_equal,
						g_free, g_free);
	state->defaults = g_hash_table_new_full(g_str_hash, g_str_equal,
						g_free, g_free);
	state->pending = g_hash_table_new_full(g_str_hash, g_str_equal,
					       g_free, g_free);
	state->rejected = g_hash_table_new_full(g_str_hash, g_str_equal,
						g_free, g_free);
	return state;
}

void config_merge_state_clear(ConfigMergeState *state)
{
	if (!state)
		return;
	g_mutex_lock(&state->lock);
	g_hash_table_remove_all(state->baseline);
	g_hash_table_remove_all(state->defaults);
	g_hash_table_remove_all(state->pending);
	g_hash_table_remove_all(state->rejected);
	state->generation = 0;
	g_mutex_unlock(&state->lock);
}

void config_merge_state_free(ConfigMergeState *state)
{
	if (!state)
		return;
	g_hash_table_destroy(state->baseline);
	g_hash_table_destroy(state->defaults);
	g_hash_table_destroy(state->pending);
	g_hash_table_destroy(state->rejected);
	g_mutex_clear(&state->lock);
	g_free(state);
}

void config_merge_state_reset_file(ConfigMergeState *state, ConfigFile *file)
{
	GList *section_node;

	if (!state)
		return;
	g_mutex_lock(&state->lock);
	g_hash_table_remove_all(state->baseline);
	g_hash_table_remove_all(state->defaults);
	g_hash_table_remove_all(state->pending);
	g_hash_table_remove_all(state->rejected);
	state->generation = 0;
	for (section_node = file ? file->sections : NULL; section_node;
	     section_node = g_list_next(section_node))
	{
		ConfigSection *section = section_node->data;
		GList *line_node;

		for (line_node = section->lines; line_node;
		     line_node = g_list_next(line_node))
		{
			ConfigLine *line = line_node->data;
			gchar *identity = merge_identity(section->name, line->key);

			g_hash_table_replace(state->baseline, identity,
					     g_strdup(line->value));
		}
	}
	g_mutex_unlock(&state->lock);
}

static void pending_mark_locked(ConfigMergeState *state, const gchar *identity,
				guint64 generation)
{
	guint64 *stored = g_new(guint64, 1);

	*stored = generation;
	g_hash_table_replace(state->pending, g_strdup(identity), stored);
}

static void add_change(ConfigMergeState *state, ConfigMergePlan *plan,
		       const gchar *section, const gchar *key,
		       const gchar *baseline, const gchar *desired,
		       gboolean dirty)
{
	ConfigMergeChange *change = g_new0(ConfigMergeChange, 1);
	gchar *identity = merge_identity(section, key);

	change->section = g_strdup(section);
	change->key = g_strdup(key);
	change->baseline = g_strdup(baseline);
	change->desired = g_strdup(desired);
	change->dirty = dirty;
	g_ptr_array_add(plan->changes, change);
	if (dirty)
		pending_mark_locked(state, identity, plan->generation);
	else
	{
		guint64 *pending = g_hash_table_lookup(state->pending, identity);

		if (pending && *pending == MERGE_LOCAL_PENDING)
			g_hash_table_remove(state->pending, identity);
	}
	g_free(identity);
}

ConfigMergePlan *config_merge_plan_capture(ConfigMergeState *state,
					   ConfigFile *desired,
					   const GPtrArray *removals)
{
	ConfigMergePlan *plan = g_new0(ConfigMergePlan, 1);
	GList *section_node;
	guint i;

	plan->changes = g_ptr_array_new_with_free_func(config_merge_change_free);
	if (!state || !desired)
		return plan;
	g_mutex_lock(&state->lock);
	plan->generation = ++state->generation;
	for (section_node = desired->sections; section_node;
	     section_node = g_list_next(section_node))
	{
		ConfigSection *section = section_node->data;
		GList *line_node;

		for (line_node = section->lines; line_node;
		     line_node = g_list_next(line_node))
		{
			ConfigLine *line = line_node->data;
			gchar *identity = merge_identity(section->name,
							 line->key);
			const gchar *baseline = g_hash_table_lookup(
				state->baseline, identity);
			const gchar *default_value = g_hash_table_lookup(
				state->defaults, identity);
			const gchar *rejected = g_hash_table_lookup(
				state->rejected, identity);
			guint64 *pending = g_hash_table_lookup(state->pending,
							       identity);
			gboolean dirty;

			if (rejected &&
			    g_strcmp0(rejected, rejected_value(line->value)) == 0)
				dirty = FALSE;
			else
			{
				if (rejected)
					g_hash_table_remove(state->rejected,
							    identity);
				if (baseline)
					dirty = g_strcmp0(baseline,
							  line->value) != 0;
				else if (pending &&
					 *pending == MERGE_LOCAL_PENDING)
					dirty = TRUE;
				else if (default_value)
					dirty = g_strcmp0(default_value,
							  line->value) != 0;
				else
					dirty = TRUE;
			}
			add_change(state, plan, section->name, line->key,
				   baseline, line->value, dirty);
			g_free(identity);
		}
	}
	for (i = 0; removals && i < removals->len; i++)
	{
		ConfigMergeKey *key = g_ptr_array_index((GPtrArray *) removals,
							i);
		gchar *identity = merge_identity(key->section, key->key);
		const gchar *baseline = g_hash_table_lookup(state->baseline,
							    identity);
		const gchar *rejected = g_hash_table_lookup(state->rejected,
							    identity);
		gboolean dirty;

		if (rejected &&
		    g_strcmp0(rejected, MERGE_REMOVED_SENTINEL) == 0)
			dirty = FALSE;
		else
		{
			if (rejected)
				g_hash_table_remove(state->rejected, identity);
			dirty = baseline != NULL;
		}
		if (dirty || baseline)
			add_change(state, plan, key->section, key->key,
				   baseline, NULL, dirty);
		else
		{
			guint64 *pending = g_hash_table_lookup(state->pending,
							       identity);

			if (pending && *pending == MERGE_LOCAL_PENDING)
				g_hash_table_remove(state->pending, identity);
		}
		g_free(identity);
	}
	g_mutex_unlock(&state->lock);
	return plan;
}

static gchar *config_value_dup(ConfigFile *file, const gchar *section,
			       const gchar *key)
{
	gchar *value = NULL;

	if (xmms_cfg_read_string(file, (gchar *) section, (gchar *) key,
				 &value))
		return value;
	return NULL;
}

static void add_update(ConfigMergeResult *result, const ConfigMergeChange *change)
{
	ConfigMergeUpdate *update = g_new0(ConfigMergeUpdate, 1);

	update->section = g_strdup(change->section);
	update->key = g_strdup(change->key);
	update->value = g_strdup(change->desired);
	g_ptr_array_add(result->updates, update);
}

static void add_conflict(ConfigMergeResult *result,
			 const ConfigMergeChange *change, const gchar *saved)
{
	ConfigMergeConflict *conflict = g_new0(ConfigMergeConflict, 1);

	conflict->section = g_strdup(change->section);
	conflict->key = g_strdup(change->key);
	conflict->desired = g_strdup(change->desired);
	conflict->saved = g_strdup(saved);
	g_ptr_array_add(result->conflicts, conflict);
}

void config_merge_plan_apply(ConfigMergePlan *plan, ConfigFile *merged,
			     const gchar *journal_filename,
			     ConfigMergeResult **result_out)
{
	ConfigMergeResult *result;
	guint i;

	(void) journal_filename;
	config_merge_result_free(*result_out);
	result = g_new0(ConfigMergeResult, 1);
	result->updates = g_ptr_array_new_with_free_func(config_merge_update_free);
	result->conflicts = g_ptr_array_new_with_free_func(
		config_merge_conflict_free);
	*result_out = result;
	for (i = 0; plan && i < plan->changes->len; i++)
	{
		ConfigMergeChange *change = g_ptr_array_index(plan->changes, i);
		gchar *current = config_value_dup(merged, change->section,
						  change->key);

		if (!change->dirty)
		{
			g_free(current);
			continue;
		}
		if (g_strcmp0(change->desired, current) == 0)
		{
			add_update(result, change);
		}
		else if (g_strcmp0(change->baseline, current) == 0)
		{
			if (change->desired)
				xmms_cfg_write_string(merged, change->section,
						      change->key,
						      change->desired);
			else
				xmms_cfg_remove_key(merged, change->section,
						    change->key);
			add_update(result, change);
		}
		else
		{
			g_warning("Shared setting conflict for %s.%s; "
				  "keeping the saved value",
				  change->section, change->key);
			add_conflict(result, change, current);
		}
		g_free(current);
	}
}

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
		guint64 *pending = g_hash_table_lookup(state->pending,
						       identity);

		if (!pending || *pending != plan->generation)
		{
			g_free(identity);
			continue;
		}
		g_hash_table_remove(state->pending, identity);
		if (conflict->saved)
			g_hash_table_replace(state->baseline, identity,
					     g_strdup(conflict->saved));
		else
		{
			g_hash_table_remove(state->baseline, identity);
			g_free(identity);
		}
		g_hash_table_replace(state->rejected, g_strdup(identity),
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
