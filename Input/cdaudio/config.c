/*
 * XMMS - Cross-platform multimedia player
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include "settings.h"
#include "../input-config.h"

void cdda_config_save(const CDDAConfig *config)
{
	InputConfigUpdate update;
	struct driveinfo *drive;
	GList *node;
	guint i;

	input_config_update_init(&update);
	if (config->drives)
	{
		drive = config->drives->data;
		input_config_update_set_string(&update, "CDDA", "device",
					       drive->device);
		input_config_update_set_string(&update, "CDDA", "directory",
					       drive->directory);
		input_config_update_set_int(&update, "CDDA", "mixer",
					    drive->mixer);
		input_config_update_set_int(&update, "CDDA", "readmode",
					    drive->dae);
		for (node = config->drives->next, i = 1; node;
		     node = node->next, i++)
		{
			gchar *label;

			drive = node->data;
			label = g_strdup_printf("device%u", i);
			input_config_update_set_string(&update, "CDDA", label,
						       drive->device);
			g_free(label);
			label = g_strdup_printf("directory%u", i);
			input_config_update_set_string(&update, "CDDA", label,
						       drive->directory);
			g_free(label);
			label = g_strdup_printf("mixer%u", i);
			input_config_update_set_int(&update, "CDDA", label,
						    drive->mixer);
			g_free(label);
			label = g_strdup_printf("readmode%u", i);
			input_config_update_set_int(&update, "CDDA", label,
						    drive->dae);
			g_free(label);
		}
	}
	input_config_update_set_int(&update, "CDDA", "num_drives",
				    g_list_length(config->drives));
	input_config_update_set_bool(&update, "CDDA", "title_override",
				     config->title_override);
	input_config_update_set_string(&update, "CDDA", "name_format",
				       config->name_format);
	input_config_update_set_bool(&update, "CDDA", "use_cddb",
				     config->use_cddb);
	input_config_update_set_string(&update, "CDDA", "cddb_server",
				       config->cddb_server);
	input_config_update_set_int(&update, "CDDA", "cddb_protocol_level",
				    config->cddb_protocol_level);
	input_config_update_set_bool(&update, "CDDA", "use_cdin",
				     config->use_cdin);
	input_config_update_set_string(&update, "CDDA", "cdin_server",
				       config->cdin_server);
	input_config_update_apply(&update);
}
