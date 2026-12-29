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

typedef struct
{
	gchar *filename;
	ConfigFile *cfgfile;
	GPtrArray *removals;
	ConfigEqSnapshot eq;
	ConfigMergePlan *plan;
	ConfigMergeResult *result;
	gchar *sync_payload;
	gsize sync_length;
}
ConfigSnapshot;

static ConfigPersistWriter *config_writer;
static ConfigMergeState *config_merge;
static ConfigSaveObserver config_observer;
static gpointer config_observer_data;
static gboolean config_save_failing;
static guint config_failure_serial;
static gint config_notify_scheduled;

static void config_save_writer_notify(gpointer data);

static ConfigMergeState *config_merge_get(void)
{
	if (!config_merge)
		config_merge = config_merge_state_new();
	return config_merge;
}

void config_save_note_loaded(ConfigFile *cfgfile)
{
	config_merge_state_reset_file(config_merge_get(), cfgfile);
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

static void config_snapshot_free(gpointer data)
{
	ConfigSnapshot *snapshot = data;

	config_eq_snapshot_clear(&snapshot->eq);
	config_merge_plan_free(snapshot->plan);
	config_merge_result_free(snapshot->result);
	g_free(snapshot->sync_payload);
	xmms_cfg_free(snapshot->cfgfile);
	if (snapshot->removals)
		g_ptr_array_free(snapshot->removals, TRUE);
	g_free(snapshot->filename);
	g_free(snapshot);
}

static void snapshot_remove(ConfigSnapshot *snapshot, ConfigFile *cfgfile,
			    const gchar *section, const gchar *key);

static void snapshot_note_removal(const gchar *section, const gchar *key,
				  gpointer data)
{
	ConfigSnapshot *snapshot = data;

	snapshot_remove(snapshot, snapshot->cfgfile, section, key);
}

static void snapshot_remove(ConfigSnapshot *snapshot, ConfigFile *cfgfile,
			    const gchar *section, const gchar *key)
{
	if (!snapshot->removals)
		snapshot->removals = g_ptr_array_new_with_free_func(
			config_merge_key_free);
	g_ptr_array_add(snapshot->removals,
			config_merge_key_new(section, key));
	xmms_cfg_remove_key(cfgfile, (gchar *) section, (gchar *) key);
}

static gchar *config_snapshot_serialize(gpointer data, gsize *length)
{
	ConfigSnapshot *snapshot = data;
	ConfigFile *merged = xmms_cfg_open_file(snapshot->filename);
	gboolean existed = merged != NULL;
	gchar *buffer;

	if (!merged)
		merged = xmms_cfg_new();
	if (snapshot->plan)
		config_merge_plan_apply(snapshot->plan, merged,
					snapshot->filename, &snapshot->result);
	if (!config_eq_snapshot_apply(&snapshot->eq, snapshot->filename,
				      existed, merged))
	{
		xmms_cfg_free(merged);
		return NULL;
	}
	g_free(snapshot->sync_payload);
	snapshot->sync_payload = config_journal_build(
		snapshot->plan, merged, &snapshot->sync_length);
	buffer = eq_store_config_serialize(merged, length);
	xmms_cfg_free(merged);
	return buffer;
}

static void config_snapshot_post_write(gpointer data, const gchar *filename,
				       gpointer snapshot_data, gboolean ok)
{
	ConfigSnapshot *snapshot = snapshot_data;

	(void) data;
	if (ok)
		config_journal_write(filename, snapshot->sync_payload,
				     snapshot->sync_length);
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
		config_merge_state_commit(config_merge, snapshot->plan,
					  snapshot->result);
	config_eq_snapshot_complete(&snapshot->eq, ok);
}

static gchar *config_snapshot_error_detail(gpointer data)
{
	ConfigSnapshot *snapshot = data;

	return config_eq_snapshot_error_detail(&snapshot->eq);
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
}

gboolean config_save_flush(void)
{
	return config_writer ? config_persist_writer_flush(config_writer) :
		TRUE;
}

void save_config(void)
{
	GList *d_iplist, *node;
	gchar *temp;
	gchar *filename, *str;
	gint i;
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
	xmms_cfg_write_boolean(cfgfile, "xmms", "allow_multiple_instances", cfg.allow_multiple_instances);
	xmms_cfg_write_boolean(cfgfile, "xmms", "use_realtime", cfg.use_realtime);
	xmms_cfg_write_boolean(cfgfile, "xmms", "always_show_cb", cfg.always_show_cb);
	xmms_cfg_write_boolean(cfgfile, "xmms", "convert_underscore", cfg.convert_underscore);
	xmms_cfg_write_boolean(cfgfile, "xmms", "convert_%20", cfg.convert_twenty);
	xmms_cfg_write_boolean(cfgfile, "xmms", "show_numbers_in_pl", cfg.show_numbers_in_pl);
	xmms_cfg_write_boolean(cfgfile, "xmms", "snap_windows", cfg.snap_windows);
	xmms_cfg_write_boolean(cfgfile, "xmms", "save_window_positions", cfg.save_window_position);
	xmms_cfg_write_boolean(cfgfile, "xmms", "dim_titlebar", cfg.dim_titlebar);
	xmms_cfg_write_boolean(cfgfile, "xmms", "use_pl_metadata", cfg.use_pl_metadata);
	xmms_cfg_write_boolean(cfgfile, "xmms", "get_info_on_load", cfg.get_info_on_load);
	xmms_cfg_write_boolean(cfgfile, "xmms", "get_info_on_demand", cfg.get_info_on_demand);
	xmms_cfg_write_boolean(cfgfile, "xmms", "eq_doublesize_linked", cfg.eq_doublesize_linked);
	xmms_cfg_write_boolean(cfgfile, "xmms", "no_playlist_advance", cfg.no_playlist_advance);
	xmms_cfg_write_boolean(cfgfile, "xmms", "sort_jump_to_file", cfg.sort_jump_to_file);
	xmms_cfg_write_boolean(cfgfile, "xmms", "smooth_title_scroll", cfg.smooth_title_scroll);
	xmms_cfg_write_boolean(cfgfile, "xmms", "use_backslash_as_dir_delimiter", cfg.use_backslash_as_dir_delimiter);
	window_geometry_write_config(cfgfile, &cfg);
	window_positions_write_config_tracked(cfgfile, &cfg,
					      snapshot_note_removal, snapshot);
	if (cfg.save_window_position)
		window_layout_write_config_tracked(cfgfile,
						    snapshot_note_removal,
						    snapshot);
	xmms_cfg_write_boolean(cfgfile, "xmms", "player_shaded", cfg.player_shaded);
	xmms_cfg_write_boolean(cfgfile, "xmms", "player_visible", cfg.player_visible);
	xmms_cfg_write_boolean(cfgfile, "xmms", "shuffle", cfg.shuffle);
	xmms_cfg_write_boolean(cfgfile, "xmms", "repeat", cfg.repeat);
	xmms_cfg_write_boolean(cfgfile, "xmms", "doublesize",
			       cfg.skin_baseline_scale > 1);
	xmms_cfg_write_boolean(cfgfile, "xmms", "skin_autoscale", cfg.skin_autoscale);
	xmms_cfg_write_boolean(cfgfile, "xmms", "skin_enlarge", cfg.skin_enlarge);
	xmms_cfg_write_float(cfgfile, "xmms", "skin_scale", cfg.skin_scale);
	xmms_cfg_write_boolean(cfgfile, "xmms", "autoscroll_songname", cfg.autoscroll);
	xmms_cfg_write_int(cfgfile, "xmms", "timer_mode", cfg.timer_mode);
	xmms_cfg_write_boolean(cfgfile, "xmms", "timer_minutes_only", cfg.timer_minutes_only);
	xmms_cfg_write_int(cfgfile, "xmms", "vis_type", cfg.vis_type);
	xmms_cfg_write_int(cfgfile, "xmms", "analyzer_mode", cfg.analyzer_mode);
	xmms_cfg_write_int(cfgfile, "xmms", "analyzer_type", cfg.analyzer_type);
	xmms_cfg_write_boolean(cfgfile, "xmms", "analyzer_peaks", cfg.analyzer_peaks);
	xmms_cfg_write_int(cfgfile, "xmms", "scope_mode", cfg.scope_mode);
	xmms_cfg_write_int(cfgfile, "xmms", "vu_mode", cfg.vu_mode);
	xmms_cfg_write_int(cfgfile, "xmms", "vis_refresh_rate", cfg.vis_refresh);
	xmms_cfg_write_int(cfgfile, "xmms", "analyzer_falloff", cfg.analyzer_falloff);
	xmms_cfg_write_int(cfgfile, "xmms", "peaks_falloff", cfg.peaks_falloff);
	xmms_cfg_write_boolean(cfgfile, "xmms", "playlist_shaded", cfg.playlist_shaded);
	xmms_cfg_write_boolean(cfgfile, "xmms", "playlist_visible", cfg.playlist_visible);
	xmms_cfg_write_boolean(cfgfile, "xmms", "playlist_transparent", cfg.playlist_transparent);
	xmms_cfg_write_string(cfgfile, "xmms", "playlist_font", cfg.playlist_font);
	if (playlist_font_scale_from_config)
		xmms_cfg_write_int(cfgfile, "xmms", "playlist_font_scale", cfg.playlist_font_scale);
	else
		snapshot_remove(snapshot, cfgfile, "xmms",
				"playlist_font_scale");
	xmms_cfg_write_boolean(cfgfile, "xmms", "use_fontsets", cfg.use_fontsets);
	xmms_cfg_write_boolean(cfgfile, "xmms", "mainwin_use_xfont", cfg.mainwin_use_xfont);
	xmms_cfg_write_string(cfgfile, "xmms", "mainwin_font", cfg.mainwin_font);
	xmms_cfg_write_int(cfgfile,
			   (gchar *) instance_identity_config_section(),
			   "playlist_position", get_playlist_position());
	xmms_cfg_write_int(cfgfile, "xmms", "snap_distance", cfg.snap_distance);
	if (cfg.save_window_position)
		xmms_cfg_write_int(cfgfile, "xmms", "window_scale",
				   cfg.enlarge_view_active ?
				   cfg.skin_baseline_scale : cfg.doublesize + 1);
	xmms_cfg_write_boolean(cfgfile, "xmms", "equalizer_visible", cfg.equalizer_visible);
	xmms_cfg_write_boolean(cfgfile, "xmms", "equalizer_shaded", cfg.equalizer_shaded);
	xmms_cfg_write_boolean(cfgfile, "xmms", "equalizer_active", cfg.equalizer_active);
	xmms_cfg_write_boolean(cfgfile, "xmms", "equalizer_autoload", cfg.equalizer_autoload);
	xmms_cfg_write_boolean(cfgfile, "xmms", "easy_move", cfg.easy_move);
	xmms_cfg_write_boolean(cfgfile, "xmms", "use_eplugins", cfg.use_eplugins);
	xmms_cfg_write_boolean(cfgfile, "xmms", "always_on_top", cfg.always_on_top);
	xmms_cfg_write_boolean(cfgfile, "xmms", "sticky", cfg.sticky);
	xmms_cfg_write_boolean(cfgfile, "xmms", "random_skin_on_play", cfg.random_skin_on_play);
	xmms_cfg_write_boolean(cfgfile, "xmms", "pause_between_songs", cfg.pause_between_songs);
	xmms_cfg_write_int(cfgfile, "xmms", "pause_between_songs_time", cfg.pause_between_songs_time);
	xmms_cfg_write_int(cfgfile, "xmms", "mouse_wheel_change", cfg.mouse_change);
	xmms_cfg_write_boolean(cfgfile, "xmms", "show_wm_decorations", cfg.show_wm_decorations);
	xmms_cfg_write_string(cfgfile, "xmms", "eqpreset_default_file", cfg.eqpreset_default_file);
	xmms_cfg_write_string(cfgfile, "xmms", "eqpreset_extension", cfg.eqpreset_extension);
	if (skin->path)
		xmms_cfg_write_string(cfgfile, "xmms", "skin", skin->path);
	else
		snapshot_remove(snapshot, cfgfile, "xmms", "skin");
	if (get_current_output_plugin())
		xmms_cfg_write_string(cfgfile, "xmms", "output_plugin",
				      g_basename(get_current_output_plugin()->filename));
	else
		snapshot_remove(snapshot, cfgfile, "xmms", "output_plugin");

	str = general_stringify_enabled_list();
	if (str)
	{
		xmms_cfg_write_string(cfgfile, "xmms", "enabled_gplugins", str);
		g_free(str);
	}
	else
		snapshot_remove(snapshot, cfgfile, "xmms",
				"enabled_gplugins");

	str = vis_stringify_enabled_list();
	if (str)
	{
		xmms_cfg_write_string(cfgfile, "xmms", "enabled_vplugins", str);
		g_free(str);
	}
	else
		snapshot_remove(snapshot, cfgfile, "xmms",
				"enabled_vplugins");

	str = effect_stringify_enabled_list();
	if (str)
	{
		xmms_cfg_write_string(cfgfile, "xmms", "enabled_eplugins", str);
		g_free(str);
	}
	else
		snapshot_remove(snapshot, cfgfile, "xmms",
				"enabled_eplugins");

	xmms_cfg_write_string(cfgfile, "xmms", "disabled_iplugins", cfg.disabled_iplugins);
	if (cfg.filesel_path)
		xmms_cfg_write_string(cfgfile, "xmms", "filesel_path", cfg.filesel_path);
	if (cfg.playlist_path)
		xmms_cfg_write_string(cfgfile, "xmms", "playlist_path", cfg.playlist_path);
	xmms_cfg_write_int(cfgfile, "xmms", "url_history_length", g_list_length(cfg.url_history));
	for (node = cfg.url_history, i = 1; node; node = g_list_next(node), i++)
	{
		str = g_strdup_printf("url_history%d", i);
		xmms_cfg_write_string(cfgfile, "xmms", str, node->data);
		g_free(str);
	}
	xmms_cfg_write_string(cfgfile, "xmms", "generic_title_format", cfg.gentitle_format);
	if (cvr_default_marker_applied())
		xmms_cfg_write_boolean(cfgfile, CVR_DEFAULT_SECTION,
				       CVR_DEFAULT_MARKER_KEY, TRUE);

	config_eq_snapshot_prepare(&snapshot->eq, cfg.equalizer_preamp,
				   cfg.equalizer_bands);
	snapshot->plan = config_merge_plan_capture(
		config_merge_get(), snapshot->cfgfile, snapshot->removals);
	config_persist_writer_submit(config_writer_get(), snapshot->filename,
				      snapshot);
}
