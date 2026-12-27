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
	grip_start_w = width;
	grip_start_h = height;
}

void playlistwin_resize_grip(int width, int height)
{
	gint scale = cfg.doublesize + 1;
	gint new_w, new_h;

	dock_snap_resize(playlistwin, scale, grip_start_w, grip_start_h,
			 width, height, &width_axis, &height_axis, TRUE,
			 &new_w, &new_h);
	if (cfg.playlist_shaded)
		new_h = cfg.playlist_height;
	playlistwin_apply_size(new_w, new_h);
}
