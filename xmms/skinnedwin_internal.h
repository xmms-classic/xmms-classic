/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2000  Peter Alm, Mikael Alm, Olle Hallnas, Thomas Nilsson and 4Front Technologies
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
#ifndef SKINNEDWIN_INTERNAL_H
#define SKINNEDWIN_INTERNAL_H

#include "skinnedwin.h"

struct _SkinnedWindow
{
	const SkinnedWindowSpec *spec;
	GtkWidget *window;
	GtkWidget *area;
	guint tick_id;
	gboolean force_pending;
	gboolean tick_again;
};

static inline gint sw_scale(SkinnedWindow * sw)
{
	gint scale = sw->spec->scale();

	return scale > 0 ? scale : 1;
}

static inline gint sw_skin_w(SkinnedWindow * sw)
{
	return sw->spec->skin_width();
}

static inline gint sw_skin_h(SkinnedWindow * sw)
{
	return *sw->spec->shaded ? sw->spec->shade_height : sw->spec->skin_height();
}

static inline gint skinnedwin_device_w(SkinnedWindow * sw)
{
	return sw_skin_w(sw) * sw_scale(sw);
}

static inline gint skinnedwin_device_h(SkinnedWindow * sw)
{
	return sw_skin_h(sw) * sw_scale(sw);
}

SkinnedWindow *skinnedwin_by_role(SkinnedRole role);
gint skinnedwin_skin_width(SkinnedWindow * sw);
gint skinnedwin_skin_height(SkinnedWindow * sw);
void skinnedwin_apply_scale(SkinnedWindow * sw);
const SkinnedWindowSpec *skinnedwin_spec(SkinnedWindow * sw);
void skinnedwin_paint_init(SkinnedWindow * sw);
void skinnedwin_paint_reset(SkinnedWindow * sw);

#endif
