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

#ifndef XMMS_WINDOW_STARTUP_LAYOUT_H
#define XMMS_WINDOW_STARTUP_LAYOUT_H

#include <glib.h>
#include "window_geometry.h"

struct Config;

gboolean window_startup_apply_saved_layout(struct Config *c, gint scale);
void window_startup_repair_stack(struct Config *c, gint scale);
void window_startup_apply_default_layout(struct Config *c, gint scale,
					 const WindowRect *wa,
					 gboolean cover_layout);
void window_startup_cover_rect(struct Config *c, gint scale, WindowRect *rect,
			       WindowRect *drag);

#endif
