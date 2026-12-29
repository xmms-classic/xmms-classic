#include "config_journal.h"
#include "config_save.h"

#include "main_internal.h"
#include "cvr_default.h"
#include "window_layout.h"
#include "instance_identity.h"

#include <errno.h>
#include <glib/gstdio.h>
#include <string.h>

#include "config_persist.h"
#include "eq_store_format.h"

gchar *config_journal_build(ConfigMergePlan *plan, ConfigFile *merged,
			    gsize *length)
{
	ConfigFile *journal = xmms_cfg_new();
	gchar *buffer;
	GList *section_node;

	(void) plan;
	if (merged)
	{
		for (section_node = merged->sections; section_node;
		     section_node = g_list_next(section_node))
		{
			ConfigSection *section = section_node->data;
			GList *line_node;

			if (g_strcmp0(section->name, "xmms") != 0)
				continue;
			for (line_node = section->lines; line_node;
			     line_node = g_list_next(line_node))
			{
				ConfigLine *line = line_node->data;

				xmms_cfg_write_string(journal, section->name,
						      line->key, line->value);
			}
		}
	}
	buffer = eq_store_config_serialize(journal, length);
	xmms_cfg_free(journal);
	return buffer;
}

gboolean config_journal_write(const gchar *filename, const gchar *payload,
			      gsize length, gchar **error)
{
	gchar *path = g_strconcat(filename, ".sync", NULL);
	gboolean ok;

	if (error)
		*error = NULL;
	if (!payload || length == 0)
	{
		if (g_remove(path) == 0 || errno == ENOENT)
			ok = TRUE;
		else
		{
			ok = FALSE;
			if (error)
				*error = g_strdup_printf(
					"journal-remove: %s", g_strerror(errno));
		}
	}
	else
	{
		gchar *write_error = NULL;

		ok = config_persist_write_atomic(
			config_persist_default_file_ops(), NULL, path, payload,
			length, &write_error);
		if (!ok && error)
			*error = g_strdup_printf(
				"journal-write: %s",
				write_error ? write_error : "unknown error");
		g_free(write_error);
	}
	g_free(path);
	return ok;
}

static void snapshot_record_remove(ConfigSnapshot *snapshot,
				   ConfigFile *cfgfile,
				   const gchar *section, const gchar *key)
{
	if (snapshot)
	{
		if (!snapshot->removals)
			snapshot->removals = g_ptr_array_new_with_free_func(
				config_merge_key_free);
		g_ptr_array_add(snapshot->removals,
				config_merge_key_new(section, key));
	}
	xmms_cfg_remove_key(cfgfile, (gchar *) section, (gchar *) key);
}

static void snapshot_note_removal(const gchar *section, const gchar *key,
				  gpointer data)
{
	ConfigSnapshot *snapshot = data;

	snapshot_record_remove(snapshot, snapshot->cfgfile, section, key);
}

static void fill_write_string(ConfigFile *cfgfile, const gchar *section,
			      const gchar *key, const gchar *value)
{
	if (value)
		xmms_cfg_write_string(cfgfile, (gchar *) section,
				      (gchar *) key, (gchar *) value);
}

static void fill_string_or_remove(ConfigFile *cfgfile, ConfigSnapshot *snapshot,
				 const gchar *key, const gchar *value)
{
	if (value)
		xmms_cfg_write_string(cfgfile, "xmms", (gchar *) key,
				      (gchar *) value);
	else
		snapshot_record_remove(snapshot, cfgfile, "xmms", key);
}

void config_snapshot_fill(ConfigFile *cfgfile, ConfigSnapshot *snapshot,
			  gboolean live)
{
	GList *node;
	gchar *str;
	gint i;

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
	fill_write_string(cfgfile, "xmms", "playlist_font", cfg.playlist_font);
	if (playlist_font_scale_from_config)
		xmms_cfg_write_int(cfgfile, "xmms", "playlist_font_scale", cfg.playlist_font_scale);
	else
		snapshot_record_remove(snapshot, cfgfile, "xmms",
				       "playlist_font_scale");
	xmms_cfg_write_boolean(cfgfile, "xmms", "use_fontsets", cfg.use_fontsets);
	xmms_cfg_write_boolean(cfgfile, "xmms", "mainwin_use_xfont", cfg.mainwin_use_xfont);
	fill_write_string(cfgfile, "xmms", "mainwin_font", cfg.mainwin_font);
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
	fill_write_string(cfgfile, "xmms", "eqpreset_default_file", cfg.eqpreset_default_file);
	fill_write_string(cfgfile, "xmms", "eqpreset_extension", cfg.eqpreset_extension);
	if (skin && skin->path)
		xmms_cfg_write_string(cfgfile, "xmms", "skin", skin->path);
	else
		snapshot_record_remove(snapshot, cfgfile, "xmms", "skin");
	if (live)
	{
		if (get_current_output_plugin())
			xmms_cfg_write_string(cfgfile, "xmms", "output_plugin",
					      g_basename(
						      get_current_output_plugin()->filename));
		else
			snapshot_record_remove(snapshot, cfgfile, "xmms",
					       "output_plugin");
		str = general_stringify_enabled_list();
		if (str)
		{
			xmms_cfg_write_string(cfgfile, "xmms",
					      "enabled_gplugins", str);
			g_free(str);
		}
		else
			snapshot_record_remove(snapshot, cfgfile, "xmms",
					       "enabled_gplugins");
		str = vis_stringify_enabled_list();
		if (str)
		{
			xmms_cfg_write_string(cfgfile, "xmms",
					      "enabled_vplugins", str);
			g_free(str);
		}
		else
			snapshot_record_remove(snapshot, cfgfile, "xmms",
					       "enabled_vplugins");
		str = effect_stringify_enabled_list();
		if (str)
		{
			xmms_cfg_write_string(cfgfile, "xmms",
					      "enabled_eplugins", str);
			g_free(str);
		}
		else
			snapshot_record_remove(snapshot, cfgfile, "xmms",
					       "enabled_eplugins");
	}
	else
	{
		if (cfg.outputplugin)
			xmms_cfg_write_string(cfgfile, "xmms", "output_plugin",
					      g_basename(cfg.outputplugin));
		else
			snapshot_record_remove(snapshot, cfgfile, "xmms",
					       "output_plugin");
		fill_string_or_remove(cfgfile, snapshot, "enabled_gplugins",
				      cfg.enabled_gplugins);
		fill_string_or_remove(cfgfile, snapshot, "enabled_vplugins",
				      cfg.enabled_vplugins);
		fill_string_or_remove(cfgfile, snapshot, "enabled_eplugins",
				      cfg.enabled_eplugins);
	}

	fill_write_string(cfgfile, "xmms", "disabled_iplugins", cfg.disabled_iplugins);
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
	fill_write_string(cfgfile, "xmms", "generic_title_format", cfg.gentitle_format);
	if (cvr_default_marker_applied())
		xmms_cfg_write_boolean(cfgfile, CVR_DEFAULT_SECTION,
				       CVR_DEFAULT_MARKER_KEY, TRUE);

}

