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

#ifndef XMMS_WINDOW_RECOVERY_INTERNAL_H
#define XMMS_WINDOW_RECOVERY_INTERNAL_H

#include "window_recovery.h"

typedef struct
{
	gint lo, hi;
}
WindowRecoverySpan;

gboolean window_recovery_rects_touch(const WindowRect *a, const WindowRect *b);
gboolean window_recovery_accessible_at(const WindowRecoveryWindow *win,
				       gint dx, gint dy,
				       const WindowRect *workareas,
				       gint workarea_count);
gboolean window_recovery_feasible(const gint *members, gint mcount,
				  const WindowRecoveryWindow *windows,
				  const WindowRect *obstacles, gint ocount,
				  const WindowRect *workareas, gint wacount,
				  gint *out_dx, gint *out_dy);
gboolean window_recovery_oversized(const gint *members, gint mcount,
				   const WindowRecoveryWindow *windows,
				   const WindowRect *obstacles, gint ocount,
				   const WindowRect *workareas, gint wacount,
				   gboolean has_player,
				   gint *out_dx, gint *out_dy);

#endif
