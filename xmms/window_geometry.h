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

#ifndef XMMS_WINDOW_GEOMETRY_H
#define XMMS_WINDOW_GEOMETRY_H

#include <glib.h>
#include "libxmms/configfile.h"

typedef enum
{
	WINDOW_GEOMETRY_MISSING = 0,
	WINDOW_GEOMETRY_VALID = 1,
	WINDOW_GEOMETRY_INVALID = 2
}
WindowGeometryState;

typedef struct
{
	WindowGeometryState state;
	gboolean dims_present;
	gint x, y, width, height;
}
WindowGeometry;

typedef struct
{
	gint x, y, width, height;
}
WindowRect;

typedef enum
{
	WINDOW_ROLE_PLAYER = 0,
	WINDOW_ROLE_EQUALIZER = 1,
	WINDOW_ROLE_PLAYLIST = 2
}
WindowPlacementRole;

struct Config;

gboolean window_rects_touch(const WindowRect *a, const WindowRect *b);
void window_config_read_hint(ConfigFile *file, const gchar *section,
			     const gchar *prefix, const gchar *suffix,
			     gchar **monitor, gboolean *relative,
			     gint *rel_x, gint *rel_y,
			     gint *hint_x, gint *hint_y, gboolean *hint_valid);
typedef void (*WindowConfigRemoveFunc)(const gchar *section,
				       const gchar *key, gpointer data);
void window_config_write_hint(ConfigFile *file, const gchar *section,
			      const gchar *prefix, const gchar *suffix,
			      const gchar *monitor, gboolean relative,
			      gint rel_x, gint rel_y,
			      gint hint_x, gint hint_y, gboolean hint_valid);
void window_config_write_hint_tracked(ConfigFile *file,
				      const gchar *section,
				      const gchar *prefix,
				      const gchar *suffix,
				      const gchar *monitor, gboolean relative,
				      gint rel_x, gint rel_y,
				      gint hint_x, gint hint_y,
				      gboolean hint_valid,
				      WindowConfigRemoveFunc remove,
				      gpointer data);
void window_geometry_parse(ConfigFile *file, const gchar *section,
			   const gchar *key_x, const gchar *key_y,
			   const gchar *key_w, const gchar *key_h,
			   gint default_w, gint default_h,
			   gint min_w, gint min_h,
			   WindowGeometry *out);
gboolean window_geometry_usable(const WindowGeometry *geom);
void window_geometry_read_config(ConfigFile *file, struct Config *cfg);
void window_geometry_write_config(ConfigFile *file, const struct Config *cfg);
void window_geometry_scale_groups(WindowRect *rects, const gboolean *present,
				  gint count, gdouble ratio);
void window_geometry_scale_layout(WindowRect *rects, const gint *new_width,
				  const gint *new_height,
				  const gboolean *present, gint count,
				  gdouble ratio);
WindowRect window_geometry_safe_placement(const WindowRect *obstacles,
					  gint obstacle_count,
					  gint width, gint height,
					  const WindowRect *workarea,
					  WindowPlacementRole role);

#endif
