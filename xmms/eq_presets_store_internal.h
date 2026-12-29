/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef EQ_PRESETS_STORE_INTERNAL_H
#define EQ_PRESETS_STORE_INTERNAL_H

#include <glib.h>

#include "libxmms/configfile.h"
#include "eq_store_format.h"

typedef struct
{
	GList *presets;
	EqGainFormat format;
	gchar *unknown;
	gboolean damaged;
	gboolean grouped;
}
EqPresetParsed;

typedef struct
{
	GList *presets;
	gchar *filename;
	gboolean migration;
	gboolean manual;
	gchar *serialize_error;
}
EqStoreSnapshot;

gboolean eqp_store_parse_config(ConfigFile *cfgfile, gboolean manual,
				EqPresetParsed *out);
void eqp_store_parsed_clear(EqPresetParsed *parsed);
ConfigFile *eqp_store_build_config(GList *list);
gchar *eqp_store_snapshot_serialize(gpointer data, gsize *length);
void eqp_store_snapshot_free(gpointer data);

#endif
