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

#include "cvr_default.h"
#include <math.h>
#include <string.h>

static gint clamp_origin(gint value, gint area_min, gint area_size,
			 gint content_size)
{
	gint low = area_min;
	gint high = MAX(area_min, area_min + area_size - content_size);

	return CLAMP(value, low, high);
}

void cvr_default_fresh_layout(gint scale, gint playlist_height_skin,
			      const GdkRectangle *workarea,
			      CvrDefaultLayout *layout)
{
	gint s = MAX(scale, 1);
	gint pl_h_skin = MAX(playlist_height_skin, 1);
	gint block_w = CVR_DEFAULT_PL_SKIN_W * s;
	gint block_h = (2 * CVR_DEFAULT_MAIN_SKIN_H + pl_h_skin) * s;
	GdkRectangle fallback = { 0, 0, block_w, block_h };
	const GdkRectangle *wa = workarea ? workarea : &fallback;
	gint x;
	gint y;

	g_return_if_fail(layout != NULL);
	x = wa->x + (wa->width - block_w) / 2;
	y = wa->y + (wa->height - block_h) / 2;
	x = clamp_origin(x, wa->x, wa->width, block_w);
	y = clamp_origin(y, wa->y, wa->height, block_h);

	layout->main_rect = (GdkRectangle)
	{
		x, y, CVR_DEFAULT_MAIN_SKIN_W * s, CVR_DEFAULT_MAIN_SKIN_H * s
	};
	layout->equalizer_rect = (GdkRectangle)
	{
		x, y + CVR_DEFAULT_MAIN_SKIN_H * s,
		CVR_DEFAULT_MAIN_SKIN_W * s, CVR_DEFAULT_MAIN_SKIN_H * s
	};
	layout->cvr_rect = (GdkRectangle)
	{
		x + CVR_DEFAULT_MAIN_SKIN_W * s, y,
		CVR_DEFAULT_CVR_SKIN_W * s, CVR_DEFAULT_CVR_SKIN_H * s
	};
	layout->playlist_rect = (GdkRectangle)
	{
		x, y + 2 * CVR_DEFAULT_MAIN_SKIN_H * s,
		CVR_DEFAULT_PL_SKIN_W * s, pl_h_skin * s
	};
}

void cvr_default_align_measured(const GdkRectangle *main_rect,
				const GdkRectangle *eq_rect,
				const GdkRectangle *playlist_rect,
				gint scale, CvrDefaultSeams *seams)
{
	gint s = MAX(scale, 1);

	g_return_if_fail(main_rect != NULL && eq_rect != NULL &&
			 playlist_rect != NULL && seams != NULL);

	seams->equalizer_rect = (GdkRectangle)
	{
		main_rect->x, main_rect->y + main_rect->height,
		eq_rect->width, eq_rect->height
	};
	seams->playlist_rect = (GdkRectangle)
	{
		main_rect->x,
		seams->equalizer_rect.y + seams->equalizer_rect.height,
		playlist_rect->width, playlist_rect->height
	};
	seams->cvr_pixel_rect = (GdkRectangle)
	{
		main_rect->x + main_rect->width,
		main_rect->y,
		MAX(1, playlist_rect->width - main_rect->width),
		MAX(1, seams->playlist_rect.y - main_rect->y)
	};
	seams->cvr_skin_width = MAX(1, (gint) rint(
		(gdouble) seams->cvr_pixel_rect.width / s));
	seams->cvr_skin_height = MAX(1, (gint) rint(
		(gdouble) seams->cvr_pixel_rect.height / s));
}

static gboolean state_marker_applied;
static gboolean state_save_pending;
static gboolean state_auto_enabled;

CvrDefaultDecision cvr_default_decide(gboolean first_run,
				      gboolean marker_applied,
				      const gchar *enabled_gplugins)
{
	CvrDefaultDecision decision = { marker_applied, FALSE, FALSE };

	if (first_run)
	{
		decision.marker_applied = TRUE;
		return decision;
	}
	if (marker_applied)
		return decision;

	decision.marker_applied = TRUE;
	decision.add_to_enabled = !cvr_default_plugin_listed(enabled_gplugins);
	decision.save_pending = TRUE;
	return decision;
}

gboolean cvr_default_plugin_listed(const gchar *enabled_gplugins)
{
	gchar **parts;
	gint i;
	gboolean found = FALSE;

	if (!enabled_gplugins || !*enabled_gplugins)
		return FALSE;
	parts = g_strsplit(enabled_gplugins, ",", 0);
	for (i = 0; parts[i]; i++)
	{
		if (strcmp(parts[i], CVR_DEFAULT_PLUGIN_BASENAME) == 0)
		{
			found = TRUE;
			break;
		}
	}
	g_strfreev(parts);
	return found;
}

gchar *cvr_default_list_add(const gchar *enabled_gplugins)
{
	if (!enabled_gplugins || !*enabled_gplugins)
		return g_strdup(CVR_DEFAULT_PLUGIN_BASENAME);
	if (cvr_default_plugin_listed(enabled_gplugins))
		return g_strdup(enabled_gplugins);
	return g_strconcat(enabled_gplugins, ",", CVR_DEFAULT_PLUGIN_BASENAME,
			   NULL);
}

void cvr_default_state_reset(void)
{
	state_marker_applied = FALSE;
	state_save_pending = FALSE;
	state_auto_enabled = FALSE;
}

void cvr_default_apply_decision(const CvrDefaultDecision *decision)
{
	state_marker_applied = decision->marker_applied;
	state_save_pending = decision->save_pending;
	state_auto_enabled = decision->add_to_enabled;
}

gboolean cvr_default_marker_applied(void)
{
	return state_marker_applied;
}

gboolean cvr_default_take_save_pending(void)
{
	gboolean pending = state_save_pending;

	state_save_pending = FALSE;
	return pending;
}

gboolean cvr_default_auto_enabled(void)
{
	return state_auto_enabled;
}
