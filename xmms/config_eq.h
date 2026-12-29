/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef CONFIG_EQ_H
#define CONFIG_EQ_H

#include <glib.h>

#include "libxmms/configfile.h"
#include "eq_store_format.h"

#define CONFIG_EQ_BANDS 10

typedef struct
{
	gboolean enabled;
	gboolean migration;
	gboolean blocked;
	gboolean unchanged;
	gboolean baseline_valid;
	gboolean baseline_legacy;
	gfloat baseline_preamp;
	gfloat baseline_bands[CONFIG_EQ_BANDS];
	gboolean own_valid;
	gfloat own_preamp;
	gfloat own_bands[CONFIG_EQ_BANDS];
	gboolean rejected_valid;
	gfloat rejected_preamp;
	gfloat rejected_bands[CONFIG_EQ_BANDS];
	gfloat desired_preamp;
	gfloat desired_bands[CONFIG_EQ_BANDS];
	gboolean committed_valid;
	gfloat committed_preamp;
	gfloat committed_bands[CONFIG_EQ_BANDS];
	gboolean conflict;
	gboolean stale;
	gchar *serialize_error;
}
ConfigEqSnapshot;

void config_eq_state_reset(void);
void config_eq_note_loaded(EqGainFormat format, gfloat preamp,
			   const gfloat bands[CONFIG_EQ_BANDS]);
gboolean config_eq_blocked(void);
void config_eq_snapshot_prepare(ConfigEqSnapshot * snapshot, gfloat preamp,
				const gfloat bands[CONFIG_EQ_BANDS]);
void config_eq_snapshot_migration(ConfigEqSnapshot * snapshot,
				  gfloat preamp,
				  const gfloat bands[CONFIG_EQ_BANDS]);
gboolean config_eq_snapshot_apply(ConfigEqSnapshot * snapshot,
				  const gchar * filename,
				  gboolean file_existed, ConfigFile * merged);
void config_eq_snapshot_complete(ConfigEqSnapshot * snapshot, gboolean ok);
gchar *config_eq_snapshot_error_detail(ConfigEqSnapshot * snapshot);
void config_eq_snapshot_clear(ConfigEqSnapshot * snapshot);

#endif
