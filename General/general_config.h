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
#ifndef GENERAL_CONFIG_H
#define GENERAL_CONFIG_H

#include <glib.h>

#include "libxmms/configfile.h"

typedef struct
{
	GHashTable *values;
}
GeneralConfigState;

typedef struct
{
	ConfigFile *file;
	GPtrArray *removals;
}
GeneralConfigUpdate;

ConfigFile *general_config_open_default(void);
void general_config_state_reset(GeneralConfigState *state);
void general_config_state_note_file(GeneralConfigState *state,
				    ConfigFile *file);
void general_config_state_note_defaults(GeneralConfigState *state,
					ConfigFile *file);
void general_config_update_init(GeneralConfigUpdate *update);
void general_config_update_clear(GeneralConfigUpdate *update);
void general_config_update_remove(GeneralConfigUpdate *update,
				  const gchar *section, const gchar *key);
gboolean general_config_state_apply(GeneralConfigState *state,
				    GeneralConfigUpdate *update);

#endif
