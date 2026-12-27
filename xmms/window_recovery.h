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

#ifndef XMMS_WINDOW_RECOVERY_H
#define XMMS_WINDOW_RECOVERY_H

#include <glib.h>
#include "window_geometry.h"

#define WINDOW_RECOVERY_MIN_DRAG_WIDTH 32

typedef enum
{
	WINDOW_RECOVERY_ROLE_PLAYER = 0,
	WINDOW_RECOVERY_ROLE_EQUALIZER = 1,
	WINDOW_RECOVERY_ROLE_PLAYLIST = 2,
	WINDOW_RECOVERY_ROLE_COVER = 3
}
WindowRecoveryRole;

typedef struct
{
	WindowRect rect;
	WindowRect drag_region;
	gint titlebar_height;
	gint scale;
	WindowRecoveryRole role;
	gboolean present;
}
WindowRecoveryWindow;

typedef struct
{
	const WindowRect *workareas;
	gint workarea_count;
	const WindowRecoveryWindow *windows;
	gint count;
}
WindowRecoveryInput;

typedef struct
{
	gboolean has_recovery;
	gint x, y;
}
WindowRecoverySaved;

typedef struct
{
	WindowRect rect;
	WindowRect intended;
	gboolean accessible_before;
	gboolean moved;
	gboolean has_recovery;
	WindowRect recovery;
}
WindowRecoveryResult;

gboolean window_recovery_window_accessible(const WindowRecoveryWindow *window,
					   const WindowRect *workareas,
					   gint workarea_count);
void window_recovery_plan(const WindowRecoveryInput *input,
			  WindowRecoveryResult *results);
void window_recovery_decide(const WindowRecoveryInput *input,
			    const WindowRecoverySaved *saved,
			    WindowRecoveryResult *results);

#endif
