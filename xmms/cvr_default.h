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
#include <gdk/gdk.h>

#define CVR_DEFAULT_PLUGIN_BASENAME "libcoverviewerxp.so"
#define CVR_DEFAULT_SECTION "coverviewerxp"
#define CVR_DEFAULT_MARKER_KEY "coverviewerxp_default_applied"

#define CVR_DEFAULT_MAIN_SKIN_W 275
#define CVR_DEFAULT_MAIN_SKIN_H 116
#define CVR_DEFAULT_CVR_SKIN_W 275
#define CVR_DEFAULT_CVR_SKIN_H 232
#define CVR_DEFAULT_PL_SKIN_W (2 * CVR_DEFAULT_MAIN_SKIN_W)

typedef struct
{
	gboolean marker_applied;
	gboolean add_to_enabled;
	gboolean save_pending;
} CvrDefaultDecision;

typedef struct
{
	GdkRectangle main_rect;
	GdkRectangle equalizer_rect;
	GdkRectangle cvr_rect;
	GdkRectangle playlist_rect;
} CvrDefaultLayout;

typedef struct
{
	GdkRectangle equalizer_rect;
	GdkRectangle playlist_rect;
	GdkRectangle cvr_pixel_rect;
	gint cvr_skin_width;
	gint cvr_skin_height;
} CvrDefaultSeams;

CvrDefaultDecision cvr_default_decide(gboolean first_run,
				      gboolean marker_applied,
				      const gchar *enabled_gplugins);
gboolean cvr_default_plugin_listed(const gchar *enabled_gplugins);
gchar *cvr_default_list_add(const gchar *enabled_gplugins);

void cvr_default_fresh_layout(gint scale, gint playlist_height_skin,
			      const GdkRectangle *workarea,
			      CvrDefaultLayout *layout);
void cvr_default_align_measured(const GdkRectangle *main_rect,
				const GdkRectangle *eq_rect,
				const GdkRectangle *playlist_rect,
				gint scale, CvrDefaultSeams *seams);

void cvr_default_state_reset(void);
void cvr_default_apply_decision(const CvrDefaultDecision *decision);
gboolean cvr_default_marker_applied(void);
gboolean cvr_default_take_save_pending(void);
gboolean cvr_default_auto_enabled(void);

typedef struct
{
	gint x;
	gint y;
	gint width;
	gint height;
} CvrUpgradeRect;

#define CVR_UPGRADE_SKIN_WIDTH 275
#define CVR_UPGRADE_SKIN_HEIGHT 232

typedef struct
{
	CvrUpgradeRect workarea;
	CvrUpgradeRect main_rect;
	CvrUpgradeRect equalizer_rect;
	CvrUpgradeRect playlist_rect;
	gboolean main_visible;
	gboolean equalizer_visible;
	gboolean playlist_visible;
	gint cvr_width;
	gint cvr_height;
	gboolean fullscreen;
} CvrUpgradeGeometryInput;

typedef struct
{
	gboolean place;
	gboolean clean;
	gint candidate;
	CvrUpgradeRect rect;
} CvrUpgradePlacement;

CvrUpgradePlacement cvr_upgrade_choose_placement(
	const CvrUpgradeGeometryInput *input);
CvrUpgradeRect cvr_upgrade_monitor_workarea(const CvrUpgradeRect *monitors,
					    gint n_monitors,
					    const CvrUpgradeRect *main_rect,
					    const CvrUpgradeRect *net_workarea,
					    gboolean has_net_workarea);
gboolean cvr_upgrade_rescale_position(gint *x, gint *y, gdouble ratio);
gboolean cvr_upgrade_rescale_config_position(gdouble ratio);

#endif
