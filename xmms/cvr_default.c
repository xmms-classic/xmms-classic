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
#include "libxmms/configfile.h"
#include "libxmms/xmms_paths.h"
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

static gboolean upgrade_rect_inside(const CvrUpgradeRect *outer,
				    const CvrUpgradeRect *inner)
{
	return inner->x >= outer->x && inner->y >= outer->y &&
	       (gint64) inner->x + inner->width <=
	       (gint64) outer->x + outer->width &&
	       (gint64) inner->y + inner->height <=
	       (gint64) outer->y + outer->height;
}

static gboolean upgrade_rect_overlap(const CvrUpgradeRect *a,
				     const CvrUpgradeRect *b)
{
	return a->x < (gint64) b->x + b->width &&
	       b->x < (gint64) a->x + a->width &&
	       a->y < (gint64) b->y + b->height &&
	       b->y < (gint64) a->y + a->height;
}

static gint64 upgrade_overlap_area(const CvrUpgradeRect *a,
				   const CvrUpgradeRect *b)
{
	gint64 x1 = MAX((gint64) a->x, (gint64) b->x);
	gint64 y1 = MAX((gint64) a->y, (gint64) b->y);
	gint64 x2 = MIN((gint64) a->x + a->width, (gint64) b->x + b->width);
	gint64 y2 = MIN((gint64) a->y + a->height, (gint64) b->y + b->height);

	if (x2 <= x1 || y2 <= y1)
		return 0;
	return (x2 - x1) * (y2 - y1);
}

static gboolean upgrade_candidate_clean(const CvrUpgradeGeometryInput *in,
					const CvrUpgradeRect *cand)
{
	if (!upgrade_rect_inside(&in->workarea, cand))
		return FALSE;
	if (in->main_visible && upgrade_rect_overlap(cand, &in->main_rect))
		return FALSE;
	if (in->equalizer_visible && upgrade_rect_overlap(cand, &in->equalizer_rect))
		return FALSE;
	if (in->playlist_visible && upgrade_rect_overlap(cand, &in->playlist_rect))
		return FALSE;
	return TRUE;
}

CvrUpgradePlacement cvr_upgrade_choose_placement(
	const CvrUpgradeGeometryInput *in)
{
	CvrUpgradePlacement out;
	CvrUpgradeRect cands[3];
	gint cluster_right, below_y, best, i;
	gboolean eq_beside;
	gint64 best_area, area;

	memset(&out, 0, sizeof (out));
	if (!in || in->fullscreen || in->cvr_width <= 0 || in->cvr_height <= 0)
		return out;

	eq_beside = in->equalizer_visible &&
		in->equalizer_rect.y < (gint64) in->main_rect.y + in->main_rect.height &&
		(gint64) in->equalizer_rect.y + in->equalizer_rect.height > in->main_rect.y;

	cluster_right = in->main_rect.x + in->main_rect.width;
	if (eq_beside)
		cluster_right = MAX((gint64) cluster_right,
				    (gint64) in->equalizer_rect.x +
				    in->equalizer_rect.width);
	cands[0] = (CvrUpgradeRect) { cluster_right, in->main_rect.y,
				    in->cvr_width, in->cvr_height };

	below_y = in->main_rect.y + in->main_rect.height;
	if (in->playlist_visible)
		below_y = in->playlist_rect.y + in->playlist_rect.height;
	else if (in->equalizer_visible)
		below_y = MAX((gint64) below_y,
			      (gint64) in->equalizer_rect.y +
			      in->equalizer_rect.height);
	cands[1] = (CvrUpgradeRect) { in->main_rect.x, below_y,
				    in->cvr_width, in->cvr_height };

	cands[2] = (CvrUpgradeRect) { in->main_rect.x - in->cvr_width, in->main_rect.y,
				    in->cvr_width, in->cvr_height };

	for (i = 0; i < 3; i++)
	{
		if (upgrade_candidate_clean(in, &cands[i]))
		{
			out.place = TRUE;
			out.clean = TRUE;
			out.candidate = i + 1;
			out.rect = cands[i];
			return out;
		}
	}

	best = 0;
	best_area = upgrade_overlap_area(&cands[0], &in->workarea);
	for (i = 1; i < 3; i++)
	{
		area = upgrade_overlap_area(&cands[i], &in->workarea);
		if (area > best_area)
		{
			best = i;
			best_area = area;
		}
	}

	out.place = TRUE;
	out.clean = FALSE;
	out.candidate = best + 1;
	out.rect = cands[best];
	out.rect.x = CLAMP(out.rect.x, in->workarea.x,
			   (gint) MAX((gint64) in->workarea.x,
				      (gint64) in->workarea.x +
				      in->workarea.width - in->cvr_width));
	out.rect.y = CLAMP(out.rect.y, in->workarea.y,
			   (gint) MAX((gint64) in->workarea.y,
				      (gint64) in->workarea.y +
				      in->workarea.height - in->cvr_height));
	return out;
}

