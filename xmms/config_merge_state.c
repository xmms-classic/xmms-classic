#include "config_merge_internal.h"

#include <string.h>

#include "instance_identity.h"

void merge_local_order_free(gpointer data)
{
	MergeLocalOrder *local = data;

	if (!local)
		return;
	config_edit_order_free(local->order);
	g_free(local->desired);
	g_free(local);
}

ConfigEditOrder *merge_state_next_order_locked(ConfigMergeState *state)
{
	gint64 now = g_get_real_time();
	guint64 timestamp = now > 0 ? (guint64) now : 0;
	gchar session_text[32];
	ConfigEditOrder *order;

	if (timestamp <= state->clock)
		timestamp = state->clock + 1;
	state->clock = timestamp;
	g_snprintf(session_text, sizeof (session_text), "%d",
		   instance_identity_session());
	order = config_edit_order_new(timestamp, session_text);
	return order;
}

void merge_state_observe_order_locked(ConfigMergeState *state,
				      const gchar *identity,
				      const ConfigEditOrder *order)
{
	guint64 timestamp;

	if (!state || !identity || !order)
		return;
	config_edit_order_table_put_identity_max(state->orders, identity,
						 order);
	timestamp = config_edit_order_timestamp(order);
	if (timestamp > state->clock)
		state->clock = timestamp;
}

void config_merge_state_commit(ConfigMergeState *state,
			       const ConfigMergePlan *plan,
			       const ConfigMergeResult *result)
{
	guint i;
	GHashTableIter iter;
	gpointer key;
	gpointer value;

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
		g_hash_table_remove(state->local_orders, identity);
		g_hash_table_remove(state->sparse, identity);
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
		g_hash_table_remove(state->local_orders, identity);
		g_hash_table_remove(state->sparse, identity);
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
	if (result->orders)
	{

		g_hash_table_iter_init(&iter, result->orders);
		while (g_hash_table_iter_next(&iter, &key, &value))
			merge_state_observe_order_locked(state, key, value);
	}
	g_mutex_unlock(&state->lock);
}

void config_merge_state_observe_order(ConfigMergeState *state,
				      const gchar *section, const gchar *key,
				      const ConfigEditOrder *order)
{
	gchar *identity;

	if (!state || !order)
		return;
	identity = merge_identity(section, key);
	g_mutex_lock(&state->lock);
	merge_state_observe_order_locked(state, identity, order);
	g_mutex_unlock(&state->lock);
	g_free(identity);
}

gboolean config_merge_state_order_stale(ConfigMergeState *state,
					const gchar *section, const gchar *key,
					const ConfigEditOrder *order)
{
	gchar *identity;
	const ConfigEditOrder *known;
	gboolean stale;

	if (!state || !order)
		return FALSE;
	identity = merge_identity(section, key);
	g_mutex_lock(&state->lock);
	known = config_edit_order_table_get_identity(state->orders,
						     identity);
	stale = known && config_edit_order_compare(order, known) < 0;
	g_mutex_unlock(&state->lock);
	g_free(identity);
	return stale;
}

ConfigEditOrder *config_merge_state_next_order(ConfigMergeState *state)
{
	ConfigEditOrder *order;

	if (!state)
		return NULL;
	g_mutex_lock(&state->lock);
	order = merge_state_next_order_locked(state);
	g_mutex_unlock(&state->lock);
	return order;
}

static void merge_state_set_curve_desired_locked(ConfigMergeState *state,
						 gfloat preamp,
						 const gfloat bands[10])
{
	state->curve_desired_valid = TRUE;
	state->curve_preamp = preamp;
	memcpy(state->curve_bands, bands, sizeof (state->curve_bands));
}

static gboolean merge_state_curve_desired_equal_locked(
	ConfigMergeState *state, gfloat preamp, const gfloat bands[10])
{
	gint i;

	if (!state->curve_desired_valid ||
	    state->curve_preamp != preamp)
		return FALSE;
	for (i = 0; i < CONFIG_EQ_BANDS; i++)
		if (state->curve_bands[i] != bands[i])
			return FALSE;
	return TRUE;
}

