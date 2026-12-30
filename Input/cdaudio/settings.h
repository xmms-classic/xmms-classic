/*
 * XMMS - Cross-platform multimedia player
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#ifndef XMMS_CDAUDIO_SETTINGS_H
#define XMMS_CDAUDIO_SETTINGS_H

#include <glib.h>

struct driveinfo {
	char *device, *directory;
	int mixer;
	gboolean valid;
	int dae;
};

typedef struct
{
	GList *drives;

	char *cddb_server;
	int cddb_protocol_level;
	gboolean use_cddb;

	char *cdin_server;
	gboolean use_cdin;

	gboolean title_override;
	char *name_format;
}
CDDAConfig;

enum {
	CDDA_MIXER_NONE,
	CDDA_MIXER_DRIVE,
};

enum {
	CDDA_READ_ANALOG,
	CDDA_READ_DAE,
};

void cdda_config_save(const CDDAConfig *config);

#endif
