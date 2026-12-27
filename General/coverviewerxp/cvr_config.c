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

#include "libxmms/configfile.h"
#include "xmms/main.h"
#include "window_geometry.h"

void cvr_config_clear(CvrConfig *cfg)
{
	if (!cfg)
		return;
	g_free(cfg->cover_directory);
	g_free(cfg->cover_keywords);
	g_free(cfg->empty_picture);
	g_free(cfg->title_format);
	g_free(cfg->font);
	cfg->cover_directory = NULL;
	cfg->cover_keywords = NULL;
	cfg->empty_picture = NULL;
	cfg->title_format = NULL;
	cfg->font = NULL;
}

void cvr_config_init_defaults(CvrConfig *cfg)
{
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
	file = xmms_cfg_open_default_file();
	if (!file)
		return;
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

		window_geometry_parse(file, (gchar *) CVR_CFG_SECTION,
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
}

void cvr_config_save(const CvrConfig *config)
{
	ConfigFile *file = xmms_cfg_open_default_file();

	if (!file)
		file = xmms_cfg_new();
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
		xmms_cfg_write_int(file, (gchar *) CVR_CFG_SECTION,
				   "window_width", config->window_width);
		xmms_cfg_write_int(file, (gchar *) CVR_CFG_SECTION,
				   "window_height", config->window_height);
		xmms_cfg_write_int(file, (gchar *) CVR_CFG_SECTION,
				   "window_x", config->window_x);
		xmms_cfg_write_int(file, (gchar *) CVR_CFG_SECTION,
				   "window_y", config->window_y);
	}
	else
	{
		gboolean resized = cfg.cover_size_override &&
			(config->window_width != cfg.cover_override_width ||
			 config->window_height != cfg.cover_override_height);

		if (config->dims_present || resized)
		{
			xmms_cfg_write_int(file, (gchar *) CVR_CFG_SECTION,
					   "window_width", resized ?
					   config->window_width :
					   config->saved_window_width);
			xmms_cfg_write_int(file, (gchar *) CVR_CFG_SECTION,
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
	xmms_cfg_write_default_file(file);
	xmms_cfg_free(file);
}
