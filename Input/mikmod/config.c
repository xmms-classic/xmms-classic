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

void mikmod_config_save(const MIKMODConfig *config)
{
	InputConfigUpdate update;

	input_config_update_init(&update);
	input_config_update_set_int(&update, "MIKMOD", "mixing_freq",
				    config->mixing_freq);
	input_config_update_set_int(&update, "MIKMOD", "volumefadeout",
				    config->volumefadeout);
	input_config_update_set_int(&update, "MIKMOD", "surround",
				    config->surround);
	input_config_update_set_int(&update, "MIKMOD", "force8bit",
				    config->force8bit);
	input_config_update_set_int(&update, "MIKMOD", "hidden_patterns",
				    config->hidden_patterns);
	input_config_update_set_int(&update, "MIKMOD", "force_mono",
				    config->force_mono);
	input_config_update_set_int(&update, "MIKMOD", "interpolation",
				    config->interpolation);
	input_config_update_set_int(&update, "MIKMOD", "panning_separation",
				    config->def_pansep);
	input_config_update_apply(&update);
}
