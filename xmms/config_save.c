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
#include "window_layout.h"
#include "config_persist.h"
#include "config_merge.h"
#include "config_journal.h"
#include "libxmms/xmms_paths.h"
#include "instance_identity.h"
#include "config_save.h"

static ConfigPersistWriter *config_writer;
static ConfigMergeState *config_merge;
static ConfigSaveObserver config_observer;
static gpointer config_observer_data;
static gboolean config_save_failing;
static guint config_failure_serial;
static gint config_notify_scheduled;

void config_merge_change_free(gpointer data)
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


static GPtrArray *config_conflicts_process(gboolean notify)
{
	GPtrArray *messages = config_conflicts_take_messages();
	guint i;

	if (notify && messages->len)
	{
		GString *joined = g_string_new(NULL);
		ConfigSaveObserver observer = config_observer;
		gpointer observer_data = config_observer_data;
		guint serial;

		for (i = 0; i < messages->len; i++)
		{
			if (i)
				g_string_append_c(joined, '\n');
			g_string_append(joined, g_ptr_array_index(messages, i));
		}
		config_save_failing = TRUE;
		serial = ++config_failure_serial;
		if (observer)
			observer(TRUE, joined->str, serial, observer_data);
		g_string_free(joined, TRUE);
	}
	return messages;
}

gchar **config_save_take_conflicts(void)
{
	GPtrArray *messages = config_conflicts_process(FALSE);
	gchar **result = g_new0(gchar *, messages->len + 1);
	guint i;

	for (i = 0; i < messages->len; i++)
		result[i] = g_strdup(g_ptr_array_index(messages, i));
	g_ptr_array_free(messages, TRUE);
	return result;
}

gboolean config_save_has_conflicts(void)
{
	return config_conflicts_pending();
}

static void config_save_writer_notify(gpointer data);

static ConfigMergeState *config_merge_get(void)
{
	if (!config_merge)
		config_merge = config_merge_state_new();
	return config_merge;
}

void config_save_note_loaded(ConfigFile *cfgfile)
{
	ConfigMergeState *state = config_merge_get();
	ConfigSnapshot defaults = { 0 };
	GList *section_node;
	guint i;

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
	{
		GPtrArray *messages = config_conflicts_process(TRUE);

		if (messages)
			g_ptr_array_free(messages, TRUE);
	}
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
		config_merge_state_commit(config_merge, snapshot->plan,
					  snapshot->result);
		config_eq_snapshot_complete(&snapshot->eq, TRUE);
		config_snapshot_record_conflicts(snapshot->result,
						 &snapshot->eq);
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

void config_save_schedule_eq_migration(void)
{
	ConfigSnapshot *snapshot = g_new0(ConfigSnapshot, 1);

	snapshot->filename = xmms_user_path("config");
	snapshot->cfgfile = xmms_cfg_new();
	config_eq_snapshot_migration(&snapshot->eq, cfg.equalizer_preamp,
				     cfg.equalizer_bands);
	config_persist_writer_submit(config_writer_get(), snapshot->filename,
				      snapshot);
}

void config_save_set_observer(ConfigSaveObserver observer, gpointer data)
{
	gchar *error;

	config_observer = observer;
	config_observer_data = data;
	if (!observer || !config_writer ||
	    config_persist_writer_last_ok(config_writer))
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
	return config_writer ?
		config_persist_writer_last_ok(config_writer) : TRUE;
}

gchar *config_save_shutdown_error(void)
{
	return config_writer ?
		config_persist_writer_dup_error(config_writer) : NULL;
}

void config_save_shutdown_retry(void)
{
	if (config_writer)
		config_persist_writer_retry(config_writer);
}

void config_save_shutdown_cleanup(void)
{
	if (!config_writer)
		return;
	config_persist_writer_free(config_writer);
	config_writer = NULL;
	config_merge_state_free(config_merge);
	config_merge = NULL;
	config_save_failing = FALSE;
	config_failure_serial = 0;
	{
		GPtrArray *messages = config_conflicts_process(FALSE);

		if (messages)
			g_ptr_array_free(messages, TRUE);
	}
}

gboolean config_save_flush(void)
{
	gboolean ok = config_writer ?
		config_persist_writer_flush(config_writer) : TRUE;
	GPtrArray *messages = config_conflicts_process(TRUE);

	if (messages)
		g_ptr_array_free(messages, TRUE);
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
	snapshot->plan = config_merge_plan_capture(
		config_merge_get(), snapshot->cfgfile, snapshot->removals);
	config_persist_writer_submit(config_writer_get(), snapshot->filename,
				      snapshot);
}
