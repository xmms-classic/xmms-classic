/*
 * CoverViewerXP plugin for XMMS Classic
 * Copyright (C) 2026 XMMS Classic contributors
 * Based on XMMS CoverViewerXP by Eric "Caligari" Villani (2003-2004)
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */
#include "cvr_config.h"
#include "cvr_paths.h"
#include "../general_config.h"

#include "libxmms/configfile.h"
#include "xmms/main.h"
#include "window_geometry.h"
#include "instance_identity.h"

static GeneralConfigState config_state;

void cvr_config_clear(CvrConfig *cfg)
{
	if (!cfg)
		return;
	g_free(cfg->cover_directory);
	g_free(cfg->cover_keywords);
	g_free(cfg->empty_picture);
	g_free(cfg->title_format);
	g_free(cfg->font);
	g_free(cfg->monitor);
	g_free(cfg->recovery_monitor);
	cfg->monitor = NULL;
	cfg->recovery_monitor = NULL;
	cfg->cover_directory = NULL;
	cfg->cover_keywords = NULL;
	cfg->empty_picture = NULL;
	cfg->title_format = NULL;
	cfg->font = NULL;
}

void cvr_config_init_defaults(CvrConfig *cfg)
{
	general_config_state_reset(&config_state);
	cvr_config_clear(cfg);
	cfg->cover_directory = cvr_cover_directory_default();
	cfg->cover_keywords = g_strdup("");
	cfg->empty_picture = cvr_asset_path("empty_cover.jpg");
	cfg->title_format = g_strdup("%t (%s : %a)");
	cfg->font = g_strdup("Sans 10");
	cfg->window_width = 360;
	cfg->window_height = 360;
	cfg->window_x = -1;
	cfg->window_y = -1;
	cfg->has_recovery = FALSE;
	cfg->recovery_x = -1;
	cfg->recovery_y = -1;
	cfg->relative = FALSE;
	cfg->hint_valid = FALSE;
	cfg->hint_x = 0;
	cfg->hint_y = 0;
	cfg->recovery_relative = FALSE;
	cfg->recovery_hint_valid = FALSE;
	cfg->recovery_hint_x = 0;
	cfg->recovery_hint_y = 0;
	cfg->slideshow_interval_ms = 3000;
	cfg->preserve_ratio = TRUE;
	cfg->slideshow = FALSE;
	cfg->fullscreen = FALSE;
	cfg->auto_hide = FALSE;
	cfg->show_buttons = TRUE;
	cfg->show_index = TRUE;
	cfg->show_title = TRUE;
	cfg->lyrics_enabled = TRUE;
	cfg->geometry_valid = FALSE;
	cfg->geometry_explicit = FALSE;
	cfg->dims_present = FALSE;
	cfg->saved_window_width = cfg->window_width;
	cfg->saved_window_height = cfg->window_height;
}

static void cvr_config_build(const CvrConfig *config,
			     GeneralConfigUpdate *update);

static gchar *read_string(ConfigFile *file, const gchar *key, gchar *fallback)
{
	gchar *value = NULL;

	if (xmms_cfg_read_string(file, CVR_CFG_SECTION, (gchar *) key, &value) &&
	    value && *value)
	{
		g_free(fallback);
		return value;
	}
	g_free(value);
	return fallback;
}

