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

#include "main_internal.h"
#include "cvr_default.h"
#include "cvr_layout_common.h"
#include "general.h"
#include <gmodule.h>
#include <string.h>

GeneralPlugin *cvr_layout_find_plugin(void)
{
	GList *node;

	if (!gp_data)
		return NULL;
	for (node = get_general_list(); node; node = node->next)
	{
		GeneralPlugin *gp = node->data;

		if (gp && gp->handle && gp->filename &&
		    g_strcmp0(g_basename(gp->filename),
			      CVR_DEFAULT_PLUGIN_BASENAME) == 0)
			return gp;
	}
	return NULL;
}

gboolean cvr_layout_plugin_enabled(GeneralPlugin *plugin)
{
	if (!plugin || !gp_data)
		return FALSE;
	return g_list_find(get_general_list(), plugin) != NULL &&
		g_list_find(get_general_enabled_list(), plugin) != NULL;
}

gboolean cvr_layout_plugin_active(GeneralPlugin *plugin)
{
	if (xmms_quitting)
		return FALSE;
	return cvr_layout_plugin_enabled(plugin);
}

gboolean cvr_layout_resolve_plugin(CvrLayoutPlugin *cvr)
{
	GeneralPlugin *gp;

	if (!cvr)
		return FALSE;
	memset(cvr, 0, sizeof (*cvr));
	gp = cvr_layout_find_plugin();
	if (!gp || !gp->handle || !g_module_supported())
		return FALSE;
	cvr->plugin = gp;
	g_module_symbol(gp->handle, "cvr_plugin_get_window",
			(gpointer *) &cvr->get_window);
	g_module_symbol(gp->handle, "cvr_plugin_get_window_geometry",
			(gpointer *) &cvr->get_geometry);
	g_module_symbol(gp->handle, "cvr_plugin_apply_window_size",
			(gpointer *) &cvr->apply_size);
	g_module_symbol(gp->handle, "cvr_plugin_apply_window_geometry",
			(gpointer *) &cvr->apply_geometry);
	g_module_symbol(gp->handle, "cvr_plugin_get_drag_bar",
			(gpointer *) &cvr->get_drag_bar);
	if (cvr->get_window && cvr->apply_size && cvr->apply_geometry)
		return TRUE;
	memset(cvr, 0, sizeof (*cvr));
	return FALSE;
}