void config_snapshot_free(gpointer data)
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

gchar *config_snapshot_serialize(gpointer data, gsize *length)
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

gboolean config_snapshot_post_write(gpointer data, const gchar *filename,
				    gpointer snapshot_data, gboolean ok,
				    gchar **error)
{
	ConfigSnapshot *snapshot = snapshot_data;

	(void) data;
	if (!ok)
		return TRUE;
	return config_journal_write(filename, snapshot->sync_payload,
				    snapshot->sync_length, error);
}

gchar *config_snapshot_error_detail(gpointer data)
{
	ConfigSnapshot *snapshot = data;

	return config_eq_snapshot_error_detail(&snapshot->eq);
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
	g_free(result);
}


G_LOCK_DEFINE_STATIC(config_conflicts);
static GPtrArray *config_conflict_notices;

static void conflict_notice_free(gpointer data)
{
	ConfigConflictNotice *notice = data;

	g_free(notice->message);
	g_free(notice);
}

static void conflict_notice_add(const gchar *message, gboolean eq,
				const ConfigEqSnapshot *eq_snapshot)
{
	ConfigConflictNotice *notice = g_new0(ConfigConflictNotice, 1);

	notice->message = g_strdup(message);
	notice->eq = eq;
	if (eq && eq_snapshot)
	{
		notice->preamp = eq_snapshot->committed_preamp;
		memcpy(notice->bands, eq_snapshot->committed_bands,
		       sizeof (notice->bands));
	}
	G_LOCK(config_conflicts);
	if (!config_conflict_notices)
		config_conflict_notices = g_ptr_array_new_with_free_func(
			conflict_notice_free);
	g_ptr_array_add(config_conflict_notices, notice);
	G_UNLOCK(config_conflicts);
}

void config_snapshot_record_conflicts(const ConfigMergeResult *result,
				      const ConfigEqSnapshot *eq)
{
	guint i;

	for (i = 0; result && i < result->conflicts->len; i++)
	{
		const ConfigMergeConflict *conflict = g_ptr_array_index(
			result->conflicts, i);
		gchar *message = g_strdup_printf(
			"Shared setting conflict for %s.%s; keeping the saved value %s",
			conflict->section, conflict->key,
			conflict->saved ? conflict->saved : "(removed)");

		conflict_notice_add(message, FALSE, NULL);
		g_free(message);
	}
	if (eq && eq->conflict)
		conflict_notice_add(
			"Equalizer gain conflict; keeping the saved curve",
			TRUE, eq);
}

gboolean config_conflicts_pending(void)
{
	gboolean pending;

	G_LOCK(config_conflicts);
	pending = config_conflict_notices && config_conflict_notices->len > 0;
	G_UNLOCK(config_conflicts);
	return pending;
}

GPtrArray *config_conflicts_take_messages(void)
{
	GPtrArray *notices;
	GPtrArray *messages = g_ptr_array_new_with_free_func(g_free);
	guint i;

	G_LOCK(config_conflicts);
	notices = config_conflict_notices;
	config_conflict_notices = NULL;
	G_UNLOCK(config_conflicts);
	for (i = 0; notices && i < notices->len; i++)
	{
		ConfigConflictNotice *notice = g_ptr_array_index(notices, i);

		g_ptr_array_add(messages, g_strdup(notice->message));
		if (notice->eq)
		{
			cfg.equalizer_preamp = notice->preamp;
			memcpy(cfg.equalizer_bands, notice->bands,
			       sizeof (cfg.equalizer_bands));
		}
	}
	if (notices)
		g_ptr_array_free(notices, TRUE);
	return messages;
}
