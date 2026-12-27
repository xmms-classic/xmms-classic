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

#include "xmms.h"
#include "window_geometry.h"
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <string.h>

#define WINDOW_GEOMETRY_MAX_DIM 16384

typedef enum
{
	INT_KEY_ABSENT,
	INT_KEY_OK,
	INT_KEY_BAD
}
IntKeyState;

static IntKeyState read_int_key(ConfigFile *file, const gchar *section,
				const gchar *key, gint *value)
{
	gchar *text = NULL, *start, *end;
	gint64 parsed;

	if (!xmms_cfg_read_string(file, (gchar *) section, (gchar *) key,
				  &text))
		return INT_KEY_ABSENT;
	start = text;
	while (g_ascii_isspace(*start))
		start++;
	errno = 0;
	parsed = g_ascii_strtoll(start, &end, 10);
	if (end == start || errno == ERANGE || parsed < G_MININT ||
	    parsed > G_MAXINT)
	{
		g_free(text);
		return INT_KEY_BAD;
	}
	while (g_ascii_isspace(*end))
		end++;
	if (*end != '\0')
	{
		g_free(text);
		return INT_KEY_BAD;
	}
	*value = (gint) parsed;
	g_free(text);
	return INT_KEY_OK;
}

void window_geometry_parse(ConfigFile *file, const gchar *section,
			   const gchar *key_x, const gchar *key_y,
			   const gchar *key_w, const gchar *key_h,
			   gint default_w, gint default_h,
			   gint min_w, gint min_h,
			   WindowGeometry *out)
{
	IntKeyState rx, ry, rw = INT_KEY_ABSENT, rh = INT_KEY_ABSENT;
	gint x = 0, y = 0, w = default_w, h = default_h;
	gboolean any_coord, coord_malformed, dims_ok = TRUE, any_dim;
	gboolean coords_ok;

	g_return_if_fail(out != NULL);
	memset(out, 0, sizeof (*out));
	out->width = default_w;
	out->height = default_h;
	rx = read_int_key(file, section, key_x, &x);
	ry = read_int_key(file, section, key_y, &y);
	any_coord = rx != INT_KEY_ABSENT || ry != INT_KEY_ABSENT;
	coord_malformed = any_coord &&
		(rx != INT_KEY_OK || ry != INT_KEY_OK);
	coords_ok = rx == INT_KEY_OK && ry == INT_KEY_OK;

	if (key_w && key_h)
	{
		rw = read_int_key(file, section, key_w, &w);
		rh = read_int_key(file, section, key_h, &h);
		any_dim = rw != INT_KEY_ABSENT || rh != INT_KEY_ABSENT;
		out->dims_present = rw == INT_KEY_OK && rh == INT_KEY_OK;
		if (any_dim)
		{
			dims_ok = out->dims_present && w >= min_w &&
				h >= min_h && w <= WINDOW_GEOMETRY_MAX_DIM &&
				h <= WINDOW_GEOMETRY_MAX_DIM;
		}
		if (out->dims_present && w >= 0 && h >= 0)
		{
			out->width = w;
			out->height = h;
		}
		if (!dims_ok)
		{
			out->width = default_w;
			out->height = default_h;
		}
	}

	if (coord_malformed)
		out->state = WINDOW_GEOMETRY_INVALID;
	else if (!coords_ok)
		out->state = dims_ok ? WINDOW_GEOMETRY_MISSING :
			WINDOW_GEOMETRY_INVALID;
	else if (x == -1 && y == -1)
		out->state = dims_ok ? WINDOW_GEOMETRY_MISSING :
			WINDOW_GEOMETRY_INVALID;
	else if (!dims_ok)
		out->state = WINDOW_GEOMETRY_INVALID;
	else
		out->state = WINDOW_GEOMETRY_VALID;

	if (out->state == WINDOW_GEOMETRY_VALID)
	{
		out->x = x;
		out->y = y;
	}
	else if (out->state == WINDOW_GEOMETRY_MISSING && x == -1 && y == -1)
	{
		out->x = -1;
		out->y = -1;
	}
}

gboolean window_geometry_usable(const WindowGeometry *geom)
{
	return geom && geom->state == WINDOW_GEOMETRY_VALID &&
		geom->dims_present;
}

