/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2003  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2004  Haavard Kvaalen
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */

#include "main_internal.h"
#include "cvr_default.h"
#include "config_eq.h"
#include "eq_store_format.h"
#include "window_layout.h"
#include "libxmms/xmms_paths.h"
#include "instance_identity.h"
#include <errno.h>
#include <glib/gstdio.h>

void make_xmms_dir(void)
{
	gchar *filename;

	filename = xmms_user_dir();
	mkdir(filename, S_IRWXU | S_IRGRP | S_IXGRP | S_IROTH | S_IXOTH);
	g_free(filename);
	filename = xmms_user_path("Skins");
	mkdir(filename, S_IRWXU | S_IRGRP | S_IXGRP | S_IROTH | S_IXOTH);
	g_free(filename);
	filename = xmms_user_path("Plugins");
	mkdir(filename, S_IRWXU | S_IRGRP | S_IXGRP | S_IROTH | S_IXOTH);
	g_free(filename);
}

static gboolean config_file_missing(const gchar *filename)
{
	GStatBuf st;

	if (g_lstat(filename, &st) == 0)
		return FALSE;
	return errno == ENOENT;
}

static gboolean write_first_run_config(const gchar *filename,
				       ConfigFile **written)
{
	ConfigFile *cfgfile;
	gboolean ok;

	make_xmms_dir();
	cfgfile = xmms_cfg_new();
	xmms_cfg_write_boolean(cfgfile, "xmms", "doublesize",
			       cfg.doublesize != 0);
	xmms_cfg_write_boolean(cfgfile, "xmms", "skin_autoscale",
			       cfg.skin_autoscale);
	xmms_cfg_write_boolean(cfgfile, "xmms", "skin_enlarge",
			       cfg.skin_enlarge);
	xmms_cfg_write_float(cfgfile, "xmms", "skin_scale", cfg.skin_scale);
	xmms_cfg_write_string(cfgfile, "xmms", "enabled_gplugins",
			      CVR_DEFAULT_PLUGIN_BASENAME);
	xmms_cfg_write_boolean(cfgfile, CVR_DEFAULT_SECTION,
			       CVR_DEFAULT_MARKER_KEY, TRUE);
	xmms_cfg_write_string(cfgfile, "xmms", EQ_GAIN_FORMAT_CONFIG_KEY,
			      EQ_GAIN_FORMAT_DB_V1_VALUE);
	ok = xmms_cfg_write_file(cfgfile, filename);
	if (ok && written)
		*written = cfgfile;
	else
		xmms_cfg_free(cfgfile);
	return ok;
}

static gfloat read_config_gain(ConfigFile *cfgfile, const gchar *key,
			       gboolean legacy)
{
	gfloat db = 0.0f;
	EqGainValueResult result;

	result = eq_store_read_gain(cfgfile, "xmms", key, legacy, &db);
	if (result == EQ_GAIN_VALUE_INVALID)
	{
		g_warning("Ignoring invalid equalizer setting %s", key);
		return 0.0f;
	}
	return result == EQ_GAIN_VALUE_VALID ? db : 0.0f;
}

static void reset_window_placement(Config *c)
{
	c->player_x = 20;
	c->player_y = 20;
	c->playlist_x = 295;
	c->playlist_y = 20;
	c->playlist_width = 300;
	c->playlist_height = 232;
	c->equalizer_x = 20;
	c->equalizer_y = 136;
	c->cover_x = -1;
	c->cover_y = -1;
	c->cover_width = 360;
	c->cover_height = 360;
}

void read_instance_window_placement(void)
{
	ConfigFile *cfgfile;
	gchar *filename;

	if (instance_identity_is_primary())
		return;
	reset_window_placement(&cfg);
	cfg.playlist_position = 0;
	window_layout_reset();
	filename = xmms_user_path("config");
	cfgfile = xmms_cfg_open_file(filename);
	if (!cfgfile)
		cfgfile = xmms_cfg_new();
	window_geometry_read_config(cfgfile, &cfg);
	window_positions_read_config(cfgfile, &cfg);
	window_layout_read_config(cfgfile);
	xmms_cfg_read_int(cfgfile,
			  (gchar *) instance_identity_config_section(),
			  "playlist_position", &cfg.playlist_position);
	xmms_cfg_free(cfgfile);
	g_free(filename);
}

