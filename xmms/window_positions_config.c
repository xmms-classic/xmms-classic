/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 The XMMS Classic Authors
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

#include "main.h"
#include <string.h>

typedef struct
{
	WindowRecoveryRole role;
	const gchar *section;
	const gchar *prefix;
	const gchar *x_key;
	const gchar *y_key;
}
PositionKeys;

static const PositionKeys core_keys[3] = {
	{ WINDOW_RECOVERY_ROLE_PLAYER, "xmms", "player", "player_x", "player_y" },
	{ WINDOW_RECOVERY_ROLE_EQUALIZER, "xmms", "equalizer",
	  "equalizer_x", "equalizer_y" },
	{ WINDOW_RECOVERY_ROLE_PLAYLIST, "xmms", "playlist",
	  "playlist_x", "playlist_y" },
};

static const PositionKeys cover_keys = {
	WINDOW_RECOVERY_ROLE_COVER, "coverviewerxp", "window",
	"window_x", "window_y"
};

static gboolean read_int_pair(ConfigFile *file, const gchar *section,
			      const gchar *kx, const gchar *ky,
			      gint *x, gint *y)
{
	gint vx = 0, vy = 0;
	gboolean rx, ry;

	rx = xmms_cfg_read_int(file, (gchar *) section, (gchar *) kx, &vx);
	ry = xmms_cfg_read_int(file, (gchar *) section, (gchar *) ky, &vy);
	if (!rx || !ry)
		return FALSE;
	*x = vx;
	*y = vy;
	return TRUE;
}

static void write_optional_pair(ConfigFile *file, const gchar *section,
				const gchar *kx, const gchar *ky,
				gboolean present, gint x, gint y)
{
	if (present)
	{
		xmms_cfg_write_int(file, (gchar *) section, (gchar *) kx, x);
		xmms_cfg_write_int(file, (gchar *) section, (gchar *) ky, y);
	}
	else
	{
		xmms_cfg_remove_key(file, (gchar *) section, (gchar *) kx);
		xmms_cfg_remove_key(file, (gchar *) section, (gchar *) ky);
	}
}

static gchar *make_key(const gchar *prefix, const gchar *suffix,
		       const gchar *kind)
{
	gchar *base = suffix && *suffix ?
		g_strdup_printf("%s_%s", prefix, suffix) : g_strdup(prefix);
	gchar *key;

	if (g_strcmp0(kind, "monitor") == 0)
	{
		if (g_strcmp0(base, "window") == 0)
			key = g_strdup("window_monitor");
		else
			key = g_strdup_printf("%s_monitor", base);
	}
	else if (g_strcmp0(kind, "relative") == 0)
		key = g_strdup_printf("%s_relative", base);
	else if (g_strcmp0(kind, "rel_x") == 0)
		key = g_strdup_printf("%s_rel_x", base);
	else if (g_strcmp0(kind, "rel_y") == 0)
		key = g_strdup_printf("%s_rel_y", base);
	else if (g_strcmp0(kind, "hint_x") == 0)
		key = g_strdup_printf("%s_hint_x", base);
	else if (g_strcmp0(kind, "hint_y") == 0)
		key = g_strdup_printf("%s_hint_y", base);
	else if (g_strcmp0(kind, "x") == 0)
		key = g_strdup_printf("%s_x", base);
	else if (g_strcmp0(kind, "y") == 0)
		key = g_strdup_printf("%s_y", base);
	else
		key = g_strdup_printf("%s_%s", base, kind);
	g_free(base);
	return key;
}

static void read_hint(ConfigFile *file, const gchar *section,
		      const gchar *prefix, const gchar *suffix,
		      gchar **monitor, gboolean *relative,
		      gint *rel_x, gint *rel_y,
		      gint *hint_x, gint *hint_y, gboolean *hint_valid)
{
	gchar *mk = make_key(prefix, suffix, "monitor");
	gchar *text = NULL;
	gint rx = 0, ry = 0;
	gchar *rkey = make_key(prefix, suffix, "relative");

	*monitor = NULL;
	*relative = FALSE;
	*hint_valid = FALSE;
	if (!xmms_cfg_read_string(file, (gchar *) section, mk, &text))
	{
		g_free(mk);
		g_free(rkey);
		return;
	}
	if (text && *text)
		*monitor = text;
	else
		g_free(text);
	if (xmms_cfg_read_boolean(file, (gchar *) section, rkey,
				  relative) && *relative && *monitor)
	{
		gchar *xkey = make_key(prefix, suffix, "rel_x");
		gchar *ykey = make_key(prefix, suffix, "rel_y");

		if (read_int_pair(file, section, xkey, ykey, &rx, &ry))
		{
			gchar *hxk = make_key(prefix, suffix, "hint_x");
			gchar *hyk = make_key(prefix, suffix, "hint_y");
			gint hx = 0, hy = 0;

			*rel_x = rx;
			*rel_y = ry;
			if (read_int_pair(file, section, hxk, hyk, &hx, &hy))
			{
				*hint_x = hx;
				*hint_y = hy;
				*hint_valid = TRUE;
			}
			g_free(hxk);
			g_free(hyk);
		}
		else
			*relative = FALSE;
		g_free(xkey);
		g_free(ykey);
	}
	g_free(mk);
	g_free(rkey);
}