void config_merge_state_note_equalizer(ConfigMergeState *state, gfloat preamp,
				       const gfloat bands[10])
{
	if (!state)
		return;
	g_mutex_lock(&state->lock);
	config_edit_order_free(state->curve_order);
	state->curve_order = merge_state_next_order_locked(state);
	merge_state_set_curve_desired_locked(state, preamp, bands);
	g_mutex_unlock(&state->lock);
}

ConfigEditOrder *config_merge_state_equalizer_order(ConfigMergeState *state,
						    gfloat preamp,
						    const gfloat bands[10],
						    gboolean need_order)
{
	ConfigEditOrder *order;

	if (!state)
		return NULL;
	g_mutex_lock(&state->lock);
	if (!need_order)
	{
		config_edit_order_free(state->curve_order);
		state->curve_order = NULL;
		state->curve_desired_valid = FALSE;
		g_mutex_unlock(&state->lock);
		return NULL;
	}
	if (!state->curve_order ||
	    !merge_state_curve_desired_equal_locked(state, preamp, bands))
	{
		config_edit_order_free(state->curve_order);
		state->curve_order = merge_state_next_order_locked(state);
		merge_state_set_curve_desired_locked(state, preamp, bands);
	}
	order = config_edit_order_copy(state->curve_order);
	g_mutex_unlock(&state->lock);
	return order;
}

void config_merge_state_equalizer_complete(ConfigMergeState *state,
					   const ConfigEditOrder *order)
{
	if (!state || !order)
		return;
	g_mutex_lock(&state->lock);
	if (state->curve_order &&
	    config_edit_order_equal(state->curve_order, order))
	{
		config_edit_order_free(state->curve_order);
		state->curve_order = NULL;
		state->curve_desired_valid = FALSE;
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

static void merge_state_note_local_locked(ConfigMergeState *state,
					  const gchar *identity)
{
	MergeLocalOrder *local = g_new0(MergeLocalOrder, 1);

	local->order = merge_state_next_order_locked(state);
	pending_mark_locked(state, identity, MERGE_LOCAL_PENDING);
	g_hash_table_replace(state->local_orders, g_strdup(identity), local);
}

void config_merge_state_note_local(ConfigMergeState *state,
				   const gchar *section, const gchar *key)
{
	gchar *identity;

	if (!state)
		return;
	identity = merge_identity(section, key);
	g_mutex_lock(&state->lock);
	g_hash_table_remove(state->sparse, identity);
	if (config_eq_is_curve_key(section, key))
	{
		config_edit_order_free(state->curve_order);
		state->curve_order = merge_state_next_order_locked(state);
		state->curve_desired_valid = FALSE;
	}
	else
		merge_state_note_local_locked(state, identity);
	g_mutex_unlock(&state->lock);
	g_free(identity);
}

gboolean config_merge_state_note_update(ConfigMergeState *state,
					const gchar *section,
					const gchar *key,
					const gchar *value)
{
	gchar *identity;
	gboolean changed = TRUE;

	if (!state)
		return FALSE;
	identity = merge_identity(section, key);
	g_mutex_lock(&state->lock);
	if (g_hash_table_contains(state->sparse, identity) &&
	    g_strcmp0(g_hash_table_lookup(state->sparse, identity),
		      value) == 0)
		changed = FALSE;
	else
	{
		g_hash_table_replace(state->sparse, g_strdup(identity),
				     value ? g_strdup(value) : NULL);
		merge_state_note_local_locked(state, identity);
	}
	g_mutex_unlock(&state->lock);
	g_free(identity);
	return changed;
}

gboolean config_merge_state_update_get(ConfigMergeState *state,
				       const gchar *section,
				       const gchar *key,
				       gchar **value)
{
	gchar *identity;
	gboolean found;

	if (value)
		*value = NULL;
	if (!state)
		return FALSE;
	identity = merge_identity(section, key);
	g_mutex_lock(&state->lock);
	found = g_hash_table_contains(state->sparse, identity);
	if (found && value)
		*value = g_strdup(g_hash_table_lookup(state->sparse,
						      identity));
	g_mutex_unlock(&state->lock);
	g_free(identity);
	return found;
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
