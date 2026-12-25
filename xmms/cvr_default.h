/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 The XMMS Classic Authors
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

#ifndef XMMS_CVR_DEFAULT_H
#define XMMS_CVR_DEFAULT_H

#include <glib.h>

#define CVR_DEFAULT_PLUGIN_BASENAME "libcoverviewerxp.so"
#define CVR_DEFAULT_SECTION "coverviewerxp"
#define CVR_DEFAULT_MARKER_KEY "coverviewerxp_default_applied"

typedef struct
{
	gboolean marker_applied;
	gboolean add_to_enabled;
	gboolean save_pending;
} CvrDefaultDecision;

CvrDefaultDecision cvr_default_decide(gboolean first_run,
				      gboolean marker_applied,
				      const gchar *enabled_gplugins);
gboolean cvr_default_plugin_listed(const gchar *enabled_gplugins);
gchar *cvr_default_list_add(const gchar *enabled_gplugins);

void cvr_default_state_reset(void);
void cvr_default_apply_decision(const CvrDefaultDecision *decision);
gboolean cvr_default_marker_applied(void);
gboolean cvr_default_take_save_pending(void);
gboolean cvr_default_auto_enabled(void);

#endif