static void write_hint(ConfigFile *file, const gchar *section,
		       const gchar *prefix, const gchar *suffix,
		       const gchar *monitor, gboolean relative,
		       gint rel_x, gint rel_y,
		       gint hint_x, gint hint_y, gboolean hint_valid)
{
	gchar *mk = make_key(prefix, suffix, "monitor");
	gchar *rk = make_key(prefix, suffix, "relative");
	gchar *xk = make_key(prefix, suffix, "rel_x");
	gchar *yk = make_key(prefix, suffix, "rel_y");
	gchar *hxk = make_key(prefix, suffix, "hint_x");
	gchar *hyk = make_key(prefix, suffix, "hint_y");

	if (monitor && *monitor && relative && hint_valid)
	{
		xmms_cfg_write_string(file, (gchar *) section, mk, monitor);
		xmms_cfg_write_boolean(file, (gchar *) section, rk, TRUE);
		xmms_cfg_write_int(file, (gchar *) section, xk, rel_x);
		xmms_cfg_write_int(file, (gchar *) section, yk, rel_y);
		xmms_cfg_write_int(file, (gchar *) section, hxk, hint_x);
		xmms_cfg_write_int(file, (gchar *) section, hyk, hint_y);
	}
	else
	{
		xmms_cfg_remove_key(file, (gchar *) section, mk);
		xmms_cfg_remove_key(file, (gchar *) section, rk);
		xmms_cfg_remove_key(file, (gchar *) section, xk);
		xmms_cfg_remove_key(file, (gchar *) section, yk);
		xmms_cfg_remove_key(file, (gchar *) section, hxk);
		xmms_cfg_remove_key(file, (gchar *) section, hyk);
	}
	g_free(mk);
	g_free(rk);
	g_free(xk);
	g_free(yk);
	g_free(hxk);
	g_free(hyk);
}

static void read_role(ConfigFile *file, const PositionKeys *keys,
		      struct Config *cfg)
{
	WindowPositionMeta *meta = &cfg->position_meta[keys->role];
	gchar *rx = make_key(keys->prefix, "recovery", "x");
	gchar *ry = make_key(keys->prefix, "recovery", "y");

	meta->recovery_present = read_int_pair(file, keys->section, rx, ry,
					       &meta->recovery_x,
					       &meta->recovery_y);
	read_hint(file, keys->section, keys->prefix, "recovery",
		  &meta->recovery_monitor, &meta->recovery_relative,
		  &meta->recovery_rel_x, &meta->recovery_rel_y,
		  &meta->recovery_hint_x, &meta->recovery_hint_y,
		  &meta->recovery_hint_valid);
	read_hint(file, keys->section, keys->prefix, "",
		  &meta->monitor, &meta->relative,
		  &meta->rel_x, &meta->rel_y,
		  &meta->hint_x, &meta->hint_y, &meta->hint_valid);
	g_free(rx);
	g_free(ry);
}

static void write_role(ConfigFile *file, const PositionKeys *keys,
		       const struct Config *cfg)
{
	const WindowPositionMeta *meta = &cfg->position_meta[keys->role];
	gchar *rx = make_key(keys->prefix, "recovery", "x");
	gchar *ry = make_key(keys->prefix, "recovery", "y");

	write_optional_pair(file, keys->section, rx, ry,
			    meta->recovery_present,
			    meta->recovery_x, meta->recovery_y);
	write_hint(file, keys->section, keys->prefix, "recovery",
		   meta->recovery_monitor, meta->recovery_relative,
		   meta->recovery_rel_x, meta->recovery_rel_y,
		   meta->recovery_hint_x, meta->recovery_hint_y,
		   meta->recovery_hint_valid);
	write_hint(file, keys->section, keys->prefix, "",
		   meta->monitor, meta->relative,
		   meta->rel_x, meta->rel_y,
		   meta->hint_x, meta->hint_y, meta->hint_valid);
	g_free(rx);
	g_free(ry);
}

void window_positions_read_config(ConfigFile *file, struct Config *cfg)
{
	gint i;

	for (i = 0; i < WINDOW_POSITION_ROLE_COUNT; i++)
		memset(&cfg->position_meta[i], 0, sizeof (WindowPositionMeta));
	for (i = 0; i < 3; i++)
		read_role(file, &core_keys[i], cfg);
	read_role(file, &cover_keys, cfg);
	cfg->player_display_x = cfg->player_x;
	cfg->player_display_y = cfg->player_y;
	cfg->equalizer_display_x = cfg->equalizer_x;
	cfg->equalizer_display_y = cfg->equalizer_y;
	cfg->playlist_display_x = cfg->playlist_x;
	cfg->playlist_display_y = cfg->playlist_y;
	cfg->cover_display_x = cfg->cover_x;
	cfg->cover_display_y = cfg->cover_y;
	cfg->cover_display_valid = cfg->cover_geometry_state ==
		WINDOW_GEOMETRY_VALID;
}

void window_positions_write_config(ConfigFile *file, const struct Config *cfg)
{
	gint i;

	if (!cfg->save_window_position)
		return;
	for (i = 0; i < 3; i++)
		write_role(file, &core_keys[i], cfg);
}

void window_positions_meta_clear(WindowPositionMeta *meta)
{
	if (!meta)
		return;
	g_clear_pointer(&meta->monitor, g_free);
	g_clear_pointer(&meta->recovery_monitor, g_free);
	meta->relative = FALSE;
	meta->recovery_relative = FALSE;
	meta->recovery_present = FALSE;
}
