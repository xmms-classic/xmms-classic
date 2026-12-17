/*  XMMS - Cross-platform multimedia player
 *
 *  Shared vis client module loading and descriptor validation. The
 *  vis client host and the player core's vis host plugin registry both
 *  load modules through this code, so a module accepted by one is
 *  accepted by the other. No toolkit types appear here.
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <gmodule.h>

#include "visclient.h"

static gboolean valid_wants(guint16 wants)
{
	return wants != 0 &&
	       (wants & ~(XMMS_VIS_CLIENT_WANT_PCM |
			  XMMS_VIS_CLIENT_WANT_FREQ)) == 0;
}

static gboolean valid_channels(guint16 wants, guint16 want,
			       guint16 channels)
{
	if (!(wants & want))
		return channels <= 2;
	return channels >= 1 && channels <= 2;
}

gboolean xmms_vis_client_descriptor_valid(const XmmsVisClient *info)
{
	if (!info || info->abi_version != XMMS_VIS_CLIENT_ABI_VERSION)
		return FALSE;
	if (info->size < G_STRUCT_OFFSET(XmmsVisClient, render) +
			 sizeof(info->render))
		return FALSE;
	if (!info->name || !info->description)
		return FALSE;
	if (!valid_wants(info->wants))
		return FALSE;
	if (!valid_channels(info->wants, XMMS_VIS_CLIENT_WANT_PCM,
			    info->pcm_channels))
		return FALSE;
	if (!valid_channels(info->wants, XMMS_VIS_CLIENT_WANT_FREQ,
			    info->freq_channels))
		return FALSE;
	return info->init && info->cleanup && info->render;
}

gboolean xmms_vis_client_has_configure(const XmmsVisClient *info)
{
	return info &&
	       info->size >= G_STRUCT_OFFSET(XmmsVisClient, configure) +
			       sizeof (info->configure) &&
	       info->configure != NULL;
}

gboolean xmms_vis_client_has_about(const XmmsVisClient *info)
{
	return info &&
	       info->size >= G_STRUCT_OFFSET(XmmsVisClient, about) +
			       sizeof (info->about) &&
	       info->about != NULL;
}

const gchar *xmms_vis_client_icon_path(const XmmsVisClient *info)
{
	if (!info ||
	    info->size < G_STRUCT_OFFSET(XmmsVisClient, icon_path) +
				 sizeof (info->icon_path))
		return NULL;
	return info->icon_path;
}

const gchar *xmms_vis_client_app_id(const XmmsVisClient *info)
{
	if (!info ||
	    info->size < G_STRUCT_OFFSET(XmmsVisClient, app_id) +
				 sizeof (info->app_id))
		return NULL;
	return info->app_id;
}

gboolean xmms_vis_client_show_configure(const XmmsVisClient *info)
{
	if (!xmms_vis_client_has_configure(info))
		return FALSE;
	info->configure();
	return TRUE;
}

gboolean xmms_vis_client_show_about(const XmmsVisClient *info)
{
	if (!xmms_vis_client_has_about(info))
		return FALSE;
	info->about();
	return TRUE;
}

const XmmsVisClient *xmms_vis_client_module_open(const gchar *path,
						 GModule **module,
						 GError **error)
{
	typedef const XmmsVisClient *(*InfoFunc)(void);
	GModule *handle;
	gpointer symbol = NULL;
	InfoFunc info_func;
	const XmmsVisClient *info;

	if (module)
		*module = NULL;
	if (!g_module_supported())
	{
		g_set_error(error, G_MODULE_ERROR, G_MODULE_ERROR_FAILED,
			    "modules are not supported on this platform");
		return NULL;
	}
	handle = g_module_open(path, G_MODULE_BIND_LOCAL);
	if (!handle)
	{
		g_set_error(error, G_MODULE_ERROR, G_MODULE_ERROR_FAILED,
			    "%s", g_module_error());
		return NULL;
	}
	if (!g_module_symbol(handle, XMMS_VIS_CLIENT_INFO_SYMBOL,
			     &symbol) || !symbol)
	{
		g_set_error(error, G_MODULE_ERROR, G_MODULE_ERROR_FAILED,
			    "%s does not export %s", path,
			    XMMS_VIS_CLIENT_INFO_SYMBOL);
		g_module_close(handle);
		return NULL;
	}
	info_func = (InfoFunc) symbol;
	info = info_func();
	if (!xmms_vis_client_descriptor_valid(info))
	{
		g_set_error(error, G_MODULE_ERROR, G_MODULE_ERROR_FAILED,
			    "%s has an incompatible visualizer ABI", path);
		g_module_close(handle);
		return NULL;
	}
	if (module)
		*module = handle;
	return info;
}
