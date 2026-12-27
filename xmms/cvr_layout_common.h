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

#ifndef XMMS_CVR_LAYOUT_COMMON_H
#define XMMS_CVR_LAYOUT_COMMON_H

#include "plugin.h"
#include <gtk/gtk.h>

typedef GtkWidget *(*CvrGetWindowFunc)(void);
typedef gboolean (*CvrGetGeomFunc)(gint *, gint *, gint *, gint *);
typedef void (*CvrApplySizeFunc)(gint, gint);
typedef void (*CvrApplyGeomFunc)(gint, gint, gint, gint);
typedef gboolean (*CvrGetDragBarFunc)(gint *, gint *, gint *, gint *,
				      gint *);

typedef struct
{
	GeneralPlugin *plugin;
	CvrGetWindowFunc get_window;
	CvrGetGeomFunc get_geometry;
	CvrApplySizeFunc apply_size;
	CvrApplyGeomFunc apply_geometry;
	CvrGetDragBarFunc get_drag_bar;
} CvrLayoutPlugin;

GeneralPlugin *cvr_layout_find_plugin(void);
gboolean cvr_layout_plugin_enabled(GeneralPlugin *plugin);
gboolean cvr_layout_plugin_active(GeneralPlugin *plugin);
gboolean cvr_layout_resolve_plugin(CvrLayoutPlugin *cvr);

#endif
