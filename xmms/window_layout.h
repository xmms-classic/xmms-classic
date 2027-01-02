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

#ifndef XMMS_WINDOW_LAYOUT_H
#define XMMS_WINDOW_LAYOUT_H

#include <glib.h>
#include "window_geometry.h"
#include "libxmms/configfile.h"

typedef enum
{
	WINDOW_LAYOUT_ROLE_PLAYER = 0,
	WINDOW_LAYOUT_ROLE_EQUALIZER = 1,
	WINDOW_LAYOUT_ROLE_PLAYLIST = 2,
	WINDOW_LAYOUT_ROLE_COVER = 3,
	WINDOW_LAYOUT_ROLE_COUNT = 4
}
WindowLayoutRole;

typedef struct {
	gint width, height;
} WindowLayoutSize;

void window_layout_scale_device(WindowRect *rects, const WindowLayoutSize *sizes,
				gint pixel_step, const gboolean *present,
				gdouble ratio);
void window_layout_fit_workarea(WindowRect *rects, const gboolean *present,
				gint count, const WindowRect *group_rects,
				const WindowRect *workarea);
void window_layout_fit_workareas(WindowRect *rects, const gboolean *present,
				 gint count, const WindowRect *group_rects,
				 const WindowRect *workareas);
void window_layout_reset(void);
void window_layout_forget_scale(gint scale);
void window_layout_default_slots(gint scale, const WindowRect *workarea,
				 const gboolean *visible,
				 WindowRect out_rects[4]);
void window_layout_read_config(ConfigFile *file);
void window_layout_write_config(ConfigFile *file);
void window_layout_write_config_tracked(ConfigFile *file,
					WindowConfigRemoveFunc remove,
					gpointer data);
gboolean window_layout_load_shown(gint scale, WindowRect rects[4],
				  gboolean present[4]);
void window_layout_apply_sizes(gint scale, const WindowRect rects[4],
			       const gboolean present[4]);
void window_layout_plan_scale(gint old_scale, gint new_scale,
			      const WindowRect *actual,
			      const gboolean *present,
			      const gint *new_width, const gint *new_height,
			      const WindowRect *workarea,
			      WindowRect *out_rects, gboolean *out_present);
void window_layout_plan_scale_areas(gint old_scale, gint new_scale,
				    const WindowRect *actual,
				    const gboolean *present,
				    const gint *new_width,
				    const gint *new_height,
				    const WindowRect *workareas,
				    WindowRect *out_rects,
				    gboolean *out_present);
void window_layout_sync(gint scale, const WindowRect *actual,
			const gboolean *present);
void window_layout_sync_roles(gint scale, const WindowRect *actual,
			      const gboolean *present,
			      const gboolean *recovered);
gboolean window_layout_state_valid(gint scale);

#endif
