#include "config_merge.h"

#include <string.h>

struct ConfigMergeState
{
	GMutex lock;
	GHashTable *baseline;
	GHashTable *pending;
	guint64 generation;
};

static gchar *merge_identity(const gchar *section, const gchar *key)
{
	return g_strdup_printf("%s\x1f%s", section, key);
}

ConfigMergeKey *config_merge_key_new(const gchar *section, const gchar *key)
{
	ConfigMergeKey *entry = g_new0(ConfigMergeKey, 1);

	entry->section = g_strdup(section);
	entry->key = g_strdup(key);
	return entry;
}

void config_merge_key_free(gpointer data)
{
	ConfigMergeKey *entry = data;

	if (!entry)
		return;
	g_free(entry->section);
	g_free(entry->key);
	g_free(entry);
}

static void merge_change_free(gpointer data)
{
	ConfigMergeChange *change = data;

	if (!change)
		return;
	g_free(change->section);
	g_free(change->key);
	g_free(change->baseline);
	g_free(change->desired);
	g_free(change);
}

static void merge_update_free(gpointer data)
{
	ConfigMergeUpdate *update = data;

	if (!update)
		return;
	g_free(update->section);
	g_free(update->key);
	g_free(update->value);
	g_free(update);
}

ConfigMergeState *config_merge_state_new(void)
{
	ConfigMergeState *state = g_new0(ConfigMergeState, 1);

	g_mutex_init(&state->lock);
	state->baseline = g_hash_table_new_full(g_str_hash, g_str_equal,
						g_free, g_free);
	state->pending = g_hash_table_new_full(g_str_hash, g_str_equal,
					       g_free, g_free);
	return state;
}

void config_merge_state_clear(ConfigMergeState *state)
{
	if (!state)
		return;
	g_mutex_lock(&state->lock);
	g_hash_table_remove_all(state->baseline);
	g_hash_table_remove_all(state->pending);
	state->generation = 0;
	g_mutex_unlock(&state->lock);
}

void config_merge_state_free(ConfigMergeState *state)
{
	if (!state)
		return;
	g_hash_table_destroy(state->baseline);
	g_hash_table_destroy(state->pending);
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
	g_hash_table_remove_all(state->pending);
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
	g_free(identity);
}

ConfigMergePlan *config_merge_plan_capture(ConfigMergeState *state,
					   ConfigFile *desired,
					   const GPtrArray *removals)
{
	ConfigMergePlan *plan = g_new0(ConfigMergePlan, 1);
	GList *section_node;
	guint i;

	plan->changes = g_ptr_array_new_with_free_func(merge_change_free);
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

			gboolean dirty = !baseline ||
				g_strcmp0(baseline, line->value) != 0;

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

		if (baseline)
			add_change(state, plan, key->section, key->key,
				   baseline, NULL, TRUE);
		g_free(identity);
	}
	g_mutex_unlock(&state->lock);
	return plan;
}

void config_merge_plan_free(ConfigMergePlan *plan)
{
	if (!plan)
		return;
	g_ptr_array_free(plan->changes, TRUE);
	g_free(plan);
}

void config_merge_result_free(ConfigMergeResult *result)
{
	if (!result)
		return;
	g_ptr_array_free(result->updates, TRUE);
	g_ptr_array_free(result->conflicts, TRUE);
	g_free(result);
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

static gboolean journal_accepts(ConfigFile *journal,
				const ConfigMergeChange *change,
				const gchar *current)
{
	gchar *value = NULL;
	gboolean accepted = FALSE;

	if (!journal || !current)
		return FALSE;
	if (xmms_cfg_read_string(journal, change->section, change->key,
				 &value))
	{
		accepted = g_strcmp0(value, current) == 0;
		g_free(value);
	}
	return accepted;
}

void config_merge_plan_apply(ConfigMergePlan *plan, ConfigFile *merged,
			     const gchar *journal_filename,
			     ConfigMergeResult **result_out)
{
	ConfigMergeResult *result;
	ConfigFile *journal = NULL;
	gchar *journal_path = NULL;
	guint i;

	if (journal_filename)
	{
		journal_path = g_strconcat(journal_filename, ".sync", NULL);
		journal = xmms_cfg_open_file(journal_path);
	}
	config_merge_result_free(*result_out);
	result = g_new0(ConfigMergeResult, 1);
	result->updates = g_ptr_array_new_with_free_func(merge_update_free);
	result->conflicts = g_ptr_array_new_with_free_func(g_free);
	*result_out = result;
	for (i = 0; plan && i < plan->changes->len; i++)
	{
		ConfigMergeChange *change = g_ptr_array_index(plan->changes, i);
		gchar *current = config_value_dup(merged, change->section,
						  change->key);

		if (g_strcmp0(change->desired, current) == 0)
		{
			if (change->dirty)
				add_update(result, change);
		}
		else if (!change->dirty)
		{
			if (!journal_accepts(journal, change, current) &&
			    change->desired)
				xmms_cfg_write_string(merged, change->section,
						      change->key,
						      change->desired);
			else if (!journal_accepts(journal, change, current) &&
				 !change->desired)
				xmms_cfg_remove_key(merged, change->section,
						    change->key);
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
			gchar *conflict = g_strdup_printf("%s.%s",
							  change->section,
							  change->key);

			g_warning("Shared setting conflict for %s.%s; "
				  "keeping the saved value",
				  change->section, change->key);
			g_ptr_array_add(result->conflicts, conflict);
			add_update(result, change);
		}
		g_free(current);
	}
	if (journal)
		xmms_cfg_free(journal);
	g_free(journal_path);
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
	if (value)
		g_hash_table_replace(state->baseline, identity,
				     g_strdup(value));
	else
		g_hash_table_remove(state->baseline, identity);
	g_mutex_unlock(&state->lock);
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
	gboolean modified = FALSE;

	if (!state)
		return FALSE;
	identity = merge_identity(section, key);
	g_mutex_lock(&state->lock);
	baseline = g_hash_table_lookup(state->baseline, identity);
	if (baseline && g_strcmp0(baseline, current) != 0)
		modified = TRUE;
	g_mutex_unlock(&state->lock);
	g_free(identity);
	return modified;
}
