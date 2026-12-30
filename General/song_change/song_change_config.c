/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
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
#include "song_change_config.h"
#include "../general_config.h"

#include "libxmms/configfile.h"

static GeneralConfigState config_state;

static void build_config(ConfigFile *file, const gchar *command,
			 const gchar *after, const gchar *end)
{
	xmms_cfg_write_string(file, "song_change", "cmd_line",
			      (gchar *) (command ? command : ""));
	xmms_cfg_write_string(file, "song_change", "cmd_line_after",
			      (gchar *) (after ? after : ""));
	xmms_cfg_write_string(file, "song_change", "cmd_line_end",
			      (gchar *) (end ? end : ""));
}

void song_change_config_load(gchar **command, gchar **after, gchar **end)
{
	ConfigFile *cfgfile;
	GeneralConfigUpdate update;

	g_free(*command);
	g_free(*after);
	g_free(*end);
	*command = NULL;
	*after = NULL;
	*end = NULL;
	if ((cfgfile = general_config_open_default()) != NULL)
	{
		general_config_state_note_file(&config_state, cfgfile);
		xmms_cfg_read_string(cfgfile, "song_change", "cmd_line",
				     command);
		xmms_cfg_read_string(cfgfile, "song_change", "cmd_line_after",
				     after);
		xmms_cfg_read_string(cfgfile, "song_change", "cmd_line_end",
				     end);
		xmms_cfg_free(cfgfile);
	}
	if (!*command)
		*command = g_strdup("");
	if (!*after)
		*after = g_strdup("");
	if (!*end)
		*end = g_strdup("");
	general_config_update_init(&update);
	build_config(update.file, *command, *after, *end);
	general_config_state_note_defaults(&config_state, update.file);
	general_config_update_clear(&update);
}

gboolean song_change_config_save(const gchar *command, const gchar *after,
				 const gchar *end)
{
	GeneralConfigUpdate update;
	gboolean ok;

	general_config_update_init(&update);
	build_config(update.file, command, after, end);
	ok = general_config_state_apply(&config_state, &update);
	general_config_update_clear(&update);
	return ok;
}
