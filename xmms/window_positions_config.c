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
#include "instance_identity.h"
#include <string.h>

typedef struct
{
	WindowRecoveryRole role;
	const gchar *prefix;
	const gchar *x_key;
	const gchar *y_key;
}
PositionKeys;

static const PositionKeys core_keys[3] = {
	{ WINDOW_RECOVERY_ROLE_PLAYER, "player", "player_x", "player_y" },
	{ WINDOW_RECOVERY_ROLE_EQUALIZER, "equalizer",
	  "equalizer_x", "equalizer_y" },
	{ WINDOW_RECOVERY_ROLE_PLAYLIST, "playlist",
	  "playlist_x", "playlist_y" },
};

static const PositionKeys cover_keys = {
	WINDOW_RECOVERY_ROLE_COVER, "window", "window_x", "window_y"
};

static const gchar *position_section(WindowRecoveryRole role)
{
	if (role == WINDOW_RECOVERY_ROLE_COVER)
		return instance_identity_cover_section();
	return instance_identity_config_section();
}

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

static void remove_position_key(ConfigFile *file, const gchar *section,
				const gchar *key,
				WindowConfigRemoveFunc remove, gpointer data)
{
	if (remove)
		remove(section, key, data);
	xmms_cfg_remove_key(file, (gchar *) section, (gchar *) key);
}

static void write_optional_pair(ConfigFile *file, const gchar *section,
				const gchar *kx, const gchar *ky,
				gboolean present, gint x, gint y,
				WindowConfigRemoveFunc remove, gpointer data)
{
	if (present)
	{
		xmms_cfg_write_int(file, (gchar *) section, (gchar *) kx, x);
		xmms_cfg_write_int(file, (gchar *) section, (gchar *) ky, y);
	}
	else
	{
		remove_position_key(file, section, kx, remove, data);
		remove_position_key(file, section, ky, remove, data);
	}
}

static void read_role(ConfigFile *file, const PositionKeys *keys,
		      struct Config *cfg)
{
	const gchar *section = position_section(keys->role);
	WindowPositionMeta *meta = &cfg->position_meta[keys->role];
	gchar *rx = g_strdup_printf("%s_recovery_x", keys->prefix);
	gchar *ry = g_strdup_printf("%s_recovery_y", keys->prefix);

	meta->recovery_present = read_int_pair(file, section, rx, ry,
					       &meta->recovery_x,
					       &meta->recovery_y);
	window_config_read_hint(file, section, keys->prefix,
				"recovery", &meta->recovery_monitor,
				&meta->recovery_relative,
				&meta->recovery_rel_x, &meta->recovery_rel_y,
				&meta->recovery_hint_x,
				&meta->recovery_hint_y,
				&meta->recovery_hint_valid);
	window_config_read_hint(file, section, keys->prefix, "",
				&meta->monitor, &meta->relative,
				&meta->rel_x, &meta->rel_y,
				&meta->hint_x, &meta->hint_y,
				&meta->hint_valid);
	g_free(rx);
	g_free(ry);
}

static void write_role(ConfigFile *file, const PositionKeys *keys,
		       const struct Config *cfg,
		       WindowConfigRemoveFunc remove, gpointer data)
{
	const gchar *section = position_section(keys->role);
	const WindowPositionMeta *meta = &cfg->position_meta[keys->role];
	gchar *rx = g_strdup_printf("%s_recovery_x", keys->prefix);
	gchar *ry = g_strdup_printf("%s_recovery_y", keys->prefix);

	write_optional_pair(file, section, rx, ry,
			    meta->recovery_present,
			    meta->recovery_x, meta->recovery_y,
			    remove, data);
	window_config_write_hint_tracked(file, section, keys->prefix,
					 "recovery", meta->recovery_monitor,
					 meta->recovery_relative,
					 meta->recovery_rel_x,
					 meta->recovery_rel_y,
					 meta->recovery_hint_x,
					 meta->recovery_hint_y,
					 meta->recovery_hint_valid,
					 remove, data);
	window_config_write_hint_tracked(file, section, keys->prefix, "",
					 meta->monitor, meta->relative,
					 meta->rel_x, meta->rel_y,
					 meta->hint_x, meta->hint_y,
					 meta->hint_valid, remove, data);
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

void window_positions_write_config_tracked(ConfigFile *file,
					   const struct Config *cfg,
					   WindowConfigRemoveFunc remove,
					   gpointer data)
{
	gint i;

	if (!cfg->save_window_position)
		return;
	for (i = 0; i < 3; i++)
		write_role(file, &core_keys[i], cfg, remove, data);
}

void window_positions_write_config(ConfigFile *file, const struct Config *cfg)
{
	window_positions_write_config_tracked(file, cfg, NULL, NULL);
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

void window_positions_remember_intended_scaled(struct Config *cfg,
					       WindowRecoveryRole role,
					       gint dx, gint dy)
{
	WindowPositionMeta *meta = &cfg->position_meta[role];
	gint x, y;

	if (role == WINDOW_RECOVERY_ROLE_EQUALIZER)
	{
		x = cfg->equalizer_x;
		y = cfg->equalizer_y;
	}
	else if (role == WINDOW_RECOVERY_ROLE_PLAYLIST)
	{
		x = cfg->playlist_x;
		y = cfg->playlist_y;
	}
	else if (role == WINDOW_RECOVERY_ROLE_COVER)
	{
		x = cfg->cover_x;
		y = cfg->cover_y;
	}
	else
	{
		x = cfg->player_x;
		y = cfg->player_y;
	}
	if (meta->relative && meta->monitor)
	{
		meta->rel_x += dx;
		meta->rel_y += dy;
		meta->hint_x = x;
		meta->hint_y = y;
		meta->hint_valid = TRUE;
	}
	else
	{
		meta->hint_x = x;
		meta->hint_y = y;
		meta->hint_valid = FALSE;
	}
}
