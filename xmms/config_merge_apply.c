#include "config_merge_internal.h"

#include <string.h>

static gchar *config_value_dup(ConfigFile *file, const gchar *section,
			       const gchar *key)
{
	gchar *value = NULL;

	if (file && xmms_cfg_read_string(file, (gchar *) section,
					 (gchar *) key, &value))
		return value;
	return NULL;
}

static void add_update_value(ConfigMergeResult *result,
			     const ConfigMergeChange *change,
			     const gchar *value)
{
	ConfigMergeUpdate *update = g_new0(ConfigMergeUpdate, 1);

	update->section = g_strdup(change->section);
	update->key = g_strdup(change->key);
	update->value = g_strdup(value);
	g_ptr_array_add(result->updates, update);
}

static void add_update(ConfigMergeResult *result,
		       const ConfigMergeChange *change)
{
	add_update_value(result, change, change->desired);
}

static void add_conflict(ConfigMergeResult *result,
			 const ConfigMergeChange *change, const gchar *saved,
			 gboolean ordered)
{
	ConfigMergeConflict *conflict = g_new0(ConfigMergeConflict, 1);

	conflict->section = g_strdup(change->section);
	conflict->key = g_strdup(change->key);
	conflict->desired = g_strdup(change->desired);
	conflict->saved = g_strdup(saved);
	conflict->ordered = ordered;
	g_ptr_array_add(result->conflicts, conflict);
}

static gboolean journal_has_value(ConfigFile *journal, const gchar *section,
				  const gchar *key, const gchar *value)
{
	gchar *stored = NULL;
	gboolean match = FALSE;

	if (!journal || !value)
		return FALSE;
	if (xmms_cfg_read_string(journal, (gchar *) section, (gchar *) key,
				 &stored))
		match = g_strcmp0(stored, value) == 0;
	g_free(stored);
	return match;
}

static gboolean journal_value_equal(ConfigFile *journal,
				    const gchar *section, const gchar *key,
				    const gchar *value)
{
	gchar *stored = NULL;
	gboolean found;
	gboolean equal;

	if (!journal)
		return FALSE;
	found = xmms_cfg_read_string(journal, (gchar *) section,
				     (gchar *) key, &stored);
	equal = found ? (value && g_strcmp0(stored, value) == 0) :
		(value == NULL);
	g_free(stored);
	return equal;
}

static void write_desired(ConfigFile *merged,
			  const ConfigMergeChange *change)
{
	if (change->desired)
		xmms_cfg_write_string(merged, (gchar *) change->section,
				      (gchar *) change->key,
				      (gchar *) change->desired);
	else
		xmms_cfg_remove_key(merged, (gchar *) change->section,
				    (gchar *) change->key);
}

static void accept_change(GHashTable *accepted,
			  const ConfigMergeChange *change)
{
	if (!change->order)
		return;
	config_edit_order_table_put_max(accepted, change->section,
					change->key, change->order);
}

static GHashTable *build_final_orders(GHashTable *old_orders,
				      ConfigFile *journal, ConfigFile *merged,
				      GHashTable *accepted)
{
	GHashTable *final = config_edit_order_table_new();
	GHashTableIter iter;
	gpointer key;
	gpointer value;

	g_hash_table_iter_init(&iter, old_orders);
	while (g_hash_table_iter_next(&iter, &key, &value))
	{
		const gchar *identity = key;
		const ConfigEditOrder *order = value;
		gchar *section = NULL;
		gchar *name = NULL;
		gchar *current;

		config_edit_order_identity_split(identity, &section, &name);
		if (!section || !name)
		{
			g_free(section);
			g_free(name);
			continue;
		}
		current = config_value_dup(merged, section, name);
		if (journal_value_equal(journal, section, name, current))
			config_edit_order_table_put_identity_max(final,
								 identity,
								 order);
		g_free(current);
		g_free(section);
		g_free(name);
	}
	g_hash_table_iter_init(&iter, accepted);
	while (g_hash_table_iter_next(&iter, &key, &value))
		config_edit_order_table_put_identity_max(final, key, value);
	return final;
}

void config_merge_plan_apply(ConfigMergePlan *plan, ConfigFile *merged,
			     const gchar *journal_filename,
			     ConfigMergeResult **result_out)
{
	ConfigMergeResult *result;
	ConfigFile *journal = NULL;
	gchar *journal_path = NULL;
	GHashTable *old_orders;
	GHashTable *accepted_orders;
	guint i;

	if (journal_filename)
	{
		journal_path = g_strconcat(journal_filename, ".sync", NULL);
		journal = xmms_cfg_open_file(journal_path);
	}
	old_orders = config_edit_order_journal_read(journal);
	accepted_orders = config_edit_order_table_new();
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

		if (change->derived)
		{
			if (g_strcmp0(change->desired, current) != 0)
				write_desired(merged, change);
			add_update(result, change);
			g_free(current);
			continue;
		}
		if (!change->dirty)
		{
			if (g_strcmp0(change->desired, current) != 0 &&
			    !journal_has_value(journal, change->section,
					       change->key, current) &&
			    (journal_has_value(journal, change->section,
					       change->key,
					       change->desired) ||
			     journal_has_value(journal, change->section,
					       change->key,
					       change->baseline) ||
			     (!journal && !current && !change->baseline &&
			      change->desired)))
				write_desired(merged, change);
			g_free(current);
			continue;
		}
		if (g_strcmp0(change->desired, current) == 0)
		{
			add_update(result, change);
			accept_change(accepted_orders, change);
		}
		else if (g_strcmp0(change->baseline, current) == 0)
		{
			gchar *identity = merge_identity(change->section,
							 change->key);
			const ConfigEditOrder *saved_order = NULL;

			if (journal_value_equal(journal, change->section,
						change->key, current))
				saved_order = config_edit_order_table_get_identity(
					old_orders, identity);
			g_free(identity);
			if (saved_order &&
			    (!change->order ||
			     config_edit_order_compare(change->order,
						       saved_order) <= 0))
			{
				g_debug("Shared setting %s.%s keeps the newer "
					"ordered value",
					change->section, change->key);
				add_conflict(result, change, current, TRUE);
			}
			else
			{
				write_desired(merged, change);
				add_update(result, change);
				accept_change(accepted_orders, change);
			}
		}
		else
		{
			gchar *identity = merge_identity(change->section,
							 change->key);
			const ConfigEditOrder *saved_order = NULL;

			if (journal_value_equal(journal, change->section,
						change->key, current))
				saved_order = config_edit_order_table_get_identity(
					old_orders, identity);
			g_free(identity);
			if (saved_order && change->order &&
			    config_edit_order_compare(change->order,
						      saved_order) > 0)
			{
				write_desired(merged, change);
				add_update(result, change);
				accept_change(accepted_orders, change);
			}
			else if (saved_order)
			{
				g_debug("Shared setting %s.%s keeps the newer "
					"ordered value",
					change->section, change->key);
				add_conflict(result, change, current, TRUE);
			}
			else
			{
				g_debug("Shared setting conflict for %s.%s; "
					"keeping the saved value %s",
					change->section, change->key,
					current ? current : "(removed)");
				add_conflict(result, change, current, FALSE);
			}
		}
		g_free(current);
	}
	result->orders = build_final_orders(old_orders, journal, merged,
					    accepted_orders);
	g_hash_table_destroy(old_orders);
	g_hash_table_destroy(accepted_orders);
	if (journal)
		xmms_cfg_free(journal);
	g_free(journal_path);
}
