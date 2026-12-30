/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef XMMS_CONFIG_EQ_CURVE_H
#define XMMS_CONFIG_EQ_CURVE_H

#include <glib.h>

#include "libxmms/configfile.h"
#include "eq_store_format.h"
#include "config_order.h"

#define CONFIG_EQ_BANDS 10

typedef struct
{
	EqGainFormat format;
	gchar *unknown;
	gfloat preamp;
	gfloat bands[CONFIG_EQ_BANDS];
}
ConfigEqCurve;

void config_eq_curve_read(ConfigFile * cfg, ConfigEqCurve * curve);
void config_eq_curve_write(ConfigFile * cfg, gfloat preamp,
			   const gfloat bands[CONFIG_EQ_BANDS]);
gboolean config_eq_curve_values_equal(gfloat a, const gfloat ab[CONFIG_EQ_BANDS],
				      gfloat b, const gfloat bb[CONFIG_EQ_BANDS]);
gboolean config_eq_is_curve_key(const gchar * section, const gchar * key);
void config_eq_curve_record_order(GHashTable * orders,
				  const ConfigEditOrder * order);
ConfigEditOrder *config_eq_curve_saved_order(const gchar * filename,
					     EqGainFormat format,
					     gfloat preamp,
					     const gfloat bands[CONFIG_EQ_BANDS]);

#endif