void read_config(void)
{
	ConfigFile *cfgfile;
	gchar *filename;
	gint i, length;
	gboolean doublesize_flag = FALSE;
	gboolean cvr_default_applied = FALSE;
	gboolean config_needs_eq_migration = FALSE;
	gboolean config_available = FALSE;

	cvr_default_state_reset();
	config_eq_state_reset();
	window_layout_reset();
	memset(&cfg, 0, sizeof (Config));
	cfg.autoscroll = TRUE;
	cfg.always_on_top = FALSE;
	cfg.sticky = FALSE;
	cfg.always_show_cb = TRUE;
	cfg.convert_underscore = TRUE;
	cfg.convert_twenty = TRUE;
	cfg.show_numbers_in_pl = TRUE;
	cfg.snap_windows = TRUE;
	cfg.save_window_position = TRUE;
	cfg.dim_titlebar = TRUE;
	cfg.get_info_on_load = FALSE;
	cfg.get_info_on_demand = TRUE;
	cfg.eq_doublesize_linked = TRUE;
	cfg.skin_autoscale = TRUE;
	cfg.skin_enlarge = FALSE;
	cfg.skin_baseline_scale = 1;
	cfg.skin_scale = 0;
	cfg.player_visible = TRUE;
	cfg.no_playlist_advance = FALSE;
	cfg.smooth_title_scroll = TRUE;
	cfg.random_skin_on_play = FALSE;
	cfg.mainwin_use_xfont = FALSE;
	cfg.use_pl_metadata = TRUE;

	cfg.playlist_transparent = FALSE;

	cfg.filesel_path = NULL;
	cfg.playlist_path = NULL;

	reset_window_placement(&cfg);

	cfg.snap_distance = 10;
	cfg.window_scale = 0;
	cfg.pause_between_songs_time = 2;

	cfg.vis_type = VIS_ANALYZER;
	cfg.analyzer_mode = ANALYZER_NORMAL;
	cfg.analyzer_type = ANALYZER_BARS;
	cfg.analyzer_peaks = TRUE;
	cfg.scope_mode = SCOPE_DOT;
	cfg.vu_mode = VU_SMOOTH;
	cfg.vis_refresh = REFRESH_FULL;
	cfg.analyzer_falloff = FALLOFF_FAST;
	cfg.peaks_falloff = FALLOFF_SLOW;
	cfg.disabled_iplugins = NULL;
	cfg.enabled_gplugins = NULL;
	cfg.mouse_change = 8;
	cfg.playlist_font_scale = XMMS_DEFAULT_PLAYLIST_FONT_SCALE;
	playlist_font_scale_from_config = FALSE;

	cfg.gentitle_format = NULL;

	filename = xmms_user_path("config");
	cfgfile = xmms_cfg_open_file(filename);
	if (cfgfile)
	{
		window_geometry_read_config(cfgfile, &cfg);
		window_positions_read_config(cfgfile, &cfg);
		window_layout_read_config(cfgfile);
		xmms_cfg_read_boolean(cfgfile, "xmms", "allow_multiple_instances", &cfg.allow_multiple_instances);
		xmms_cfg_read_boolean(cfgfile, "xmms", "use_realtime", &cfg.use_realtime);
		xmms_cfg_read_boolean(cfgfile, "xmms", "always_show_cb", &cfg.always_show_cb);
		xmms_cfg_read_boolean(cfgfile, "xmms", "convert_underscore", &cfg.convert_underscore);
		xmms_cfg_read_boolean(cfgfile, "xmms", "convert_%20", &cfg.convert_twenty);
		xmms_cfg_read_boolean(cfgfile, "xmms", "show_numbers_in_pl", &cfg.show_numbers_in_pl);
		xmms_cfg_read_boolean(cfgfile, "xmms", "snap_windows", &cfg.snap_windows);
		xmms_cfg_read_boolean(cfgfile, "xmms", "save_window_positions", &cfg.save_window_position);
		xmms_cfg_read_boolean(cfgfile, "xmms", "dim_titlebar", &cfg.dim_titlebar);
		xmms_cfg_read_boolean(cfgfile, "xmms", "get_info_on_load", &cfg.get_info_on_load);
		xmms_cfg_read_boolean(cfgfile, "xmms", "get_info_on_demand", &cfg.get_info_on_demand);
		xmms_cfg_read_boolean(cfgfile, "xmms", "eq_doublesize_linked", &cfg.eq_doublesize_linked);
		xmms_cfg_read_boolean(cfgfile, "xmms", "no_playlist_advance", &cfg.no_playlist_advance);
		xmms_cfg_read_boolean(cfgfile, "xmms", "sort_jump_to_file", &cfg.sort_jump_to_file);
		xmms_cfg_read_boolean(cfgfile, "xmms", "use_pl_metadata", &cfg.use_pl_metadata);
		xmms_cfg_read_boolean(cfgfile, "xmms", "smooth_title_scroll", &cfg.smooth_title_scroll);
		xmms_cfg_read_boolean(cfgfile, "xmms", "use_backslash_as_dir_delimiter", &cfg.use_backslash_as_dir_delimiter);
		xmms_cfg_read_boolean(cfgfile, "xmms", "player_shaded", &cfg.player_shaded);
		xmms_cfg_read_boolean(cfgfile, "xmms", "player_visible", &cfg.player_visible);
		xmms_cfg_read_boolean(cfgfile, "xmms", "shuffle", &cfg.shuffle);
		xmms_cfg_read_boolean(cfgfile, "xmms", "repeat", &cfg.repeat);
		xmms_cfg_read_boolean(cfgfile, "xmms", "doublesize", &doublesize_flag);
		cfg.doublesize = doublesize_flag;
		xmms_cfg_read_boolean(cfgfile, "xmms", "skin_autoscale", &cfg.skin_autoscale);
		xmms_cfg_read_boolean(cfgfile, "xmms", "skin_enlarge", &cfg.skin_enlarge);
		xmms_cfg_read_float(cfgfile, "xmms", "skin_scale", &cfg.skin_scale);
		xmms_cfg_read_boolean(cfgfile, "xmms", "autoscroll_songname", &cfg.autoscroll);
		xmms_cfg_read_int(cfgfile, "xmms", "timer_mode", &cfg.timer_mode);
		xmms_cfg_read_boolean(cfgfile, "xmms", "timer_minutes_only", &cfg.timer_minutes_only);
		xmms_cfg_read_int(cfgfile, "xmms", "vis_type", &cfg.vis_type);
		xmms_cfg_read_int(cfgfile, "xmms", "analyzer_mode", &cfg.analyzer_mode);
		xmms_cfg_read_int(cfgfile, "xmms", "analyzer_type", &cfg.analyzer_type);
		xmms_cfg_read_boolean(cfgfile, "xmms", "analyzer_peaks", &cfg.analyzer_peaks);
		xmms_cfg_read_int(cfgfile, "xmms", "scope_mode", &cfg.scope_mode);
		xmms_cfg_read_int(cfgfile, "xmms", "vu_mode", &cfg.vu_mode);
		xmms_cfg_read_int(cfgfile, "xmms", "vis_refresh_rate", &cfg.vis_refresh);
		xmms_cfg_read_int(cfgfile, "xmms", "analyzer_falloff", &cfg.analyzer_falloff);
		xmms_cfg_read_int(cfgfile, "xmms", "peaks_falloff", &cfg.peaks_falloff);
		xmms_cfg_read_boolean(cfgfile, "xmms", "playlist_shaded", &cfg.playlist_shaded);
		xmms_cfg_read_boolean(cfgfile, "xmms", "playlist_visible", &cfg.playlist_visible);
		xmms_cfg_read_boolean(cfgfile, "xmms", "playlist_transparent", &cfg.playlist_transparent);
		xmms_cfg_read_string(cfgfile, "xmms", "playlist_font", &cfg.playlist_font);
		playlist_font_scale_from_config =
			xmms_cfg_read_int(cfgfile, "xmms", "playlist_font_scale",
					  &cfg.playlist_font_scale);
		xmms_cfg_read_boolean(cfgfile, "xmms", "use_fontsets", &cfg.use_fontsets);
		xmms_cfg_read_boolean(cfgfile, "xmms", "mainwin_use_xfont", &cfg.mainwin_use_xfont);
		xmms_cfg_read_string(cfgfile, "xmms", "mainwin_font", &cfg.mainwin_font);
		xmms_cfg_read_int(cfgfile, "xmms", "playlist_position", &cfg.playlist_position);
		xmms_cfg_read_int(cfgfile, "xmms", "snap_distance", &cfg.snap_distance);
		xmms_cfg_read_int(cfgfile, "xmms", "window_scale", &cfg.window_scale);
		xmms_cfg_read_boolean(cfgfile, "xmms", "equalizer_visible", &cfg.equalizer_visible);
		xmms_cfg_read_boolean(cfgfile, "xmms", "equalizer_active", &cfg.equalizer_active);
		xmms_cfg_read_boolean(cfgfile, "xmms", "equalizer_shaded", &cfg.equalizer_shaded);
		xmms_cfg_read_boolean(cfgfile, "xmms", "equalizer_autoload", &cfg.equalizer_autoload);
		xmms_cfg_read_boolean(cfgfile, "xmms", "easy_move", &cfg.easy_move);
		{
			EqGainFormat format;
			gchar *unknown = NULL;
			gboolean legacy;
			gint b;

			format = eq_store_format_read(cfgfile, "xmms",
						      EQ_GAIN_FORMAT_CONFIG_KEY,
						      &unknown);
			if (format == EQ_GAIN_FORMAT_UNKNOWN)
				g_warning("Ignoring unsupported equalizer "
					  "gain format '%s'",
					  unknown ? unknown : "");
			g_free(unknown);
			legacy = format == EQ_GAIN_FORMAT_ABSENT;
			if (format != EQ_GAIN_FORMAT_UNKNOWN)
			{
				cfg.equalizer_preamp = read_config_gain(
					cfgfile, "equalizer_preamp", legacy);
				for (b = 0; b < 10; b++)
				{
					gchar eqtext[18];

					g_snprintf(eqtext, sizeof (eqtext),
						   "equalizer_band%d", b);
					cfg.equalizer_bands[b] = read_config_gain(
						cfgfile, eqtext, legacy);
				}
			}
			config_eq_note_loaded(format, cfg.equalizer_preamp,
					      cfg.equalizer_bands);
			if (format == EQ_GAIN_FORMAT_ABSENT)
				config_needs_eq_migration = TRUE;
		}
		xmms_cfg_read_string(cfgfile, "xmms", "eqpreset_default_file", &cfg.eqpreset_default_file);
		xmms_cfg_read_string(cfgfile, "xmms", "eqpreset_extension", &cfg.eqpreset_extension);
		xmms_cfg_read_string(cfgfile, "xmms", "skin", &cfg.skin);
		xmms_cfg_read_string(cfgfile, "xmms", "output_plugin", &cfg.outputplugin);
		xmms_cfg_read_string(cfgfile, "xmms", "enabled_gplugins", &cfg.enabled_gplugins);
		xmms_cfg_read_boolean(cfgfile, CVR_DEFAULT_SECTION,
				      CVR_DEFAULT_MARKER_KEY, &cvr_default_applied);
		xmms_cfg_read_string(cfgfile, "xmms", "enabled_vplugins", &cfg.enabled_vplugins);
		xmms_cfg_read_string(cfgfile, "xmms", "enabled_eplugins", &cfg.enabled_eplugins);
		xmms_cfg_read_string(cfgfile, "xmms", "filesel_path", &cfg.filesel_path);
		xmms_cfg_read_string(cfgfile, "xmms", "playlist_path", &cfg.playlist_path);
		xmms_cfg_read_string(cfgfile, "xmms", "disabled_iplugins", &cfg.disabled_iplugins);
		xmms_cfg_read_boolean(cfgfile, "xmms", "use_eplugins", &cfg.use_eplugins);
		xmms_cfg_read_boolean(cfgfile, "xmms", "always_on_top", &cfg.always_on_top);
		xmms_cfg_read_boolean(cfgfile, "xmms", "sticky", &cfg.sticky);
		xmms_cfg_read_boolean(cfgfile, "xmms", "random_skin_on_play", &cfg.random_skin_on_play);
		xmms_cfg_read_boolean(cfgfile, "xmms", "pause_between_songs", &cfg.pause_between_songs);
		xmms_cfg_read_int(cfgfile, "xmms", "pause_between_songs_time", &cfg.pause_between_songs_time);
		xmms_cfg_read_int(cfgfile, "xmms", "mouse_wheel_change", &cfg.mouse_change);
		xmms_cfg_read_boolean(cfgfile, "xmms", "show_wm_decorations", &cfg.show_wm_decorations);
		if (xmms_cfg_read_int(cfgfile, "xmms", "url_history_length", &length))
		{
			for(i = 1; i <= length; i++)
			{
				gchar str[19], *temp;

				sprintf(str, "url_history%d", i);
				if (xmms_cfg_read_string(cfgfile, "xmms", str, &temp))
					cfg.url_history = g_list_append(cfg.url_history, temp);
			}
		}
		xmms_cfg_read_string(cfgfile, "xmms", "generic_title_format", &cfg.gentitle_format);
		config_save_note_loaded(cfgfile);
		xmms_cfg_free(cfgfile);
		config_available = TRUE;
	}
	else if (config_file_missing(filename))
	{
		ConfigFile *starter = NULL;

		cfg.doublesize = 0;
		cfg.skin_autoscale = TRUE;
		cfg.skin_enlarge = TRUE;
		cfg.skin_scale = 0;
		cfg.equalizer_visible = TRUE;
		cfg.playlist_visible = TRUE;
		cfg.playlist_width = XMMS_FIRST_RUN_PLAYLIST_WIDTH;
		cfg.enabled_gplugins = g_strdup(CVR_DEFAULT_PLUGIN_BASENAME);
		xmms_first_run = TRUE;
		config_available = TRUE;
		if (write_first_run_config(filename, &starter))
		{
			config_save_note_loaded(starter);
			xmms_cfg_free(starter);
		}
		else
		{
			gchar *error = g_strdup_printf(
				"write-config: unable to write initial "
				"configuration at %s", filename);

			config_save_note_loaded(NULL);
			g_warning("%s", error);
			config_save_note_startup_error(error);
			g_free(error);
		}
		config_eq_note_loaded(EQ_GAIN_FORMAT_DB_V1,
				      cfg.equalizer_preamp,
				      cfg.equalizer_bands);
	}
	else
	{
		gchar *error = g_strdup_printf(
			"read-config: unable to read existing configuration at "
			"%s", filename);

		config_save_note_loaded(NULL);
		config_eq_note_loaded(EQ_GAIN_FORMAT_UNKNOWN,
				      cfg.equalizer_preamp, cfg.equalizer_bands);
		g_warning("%s", error);
		config_save_note_startup_error(error);
		g_free(error);
	}
	if (config_available)
	{
		CvrDefaultDecision decision =
			cvr_default_decide(xmms_first_run, cvr_default_applied,
					   cfg.enabled_gplugins);

		cvr_default_apply_decision(&decision);
		if (decision.add_to_enabled)
		{
			gchar *list = cvr_default_list_add(cfg.enabled_gplugins);

			g_free(cfg.enabled_gplugins);
			cfg.enabled_gplugins = list;
		}
	}

	if (cfg.playlist_font && strlen(cfg.playlist_font) == 0)
	{
		g_free(cfg.playlist_font);
		cfg.playlist_font = NULL;
	}
	if (cfg.mainwin_font && strlen(cfg.mainwin_font) == 0)
	{
		g_free(cfg.mainwin_font);
		cfg.mainwin_font = NULL;
	}
	if (cfg.playlist_font == NULL ||
	    !strcmp(cfg.playlist_font, XMMS_LEGACY_PLAYLIST_FONT) ||
	    !strcmp(cfg.playlist_font, XMMS_INTERIM_PLAYLIST_FONT) ||
	    !strcmp(cfg.playlist_font, XMMS_INTERIM_FIXED_PLAYLIST_FONT) ||
	    !strcmp(cfg.playlist_font, XMMS_INTERIM_PROPORTIONAL_PLAYLIST_FONT) ||
	    !strcmp(cfg.playlist_font, XMMS_INTERIM_SEMICONDENSED_PLAYLIST_FONT) ||
	    !strcmp(cfg.playlist_font, XMMS_INTERIM_LATIN1_PLAYLIST_FONT) ||
	    !strcmp(cfg.playlist_font, XMMS_INTERIM_CLASSIC_FONT))
	{
		g_free(cfg.playlist_font);
		cfg.playlist_font = g_strdup(XMMS_DEFAULT_PLAYLIST_FONT);
		if (cfg.playlist_font_scale == XMMS_INTERIM_PLAYLIST_FONT_SCALE)
			cfg.playlist_font_scale = XMMS_DEFAULT_PLAYLIST_FONT_SCALE;
	}
	cfg.playlist_font_scale = CLAMP(cfg.playlist_font_scale,
					XMMS_MIN_PLAYLIST_FONT_SCALE,
					XMMS_MAX_PLAYLIST_FONT_SCALE);
	if (cfg.mainwin_font == NULL ||
	    !strcmp(cfg.mainwin_font, XMMS_LEGACY_MAINWIN_FONT) ||
	    !strcmp(cfg.mainwin_font, XMMS_INTERIM_MAINWIN_FONT) ||
	    !strcmp(cfg.mainwin_font, XMMS_INTERIM_FIXED_MAINWIN_FONT) ||
	    !strcmp(cfg.mainwin_font, XMMS_INTERIM_PROPORTIONAL_MAINWIN_FONT) ||
	    !strcmp(cfg.mainwin_font, XMMS_INTERIM_LATIN1_MAINWIN_FONT) ||
	    !strcmp(cfg.mainwin_font, XMMS_INTERIM_CLASSIC_FONT))
	{
		g_free(cfg.mainwin_font);
		cfg.mainwin_font = g_strdup(XMMS_DEFAULT_MAINWIN_FONT);
	}
	if (cfg.gentitle_format == NULL)
		cfg.gentitle_format = g_strdup("%p - %t");
	{
		gchar *plugin = output_plugin_resolve_default(cfg.outputplugin,
							      plugin_dir_list[0]);

		g_free(cfg.outputplugin);
		cfg.outputplugin = plugin;
	}
	if (cfg.eqpreset_default_file == NULL)
		cfg.eqpreset_default_file =
			g_strdup(XMMS_DEFAULT_EQPRESET_DEFAULT_FILE);
	if (cfg.eqpreset_extension == NULL)
		cfg.eqpreset_extension =
			g_strdup(XMMS_DEFAULT_EQPRESET_EXTENSION);

	if (config_needs_eq_migration)
		config_save_schedule_eq_migration();
	g_free(filename);
}

gchar *xmms_get_gentitle_format(void)
{
	return cfg.gentitle_format;
}