CvrUpgradeRect cvr_upgrade_monitor_workarea(const CvrUpgradeRect *monitors,
					    gint n_monitors,
					    const CvrUpgradeRect *main_rect,
					    const CvrUpgradeRect *net_workarea,
					    gboolean has_net_workarea)
{
	CvrUpgradeRect wa = { 0, 0, 0, 0 };
	gint best = -1, i;
	gint64 best_area = -1;

	if (!monitors || n_monitors <= 0 || !main_rect)
		return wa;

	for (i = 0; i < n_monitors; i++)
	{
		gint64 area = upgrade_overlap_area(&monitors[i], main_rect);

		if (area > best_area)
		{
			best = i;
			best_area = area;
		}
	}
	wa = monitors[best];

	if (has_net_workarea && net_workarea)
	{
		CvrUpgradeRect inter;
		gint64 x1 = MAX((gint64) wa.x, (gint64) net_workarea->x);
		gint64 y1 = MAX((gint64) wa.y, (gint64) net_workarea->y);
		gint64 x2 = MIN((gint64) wa.x + wa.width,
				(gint64) net_workarea->x + net_workarea->width);
		gint64 y2 = MIN((gint64) wa.y + wa.height,
				(gint64) net_workarea->y + net_workarea->height);

		inter = (CvrUpgradeRect) { (gint) x1, (gint) y1,
					   (gint) MAX((gint64) 0, x2 - x1),
					   (gint) MAX((gint64) 0, y2 - y1) };
		if (inter.width > 0 && inter.height > 0)
			wa = inter;
	}
	return wa;
}

gboolean cvr_upgrade_rescale_position(gint *x, gint *y, gdouble ratio)
{
	gint nx, ny;

	if (!x || !y || *x == -1 || *y == -1 || ratio <= 0.0)
		return FALSE;
	nx = (gint) rint(*x * ratio);
	ny = (gint) rint(*y * ratio);
	if (nx == *x && ny == *y)
		return FALSE;
	*x = nx;
	*y = ny;
	return TRUE;
}

gboolean cvr_upgrade_rescale_config_position(gdouble ratio)
{
	ConfigFile *cfgfile;
	gchar *filename;
	gint x = -1, y = -1;
	gboolean changed = FALSE;

	filename = xmms_user_path("config");
	cfgfile = xmms_cfg_open_file(filename);
	if (cfgfile)
	{
		if (xmms_cfg_read_int(cfgfile, CVR_DEFAULT_SECTION, "window_x", &x))
		{
			xmms_cfg_read_int(cfgfile, CVR_DEFAULT_SECTION, "window_y", &y);
			if (cvr_upgrade_rescale_position(&x, &y, ratio))
			{
				xmms_cfg_write_int(cfgfile, CVR_DEFAULT_SECTION, "window_x", x);
				xmms_cfg_write_int(cfgfile, CVR_DEFAULT_SECTION, "window_y", y);
				changed = xmms_cfg_write_file(cfgfile, filename);
			}
		}
		xmms_cfg_free(cfgfile);
	}
	g_free(filename);
	return changed;
}
