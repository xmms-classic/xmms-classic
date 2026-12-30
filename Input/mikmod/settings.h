/*
 * XMMS - Cross-platform multimedia player
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#ifndef XMMS_MIKMOD_SETTINGS_H
#define XMMS_MIKMOD_SETTINGS_H

enum {
	SAMPLE_FREQ_44 = 0,
	SAMPLE_FREQ_22,
	SAMPLE_FREQ_11,
};

typedef struct
{
	int mixing_freq;
	int volumefadeout;
	int surround;
	int force8bit;
	int hidden_patterns;
	int force_mono;
	int interpolation;
	int filename_titles;
	int def_pansep;
}
MIKMODConfig;

void mikmod_config_save(const MIKMODConfig *config);

#endif
