/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2002  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2002  Haavard Kvaalen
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
#include "control_backend.h"
#include "libxmms/trace.h"

struct OutputPluginData *op_data;

OutputPlugin *get_current_output_plugin(void)
{
	return op_data->current_output_plugin;
}

OutputPlugin *get_active_output_plugin(void)
{
	return op_data->active_output_plugin;
}

void set_current_output_plugin(int i)
{
	GList *node = g_list_nth(op_data->output_list, i);
	if (node)
		op_data->current_output_plugin = node->data;
	else
		op_data->current_output_plugin = NULL;
}

void output_activate_selected(void)
{
	gboolean changed =
		op_data->active_output_plugin != op_data->current_output_plugin ||
		op_data->failed_output_plugin != NULL;

	op_data->active_output_plugin = op_data->current_output_plugin;
	op_data->failed_output_plugin = NULL;
	if (changed)
		ctrlsocket_backend_plugins_changed();
}

void output_report_init_failure(void)
{
	if (op_data->failed_output_plugin == op_data->active_output_plugin)
		return;
	op_data->failed_output_plugin = op_data->active_output_plugin;
	ctrlsocket_backend_plugins_changed();
}

gboolean output_init_failed(void)
{
	return op_data->failed_output_plugin != NULL;
}

GList *get_output_list(void)
{
	return op_data->output_list;
}

void output_about(int i)
{
	OutputPlugin *out = (OutputPlugin *) g_list_nth(op_data->output_list, i)->data;
	if (!out || !out->about)
		return;
	XMMS_TRACE_CALLBACK("plugin.about.output");
	out->about();
}

void output_configure(int i)
{
	OutputPlugin *out = (OutputPlugin *) g_list_nth(op_data->output_list, i)->data;
	if (!out || !out->configure)
		return;
	XMMS_TRACE_CALLBACK("plugin.configure.output");
	out->configure();
}

void output_get_volume(int *l, int *r)
{
	OutputPlugin *active = op_data->active_output_plugin ?
		op_data->active_output_plugin : op_data->current_output_plugin;

	if (active && active->get_volume)
		active->get_volume(l, r);
	else
		(*l) = (*r) = -1;
}

void output_set_volume(int l, int r)
{
	OutputPlugin *active = op_data->active_output_plugin ?
		op_data->active_output_plugin : op_data->current_output_plugin;

	if (active && active->set_volume)
		active->set_volume(l, r);
}
