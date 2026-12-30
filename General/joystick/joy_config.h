/*  Joystick plugin configuration declarations.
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
#ifndef _JOY_CONFIG_H_
#define _JOY_CONFIG_H_

#include <glib.h>

typedef enum joy_cmd_en
{
	JC_PLAYPAUSE, JC_STOP, JC_NEXT, JC_PREV, JC_FWD5, JC_BWD5, JC_VOLUP,
	JC_VOLDWN, JC_FWD, JC_RWD, JC_SHUFFLE, JC_REPEAT, JC_ALT, JC_NONE
}
joy_cmd;

typedef struct joy_config_st
{
	int sens;
	gchar *device_1, *device_2;
	int up, down, left, right;
	int alt_up, alt_down, alt_left, alt_right;
	int num_buttons;
	int *button_cmd;
}
joy_config;

extern joy_config joy_cfg;

void joyapp_read_config(void);
void joyapp_save_config(void);
void joyapp_read_buttoncmd(void);
void joyapp_save_buttoncmd(void);

#endif
