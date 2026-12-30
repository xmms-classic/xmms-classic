/*
 * XMMS - Cross-platform multimedia player
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include "main_internal.h"
#include "cvr_default.h"
#include "config_eq.h"
#include "eq_state.h"
#include "window_layout.h"
#include "config_persist.h"
#include "config_merge.h"
#include "config_journal.h"
#include "libxmms/xmms_paths.h"
#include "instance_identity.h"
#include "config_save.h"
#include "libxmms/configupdate_internal.h"

static ConfigPersistWriter *config_writer;
static ConfigMergeState *config_merge;
static ConfigSaveObserver config_observer;
static gpointer config_observer_data;
static gboolean config_save_failing;
static guint config_failure_serial;
static gint config_notify_scheduled;
static gchar *config_startup_error;
static gint config_submit_sequence;

static void config_save_writer_notify(gpointer data);

static ConfigMergeState *config_merge_get(void)
{
	if (!config_merge)
		config_merge = config_merge_state_new();
	return config_merge;
}

gboolean config_save_note_update(const gchar *section, const gchar *key,
				 const gchar *value)
{
	return config_merge_state_note_update(config_merge_get(), section,
					      key, value);
}

gboolean config_save_get_update(const gchar *section, const gchar *key,
				gchar **value)
{
	if (!config_merge)
		return FALSE;
	return config_merge_state_update_get(config_merge, section, key,
					     value);
}

static gboolean config_save_apply_changes(const XmmsCfgChange *changes,
					  guint n_changes, gpointer data)
{
	guint i;

	(void) data;
	for (i = 0; i < n_changes; i++)
	{
		if (!changes[i].section || !changes[i].section[0] ||
		    !changes[i].key || !changes[i].key[0])
			return FALSE;
	}
	if (n_changes == 0)
		return TRUE;
	for (i = 0; i < n_changes; i++)
		config_save_note_update(changes[i].section, changes[i].key,
					changes[i].value);
	save_config();
	return TRUE;
}

static void config_save_eq_edited(gpointer data)
{
	(void) data;
	config_merge_state_note_equalizer(config_merge_get(),
					  cfg.equalizer_preamp,
					  cfg.equalizer_bands);
}

void config_save_note_loaded(ConfigFile *cfgfile)
{
	ConfigMergeState *state = config_merge_get();

	xmms_cfg_set_change_handler(config_save_apply_changes, NULL);
	eq_state_set_edited_func(config_save_eq_edited, NULL);
	ConfigSnapshot defaults = { 0 };
	GList *section_node;
	guint i;

	g_free(config_startup_error);
	config_startup_error = NULL;
	config_merge_state_reset_file(state, cfgfile);
	defaults.cfgfile = xmms_cfg_new();
	config_snapshot_fill(defaults.cfgfile, &defaults, FALSE);
	for (section_node = defaults.cfgfile->sections; section_node;
	     section_node = g_list_next(section_node))
	{
		ConfigSection *section = section_node->data;
		GList *line_node;

		for (line_node = section->lines; line_node;
		     line_node = g_list_next(line_node))
		{
			ConfigLine *line = line_node->data;

			config_merge_state_note_default(state, section->name,
							line->key,
							line->value);
		}
	}
	for (i = 0; defaults.removals && i < defaults.removals->len; i++)
	{
		ConfigMergeKey *key = g_ptr_array_index(defaults.removals, i);

		config_merge_state_note_default(state, key->section, key->key,
						NULL);
	}
	if (defaults.removals)
		g_ptr_array_free(defaults.removals, TRUE);
	xmms_cfg_free(defaults.cfgfile);
}

gboolean config_save_key_loaded(const gchar *section, const gchar *key)
{
	return config_merge_state_has_baseline(config_merge, section, key);
}

gboolean config_save_key_pending(const gchar *section, const gchar *key)
{
	return config_merge_state_key_pending(config_merge, section, key);
}

gboolean config_save_key_modified(const gchar *section, const gchar *key,
				  const gchar *current)
{
	return config_merge_state_key_modified(config_merge, section, key,
					       current);
}

void config_save_note_external(const gchar *section, const gchar *key,
			       const gchar *value)
{
	config_merge_state_note_external(config_merge_get(), section, key,
					 value);
}

void config_save_note_local(const gchar *section, const gchar *key)
{
	config_merge_state_note_local(config_merge_get(), section, key);
}

void config_save_observe_order(const gchar *section, const gchar *key,
			       const ConfigEditOrder *order)
{
	config_merge_state_observe_order(config_merge_get(), section, key,
					 order);
}

gboolean config_save_order_stale(const gchar *section, const gchar *key,
				 const ConfigEditOrder *order)
{
	return config_merge_state_order_stale(config_merge_get(), section, key,
					     order);
}

void config_save_note_startup_error(const gchar *error)
{
	g_free(config_startup_error);
	config_startup_error = error ? g_strdup(error) : NULL;
	if (!config_startup_error || !config_observer)
		return;
	if (!config_save_failing)
	{
		config_save_failing = TRUE;
		config_failure_serial++;
	}
	config_observer(TRUE, config_startup_error, config_failure_serial,
			config_observer_data);
}

static gboolean config_save_deliver(gpointer data)
{
	ConfigSaveObserver observer;
	gpointer observer_data;
	gchar *error;
	gboolean ok;

	(void) data;
	g_atomic_int_set(&config_notify_scheduled, 0);
	if (!config_writer)
		return G_SOURCE_REMOVE;
	ok = config_persist_writer_last_ok(config_writer);
	error = config_persist_writer_dup_error(config_writer);
	observer = config_observer;
	observer_data = config_observer_data;
	if (!ok && error)
	{
		if (!config_save_failing)
		{
			config_save_failing = TRUE;
			config_failure_serial++;
		}
		if (observer)
			observer(TRUE, error, config_failure_serial,
				 observer_data);
	}
	else if (ok && config_save_failing)
	{
		config_save_failing = FALSE;
		if (observer)
			observer(FALSE, NULL, config_failure_serial,
				 observer_data);
	}
	g_free(error);
	config_reconciliation_apply();
	return G_SOURCE_REMOVE;
}

static void config_save_writer_notify(gpointer data)
{
	(void) data;
	if (g_atomic_int_compare_and_exchange(&config_notify_scheduled,
					      0, 1))
		g_idle_add(config_save_deliver, NULL);
}

static void config_snapshot_complete(gpointer data, gpointer snapshot_data,
				     gboolean ok, const gchar *error)
{
	ConfigSnapshot *snapshot = snapshot_data;

	(void) data;
	(void) error;
	if (ok)
	{
		gboolean reconcile;

		g_free(config_startup_error);
		config_startup_error = NULL;
		config_merge_state_commit(config_merge, snapshot->plan,
					  snapshot->result);
		config_eq_snapshot_complete(&snapshot->eq, TRUE);
		config_merge_state_equalizer_complete(config_merge,
						      snapshot->eq.order);
		if (snapshot->sequence !=
		    (guint64) g_atomic_int_get(&config_submit_sequence))
			return;
		reconcile = snapshot->eq.committed_valid &&
			!snapshot->eq.blocked &&
			(snapshot->eq.conflict ||
			 !config_eq_curve_values_equal(
				 snapshot->eq.desired_preamp,
				 snapshot->eq.desired_bands,
				 snapshot->eq.committed_preamp,
				 snapshot->eq.committed_bands));
		if (reconcile)
			config_snapshot_record_reconciliation(&snapshot->eq);
		else
			config_reconciliation_clear();
	}
	else
		config_eq_snapshot_complete(&snapshot->eq, FALSE);
}

static ConfigPersistWriter *config_writer_get(void)
{
	if (!config_writer)
	{
		config_writer = config_persist_writer_new(
			config_persist_default_file_ops(), NULL,
			config_snapshot_serialize, config_snapshot_free);
		config_persist_writer_set_notify(config_writer,
						 config_save_writer_notify,
						 NULL);
		config_persist_writer_set_complete(config_writer,
						   config_snapshot_complete,
						   NULL);
		config_persist_writer_set_error_detail(config_writer,
						       config_snapshot_error_detail);
		config_persist_writer_set_post_write(config_writer,
						     config_snapshot_post_write,
						     NULL);
	}
	return config_writer;
}

static void config_save_submit_snapshot(ConfigSnapshot *snapshot)
{
	snapshot->sequence =
		(guint64) g_atomic_int_add(&config_submit_sequence, 1) + 1;
	config_persist_writer_submit(config_writer_get(), snapshot->filename,
				      snapshot);
}

void config_save_schedule_eq_migration(void)
{
	ConfigSnapshot *snapshot = g_new0(ConfigSnapshot, 1);

	snapshot->filename = xmms_user_path("config");
	snapshot->cfgfile = xmms_cfg_new();
	snapshot->plan = g_new0(ConfigMergePlan, 1);
	snapshot->plan->changes =
		g_ptr_array_new_with_free_func(config_merge_change_free);
	config_eq_snapshot_migration(&snapshot->eq, cfg.equalizer_preamp,
				     cfg.equalizer_bands);
	snapshot->eq.order = config_merge_state_next_order(
		config_merge_get());
	config_save_submit_snapshot(snapshot);
}

void config_save_set_observer(ConfigSaveObserver observer, gpointer data)
{
	gchar *error;

	config_observer = observer;
	config_observer_data = data;
	if (!observer)
		return;
	if (config_startup_error)
	{
		if (!config_save_failing)
		{
			config_save_failing = TRUE;
			config_failure_serial++;
		}
		observer(TRUE, config_startup_error, config_failure_serial,
			 data);
		return;
	}
	if (!config_writer || config_persist_writer_last_ok(config_writer))
		return;
	error = config_persist_writer_dup_error(config_writer);
	if (!error)
		return;
	if (!config_save_failing)
	{
		config_save_failing = TRUE;
		config_failure_serial++;
	}
	observer(TRUE, error, config_failure_serial, data);
	g_free(error);
}

void config_save_retry(void)
{
	if (config_startup_error)
		save_config();
	if (config_writer)
		config_persist_writer_retry(config_writer);
}

void config_save_begin_shutdown(void)
{
	if (config_writer)
		config_persist_writer_shutdown_begin(config_writer);
}

gboolean config_save_shutdown_pending(void)
{
	return config_writer ?
		config_persist_writer_pending(config_writer) : FALSE;
}

gboolean config_save_shutdown_ok(void)
{
	if (config_startup_error)
		return FALSE;
	return config_writer ?
		config_persist_writer_last_ok(config_writer) : TRUE;
}

gchar *config_save_shutdown_error(void)
{
	if (config_startup_error)
		return g_strdup(config_startup_error);
	return config_writer ?
		config_persist_writer_dup_error(config_writer) : NULL;
}

void config_save_shutdown_retry(void)
{
	if (config_startup_error)
	{
		save_config();
		if (config_writer)
			config_persist_writer_shutdown_begin(config_writer);
	}
	if (config_writer)
		config_persist_writer_retry(config_writer);
}

void config_save_shutdown_cleanup(void)
{
	xmms_cfg_set_change_handler(NULL, NULL);
	eq_state_set_edited_func(NULL, NULL);
	if (config_writer)
	{
		config_persist_writer_free(config_writer);
		config_writer = NULL;
	}
	config_merge_state_free(config_merge);
	config_merge = NULL;
	g_free(config_startup_error);
	config_startup_error = NULL;
	config_save_failing = FALSE;
	config_failure_serial = 0;
	g_atomic_int_set(&config_submit_sequence, 0);
	config_reconciliation_clear();
}

gboolean config_save_flush(void)
{
	gboolean ok = config_writer ?
		config_persist_writer_flush(config_writer) : TRUE;

	config_reconciliation_apply();
	return ok;
}

void save_config(void)
{
	GList *d_iplist;
	gchar *temp;
	gchar *filename;
	ConfigFile *cfgfile;
	ConfigSnapshot *snapshot;
	if (cfg.save_window_position)
		skinnedwin_layout_sync();
	if (cfg.disabled_iplugins)
		g_free(cfg.disabled_iplugins);
	if (disabled_iplugins && (g_list_length(disabled_iplugins) > 0))
	{
		d_iplist = disabled_iplugins;
		cfg.disabled_iplugins = g_strdup(g_basename(((InputPlugin *) d_iplist->data)->filename));
		d_iplist = d_iplist->next;
		while (d_iplist != NULL)
		{
			temp = cfg.disabled_iplugins;
			cfg.disabled_iplugins = g_strconcat(temp, ",", g_basename(((InputPlugin *) d_iplist->data)->filename), NULL);
			g_free(temp);
			d_iplist = d_iplist->next;
		}
	}
	else
		cfg.disabled_iplugins = g_strdup("");
	filename = xmms_user_path("config");
	snapshot = g_new0(ConfigSnapshot, 1);
	snapshot->filename = filename;
	snapshot->cfgfile = xmms_cfg_new();
	cfgfile = snapshot->cfgfile;
	config_snapshot_fill(cfgfile, snapshot, TRUE);
	config_eq_snapshot_prepare(&snapshot->eq, cfg.equalizer_preamp,
				   cfg.equalizer_bands);
	{
		gboolean need_order = snapshot->eq.enabled &&
			!snapshot->eq.blocked &&
			(!snapshot->eq.unchanged ||
			 (snapshot->eq.baseline_valid &&
			  snapshot->eq.baseline_legacy));

		snapshot->eq.order = config_merge_state_equalizer_order(
			config_merge_get(), cfg.equalizer_preamp,
			cfg.equalizer_bands, need_order);
	}
	snapshot->plan = config_merge_plan_capture(
		config_merge_get(), snapshot->cfgfile, snapshot->removals);
	config_save_submit_snapshot(snapshot);
}
