/*  Joystick plugin configuration persistence.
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
#include "joy_config.h"
#include "../general_config.h"

#include "libxmms/configfile.h"

joy_config joy_cfg =
{
	10000,
	NULL, NULL,
	JC_VOLUP, JC_VOLDWN, JC_PREV, JC_NEXT,
	JC_FWD5, JC_BWD5, JC_RWD, JC_FWD,
	0, NULL
};

static GeneralConfigState config_state;

static void build_config(ConfigFile *cfile)
{
	xmms_cfg_write_string(cfile, "joystick", "device1", joy_cfg.device_1);
	xmms_cfg_write_string(cfile, "joystick", "device2", joy_cfg.device_2);
	xmms_cfg_write_int(cfile, "joystick", "sensitivity", joy_cfg.sens);
	xmms_cfg_write_int(cfile, "joystick", "up", joy_cfg.up);
	xmms_cfg_write_int(cfile, "joystick", "down", joy_cfg.down);
	xmms_cfg_write_int(cfile, "joystick", "left", joy_cfg.left);
	xmms_cfg_write_int(cfile, "joystick", "right", joy_cfg.right);
	xmms_cfg_write_int(cfile, "joystick", "alt_up", joy_cfg.alt_up);
	xmms_cfg_write_int(cfile, "joystick", "alt_down", joy_cfg.alt_down);
	xmms_cfg_write_int(cfile, "joystick", "alt_left", joy_cfg.alt_left);
	xmms_cfg_write_int(cfile, "joystick", "alt_right", joy_cfg.alt_right);
}

static void build_buttoncmd(ConfigFile *cfile)
{
	gint i;

	for (i = 0; i < joy_cfg.num_buttons; i++)
	{
		gchar *button = g_strdup_printf("button%d", i + 1);

		xmms_cfg_write_int(cfile, "joystick", button,
				   joy_cfg.button_cmd[i]);
		g_free(button);
	}
}

void joyapp_read_config(void)
{
	ConfigFile *cfile;
	GeneralConfigUpdate update;

	joy_cfg.device_1 = g_strdup("/dev/js0");
	joy_cfg.device_2 = g_strdup("/dev/js1");
	cfile = general_config_open_default();
	if (cfile)
		general_config_state_note_file(&config_state, cfile);
	xmms_cfg_read_string(cfile, "joystick", "device1", &joy_cfg.device_1);
	xmms_cfg_read_string(cfile, "joystick", "device2", &joy_cfg.device_2);
	xmms_cfg_read_int(cfile, "joystick", "sensitivity", &joy_cfg.sens);
	xmms_cfg_read_int(cfile, "joystick", "up", &joy_cfg.up);
	xmms_cfg_read_int(cfile, "joystick", "down", &joy_cfg.down);
	xmms_cfg_read_int(cfile, "joystick", "left", &joy_cfg.left);
	xmms_cfg_read_int(cfile, "joystick", "right", &joy_cfg.right);
	xmms_cfg_read_int(cfile, "joystick", "alt_up", &joy_cfg.alt_up);
	xmms_cfg_read_int(cfile, "joystick", "alt_down", &joy_cfg.alt_down);
	xmms_cfg_read_int(cfile, "joystick", "alt_left", &joy_cfg.alt_left);
	xmms_cfg_read_int(cfile, "joystick", "alt_right", &joy_cfg.alt_right);
	xmms_cfg_free(cfile);
	general_config_update_init(&update);
	build_config(update.file);
	general_config_state_note_defaults(&config_state, update.file);
	general_config_update_clear(&update);
}

void joyapp_read_buttoncmd(void)
{
	ConfigFile *cfile;
	gchar *button;
	int i;
	GeneralConfigUpdate update;

	cfile = general_config_open_default();
	for (i = 0; i < joy_cfg.num_buttons; i++)
	{
		joy_cfg.button_cmd[i] = 13;
		button = g_strdup_printf("button%d", i + 1);
		xmms_cfg_read_int(cfile, "joystick", button,
				  &joy_cfg.button_cmd[i]);
		g_free(button);
	}
	xmms_cfg_free(cfile);
	general_config_update_init(&update);
	build_buttoncmd(update.file);
	general_config_state_note_defaults(&config_state, update.file);
	general_config_update_clear(&update);
}

void joyapp_save_buttoncmd(void)
{
	GeneralConfigUpdate update;

	general_config_update_init(&update);
	build_buttoncmd(update.file);
	general_config_state_apply(&config_state, &update);
	general_config_update_clear(&update);
}

void joyapp_save_config(void)
{
	GeneralConfigUpdate update;

	general_config_update_init(&update);
	build_config(update.file);
	general_config_state_apply(&config_state, &update);
	general_config_update_clear(&update);
	joyapp_save_buttoncmd();
}
