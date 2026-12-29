/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef EQ_PRESETS_INTERNAL_H
#define EQ_PRESETS_INTERNAL_H

#include "eq_presets.h"

EqPreset *eqp_find_preset(GList * list, const gchar * name);
void eqp_free_presets(GList * list);
GList *eqp_copy_presets(const GList * list);

#endif
