/*  XMMS - Cross-platform multimedia player
 *
 *  Core plugin listing and stable-identity operations for the control
 *  protocol (main thread only).
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "xmms.h"
#include "control_plugins.h"
#include "control_backend.h"
#include "vis_host_control.h"
#include "vis_host_lifecycle.h"
#include "vis_host_plugins.h"

static const gchar *module_basename(const gchar *path)
{
	const gchar *slash;

	if (!path)
		return "";
	slash = strrchr(path, '/');
	return slash ? slash + 1 : path;
}

static gchar *plugin_label(const gchar *description, const gchar *filename)
{
	return g_strdup_printf("%s   [%s]",
			       description ? description : "",
			       module_basename(filename));
}

static guint16 plugin_flags(gboolean enabled, gboolean selected,
			    gboolean configurable, gboolean aboutable)
{
	guint16 flags = 0;

	if (enabled)
		flags |= XMMS_CTRL_PLUGIN_ENABLED;
	if (selected)
		flags |= XMMS_CTRL_PLUGIN_SELECTED;
	if (configurable)
		flags |= XMMS_CTRL_PLUGIN_CONFIGURABLE;
	if (aboutable)
		flags |= XMMS_CTRL_PLUGIN_ABOUTABLE;
	return flags;
}

static void append_plugin(GPtrArray *result, guint16 index, guint16 category,
			  guint16 flags, const gchar *description,
			  const gchar *filename)
{
	gchar *identity = g_strdup(module_basename(filename));

	g_ptr_array_add(result,
			xmms_ctrl_plugin_info_new(index, category, flags,
						  identity,
						  plugin_label(description,
							       filename)));
	g_free(identity);
}

static GList *plugin_list(guint16 category)
{
	switch (category)
	{
	case XMMS_CTRL_PLUGIN_INPUT:
		return get_input_list();
	case XMMS_CTRL_PLUGIN_OUTPUT:
		return get_output_list();
	case XMMS_CTRL_PLUGIN_GENERAL:
		return get_general_list();
	case XMMS_CTRL_PLUGIN_VIS:
		return get_vis_list();
	case XMMS_CTRL_PLUGIN_EFFECT:
		return get_effect_list();
	default:
		return NULL;
	}
}

static const gchar *plugin_filename(guint16 category, gpointer plugin)
{
	switch (category)
	{
	case XMMS_CTRL_PLUGIN_INPUT:
		return ((InputPlugin *) plugin)->filename;
	case XMMS_CTRL_PLUGIN_OUTPUT:
		return ((OutputPlugin *) plugin)->filename;
	case XMMS_CTRL_PLUGIN_GENERAL:
		return ((GeneralPlugin *) plugin)->filename;
	case XMMS_CTRL_PLUGIN_VIS:
		return ((VisPlugin *) plugin)->filename;
	case XMMS_CTRL_PLUGIN_EFFECT:
		return ((EffectPlugin *) plugin)->filename;
	default:
		return NULL;
	}
}

static gboolean find_plugin(guint16 category, const gchar *identity,
			    guint16 *index_out, gpointer *plugin_out)
{
	GList *list = plugin_list(category);
	GList *node;
	guint32 pos = 0;
	guint32 matches = 0;
	gpointer found = NULL;
	guint16 found_index = 0;

	if (!list || !identity || !identity[0])
		return FALSE;
	for (node = list; node; node = node->next)
	{
		const gchar *filename = plugin_filename(category, node->data);

		if (filename &&
		    strcmp(module_basename(filename), identity) == 0)
		{
			found = node->data;
			found_index = (guint16) pos;
			matches++;
		}
		pos++;
	}
	if (matches != 1)
		return FALSE;
	if (index_out)
		*index_out = found_index;
	if (plugin_out)
		*plugin_out = found;
	return TRUE;
}

GPtrArray *core_plugin_list(gpointer data, guint16 category)
{
	GPtrArray *result;
	GList *node;
	guint16 index = 0;

	(void) data;
	result = g_ptr_array_new_with_free_func(xmms_ctrl_plugin_info_free);
	switch (category)
	{
	case XMMS_CTRL_PLUGIN_INPUT:
		for (node = get_input_list(); node; node = node->next)
		{
			InputPlugin *ip = node->data;

			append_plugin(result, index++, category,
				      plugin_flags(!g_list_find(disabled_iplugins,
								ip),
						   FALSE,
						   ip->configure != NULL,
						   ip->about != NULL),
				      ip->description, ip->filename);
		}
		break;
	case XMMS_CTRL_PLUGIN_OUTPUT:
		for (node = get_output_list(); node; node = node->next)
		{
			OutputPlugin *op = node->data;
			guint16 flags = plugin_flags(
				FALSE, op == get_current_output_plugin(),
				op->configure != NULL, op->about != NULL);

			if (op == get_active_output_plugin())
				flags |= XMMS_CTRL_PLUGIN_ACTIVE;
			if (output_init_failed() &&
			    op == get_active_output_plugin())
				flags |= XMMS_CTRL_PLUGIN_FAILED;
			append_plugin(result, index++, category, flags,
				      op->description, op->filename);
		}
		break;
	case XMMS_CTRL_PLUGIN_GENERAL:
		for (node = get_general_list(); node; node = node->next)
		{
			GeneralPlugin *gp = node->data;

			append_plugin(result, index, category,
				      plugin_flags(general_enabled(index),
						   FALSE,
						   gp->configure != NULL,
						   gp->about != NULL),
				      gp->description, gp->filename);
			index++;
		}
		break;
	case XMMS_CTRL_PLUGIN_VIS:
		for (node = get_vis_list(); node; node = node->next)
		{
			VisPlugin *vp = node->data;

			append_plugin(result, index, category,
				      plugin_flags(vis_enabled(index),
						   FALSE,
						   vp->configure != NULL,
						   vp->about != NULL),
				      vp->description, vp->filename);
			index++;
		}
		break;
	case XMMS_CTRL_PLUGIN_EFFECT:
		for (node = get_effect_list(); node; node = node->next)
		{
			EffectPlugin *ep = node->data;

			append_plugin(result, index, category,
				      plugin_flags(effect_enabled(index),
						   FALSE,
						   ep->configure != NULL,
						   ep->about != NULL),
				      ep->description, ep->filename);
			index++;
		}
		break;
	case XMMS_CTRL_PLUGIN_VIS_CLIENT:
		for (node = vis_host_plugins_list(); node; node = node->next)
		{
			VisHostPluginEntry *entry = node->data;

			append_plugin(result, index++, category,
				      plugin_flags(vis_host_lifecycle_enabled(entry->path),
						   FALSE, entry->configurable,
						   entry->aboutable),
				      entry->description, entry->path);
		}
		break;
	default:
		break;
	}
	return result;
}

gboolean core_plugin_set_enabled(gpointer data, guint16 category,
				 const gchar *identity, gboolean enabled)
{
	guint16 index;
	gpointer plugin;
	gboolean was_enabled;

	(void) data;
	switch (category)
	{
	case XMMS_CTRL_PLUGIN_INPUT:
		if (!find_plugin(category, identity, &index, &plugin))
			return FALSE;
		was_enabled = !g_list_find(disabled_iplugins, plugin);
		if (was_enabled == enabled)
			return TRUE;
		if (enabled)
			disabled_iplugins =
				g_list_remove(disabled_iplugins, plugin);
		else
			disabled_iplugins =
				g_list_append(disabled_iplugins, plugin);
		break;
	case XMMS_CTRL_PLUGIN_GENERAL:
	case XMMS_CTRL_PLUGIN_VIS:
	case XMMS_CTRL_PLUGIN_EFFECT:
		if (!find_plugin(category, identity, &index, &plugin))
			return FALSE;
		if (category == XMMS_CTRL_PLUGIN_GENERAL &&
		    general_enabled(index) == enabled)
			return TRUE;
		if (category == XMMS_CTRL_PLUGIN_VIS &&
		    vis_enabled(index) == enabled)
			return TRUE;
		if (category == XMMS_CTRL_PLUGIN_EFFECT &&
		    effect_enabled(index) == enabled)
			return TRUE;
		if (category == XMMS_CTRL_PLUGIN_GENERAL)
			enable_general_plugin(index, enabled);
		else if (category == XMMS_CTRL_PLUGIN_VIS)
			enable_vis_plugin(index, enabled);
		else
			enable_effect_plugin(index, enabled);
		break;
	case XMMS_CTRL_PLUGIN_VIS_CLIENT:
		return vis_host_control_set_enabled(identity, enabled);
	default:
		return FALSE;
	}
	save_config();
	ctrlsocket_backend_plugins_changed();
	return TRUE;
}

gboolean core_plugin_configure(gpointer data, guint16 category,
			       const gchar *identity)
{
	guint16 index;
	gpointer plugin;

	(void) data;
	switch (category)
	{
	case XMMS_CTRL_PLUGIN_INPUT:
		if (!find_plugin(category, identity, &index, &plugin) ||
		    !((InputPlugin *) plugin)->configure)
			return FALSE;
		input_configure(index);
		return TRUE;
	case XMMS_CTRL_PLUGIN_OUTPUT:
		if (!find_plugin(category, identity, &index, &plugin) ||
		    !((OutputPlugin *) plugin)->configure)
			return FALSE;
		output_configure(index);
		return TRUE;
	case XMMS_CTRL_PLUGIN_GENERAL:
		if (!find_plugin(category, identity, &index, &plugin) ||
		    !((GeneralPlugin *) plugin)->configure)
			return FALSE;
		general_configure(index);
		return TRUE;
	case XMMS_CTRL_PLUGIN_VIS:
		if (!find_plugin(category, identity, &index, &plugin) ||
		    !((VisPlugin *) plugin)->configure)
			return FALSE;
		vis_configure(index);
		return TRUE;
	case XMMS_CTRL_PLUGIN_EFFECT:
		if (!find_plugin(category, identity, &index, &plugin) ||
		    !((EffectPlugin *) plugin)->configure)
			return FALSE;
		effect_configure(index);
		return TRUE;
	case XMMS_CTRL_PLUGIN_VIS_CLIENT:
		return vis_host_control_configure(identity);
	default:
		return FALSE;
	}
}

gboolean core_plugin_about(gpointer data, guint16 category,
			   const gchar *identity)
{
	guint16 index;
	gpointer plugin;

	(void) data;
	switch (category)
	{
	case XMMS_CTRL_PLUGIN_INPUT:
		if (!find_plugin(category, identity, &index, &plugin) ||
		    !((InputPlugin *) plugin)->about)
			return FALSE;
		input_about(index);
		return TRUE;
	case XMMS_CTRL_PLUGIN_OUTPUT:
		if (!find_plugin(category, identity, &index, &plugin) ||
		    !((OutputPlugin *) plugin)->about)
			return FALSE;
		output_about(index);
		return TRUE;
	case XMMS_CTRL_PLUGIN_GENERAL:
		if (!find_plugin(category, identity, &index, &plugin) ||
		    !((GeneralPlugin *) plugin)->about)
			return FALSE;
		general_about(index);
		return TRUE;
	case XMMS_CTRL_PLUGIN_VIS:
		if (!find_plugin(category, identity, &index, &plugin) ||
		    !((VisPlugin *) plugin)->about)
			return FALSE;
		vis_about(index);
		return TRUE;
	case XMMS_CTRL_PLUGIN_EFFECT:
		if (!find_plugin(category, identity, &index, &plugin) ||
		    !((EffectPlugin *) plugin)->about)
			return FALSE;
		effect_about(index);
		return TRUE;
	case XMMS_CTRL_PLUGIN_VIS_CLIENT:
		return vis_host_control_about(identity);
	default:
		return FALSE;
	}
}

gboolean core_select_output(gpointer data, const gchar *identity)
{
	guint16 index;
	gpointer plugin;
	OutputPlugin *op;

	(void) data;
	if (!find_plugin(XMMS_CTRL_PLUGIN_OUTPUT, identity, &index, &plugin))
		return FALSE;
	op = plugin;
	if (op != get_current_output_plugin())
	{
		set_current_output_plugin(index);
		save_config();
		ctrlsocket_backend_plugins_changed();
	}
	return TRUE;
}
