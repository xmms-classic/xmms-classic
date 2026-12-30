#include "config_merge_internal.h"

#include <string.h>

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

gboolean config_merge_key_derived(const gchar *section, const gchar *key)
{
	if (g_strcmp0(section, "xmms") != 0)
		return FALSE;
	return g_strcmp0(key, "doublesize") == 0 ||
		g_strcmp0(key, "window_scale") == 0;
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

void config_merge_result_free(ConfigMergeResult *result)
{
	if (!result)
		return;
	g_ptr_array_free(result->updates, TRUE);
	g_ptr_array_free(result->conflicts, TRUE);
	if (result->orders)
		g_hash_table_destroy(result->orders);
	g_free(result);
}

void config_merge_change_free(gpointer data)
{
	ConfigMergeChange *change = data;

	if (!change)
		return;
	g_free(change->section);
	g_free(change->key);
	g_free(change->baseline);
	g_free(change->desired);
	config_edit_order_free(change->order);
	g_free(change);
}

void config_merge_update_free(gpointer data)
{
	ConfigMergeUpdate *update = data;

	if (!update)
		return;
	g_free(update->section);
	g_free(update->key);
	g_free(update->value);
	g_free(update);
}

void config_merge_plan_free(ConfigMergePlan *plan)
{
	if (!plan)
		return;
	g_ptr_array_free(plan->changes, TRUE);
	g_free(plan);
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
	state->local_orders = g_hash_table_new_full(
		g_str_hash, g_str_equal, g_free, merge_local_order_free);
	state->sparse = g_hash_table_new_full(g_str_hash, g_str_equal,
					      g_free, g_free);
	state->orders = config_edit_order_table_new();
	return state;
}

static void merge_state_reset_locked(ConfigMergeState *state)
{
	g_hash_table_remove_all(state->baseline);
	g_hash_table_remove_all(state->defaults);
	g_hash_table_remove_all(state->pending);
	g_hash_table_remove_all(state->rejected);
	g_hash_table_remove_all(state->local_orders);
	g_hash_table_remove_all(state->sparse);
	g_hash_table_remove_all(state->orders);
	config_edit_order_free(state->curve_order);
	state->curve_order = NULL;
	state->curve_desired_valid = FALSE;
	state->clock = 0;
	state->generation = 0;
}

void config_merge_state_clear(ConfigMergeState *state)
{
	if (!state)
		return;
	g_mutex_lock(&state->lock);
	merge_state_reset_locked(state);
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
	g_hash_table_destroy(state->local_orders);
	g_hash_table_destroy(state->sparse);
	g_hash_table_destroy(state->orders);
	config_edit_order_free(state->curve_order);
	g_mutex_clear(&state->lock);
	g_free(state);
}

void config_merge_state_reset_file(ConfigMergeState *state, ConfigFile *file)
{
	GList *section_node;

	if (!state)
		return;
	g_mutex_lock(&state->lock);
	merge_state_reset_locked(state);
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

static ConfigEditOrder *order_for_change_locked(ConfigMergeState *state,
						const gchar *identity,
						const gchar *desired,
						gboolean dirty,
						gboolean derived)
{
	MergeLocalOrder *local;

	if (!dirty || derived)
	{
		g_hash_table_remove(state->local_orders, identity);
		return NULL;
	}
	local = g_hash_table_lookup(state->local_orders, identity);
	if (!local)
	{
		local = g_new0(MergeLocalOrder, 1);
		local->order = merge_state_next_order_locked(state);
		local->desired = g_strdup(desired);
		local->desired_known = TRUE;
		g_hash_table_replace(state->local_orders, g_strdup(identity),
				     local);
	}
	else if (local->desired_known &&
		 g_strcmp0(local->desired, desired) != 0)
	{
		ConfigEditOrder *fresh = merge_state_next_order_locked(state);

		config_edit_order_free(local->order);
		local->order = fresh;
		g_free(local->desired);
		local->desired = g_strdup(desired);
	}
	else if (!local->desired_known)
	{
		local->desired = g_strdup(desired);
		local->desired_known = TRUE;
	}
	return config_edit_order_copy(local->order);
}

static void add_change(ConfigMergeState *state, ConfigMergePlan *plan,
		       const gchar *section, const gchar *key,
		       const gchar *baseline, const gchar *desired,
		       gboolean dirty, ConfigEditOrder *order)
{
	ConfigMergeChange *change = g_new0(ConfigMergeChange, 1);
	gchar *identity = merge_identity(section, key);

	change->section = g_strdup(section);
	change->key = g_strdup(key);
	change->baseline = g_strdup(baseline);
	change->desired = g_strdup(desired);
	change->dirty = dirty;
	change->derived = config_merge_key_derived(section, key);
	change->order = order;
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
	GHashTable *seen;
	GList *section_node;
	GList *sparse_ids = NULL;
	GList *node;
	guint i;

	plan->changes = g_ptr_array_new_with_free_func(config_merge_change_free);
	if (!state || !desired)
		return plan;
	seen = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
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
			const gchar *baseline;

			if (g_hash_table_contains(state->sparse, identity))
			{
				g_free(identity);
				continue;
			}
			baseline = g_hash_table_lookup(state->baseline,
						       identity);
			const gchar *default_value = g_hash_table_lookup(
				state->defaults, identity);
			const gchar *rejected = g_hash_table_lookup(
				state->rejected, identity);
			guint64 *pending = g_hash_table_lookup(state->pending,
							       identity);
			ConfigEditOrder *order;
			gboolean dirty;
			gboolean pending_edit = pending != NULL;

			if (rejected &&
			    g_strcmp0(rejected, rejected_value(line->value)) == 0)
				dirty = FALSE;
			else
			{
				if (rejected)
					g_hash_table_remove(state->rejected,
							    identity);
				if (pending_edit)
					dirty = TRUE;
				else if (baseline)
					dirty = g_strcmp0(baseline,
							  line->value) != 0;
				else if (default_value)
					dirty = g_strcmp0(default_value,
							  line->value) != 0;
				else
					dirty = TRUE;
			}
			if (g_hash_table_contains(state->local_orders,
						  identity) &&
			    !config_merge_key_derived(section->name,
						      line->key))
				dirty = TRUE;
			order = order_for_change_locked(
				state, identity, line->value, dirty,
				config_merge_key_derived(section->name,
							 line->key));
			add_change(state, plan, section->name, line->key,
				   baseline, line->value, dirty, order);
			g_hash_table_add(seen, identity);
		}
	}
	for (i = 0; removals && i < removals->len; i++)
	{
		ConfigMergeKey *key = g_ptr_array_index((GPtrArray *) removals,
							i);
		gchar *identity = merge_identity(key->section, key->key);
		const gchar *baseline;

		if (g_hash_table_contains(state->sparse, identity))
		{
			g_free(identity);
			continue;
		}
		baseline = g_hash_table_lookup(state->baseline, identity);
		const gchar *rejected = g_hash_table_lookup(state->rejected,
							    identity);
		ConfigEditOrder *order;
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
		order = order_for_change_locked(
			state, identity, NULL, dirty,
			config_merge_key_derived(key->section, key->key));
		if (dirty || baseline)
			add_change(state, plan, key->section, key->key,
				   baseline, NULL, dirty, order);
		else
		{
			guint64 *pending = g_hash_table_lookup(state->pending,
							       identity);

			config_edit_order_free(order);
			if (pending && *pending == MERGE_LOCAL_PENDING)
				g_hash_table_remove(state->pending, identity);
		}
		g_hash_table_add(seen, identity);
	}
	{
		GHashTableIter iter;
		gpointer key;

		g_hash_table_iter_init(&iter, state->sparse);
		while (g_hash_table_iter_next(&iter, &key, NULL))
			sparse_ids = g_list_append(sparse_ids,
						   g_strdup(key));
	}
	for (node = sparse_ids; node; node = g_list_next(node))
	{
		const gchar *identity = node->data;
		gchar *section = NULL;
		gchar *key = NULL;
		const gchar *baseline;
		const gchar *default_value;
		const gchar *rejected;
		const gchar *value;
		guint64 *pending;
		ConfigEditOrder *order;
		gboolean dirty;

		if (g_hash_table_contains(seen, identity))
		{
			g_hash_table_remove(state->sparse, identity);
			continue;
		}
		config_edit_order_identity_split(identity, &section, &key);
		if (!section || !key)
		{
			g_free(section);
			g_free(key);
			continue;
		}
		value = g_hash_table_lookup(state->sparse, identity);
		baseline = g_hash_table_lookup(state->baseline, identity);
		default_value = g_hash_table_lookup(state->defaults, identity);
		rejected = g_hash_table_lookup(state->rejected, identity);
		pending = g_hash_table_lookup(state->pending, identity);
		if (value)
		{
			gboolean pending_edit = pending != NULL;

			if (rejected &&
			    g_strcmp0(rejected, value) == 0)
				dirty = FALSE;
			else
			{
				if (rejected)
					g_hash_table_remove(state->rejected,
							    identity);
				if (pending_edit)
					dirty = TRUE;
				else if (baseline)
					dirty = g_strcmp0(baseline,
							  value) != 0;
				else if (default_value)
					dirty = g_strcmp0(default_value,
							  value) != 0;
				else
					dirty = TRUE;
			}
		}
		else if (rejected &&
			 g_strcmp0(rejected, MERGE_REMOVED_SENTINEL) == 0)
			dirty = FALSE;
		else
		{
			if (rejected)
				g_hash_table_remove(state->rejected,
						    identity);
			dirty = baseline != NULL || pending != NULL;
		}
		order = order_for_change_locked(
			state, identity, value, dirty,
			config_merge_key_derived(section, key));
		if (dirty)
			add_change(state, plan, section, key, baseline, value,
				   TRUE, order);
		else
		{
			config_edit_order_free(order);
			if (pending && *pending == MERGE_LOCAL_PENDING)
				g_hash_table_remove(state->pending, identity);
			g_hash_table_remove(state->sparse, identity);
		}
		g_free(section);
		g_free(key);
	}
	g_list_free_full(sparse_ids, g_free);
	g_hash_table_destroy(seen);
	g_mutex_unlock(&state->lock);
	return plan;
}