void window_geometry_read_config(ConfigFile *file, struct Config *cfg)
{
	WindowGeometry geom;

	window_geometry_parse(file, "xmms", "player_x", "player_y",
			      NULL, NULL, 0, 0, 0, 0, &geom);
	cfg->player_geometry_state = geom.state;
	if (geom.state == WINDOW_GEOMETRY_VALID)
	{
		cfg->player_x = geom.x;
		cfg->player_y = geom.y;
	}
	window_geometry_parse(file, "xmms", "equalizer_x", "equalizer_y",
			      NULL, NULL, 0, 0, 0, 0, &geom);
	cfg->equalizer_geometry_state = geom.state;
	if (geom.state == WINDOW_GEOMETRY_VALID)
	{
		cfg->equalizer_x = geom.x;
		cfg->equalizer_y = geom.y;
	}
	window_geometry_parse(file, "xmms", "playlist_x", "playlist_y",
			      "playlist_width", "playlist_height",
			      300, 232, 275, 116, &geom);
	cfg->playlist_geometry_state = geom.state;
	cfg->playlist_width = geom.width;
	cfg->playlist_height = geom.height;
	cfg->saved_playlist_width = geom.width;
	cfg->saved_playlist_height = geom.height;
	cfg->saved_playlist_dims_present = geom.dims_present;
	if (geom.state == WINDOW_GEOMETRY_VALID)
	{
		cfg->playlist_x = geom.x;
		cfg->playlist_y = geom.y;
	}
	window_geometry_parse(file, "coverviewerxp", "window_x", "window_y",
			      "window_width", "window_height",
			      360, 360, 240, 220, &geom);
	cfg->cover_geometry_state = geom.state;
	cfg->cover_dims_present = geom.dims_present;
	cfg->cover_width = geom.width;
	cfg->cover_height = geom.height;
	if (geom.state == WINDOW_GEOMETRY_VALID)
	{
		cfg->cover_x = geom.x;
		cfg->cover_y = geom.y;
	}
	else
	{
		cfg->cover_x = -1;
		cfg->cover_y = -1;
	}
}

void window_geometry_write_config(ConfigFile *file, const struct Config *cfg)
{
	gint width = cfg->saved_playlist_width;
	gint height = cfg->saved_playlist_height;
	gboolean resized;

	if (cfg->save_window_position)
	{
		xmms_cfg_write_int(file, "xmms", "player_x", cfg->player_x);
		xmms_cfg_write_int(file, "xmms", "player_y", cfg->player_y);
		xmms_cfg_write_int(file, "xmms", "playlist_x", cfg->playlist_x);
		xmms_cfg_write_int(file, "xmms", "playlist_y", cfg->playlist_y);
		xmms_cfg_write_int(file, "xmms", "playlist_width",
				   cfg->playlist_width);
		xmms_cfg_write_int(file, "xmms", "playlist_height",
				   cfg->playlist_height);
		xmms_cfg_write_int(file, "xmms", "equalizer_x",
				   cfg->equalizer_x);
		xmms_cfg_write_int(file, "xmms", "equalizer_y",
				   cfg->equalizer_y);
		return;
	}
	resized = cfg->layout_playlist_width > 0 &&
		(cfg->playlist_width != cfg->layout_playlist_width ||
		 cfg->playlist_height != cfg->layout_playlist_height);
	if (resized)
	{
		width = cfg->playlist_width;
		height = cfg->playlist_height;
	}
	if (cfg->saved_playlist_dims_present || resized)
	{
		xmms_cfg_write_int(file, "xmms", "playlist_width", width);
		xmms_cfg_write_int(file, "xmms", "playlist_height", height);
	}
}

static gboolean rects_touch(const WindowRect *a, const WindowRect *b)
{
	gboolean touch_x = a->x + a->width == b->x ||
		b->x + b->width == a->x;
	gboolean touch_y = a->y + a->height == b->y ||
		b->y + b->height == a->y;
	gboolean overlap_x = a->x <= b->x + b->width &&
		b->x <= a->x + a->width;
	gboolean overlap_y = a->y <= b->y + b->height &&
		b->y <= a->y + a->height;

	return (touch_x && overlap_y) || (touch_y && overlap_x);
}

void window_geometry_scale_layout(WindowRect *rects, const gint *new_width,
				  const gint *new_height,
				  const gboolean *present, gint count,
				  gdouble ratio)
{
	WindowRect old[8];
	gint parent[8];
	gint i, j, k, pass;

	g_return_if_fail(rects != NULL && new_width != NULL &&
			 new_height != NULL && present != NULL);
	g_return_if_fail(count > 0 && count <= 8);
	for (i = 0; i < count; i++)
	{
		old[i] = rects[i];
		parent[i] = i;
	}
	for (i = 0; i < count; i++)
	{
		if (!present[i])
			continue;
		for (j = i + 1; j < count; j++)
		{
			if (!present[j] || !rects_touch(&old[i], &old[j]))
				continue;
			parent[j] = parent[i];
			for (k = j + 1; k < count; k++)
				if (parent[k] == j)
					parent[k] = parent[i];
		}
	}
	for (i = 0; i < count; i++)
	{
		gint ax = G_MAXINT, ay = G_MAXINT;

		if (!present[i])
			continue;
		for (j = 0; j < count; j++)
		{
			if (!present[j] || parent[j] != parent[i])
				continue;
			ax = MIN(ax, old[j].x);
			ay = MIN(ay, old[j].y);
		}
		rects[i].x = ax + (gint) rint((old[i].x - ax) * ratio);
		rects[i].y = ay + (gint) rint((old[i].y - ay) * ratio);
		rects[i].width = new_width[i];
		rects[i].height = new_height[i];
	}
	for (pass = 0; pass < count; pass++)
	{
		gboolean changed = FALSE;

		for (i = 0; i < count; i++)
		{
			gint left = G_MININT, above = G_MININT;
			gboolean has_left = FALSE, has_above = FALSE;

			if (!present[i])
				continue;
			for (j = 0; j < count; j++)
			{
				gboolean overlap_x, overlap_y;

				if (j == i || !present[j])
					continue;
				overlap_x = old[i].x <= old[j].x + old[j].width &&
					old[j].x <= old[i].x + old[i].width;
				overlap_y = old[i].y <= old[j].y + old[j].height &&
					old[j].y <= old[i].y + old[i].height;
				if (old[j].x + old[j].width == old[i].x &&
				    overlap_y)
				{
					left = MAX(left, rects[j].x +
						   rects[j].width);
					has_left = TRUE;
				}
				if (old[j].y + old[j].height == old[i].y &&
				    overlap_x)
				{
					above = MAX(above, rects[j].y +
						    rects[j].height);
					has_above = TRUE;
				}
			}
			if (has_left && rects[i].x != left)
			{
				rects[i].x = left;
				changed = TRUE;
			}
			if (has_above && rects[i].y != above)
			{
				rects[i].y = above;
				changed = TRUE;
			}
		}
		if (!changed)
			break;
	}
}