void cvr_config_load(CvrConfig *cfg)
{
	ConfigFile *file;

	cvr_config_init_defaults(cfg);
	file = general_config_open_default();
	if (!file)
		return;
	general_config_state_note_file(&config_state, file);
	cfg->cover_directory = read_string(file, "cover_directory",
					   cfg->cover_directory);
	cfg->cover_keywords = read_string(file, "cover_keywords",
					  cfg->cover_keywords);
	cfg->empty_picture = read_string(file, "empty_picture",
					 cfg->empty_picture);
	cfg->title_format = read_string(file, "title_format",
					cfg->title_format);
	cfg->font = read_string(file, "font", cfg->font);
	{
		WindowGeometry geom;
		const gchar *section = instance_identity_cover_section();

		window_geometry_parse(file, (gchar *) section,
				      "window_x", "window_y",
				      "window_width", "window_height",
				      360, 360, 240, 220, &geom);
		cfg->window_width = geom.width;
		cfg->window_height = geom.height;
		cfg->saved_window_width = geom.width;
		cfg->saved_window_height = geom.height;
		cfg->dims_present = geom.dims_present;
		cfg->geometry_valid =
			geom.state == WINDOW_GEOMETRY_VALID;
		cfg->geometry_explicit = window_geometry_usable(&geom);
		if (cfg->geometry_valid)
		{
			cfg->window_x = geom.x;
			cfg->window_y = geom.y;
		}
		else
		{
			cfg->window_x = -1;
			cfg->window_y = -1;
		}
		{
			gint rx = 0, ry = 0;

			if (xmms_cfg_read_int(file,
					      (gchar *) section,
					      "window_recovery_x", &rx) &&
			    xmms_cfg_read_int(file,
					      (gchar *) section,
					      "window_recovery_y", &ry))
			{
				cfg->has_recovery = TRUE;
				cfg->recovery_x = rx;
				cfg->recovery_y = ry;
			}
		}
		window_config_read_hint(file, section, "window", "",
					&cfg->monitor, &cfg->relative,
					&cfg->rel_x, &cfg->rel_y,
					&cfg->hint_x, &cfg->hint_y,
					&cfg->hint_valid);
		window_config_read_hint(file, section, "window",
					"recovery",
					&cfg->recovery_monitor,
					&cfg->recovery_relative,
					&cfg->recovery_rel_x,
					&cfg->recovery_rel_y,
					&cfg->recovery_hint_x,
					&cfg->recovery_hint_y,
					&cfg->recovery_hint_valid);
	}
	xmms_cfg_read_int(file, (gchar *) CVR_CFG_SECTION,
			  "slideshow_interval_ms", &cfg->slideshow_interval_ms);
	xmms_cfg_read_boolean(file, (gchar *) CVR_CFG_SECTION,
			      "preserve_ratio", &cfg->preserve_ratio);
	xmms_cfg_read_boolean(file, (gchar *) CVR_CFG_SECTION, "slideshow",
			      &cfg->slideshow);
	xmms_cfg_read_boolean(file, (gchar *) CVR_CFG_SECTION, "auto_hide",
			      &cfg->auto_hide);
	xmms_cfg_read_boolean(file, (gchar *) CVR_CFG_SECTION, "show_buttons",
			      &cfg->show_buttons);
	xmms_cfg_read_boolean(file, (gchar *) CVR_CFG_SECTION, "show_index",
			      &cfg->show_index);
	xmms_cfg_read_boolean(file, (gchar *) CVR_CFG_SECTION, "show_title",
			      &cfg->show_title);
	xmms_cfg_read_boolean(file, (gchar *) CVR_CFG_SECTION, "lyrics_enabled",
			      &cfg->lyrics_enabled);
	xmms_cfg_free(file);
	if (cfg->slideshow_interval_ms < 250)
		cfg->slideshow_interval_ms = 3000;
	{
		GeneralConfigUpdate update;

		general_config_update_init(&update);
		cvr_config_build(cfg, &update);
		general_config_state_note_defaults(&config_state,
						   update.file);
		general_config_update_clear(&update);
	}
}

static void cvr_config_remove(const gchar *section, const gchar *key,
			      gpointer data)
{
	general_config_update_remove(data, section, key);
}

