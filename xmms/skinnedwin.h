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
#ifndef SKINNEDWIN_H
#define SKINNEDWIN_H

#include <gtk/gtk.h>
#include "widget.h"
#include "skinnedwin_chrome.h"

typedef struct _SkinnedWindow SkinnedWindow;

typedef enum
{
	SKINNED_MASK_NONE, SKINNED_MASK_MAIN, SKINNED_MASK_EQ
}
SkinnedMask;

typedef struct
{
	const gchar *title;
	const gchar *xclass;
	SkinnedRole role;
	gboolean resizable;
	SkinnedMask mask;
	gint shade_height;
	gint (*skin_width) (void);
	gint (*skin_height) (void);
	gint (*scale) (void);
	gboolean *shaded;
	gboolean *visible;
	gint *pos_x, *pos_y;
	cairo_surface_t **surface;
	GList **widgets;
	void (*paint_bg) (SkinnedWindow * sw, cairo_t * cr);
	void (*configure_hook) (SkinnedWindow * sw, WidgetEvent * event);
	void (*apply_shade) (SkinnedWindow * sw, gboolean shaded);
	void (*before_show) (SkinnedWindow * sw);
	void (*shown) (SkinnedWindow * sw);
	void (*before_hide) (SkinnedWindow * sw);
	void (*hidden) (SkinnedWindow * sw);
	void (*apply_scale) (SkinnedWindow * sw);
	void (*connect_events) (SkinnedWindow * sw, GtkWidget * window,
				GtkWidget * area);
} SkinnedWindowSpec;

SkinnedWindow *skinnedwin_create(const SkinnedWindowSpec * spec);
void skinnedwin_recreate(SkinnedWindow * sw);
void skinnedwin_show(SkinnedWindow * sw, gboolean show);
void skinnedwin_real_show(SkinnedWindow * sw);
void skinnedwin_real_hide(SkinnedWindow * sw);
void skinnedwin_set_shade(SkinnedWindow * sw, gboolean shaded);
void skinnedwin_set_shape_mask(SkinnedWindow * sw);
void skinnedwin_record_position(SkinnedWindow * sw);
void skinnedwin_configure(SkinnedWindow * sw, WidgetEvent * event);
void skinnedwin_paint(SkinnedWindow * sw, cairo_t * cr);
void skinnedwin_queue_redraw(SkinnedWindow * sw);
void skinnedwin_draw(SkinnedWindow * sw, gboolean force);
void skinnedwin_raise(SkinnedWindow * sw);
void skinnedwin_set_scale(SkinnedWindow * sw, gint scale_minus_one);
void skinnedwin_resize_scale(SkinnedWindow * sw, gint scale_minus_one);
void skinnedwin_resize_surface(SkinnedWindow * sw, gint skin_w, gint skin_h);
void skinnedwin_set_scale_all(gint new_scale);
void skinnedwin_layout_sync(void);
void skinnedwin_resnap_startup(gboolean positions_scaled);
void skinnedwin_xevent_init(void);

GtkWidget *skinnedwin_window(SkinnedWindow * sw);

#endif
