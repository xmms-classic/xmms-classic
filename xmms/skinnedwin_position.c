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
#include "skinnedwin_internal.h"

void skinnedwin_record_position(SkinnedWindow * sw)
{
	const SkinnedWindowSpec *spec = skinnedwin_spec(sw);
	gint x, y;

	if (!cfg.save_window_position ||
	    !gtk_widget_get_visible(skinnedwin_window(sw)))
		return;
	widget_surface_root_origin(skinnedwin_window(sw), &x, &y);
	window_positions_record_skinned(&cfg, spec->role,
					skinnedwin_window(sw), x, y);
}
