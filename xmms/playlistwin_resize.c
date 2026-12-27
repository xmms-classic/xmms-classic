/* Playlist editor grip resize helpers.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include "playlistwin_internal.h"
#include "dock_snap.h"

static gint grip_start_w, grip_start_h;
static const ResizeSnapAxis width_axis = { 275, 275, 25 };
static const ResizeSnapAxis height_axis = { 116, 58, 29 };

void playlistwin_resize_grip_begin(int width, int height)
{
	dock_snap_begin_resize(playlistwin);
	grip_start_w = width;
	grip_start_h = height;
}

void playlistwin_resize_grip(int width, int height)
{
	gint scale = cfg.doublesize + 1;
	gint old_w = cfg.playlist_width, old_h = cfg.playlist_height;
	gint new_w, new_h;

	dock_snap_resize(playlistwin, scale, grip_start_w, grip_start_h,
			 width, height, &width_axis, &height_axis, TRUE,
			 &new_w, &new_h);
	if (cfg.playlist_shaded)
		new_h = cfg.playlist_height;
	if (new_w == old_w && new_h == old_h)
		return;
	playlistwin_apply_size(new_w, new_h);
	dock_snap_shift_neighbors(playlistwin, old_w * scale,
				  (cfg.playlist_shaded ? 14 : old_h) * scale,
				  new_w * scale,
				  (cfg.playlist_shaded ? 14 : new_h) * scale);
}