static void cvr_config_build(const CvrConfig *config,
			     GeneralConfigUpdate *update)
{
	ConfigFile *file = update->file;

	xmms_cfg_write_string(file, (gchar *) CVR_CFG_SECTION,
			      "cover_directory", (gchar *) config->cover_directory);
	xmms_cfg_write_string(file, (gchar *) CVR_CFG_SECTION,
			      "cover_keywords", (gchar *) config->cover_keywords);
	xmms_cfg_write_string(file, (gchar *) CVR_CFG_SECTION,
			      "empty_picture", (gchar *) config->empty_picture);
	xmms_cfg_write_string(file, (gchar *) CVR_CFG_SECTION,
			      "title_format", (gchar *) config->title_format);
	xmms_cfg_write_string(file, (gchar *) CVR_CFG_SECTION, "font",
			      (gchar *) config->font);
	if (cfg.save_window_position)
	{
		const gchar *section = instance_identity_cover_section();
		const WindowPositionMeta *meta =
			&cfg.position_meta[WINDOW_RECOVERY_ROLE_COVER];
		gboolean view = cfg.enlarge_view_active;
		gboolean has_rec = view ? meta->recovery_present :
			config->has_recovery;
		gint ww = view ? cfg.enlarge_saved_cover_w : config->window_width;
		gint wh = view ? cfg.enlarge_saved_cover_h : config->window_height;
		gint wx = view ? cfg.cover_x : config->window_x;
		gint wy = view ? cfg.cover_y : config->window_y;
		gint rx = view ? meta->recovery_x : config->recovery_x;
		gint ry = view ? meta->recovery_y : config->recovery_y;

		xmms_cfg_write_int(file, (gchar *) section,
				   "window_width", ww);
		xmms_cfg_write_int(file, (gchar *) section,
				   "window_height", wh);
		xmms_cfg_write_int(file, (gchar *) section,
				   "window_x", wx);
		xmms_cfg_write_int(file, (gchar *) section,
				   "window_y", wy);
		if (has_rec)
		{
			xmms_cfg_write_int(file, (gchar *) section,
					   "window_recovery_x", rx);
			xmms_cfg_write_int(file, (gchar *) section,
					   "window_recovery_y", ry);
		}
		else
		{
			general_config_update_remove(update, section,
						     "window_recovery_x");
			general_config_update_remove(update, section,
						     "window_recovery_y");
		}
		window_config_write_hint_tracked(
			file, section, "window", "",
			view ? meta->monitor : config->monitor,
			view ? meta->relative : config->relative,
			view ? meta->rel_x : config->rel_x,
			view ? meta->rel_y : config->rel_y,
			view ? meta->hint_x : config->hint_x,
			view ? meta->hint_y : config->hint_y,
			view ? meta->hint_valid : config->hint_valid,
			cvr_config_remove, update);
		window_config_write_hint_tracked(
			file, section, "window", "recovery",
			has_rec ? (view ? meta->recovery_monitor :
				   config->recovery_monitor) : NULL,
			has_rec && (view ? meta->recovery_relative :
				    config->recovery_relative),
			view ? meta->recovery_rel_x : config->recovery_rel_x,
			view ? meta->recovery_rel_y : config->recovery_rel_y,
			view ? meta->recovery_hint_x : config->recovery_hint_x,
			view ? meta->recovery_hint_y : config->recovery_hint_y,
			view ? meta->recovery_hint_valid : config->recovery_hint_valid,
			cvr_config_remove, update);
	}
	else
	{
		const gchar *section = instance_identity_cover_section();
		gboolean resized = cfg.cover_size_override &&
			(config->window_width != cfg.cover_override_width ||
			 config->window_height != cfg.cover_override_height);

		if (config->dims_present || resized)
		{
			xmms_cfg_write_int(file, (gchar *) section,
					   "window_width", resized ?
					   config->window_width :
					   config->saved_window_width);
			xmms_cfg_write_int(file, (gchar *) section,
					   "window_height", resized ?
					   config->window_height :
					   config->saved_window_height);
		}
	}
	xmms_cfg_write_int(file, (gchar *) CVR_CFG_SECTION,
			   "slideshow_interval_ms", config->slideshow_interval_ms);
	xmms_cfg_write_boolean(file, (gchar *) CVR_CFG_SECTION,
			       "preserve_ratio", config->preserve_ratio);
	xmms_cfg_write_boolean(file, (gchar *) CVR_CFG_SECTION, "slideshow",
			       config->slideshow);
	xmms_cfg_write_boolean(file, (gchar *) CVR_CFG_SECTION, "auto_hide",
			       config->auto_hide);
	xmms_cfg_write_boolean(file, (gchar *) CVR_CFG_SECTION, "show_buttons",
			       config->show_buttons);
	xmms_cfg_write_boolean(file, (gchar *) CVR_CFG_SECTION, "show_index",
			       config->show_index);
	xmms_cfg_write_boolean(file, (gchar *) CVR_CFG_SECTION, "show_title",
			       config->show_title);
	xmms_cfg_write_boolean(file, (gchar *) CVR_CFG_SECTION, "lyrics_enabled",
			       config->lyrics_enabled);
}

void cvr_config_save(const CvrConfig *config)
{
	GeneralConfigUpdate update;

	general_config_update_init(&update);
	cvr_config_build(config, &update);
	general_config_state_apply(&config_state, &update);
	general_config_update_clear(&update);
}