void window_geometry_scale_groups(WindowRect *rects, const gboolean *present,
				  gint count, gdouble ratio)
{
	gint new_width[8], new_height[8];
	gint i;

	for (i = 0; i < count; i++)
	{
		new_width[i] = (gint) rint(rects[i].width * ratio);
		new_height[i] = (gint) rint(rects[i].height * ratio);
	}
	window_geometry_scale_layout(rects, new_width, new_height, present,
				     count, ratio);
}

static gboolean rect_fits_workarea(const WindowRect *rect,
				   const WindowRect *workarea)
{
	return rect->x >= workarea->x && rect->y >= workarea->y &&
		rect->x + rect->width <= workarea->x + workarea->width &&
		rect->y + rect->height <=
		workarea->y + workarea->height;
}

static gboolean rect_overlaps_any(const WindowRect *rect,
				  const WindowRect *obstacles,
				  gint count)
{
	gint i;

	for (i = 0; i < count; i++)
	{
		const WindowRect *o = &obstacles[i];

		if (rect->x < o->x + o->width &&
		    o->x < rect->x + rect->width &&
		    rect->y < o->y + o->height &&
		    o->y < rect->y + rect->height)
			return TRUE;
	}
	return FALSE;
}

static void candidate_around(const WindowRect *o, gint width, gint height,
			     gint order[4], WindowRect out[4])
{
	WindowRect list[4] = {
		{ o->x, o->y - height, width, height },
		{ o->x - width, o->y, width, height },
		{ o->x + o->width, o->y, width, height },
		{ o->x, o->y + o->height, width, height },
	};
	gint i;

	for (i = 0; i < 4; i++)
		out[i] = list[order[i]];
}

static void clampi_rect(WindowRect *rect, const WindowRect *workarea)
{
	gint max_x = MAX(workarea->x, workarea->x + workarea->width -
			 rect->width);
	gint max_y = MAX(workarea->y, workarea->y + workarea->height -
			 rect->height);

	rect->x = CLAMP(rect->x, workarea->x, max_x);
	rect->y = CLAMP(rect->y, workarea->y, max_y);
}

WindowRect window_geometry_safe_placement(const WindowRect *obstacles,
					  gint obstacle_count,
					  gint width, gint height,
					  const WindowRect *workarea,
					  WindowPlacementRole role)
{
	WindowRect fallback = { 0, 0, MAX(width, 1), MAX(height, 1) };
	WindowRect wa = { 0, 0, 1280, 1024 };
	gint order[4] = { 0, 1, 2, 3 };
	gint i, pass;

	if (workarea && workarea->width > 0 && workarea->height > 0)
		wa = *workarea;
	if (width <= 0 || height <= 0)
		return fallback;
	if (role == WINDOW_ROLE_PLAYER)
	{
		order[0] = 0;
		order[1] = 1;
		order[2] = 2;
		order[3] = 3;
	}
	else if (role == WINDOW_ROLE_EQUALIZER)
	{
		order[0] = 3;
		order[1] = 2;
		order[2] = 1;
		order[3] = 0;
	}
	else
	{
		order[0] = 3;
		order[1] = 2;
		order[2] = 1;
		order[3] = 0;
	}
	for (pass = 0; pass < 2; pass++)
	{
		gint c;

		for (c = 0; c < 4; c++)
		{
			for (i = 0; i < obstacle_count; i++)
			{
				WindowRect cands[4];
				WindowRect cand;

				candidate_around(&obstacles[i], width,
						 height, order, cands);
				cand = cands[c];
				if (pass == 1)
					clampi_rect(&cand, &wa);
				if (!rect_fits_workarea(&cand, &wa))
					continue;
				if (rect_overlaps_any(&cand, obstacles,
						      obstacle_count))
					continue;
				return cand;
			}
		}
	}
	fallback.x = wa.x;
	fallback.y = wa.y;
	clampi_rect(&fallback, &wa);
	return fallback;
}
