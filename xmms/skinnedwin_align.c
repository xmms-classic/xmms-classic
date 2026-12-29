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

#include "main_internal.h"
#include "skinnedwin_internal.h"
#include "skinnedwin_align.h"
#include "cvr_layout_common.h"
#include "window_positions.h"
#include <string.h>

#define ALIGN_POLL_MS 20
#define ALIGN_MAX_TICKS 150
#define ALIGN_STABLE_NEEDED 3

typedef struct
{
	WindowRect target[4];
	gboolean dock_cover_to_main;
	gboolean expect_view_active;
	guint source_id;
	guint ticks;
	guint stable_reads;
}
SkinnedAlignJob;

static SkinnedAlignJob align_job;

static gboolean align_tick(gpointer data)
{
	SkinnedWindow *sw[3];
	GtkWidget *cvr_w = NULL;
	CvrLayoutPlugin cvr;
	gint cx = align_job.target[3].x, cy = align_job.target[3].y;
	gint mismatches = 0;
	gint i;

	(void) data;
	if (xmms_quitting ||
	    align_job.expect_view_active != cfg.enlarge_view_active)
	{
		align_job.source_id = 0;
		return G_SOURCE_REMOVE;
	}
	sw[0] = skinnedwin_by_role(SKINNED_ROLE_PLAYER);
	sw[1] = skinnedwin_by_role(SKINNED_ROLE_EQUALIZER);
	sw[2] = skinnedwin_by_role(SKINNED_ROLE_PLAYLIST);
	for (i = 0; i < 3; i++)
	{
		gint x = 0, y = 0;

		if (!sw[i] || !skinnedwin_window(sw[i]))
			continue;
		dock_get_widget_pos(skinnedwin_window(sw[i]), &x, &y);
		if (x != align_job.target[i].x || y != align_job.target[i].y)
			mismatches++;
	}
	if (cvr_layout_resolve_plugin(&cvr) && cvr.get_window)
		cvr_w = cvr.get_window();
	if (cvr_w && align_job.dock_cover_to_main && sw[0])
	{
		GtkWidget *mw = skinnedwin_window(sw[0]);
		gint mx = 0, my = 0, mwidth = 0, mheight = 0;

		dock_get_widget_pos(mw, &mx, &my);
		dock_get_widget_size(mw, &mwidth, &mheight);
		cx = mx + mwidth;
		cy = my;
	}
	if (cvr_w)
	{
		gint x = 0, y = 0;

		dock_get_widget_pos(cvr_w, &x, &y);
		if (x != cx || y != cy)
			mismatches++;
	}

	if (mismatches > 0)
	{
		align_job.stable_reads = 0;
		for (i = 0; i < 3; i++)
		{
			gint x = 0, y = 0;

			if (!sw[i] || !skinnedwin_window(sw[i]))
				continue;
			dock_get_widget_pos(skinnedwin_window(sw[i]), &x, &y);
			if (x == align_job.target[i].x && y == align_job.target[i].y)
				continue;
			dock_set_uposition(skinnedwin_window(sw[i]),
					   align_job.target[i].x,
					   align_job.target[i].y);
			window_positions_set_display(&cfg, (WindowRecoveryRole) i,
						     align_job.target[i].x,
						     align_job.target[i].y);
		}
		if (cvr_w)
		{
			gint x = 0, y = 0;

			dock_get_widget_pos(cvr_w, &x, &y);
			if (x != cx || y != cy)
			{
				dock_set_uposition(cvr_w, cx, cy);
				window_positions_set_display(&cfg,
							     WINDOW_RECOVERY_ROLE_COVER,
							     cx, cy);
			}
		}
		gdk_display_flush(gdk_display_get_default());
	}
	else
		align_job.stable_reads++;

	align_job.ticks++;
	if (align_job.stable_reads >= ALIGN_STABLE_NEEDED ||
	    align_job.ticks >= ALIGN_MAX_TICKS)
	{
		align_job.source_id = 0;
		return G_SOURCE_REMOVE;
	}
	return G_SOURCE_CONTINUE;
}

void skinnedwin_align_cancel(void)
{
	g_clear_handle_id(&align_job.source_id, g_source_remove);
}

void skinnedwin_align_start(const WindowRect *targets,
			    gboolean dock_cover_to_main,
			    gboolean expect_view_active)
{
	g_return_if_fail(targets != NULL);
	skinnedwin_align_cancel();
	memset(&align_job, 0, sizeof (align_job));
	memcpy(align_job.target, targets, sizeof (align_job.target));
	align_job.dock_cover_to_main = dock_cover_to_main;
	align_job.expect_view_active = expect_view_active;
	align_job.source_id = g_timeout_add(ALIGN_POLL_MS, align_tick, NULL);
}
