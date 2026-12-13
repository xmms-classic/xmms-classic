/*  XMMS - Cross-platform multimedia player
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
#ifndef SKINNEDWIN_CHROME_H
#define SKINNEDWIN_CHROME_H

#include <glib.h>

typedef enum
{
	SKINNED_ROLE_NONE, SKINNED_ROLE_PLAYER, SKINNED_ROLE_PLAYLIST,
	SKINNED_ROLE_EQUALIZER
}
SkinnedRole;

typedef struct
{
	gboolean draw;
	gboolean resize;
	gboolean raise;
	gboolean shape;
}
SkinnedShowPlan;

gboolean skinnedwin_chrome_transient(SkinnedRole role);
gboolean skinnedwin_chrome_draw_on_recreate(SkinnedRole role);
gboolean skinnedwin_chrome_draw_requires_visible(SkinnedRole role);
gboolean skinnedwin_chrome_shape_on_configure(SkinnedRole role);
gboolean skinnedwin_chrome_shape_requires_visible(SkinnedRole role);
gboolean skinnedwin_chrome_raise_requires_visible(SkinnedRole role);
gboolean skinnedwin_chrome_present_on_raise(SkinnedRole role);
gboolean skinnedwin_chrome_resize_shell_on_shade(SkinnedRole role);
SkinnedShowPlan skinnedwin_chrome_show_plan(SkinnedRole role,
					    gboolean decorated);

#endif
