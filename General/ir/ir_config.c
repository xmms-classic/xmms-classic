/*  IRman plugin for xmms by Charles Sielski (stray@teklabs.net) ..
 *  XMMS is Copyright (C) 1998-2000  Peter Alm, Mikael Alm, Olle Hallnas, Thomas Nilsson and 4Front Technologies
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
#include "ir.h"
#include "../general_config.h"

#include <stdio.h>

irConfig ircfg;

static GeneralConfigState config_state;

static void build_config(ConfigFile *cfgfile)
{
	gchar buttontext[20];
	gint i;

	xmms_cfg_write_string(cfgfile, "irman", "device", ircfg.device);
	xmms_cfg_write_int(cfgfile, "irman", "codelen", ircfg.codelen);
	for (i = 0; i < 10; i++)
	{
		sprintf(buttontext, "button%d", i);
		xmms_cfg_write_string(cfgfile, "irman", buttontext,
				      ircfg.button[i]);
		sprintf(buttontext, "playlist%d", i);
		xmms_cfg_write_string(cfgfile, "irman", buttontext,
				      ircfg.playlist[i]);
	}
	for (i = 10; i < 100; i++)
	{
		sprintf(buttontext, "playlist%d", i);
		xmms_cfg_write_string(cfgfile, "irman", buttontext,
				      ircfg.playlist[i]);
	}
	xmms_cfg_write_string(cfgfile, "irman", "button_play",
			      ircfg.button_play);
	xmms_cfg_write_string(cfgfile, "irman", "button_stop",
			      ircfg.button_stop);
	xmms_cfg_write_string(cfgfile, "irman", "button_next",
			      ircfg.button_next);
	xmms_cfg_write_string(cfgfile, "irman", "button_prev",
			      ircfg.button_prev);
	xmms_cfg_write_string(cfgfile, "irman", "button_pause",
			      ircfg.button_pause);
	xmms_cfg_write_string(cfgfile, "irman", "button_seekf",
			      ircfg.button_seekf);
	xmms_cfg_write_string(cfgfile, "irman", "button_seekb",
			      ircfg.button_seekb);
	xmms_cfg_write_string(cfgfile, "irman", "button_volup",
			      ircfg.button_volup);
	xmms_cfg_write_string(cfgfile, "irman", "button_voldown",
			      ircfg.button_voldown);
	xmms_cfg_write_string(cfgfile, "irman", "button_shuffle",
			      ircfg.button_shuffle);
	xmms_cfg_write_string(cfgfile, "irman", "button_repeat",
			      ircfg.button_repeat);
	xmms_cfg_write_string(cfgfile, "irman", "button_playlist",
			      ircfg.button_playlist);
	xmms_cfg_write_string(cfgfile, "irman", "button_plus100",
			      ircfg.button_plus100);
}

void irapp_read_config(void)
{
	ConfigFile *cfgfile;
	gchar buttontext[20];
	gint i;
	GeneralConfigUpdate update;

	ircfg.device = g_strdup("/dev/ttyS1");
	ircfg.codelen = 6;
	for (i = 0; i < 10; i++)
	{
		ircfg.button[i] = g_strdup("");
		ircfg.playlist[i] = g_strdup("");
	}
	for (i = 10; i < 100; i++)
		ircfg.playlist[i] = g_strdup("");

	ircfg.button_play = g_strdup("");
	ircfg.button_stop = g_strdup("");
	ircfg.button_next = g_strdup("");
	ircfg.button_prev = g_strdup("");
	ircfg.button_pause = g_strdup("");
	ircfg.button_seekf = g_strdup("");
	ircfg.button_seekb = g_strdup("");
	ircfg.button_volup = g_strdup("");
	ircfg.button_voldown = g_strdup("");
	ircfg.button_shuffle = g_strdup("");
	ircfg.button_repeat = g_strdup("");
	ircfg.button_playlist = g_strdup("");
	ircfg.button_plus100 = g_strdup("");

	cfgfile = general_config_open_default();
	if (cfgfile)
	{
		general_config_state_note_file(&config_state, cfgfile);
		xmms_cfg_read_string(cfgfile, "irman", "device",
				     &ircfg.device);
		xmms_cfg_read_int(cfgfile, "irman", "codelen",
				  &ircfg.codelen);
		for (i = 0; i < 10; i++)
		{
			sprintf(buttontext, "button%d", i);
			xmms_cfg_read_string(cfgfile, "irman", buttontext,
					     &ircfg.button[i]);
			sprintf(buttontext, "playlist%d", i);
			xmms_cfg_read_string(cfgfile, "irman", buttontext,
					     &ircfg.playlist[i]);
		}
		for (i = 10; i < 100; i++)
		{
			sprintf(buttontext, "playlist%d", i);
			xmms_cfg_read_string(cfgfile, "irman", buttontext,
					     &ircfg.playlist[i]);
		}
		xmms_cfg_read_string(cfgfile, "irman", "button_play",
				     &ircfg.button_play);
		xmms_cfg_read_string(cfgfile, "irman", "button_stop",
				     &ircfg.button_stop);
		xmms_cfg_read_string(cfgfile, "irman", "button_next",
				     &ircfg.button_next);
		xmms_cfg_read_string(cfgfile, "irman", "button_prev",
				     &ircfg.button_prev);
		xmms_cfg_read_string(cfgfile, "irman", "button_pause",
				     &ircfg.button_pause);
		xmms_cfg_read_string(cfgfile, "irman", "button_seekf",
				     &ircfg.button_seekf);
		xmms_cfg_read_string(cfgfile, "irman", "button_seekb",
				     &ircfg.button_seekb);
		xmms_cfg_read_string(cfgfile, "irman", "button_volup",
				     &ircfg.button_volup);
		xmms_cfg_read_string(cfgfile, "irman", "button_voldown",
				     &ircfg.button_voldown);
		xmms_cfg_read_string(cfgfile, "irman", "button_shuffle",
				     &ircfg.button_shuffle);
		xmms_cfg_read_string(cfgfile, "irman", "button_repeat",
				     &ircfg.button_repeat);
		xmms_cfg_read_string(cfgfile, "irman", "button_playlist",
				     &ircfg.button_playlist);
		xmms_cfg_read_string(cfgfile, "irman", "button_plus100",
				     &ircfg.button_plus100);
		xmms_cfg_free(cfgfile);
	}
	else
		general_config_state_reset(&config_state);
	general_config_update_init(&update);
	build_config(update.file);
	general_config_state_note_defaults(&config_state, update.file);
	general_config_update_clear(&update);
}

void irapp_save_config(void)
{
	GeneralConfigUpdate update;

	general_config_update_init(&update);
	build_config(update.file);
	general_config_state_apply(&config_state, &update);
	general_config_update_clear(&update);
}
